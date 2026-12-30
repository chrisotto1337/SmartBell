import { Hono, type Context } from "hono";
import { canManageFor } from "../access";
import { getMember, type MemberRow } from "../db";
import {
  configChanged,
  getDevice,
  isOnline,
  listAlarms,
  MAX_ALARMS,
  notifyDevice,
  SOUNDS,
  type AlarmRow,
  nightJson,
  type DeviceRow,
} from "../devices";
import type { AppEnv } from "../env";
import { requireSession } from "../session";
import { DAY, newId, now } from "../util";
import { deviceApps, getApp, MAX_APPS_PER_DEVICE, runnable } from "../apps";
import { getSkin, nameFor, visibleTo } from "../skins";
import { readJson } from "./json";
import { canonicalTimeZone, DEFAULT_TIME_ZONE } from "../../../sdk/timezones.js";
import { getAccount, spotifyConfigured, URI, type AlarmMusic } from "../spotify";
import { devicePlugins, MAX_PLUGINS_PER_DEVICE, supportsPlugins, type PluginRow } from "../plugins";
import { canEncrypt, encrypt } from "../crypto";
import { MAX_WIFI, storedReport, validPassword, validSsid, wifiJson, wifiRows } from "../wifi";

export const devices = new Hono<AppEnv>();

devices.use("*", requireSession);

const TIME = /^([01]\d|2[0-3]):[0-5]\d$/;
const MAX_FAILED_PAIRINGS = 10;
const PAIRING_WINDOW = DAY / 96; // 15 minutes

function musicJson(m: AlarmMusic | undefined) {
  return m ? { uri: m.uri, name: m.name, deviceId: m.device_id, deviceName: m.device_name, volume: m.volume } : null;
}

async function musicFor(db: D1Database, deviceId: string): Promise<Map<string, AlarmMusic>> {
  const { results } = await db
    .prepare("SELECT m.* FROM alarm_music m JOIN alarms a ON a.id = m.alarm_id WHERE a.device_id = ?")
    .bind(deviceId)
    .all<AlarmMusic & { alarm_id: string }>();
  return new Map(results.map((m) => [m.alarm_id, m]));
}

function alarmJson(a: AlarmRow, music?: AlarmMusic) {
  return {
    music: musicJson(music),
    id: a.id,
    time: a.time,
    days: a.days,
    enabled: a.enabled === 1,
    snooze: a.snooze,
    sound: a.sound,
    label: a.label,
  };
}

async function deviceJson(c: Context<AppEnv>, d: DeviceRow, owner: MemberRow) {
  const skin = d.skin_id ? await getSkin(c.env.DB, d.skin_id) : null;
  const capabilities = d.capabilities ? JSON.parse(d.capabilities) : null;
  return {
    id: d.id,
    name: d.name,
    owner: { id: owner.id, nickname: owner.nickname },
    firmware: d.firmware,
    capabilities,
    pairedAt: d.paired_at,
    lastSeenAt: d.last_seen_at,
    online: await isOnline(c.env, d.id),
    skin: skin && visibleTo(skin, owner) ? { id: skin.id, name: nameFor(skin, owner) } : null,
    apps: (await deviceApps(c.env.DB, d.id, owner)).map((a) => ({ id: a.id, name: a.name })),
    // Set per member by a parent, see routes/family.ts. Older firmware ignores it.
    appLimit: { minutes: owner.app_minutes, supported: capabilities?.appLimit === true },
    night: nightJson(d),
    // Older firmware ignores the time zone and stays on German time.
    timeZone: { name: d.time_zone ?? DEFAULT_TIME_ZONE, supported: capabilities?.timeZone === true },
    plugins: {
      supported: supportsPlugins(d.capabilities, "xtensa"),
      installed: (await devicePlugins(c.env.DB, d.id)).map((p) => ({
        name: p.name,
        version: p.version,
        title: c.get("member").locale === "en" ? p.title_en : p.title_de,
      })),
      status: d.plugin_status ? JSON.parse(d.plugin_status) : null,
      statusAt: d.plugin_status_at,
    },
    battery: d.battery === null ? null : { percent: d.battery, charging: d.charging === 1, at: d.battery_at },
    wifi: wifiJson(d, await wifiRows(c.env.DB, d.id), canEncrypt(c.env)),
  };
}

