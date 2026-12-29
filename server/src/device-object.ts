import { DurableObject } from "cloudflare:workers";
import { aiConfigured } from "./ai";
import { pauseMusic, spotifyConfigured, wakeWithMusic, type AlarmMusic } from "./spotify";
import { deviceApps } from "./apps";
import { getMember } from "./db";
import { deviceConfig, getDevice, newPairingCode, PAIRING_TTL } from "./devices";
import type { Bindings } from "./env";
import { firmwareFor } from "./firmware";
import { now, safeEqual, sha256 } from "./util";
import { applyReport, parseReport, takeWifiMessages } from "./wifi";

/** What we remember about each socket, survives hibernation. */
interface Attachment {
  deviceId: string;
  /** This server as the clock reaches it, for the firmware address. */
  origin?: string;
  state: "new" | "pairing" | "authed";
  secretHash?: string;
  firmware?: string | null;
  caps?: string | null;
  /** The clock was told on this socket that it is not paired (any more). */
  toldUnpaired?: boolean;
}

/**
 * One instance per device. Holds the device's WebSocket and pushes changes.
 * Uses hibernation, so an idle connection costs nothing.
 */
export class DeviceConnection extends DurableObject<Bindings> {
  constructor(ctx: DurableObjectState, env: Bindings) {
    super(ctx, env);
    // Keep-alive pings are answered without waking the object.
    ctx.setWebSocketAutoResponse(new WebSocketRequestResponsePair("ping", "pong"));
  }

  async fetch(request: Request): Promise<Response> {
    const deviceId = request.headers.get("x-device-id");
    if (request.headers.get("upgrade") !== "websocket" || !deviceId) {
      return new Response("expected websocket", { status: 426 });
    }
    const pair = new WebSocketPair();
    const attachment: Attachment = { deviceId, origin: new URL(request.url).origin, state: "new" };
    this.ctx.acceptWebSocket(pair[1]);
    pair[1].serializeAttachment(attachment);
    return new Response(null, { status: 101, webSocket: pair[0] });
  }

  async webSocketMessage(ws: WebSocket, raw: string | ArrayBuffer): Promise<void> {
    if (typeof raw !== "string" || raw.length > 4096) return;
    let msg: Record<string, unknown>;
    try {
      msg = JSON.parse(raw);
    } catch {
      return;
    }
    const att = ws.deserializeAttachment() as Attachment;
    if (msg.type === "hello") await this.hello(ws, att, msg);
    else if (msg.type === "ring" && att.state === "authed") await this.ring(att, msg);
    else if (msg.type === "status" && att.state === "authed") await this.status(att, msg);
    else if (msg.type === "plugins" && att.state === "authed") await this.pluginStatus(att, msg);
    else if (msg.type === "wifi" && att.state === "authed") await this.wifiReport(att, msg);
    else if (msg.type === "update_check" && att.state === "authed") await this.updateCheck(ws, att);
  }

  async webSocketClose(ws: WebSocket, code: number): Promise<void> {
    try {
      ws.close(code === 1005 ? 1000 : code);
    } catch {
      // already closed
    }
  }

  /** The device says who it is: either log it in, or give it a pairing code. */
  private async hello(ws: WebSocket, att: Attachment, msg: Record<string, unknown>) {
    if (typeof msg.secret !== "string" || msg.secret.length !== 64) return this.reject(ws, "bad_hello");
    if (msg.deviceId !== att.deviceId) return this.reject(ws, "bad_hello");
    const secretHash = await sha256(msg.secret);
    const firmware = typeof msg.fw === "string" ? msg.fw.slice(0, 20) : null;
    const caps = msg.caps && typeof msg.caps === "object" ? JSON.stringify(msg.caps).slice(0, 1000) : null;

    const device = await getDevice(this.env.DB, att.deviceId);
    if (device) {
      if (!safeEqual(device.secret_hash, secretHash)) return this.reject(ws, "auth");
      await this.env.DB.prepare("UPDATE devices SET last_seen_at = ?, firmware = ?, capabilities = ? WHERE id = ?")
        .bind(now(), firmware, caps, device.id)
        .run();
      ws.serializeAttachment({ ...att, state: "authed", secretHash } satisfies Attachment);
      await this.sendConfig(ws);
      return;
    }

    // A clock that was offline while it was unpaired still believes it is paired and ignores
    // the code. So tell it first; it forgets its config and says hello again for the code.
    if (!att.toldUnpaired) {
      ws.serializeAttachment({ ...att, toldUnpaired: true } satisfies Attachment);
      ws.send(JSON.stringify({ type: "unpaired" }));
      return;
    }

    ws.serializeAttachment({ ...att, state: "pairing", secretHash, firmware, caps } satisfies Attachment);
    await this.sendPairingCode(ws);
  }