/** Night mode from the app, or null if it is not valid. */
function parseNight(v: unknown): { enabled: boolean; from: string; to: string; brightness: number } | null {
  if (!v || typeof v !== "object") return null;
  const n = v as Record<string, unknown>;
  if (typeof n.enabled !== "boolean") return null;
  if (typeof n.from !== "string" || !TIME.test(n.from) || typeof n.to !== "string" || !TIME.test(n.to)) return null;
  if (typeof n.brightness !== "number" || !Number.isInteger(n.brightness) || n.brightness < 5 || n.brightness > 100) {
    return null;
  }
  return { enabled: n.enabled, from: n.from, to: n.to, brightness: n.brightness };
}

function utf8Length(s: string): number {
  return new TextEncoder().encode(s).length;
}

function isValidName(v: unknown): v is string {
  return typeof v === "string" && v.trim().length >= 1 && v.trim().length <= 40;
}

/** Loads a device the caller may manage, or null. */
async function loadDevice(c: Context<AppEnv>, id: string) {
  const device = await getDevice(c.env.DB, id);
  if (!device) return null;
  const owner = await getMember(c.env.DB, device.member_id);
  if (!owner || !canManageFor(c.get("member"), owner)) return null;
  return { device, owner };
}

// ---- Devices

/** Own devices, or those of a family member the caller manages (?member=…). */
devices.get("/", async (c) => {
  const me = c.get("member");
  const memberId = c.req.query("member") ?? me.id;
  const owner = memberId === me.id ? me : await getMember(c.env.DB, memberId);
  if (!owner || !canManageFor(me, owner)) return c.json({ error: "not_found" }, 404);
  const { results } = await c.env.DB.prepare("SELECT * FROM devices WHERE member_id = ? ORDER BY paired_at")
    .bind(owner.id)
    .all<DeviceRow>();
  return c.json({ devices: await Promise.all(results.map((d) => deviceJson(c, d, owner))) });
});

/** Pairs the device that shows this code, for the caller or a member they manage. */
devices.post("/pair", async (c) => {
  const me = c.get("member");
  const body = await readJson<{ code?: unknown; name?: unknown; memberId?: unknown }>(c);
  const code = typeof body?.code === "string" ? body.code.replace(/\s/g, "") : "";
  const name = isValidName(body?.name) ? body.name.trim() : "SmartBell";
  if (!/^\d{6}$/.test(code)) return c.json({ error: "invalid_input" }, 400);

  const owner =
    typeof body?.memberId === "string" && body.memberId !== me.id ? await getMember(c.env.DB, body.memberId) : me;
  if (!owner || !canManageFor(me, owner)) return c.json({ error: "not_found" }, 404);

  const db = c.env.DB;
  const recent = await db
    .prepare("SELECT COUNT(*) AS n FROM pairing_attempts WHERE member_id = ? AND at > ?")
    .bind(me.id, now() - PAIRING_WINDOW)
    .first<{ n: number }>();
  if ((recent?.n ?? 0) >= MAX_FAILED_PAIRINGS) return c.json({ error: "too_many_attempts" }, 429);

  const pairing = await db
    .prepare("SELECT * FROM pairing_codes WHERE code = ? AND expires_at > ?")
    .bind(code, now())
    .first<{ device_id: string; secret_hash: string; capabilities: string | null; firmware: string | null }>();
  if (!pairing) {
    await db.prepare("INSERT INTO pairing_attempts (member_id, at) VALUES (?, ?)").bind(me.id, now()).run();
    return c.json({ error: "pairing_code_invalid" }, 404);
  }

  const pairedAt = now();
  await db.batch([
    db.prepare("DELETE FROM pairing_codes WHERE code = ?").bind(code),
    // A device that was paired before gets a fresh start.
    db.prepare("DELETE FROM devices WHERE id = ?").bind(pairing.device_id),
    db
      .prepare(
        "INSERT INTO devices (id, member_id, name, secret_hash, capabilities, firmware, config_version, paired_at, last_seen_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
      )
      .bind(
        pairing.device_id,
        owner.id,
        name,
        pairing.secret_hash,
        pairing.capabilities,
        pairing.firmware,
        pairedAt,
        pairedAt,
        pairedAt,
      ),
  ]);
  await notifyDevice(c.env, pairing.device_id);
  const device = (await getDevice(db, pairing.device_id))!;
  return c.json({ device: await deviceJson(c, device, owner) }, 201);
});

devices.get("/:id", async (c) => {
  const found = await loadDevice(c, c.req.param("id"));
  if (!found) return c.json({ error: "not_found" }, 404);
  const alarms = await listAlarms(c.env.DB, found.device.id);
  const music = await musicFor(c.env.DB, found.device.id);
  return c.json({
    device: await deviceJson(c, found.device, found.owner),
    alarms: alarms.map((a) => alarmJson(a, music.get(a.id))),
  });
});

devices.patch("/:id", async (c) => {
  const found = await loadDevice(c, c.req.param("id"));
  if (!found) return c.json({ error: "not_found" }, 404);
  const body = await readJson<{ name?: unknown; skinId?: unknown; night?: unknown; timeZone?: unknown }>(c);
  if (!body || [body.name, body.skinId, body.night, body.timeZone].every((v) => v === undefined)) {
    return c.json({ error: "invalid_input" }, 400);
  }
  const night = body.night === undefined ? undefined : parseNight(body.night);
  if (night === null) return c.json({ error: "invalid_input" }, 400);
  const timeZone = body.timeZone === undefined ? undefined : canonicalTimeZone(body.timeZone);
  if (timeZone === null) return c.json({ error: "invalid_input" }, 400);
  if (body.name !== undefined) {
    if (!isValidName(body.name)) return c.json({ error: "invalid_input" }, 400);
    await c.env.DB.prepare("UPDATE devices SET name = ? WHERE id = ?").bind(body.name.trim(), found.device.id).run();
  }
  if (body.skinId !== undefined) {
    if (body.skinId !== null) {
      if (typeof body.skinId !== "string") return c.json({ error: "invalid_input" }, 400);
      const skin = await getSkin(c.env.DB, body.skinId);
      // The clock's owner must be allowed to use the skin, not just the caller.
      if (!skin || !visibleTo(skin, found.owner)) return c.json({ error: "not_found" }, 404);
    }
    await c.env.DB.prepare("UPDATE devices SET skin_id = ? WHERE id = ?").bind(body.skinId, found.device.id).run();
    await configChanged(c.env, found.device.id);
  }
  if (night) {
    await c.env.DB.prepare(
      "UPDATE devices SET night_enabled = ?, night_from = ?, night_to = ?, night_brightness = ? WHERE id = ?",
    )
      .bind(night.enabled ? 1 : 0, night.from, night.to, night.brightness, found.device.id)
      .run();
    await configChanged(c.env, found.device.id);
  }
  if (timeZone) {
    await c.env.DB.prepare("UPDATE devices SET time_zone = ? WHERE id = ?").bind(timeZone, found.device.id).run();
    await configChanged(c.env, found.device.id);
  }
  return c.json({ ok: true });
});

/** Sets the apps on a clock, in launcher order. Only approved apps the owner may use. */
devices.put("/:id/apps", async (c) => {
  const found = await loadDevice(c, c.req.param("id"));
  if (!found) return c.json({ error: "not_found" }, 404);
  const body = await readJson<{ appIds?: unknown }>(c);
  const ids = body?.appIds;
  if (!Array.isArray(ids) || ids.some((x) => typeof x !== "string") || new Set(ids).size !== ids.length) {
    return c.json({ error: "invalid_input" }, 400);
  }
  if (ids.length > MAX_APPS_PER_DEVICE) return c.json({ error: "too_many_apps_on_clock" }, 409);
  for (const id of ids as string[]) {
    const app = await getApp(c.env.DB, id);
    if (!app || !runnable(app, found.owner)) return c.json({ error: "app_not_approved" }, 409);
  }
  const db = c.env.DB;
  await db.batch([
    db.prepare("DELETE FROM device_apps WHERE device_id = ?").bind(found.device.id),
    ...(ids as string[]).map((id, i) =>
      db.prepare("INSERT INTO device_apps (device_id, app_id, position) VALUES (?, ?, ?)").bind(found.device.id, id, i),
    ),
  ]);
  await configChanged(c.env, found.device.id);
  return c.json({ ok: true });
});

/**
 * Sets the plugins on a clock. Only a family admin may: plugins are native
 * code, so a grown-up decides, also for their own clock.
 */