  private async sendPairingCode(ws: WebSocket) {
    const { deviceId, secretHash, firmware = null, caps = null } = ws.deserializeAttachment() as Attachment;
    const db = this.env.DB;
    await db.prepare("DELETE FROM pairing_codes WHERE device_id = ? OR expires_at < ?").bind(deviceId, now()).run();
    for (let attempt = 0; attempt < 5; attempt++) {
      const code = newPairingCode();
      try {
        await db
          .prepare(
            "INSERT INTO pairing_codes (code, device_id, secret_hash, capabilities, firmware, expires_at) VALUES (?, ?, ?, ?, ?, ?)",
          )
          .bind(code, deviceId, secretHash, caps, firmware, now() + PAIRING_TTL)
          .run();
        ws.send(JSON.stringify({ type: "pairing", code }));
        // Fresh code shortly before this one expires.
        await this.ctx.storage.setAlarm(now() + PAIRING_TTL - 30_000);
        return;
      } catch {
        // code taken, try another
      }
    }
  }

  /** Renews pairing codes for devices that are still waiting. */
  async alarm(): Promise<void> {
    for (const ws of this.ctx.getWebSockets()) {
      const att = ws.deserializeAttachment() as Attachment;
      if (att.state === "pairing") await this.sendPairingCode(ws);
    }
  }

  private async ring(att: Attachment, msg: Record<string, unknown>) {
    await this.env.DB.prepare("UPDATE devices SET last_seen_at = ? WHERE id = ?").bind(now(), att.deviceId).run();
    if (typeof msg.alarmId === "string") await this.music(att.deviceId, msg.alarmId, String(msg.event));
    // A one-time alarm is done after it rang; the device already switched it off.
    if ((msg.event === "dismissed" || msg.event === "timeout") && typeof msg.alarmId === "string") {
      const result = await this.env.DB.prepare(
        "UPDATE alarms SET enabled = 0, updated_at = ? WHERE id = ? AND device_id = ? AND days = 0 AND enabled = 1",
      )
        .bind(now(), msg.alarmId, att.deviceId)
        .run();
      if (result.meta.changes > 0) {
        await this.env.DB.prepare("UPDATE devices SET config_version = ? WHERE id = ?").bind(now(), att.deviceId).run();
        await this.refresh();
      }
    }
  }

  /** Spotify music for the alarm, if it has some. Runs after the reply, so the clock never waits. */
  private async music(deviceId: string, alarmId: string, event: string) {
    if (!["started", "resumed", "snoozed", "timeout"].includes(event) || !spotifyConfigured(this.env)) return;
    const row = await this.env.DB.prepare(
      `SELECT m.*, d.member_id FROM alarm_music m JOIN alarms a ON a.id = m.alarm_id JOIN devices d ON d.id = a.device_id
       WHERE m.alarm_id = ? AND a.device_id = ?`,
    )
      .bind(alarmId, deviceId)
      .first<AlarmMusic & { member_id: string }>();
    if (!row) return;
    const work =
      event === "started" || event === "resumed"
        ? wakeWithMusic(this.env, row.member_id, row)
        : pauseMusic(this.env, row.member_id, row);
    this.ctx.waitUntil(work);
  }

  /** Battery level, so parents see in the app when a clock needs charging. */
  private async status(att: Attachment, msg: Record<string, unknown>) {
    const battery = msg.battery;
    if (typeof battery !== "number" || !Number.isInteger(battery) || battery < 0 || battery > 100) return;
    await this.env.DB.prepare("UPDATE devices SET battery = ?, charging = ?, battery_at = ?, last_seen_at = ? WHERE id = ?")
      .bind(battery, msg.charging === true ? 1 : 0, now(), now(), att.deviceId)
      .run();
  }