devices.put("/:id/plugins", async (c) => {
  const found = await loadDevice(c, c.req.param("id"));
  if (!found) return c.json({ error: "not_found" }, 404);
  const me = c.get("member");
  if (me.role !== "admin") return c.json({ error: "forbidden" }, 403);
  const body = await readJson<{ names?: unknown }>(c);
  const names = body?.names;
  if (!Array.isArray(names) || names.some((x) => typeof x !== "string") || new Set(names).size !== names.length) {
    return c.json({ error: "invalid_input" }, 400);
  }
  if (names.length > MAX_PLUGINS_PER_DEVICE) return c.json({ error: "too_many_plugins" }, 409);
  const db = c.env.DB;
  for (const name of names as string[]) {
    const plugin = await db.prepare("SELECT * FROM plugins WHERE name = ?").bind(name).first<PluginRow>();
    if (!plugin) return c.json({ error: "not_found" }, 404);
    if (!supportsPlugins(found.device.capabilities, plugin.arch)) return c.json({ error: "not_supported" }, 409);
  }
  const keep = new Set(names as string[]);
  const current = await devicePlugins(db, found.device.id);
  const at = now();
  const changes = [
    ...current
      .filter((p) => !keep.has(p.name))
      .map((p) => db.prepare("DELETE FROM device_plugins WHERE device_id = ? AND plugin_name = ?").bind(found.device.id, p.name)),
    ...(names as string[])
      .filter((n) => !current.some((p) => p.name === n))
      .map((n) =>
        db
          .prepare("INSERT INTO device_plugins (device_id, plugin_name, approved_by, approved_at) VALUES (?, ?, ?, ?)")
          .bind(found.device.id, n, me.id, at),
      ),
  ];
  if (changes.length > 0) await db.batch(changes);
  await configChanged(c.env, found.device.id);
  return c.json({ ok: true });
});

/** Unpairs: the device forgets its alarms and shows a new pairing code. */
devices.delete("/:id", async (c) => {
  const found = await loadDevice(c, c.req.param("id"));
  if (!found) return c.json({ error: "not_found" }, 404);
  await c.env.DB.prepare("DELETE FROM devices WHERE id = ?").bind(found.device.id).run();
  await notifyDevice(c.env, found.device.id);
  return c.json({ ok: true });
});

// ---- Wi-Fi profiles

/** Adds a profile (or a new password for one). It reaches the clock when it is online. */
devices.post("/:id/wifi", async (c) => {
  const found = await loadDevice(c, c.req.param("id"));
  if (!found) return c.json({ error: "not_found" }, 404);
  if (!canEncrypt(c.env)) return c.json({ error: "wifi_unavailable" }, 503);
  const body = await readJson<{ ssid?: unknown; password?: unknown }>(c);
  if (!body || !validSsid(body.ssid) || !validPassword(body.password)) return c.json({ error: "invalid_input" }, 400);
  const id = found.device.id;
  const ssid = body.ssid;
  const report = storedReport(found.device);
  const rows = await wifiRows(c.env.DB, id);
  const names = new Set([...(report?.profiles ?? []), ...rows.filter((r) => r.action === "add").map((r) => r.ssid)]);
  for (const r of rows) if (r.action === "remove") names.delete(r.ssid);
  if (!names.has(ssid) && names.size >= MAX_WIFI) return c.json({ error: "wifi_full" }, 409);
  const password = await encrypt(c.env, body.password);
  await c.env.DB.prepare(
    `INSERT INTO wifi_profiles (device_id, ssid, action, password, sent_at, created_at) VALUES (?, ?, 'add', ?, NULL, ?)
     ON CONFLICT (device_id, ssid) DO UPDATE SET action = 'add', password = excluded.password, sent_at = NULL`,
  )
    .bind(id, ssid, password, now())
    .run();
  await notifyDevice(c.env, id);
  return c.json({ ok: true }, 201);
});

/** Removes a profile from the clock. Not the one it is using: that would cut it off. */
devices.delete("/:id/wifi", async (c) => {
  const found = await loadDevice(c, c.req.param("id"));
  if (!found) return c.json({ error: "not_found" }, 404);
  const ssid = c.req.query("ssid");
  if (!validSsid(ssid)) return c.json({ error: "invalid_input" }, 400);
  const id = found.device.id;
  const report = storedReport(found.device);
  if (report?.active === ssid) return c.json({ error: "wifi_active" }, 409);
  const onClock = report?.profiles.includes(ssid) ?? false;
  if (onClock) {
    await c.env.DB.prepare(
      `INSERT INTO wifi_profiles (device_id, ssid, action, password, sent_at, created_at) VALUES (?, ?, 'remove', NULL, NULL, ?)
       ON CONFLICT (device_id, ssid) DO UPDATE SET action = 'remove', password = NULL, sent_at = NULL`,
    )
      .bind(id, ssid, now())
      .run();
    await notifyDevice(c.env, id);
  } else {
    // Never reached the clock: just forget it here.
    const result = await c.env.DB.prepare("DELETE FROM wifi_profiles WHERE device_id = ? AND ssid = ?").bind(id, ssid).run();
    if (result.meta.changes === 0) return c.json({ error: "not_found" }, 404);
  }
  return c.json({ ok: true });
});

// ---- Alarms

type AlarmInput = { time: string; days: number; enabled: boolean; snooze: number; sound: string; label: string };

/** Validates a full alarm (create) or the given fields (update). Returns null if invalid. */
function parseAlarm(body: Record<string, unknown> | null, partial: boolean): Partial<AlarmInput> | null {
  if (!body) return null;
  const out: Partial<AlarmInput> = {};
  const has = (k: string) => body[k] !== undefined;
  if (has("time") || !partial) {
    if (typeof body.time !== "string" || !TIME.test(body.time)) return null;
    out.time = body.time;
  }
  if (has("days") || !partial) {
    const days = body.days ?? 0;
    if (typeof days !== "number" || !Number.isInteger(days) || days < 0 || days > 127) return null;
    out.days = days;
  }
  if (has("enabled")) {
    if (typeof body.enabled !== "boolean") return null;
    out.enabled = body.enabled;
  }
  if (has("snooze")) {
    if (typeof body.snooze !== "number" || !Number.isInteger(body.snooze) || body.snooze < 1 || body.snooze > 30) return null;
    out.snooze = body.snooze;
  }
  if (has("sound")) {
    if (typeof body.sound !== "string" || !(SOUNDS as readonly string[]).includes(body.sound)) return null;
    out.sound = body.sound;
  }
  if (has("label")) {
    if (typeof body.label !== "string" || utf8Length(body.label.trim()) > 47) return null;
    out.label = body.label.trim();
  }
  return out;
}

devices.post("/:id/alarms", async (c) => {
  const found = await loadDevice(c, c.req.param("id"));
  if (!found) return c.json({ error: "not_found" }, 404);
  const input = parseAlarm(await readJson<Record<string, unknown>>(c), false);
  if (!input) return c.json({ error: "invalid_input" }, 400);
  const count = await c.env.DB.prepare("SELECT COUNT(*) AS n FROM alarms WHERE device_id = ?")
    .bind(found.device.id)
    .first<{ n: number }>();
  if ((count?.n ?? 0) >= MAX_ALARMS) return c.json({ error: "too_many_alarms" }, 409);
  const alarm: AlarmRow = {
    id: newId(),
    device_id: found.device.id,
    time: input.time!,
    days: input.days!,
    enabled: input.enabled === false ? 0 : 1,
    snooze: input.snooze ?? 9,
    sound: input.sound ?? "chime",
    label: input.label ?? "",
    created_at: now(),
    updated_at: now(),
  };
  await c.env.DB.prepare(
    "INSERT INTO alarms (id, device_id, time, days, enabled, snooze, sound, label, created_at, updated_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
  )
    .bind(alarm.id, alarm.device_id, alarm.time, alarm.days, alarm.enabled, alarm.snooze, alarm.sound, alarm.label, alarm.created_at, alarm.updated_at)
    .run();
  await configChanged(c.env, found.device.id);
  return c.json({ alarm: alarmJson(alarm) }, 201);
});