  /** Safe mode and the state of each plugin, for the family admin. */
  private async pluginStatus(att: Attachment, msg: Record<string, unknown>) {
    const list = Array.isArray(msg.plugins) ? msg.plugins.slice(0, 4) : [];
    const plugins = list
      .filter((p): p is Record<string, unknown> => !!p && typeof p === "object")
      .map((p) => ({
        name: String(p.name ?? "").slice(0, 32),
        version: String(p.version ?? "").slice(0, 16),
        state: ["waiting", "loaded", "failed", "off"].includes(String(p.state)) ? String(p.state) : "waiting",
        error: String(p.error ?? "").slice(0, 80),
      }));
    const status = JSON.stringify({ safeMode: msg.safeMode === true, plugins });
    await this.env.DB.prepare("UPDATE devices SET plugin_status = ?, plugin_status_at = ? WHERE id = ?")
      .bind(status, now(), att.deviceId)
      .run();
  }

  /** Someone pressed "check for update" on the clock: look at GitHub now, not in an hour. */
  private async updateCheck(ws: WebSocket, att: Attachment) {
    const device = await getDevice(this.env.DB, att.deviceId);
    if (!device) return;
    const firmware = await firmwareFor(att.origin, this.env.FIRMWARE_REPO, device.capabilities, device.firmware, true);
    ws.send(JSON.stringify({ type: "update", firmware }));
  }

  /** The clock's Wi-Fi profiles (names only). */
  private async wifiReport(att: Attachment, msg: Record<string, unknown>) {
    const report = parseReport(msg);
    if (report) await applyReport(this.env.DB, att.deviceId, report);
  }

  private async sendConfig(ws: WebSocket) {
    const { deviceId, origin } = ws.deserializeAttachment() as Attachment;
    const device = await getDevice(this.env.DB, deviceId);
    if (!device) return;
    // Wi-Fi changes first: the clock reports its list after the config, so that list includes them.
    for (const m of await takeWifiMessages(this.env, deviceId)) ws.send(JSON.stringify(m));
    const config: Record<string, unknown> = await deviceConfig(this.env.DB, device, aiConfigured(this.env));
    const firmware = await firmwareFor(origin, this.env.FIRMWARE_REPO, device.capabilities, device.firmware);
    if (firmware) config.firmware = firmware;
    ws.send(JSON.stringify({ type: "config", config }));
    // App code travels separately, one message per app, after the list in the config.
    const owner = await getMember(this.env.DB, device.member_id);
    if (!owner) return;
    for (const app of await deviceApps(this.env.DB, device.id, owner)) {
      ws.send(JSON.stringify({ type: "app", id: app.id, version: app.version, code: app.code }));
    }
  }

  private reject(ws: WebSocket, code: string) {
    ws.send(JSON.stringify({ type: "error", code }));
    ws.close(4001, code);
  }

  /** Called by the Worker after anything changed: pairing, alarms, unpairing. */
  async refresh(): Promise<void> {
    for (const ws of this.ctx.getWebSockets()) {
      const att = ws.deserializeAttachment() as Attachment;
      const device = await getDevice(this.env.DB, att.deviceId);
      if (att.state === "authed") {
        if (device && device.secret_hash === att.secretHash) {
          await this.sendConfig(ws);
        } else {
          ws.serializeAttachment({ ...att, state: "new", toldUnpaired: true } satisfies Attachment);
          ws.send(JSON.stringify({ type: "unpaired" }));
        }
      } else if (att.state === "pairing" && device && device.secret_hash === att.secretHash) {
        ws.serializeAttachment({ ...att, state: "authed" } satisfies Attachment);
        await this.sendConfig(ws);
      }
    }
  }

  async online(): Promise<boolean> {
    return this.ctx
      .getWebSockets()
      .some((ws) => (ws.deserializeAttachment() as Attachment).state === "authed");
  }
}