devices.patch("/:id/alarms/:alarmId", async (c) => {
  const found = await loadDevice(c, c.req.param("id"));
  if (!found) return c.json({ error: "not_found" }, 404);
  const alarm = await c.env.DB.prepare("SELECT * FROM alarms WHERE id = ? AND device_id = ?")
    .bind(c.req.param("alarmId"), found.device.id)
    .first<AlarmRow>();
  if (!alarm) return c.json({ error: "not_found" }, 404);
  const input = parseAlarm(await readJson<Record<string, unknown>>(c), true);
  if (!input) return c.json({ error: "invalid_input" }, 400);
  const next: AlarmRow = {
    ...alarm,
    ...(input.time !== undefined && { time: input.time }),
    ...(input.days !== undefined && { days: input.days }),
    ...(input.enabled !== undefined && { enabled: input.enabled ? 1 : 0 }),
    ...(input.snooze !== undefined && { snooze: input.snooze }),
    ...(input.sound !== undefined && { sound: input.sound }),
    ...(input.label !== undefined && { label: input.label }),
    updated_at: now(),
  };
  await c.env.DB.prepare(
    "UPDATE alarms SET time = ?, days = ?, enabled = ?, snooze = ?, sound = ?, label = ?, updated_at = ? WHERE id = ?",
  )
    .bind(next.time, next.days, next.enabled, next.snooze, next.sound, next.label, next.updated_at, next.id)
    .run();
  await configChanged(c.env, found.device.id);
  return c.json({ alarm: alarmJson(next, (await musicFor(c.env.DB, found.device.id)).get(next.id)) });
});

/**
 * Music for an alarm: a playlist from the clock owner's Spotify, played on one
 * of their Spotify Connect devices. The clock rings with its own sound as well.
 */
devices.put("/:id/alarms/:alarmId/music", async (c) => {
  const found = await loadDevice(c, c.req.param("id"));
  if (!found) return c.json({ error: "not_found" }, 404);
  const alarm = await c.env.DB.prepare("SELECT id FROM alarms WHERE id = ? AND device_id = ?")
    .bind(c.req.param("alarmId"), found.device.id)
    .first();
  if (!alarm) return c.json({ error: "not_found" }, 404);
  const body = await readJson<Record<string, unknown>>(c);
  const ok =
    body &&
    typeof body.uri === "string" &&
    URI.test(body.uri) &&
    typeof body.name === "string" &&
    body.name.trim().length > 0 &&
    body.name.length <= 100 &&
    (body.deviceId === null || (typeof body.deviceId === "string" && /^[A-Za-z0-9]{1,64}$/.test(body.deviceId))) &&
    typeof body.deviceName === "string" &&
    body.deviceName.length <= 60 &&
    typeof body.volume === "number" &&
    Number.isInteger(body.volume) &&
    body.volume >= 5 &&
    body.volume <= 100;
  if (!ok) return c.json({ error: "invalid_input" }, 400);
  if (!spotifyConfigured(c.env) || !(await getAccount(c.env, found.owner.id))) {
    return c.json({ error: "spotify_not_linked" }, 409);
  }
  await c.env.DB.prepare(
    `INSERT INTO alarm_music (alarm_id, uri, name, device_id, device_name, volume) VALUES (?, ?, ?, ?, ?, ?)
     ON CONFLICT (alarm_id) DO UPDATE SET uri = excluded.uri, name = excluded.name, device_id = excluded.device_id,
       device_name = excluded.device_name, volume = excluded.volume`,
  )
    .bind(alarm.id, body.uri, (body.name as string).trim(), body.deviceId, body.deviceName, body.volume)
    .run();
  return c.json({ ok: true });
});

devices.delete("/:id/alarms/:alarmId/music", async (c) => {
  const found = await loadDevice(c, c.req.param("id"));
  if (!found) return c.json({ error: "not_found" }, 404);
  await c.env.DB.prepare(
    "DELETE FROM alarm_music WHERE alarm_id = (SELECT id FROM alarms WHERE id = ? AND device_id = ?)",
  )
    .bind(c.req.param("alarmId"), found.device.id)
    .run();
  return c.json({ ok: true });
});

devices.delete("/:id/alarms/:alarmId", async (c) => {
  const found = await loadDevice(c, c.req.param("id"));
  if (!found) return c.json({ error: "not_found" }, 404);
  const result = await c.env.DB.prepare("DELETE FROM alarms WHERE id = ? AND device_id = ?")
    .bind(c.req.param("alarmId"), found.device.id)
    .run();
  if (result.meta.changes === 0) return c.json({ error: "not_found" }, 404);
  await configChanged(c.env, found.device.id);
  return c.json({ ok: true });
});
