import { decrypt } from "./crypto";
import type { DeviceRow } from "./devices";
import type { Bindings } from "./env";
import { now } from "./util";

/**
 * Wi-Fi profiles. The clock owns its list and reports it (names only). Profiles
 * added or removed in the app wait here until the clock is online, then go to it
 * as wifi_add / wifi_remove. Passwords from the app stay encrypted here, so a
 * profile can be sent again; the clock keeps its own copy encrypted too.
 */
export const MAX_WIFI = 10; // firmware limit, SB_MAX_WIFI
const NAME_MAX = 32; // bytes, the Wi-Fi limit
const PASS_MIN = 8; // WPA
const PASS_MAX = 64;
/** A report that crossed a message on the way is not taken as "deleted on the clock". */
const GRACE_MS = 10_000;

export interface WifiRow {
  device_id: string;
  ssid: string;
  action: "add" | "remove";
  password: string | null;
  sent_at: number | null;
  created_at: number;
}

export interface WifiReport {
  profiles: string[];
  active: string | null;
}

const bytes = (s: string) => new TextEncoder().encode(s).length;

export function validSsid(v: unknown): v is string {
  return typeof v === "string" && bytes(v) >= 1 && bytes(v) <= NAME_MAX && !/[\u0000-\u001f]/.test(v);
}

export function validPassword(v: unknown): v is string {
  if (typeof v !== "string" || /[\u0000-\u001f\u007f]/.test(v)) return false;
  const n = bytes(v);
  return n === 0 || (n >= PASS_MIN && n <= PASS_MAX);
}

export function parseReport(msg: Record<string, unknown>): WifiReport | null {
  if (!Array.isArray(msg.profiles) || msg.profiles.length > MAX_WIFI) return null;
  const profiles = msg.profiles.filter(validSsid);
  if (profiles.length !== msg.profiles.length) return null;
  const active = validSsid(msg.active) && profiles.includes(msg.active) ? msg.active : null;
  return { profiles, active };
}

export function storedReport(device: Pick<DeviceRow, "wifi">): WifiReport | null {
  if (!device.wifi) return null;
  try {
    return parseReport(JSON.parse(device.wifi));
  } catch {
    return null;
  }
}

export async function wifiRows(db: D1Database, deviceId: string): Promise<WifiRow[]> {
  const { results } = await db
    .prepare("SELECT * FROM wifi_profiles WHERE device_id = ? ORDER BY created_at")
    .bind(deviceId)
    .all<WifiRow>();
  return results;
}

/** What the app shows: the clock's list plus what is on its way. Never passwords. */
export function wifiJson(device: DeviceRow, rows: WifiRow[], canAdd: boolean) {
  const report = storedReport(device);
  const onClock = report?.profiles ?? [];
  const removing = new Set(rows.filter((r) => r.action === "remove").map((r) => r.ssid));
  const profiles: { ssid: string; active: boolean; onClock: boolean; pending: "add" | "remove" | null }[] = onClock.map(
    (ssid) => ({ ssid, active: report?.active === ssid, onClock: true, pending: removing.has(ssid) ? "remove" : null }),
  );
  for (const r of rows) {
    if (r.action === "add" && !onClock.includes(r.ssid)) {
      profiles.push({ ssid: r.ssid, active: false, onClock: false, pending: "add" });
    }
  }
  return { max: MAX_WIFI, reportedAt: device.wifi_at, canAdd, profiles };
}

/** Messages for the clock that have not gone out yet; marks them sent. */
export async function takeWifiMessages(env: Bindings, deviceId: string): Promise<object[]> {
  const rows = (await wifiRows(env.DB, deviceId)).filter((r) => r.sent_at === null);
  const out: object[] = [];
  for (const r of rows) {
    if (r.action === "remove") {
      out.push({ type: "wifi_remove", ssid: r.ssid });
    } else {
      let password: string;
      try {
        password = await decrypt(env, r.password ?? "");
      } catch {
        // The key changed: this password is lost, ask again in the app.
        await env.DB.prepare("DELETE FROM wifi_profiles WHERE device_id = ? AND ssid = ?").bind(deviceId, r.ssid).run();
        continue;
      }
      out.push({ type: "wifi_add", ssid: r.ssid, password });
    }
    await env.DB.prepare("UPDATE wifi_profiles SET sent_at = ? WHERE device_id = ? AND ssid = ?")
      .bind(now(), deviceId, r.ssid)
      .run();
  }
  return out;
}

/**
 * The clock told us its list. A sent profile that is missing was deleted on the
 * clock (or did not fit); a sent removal that is gone is done.
 */
export async function applyReport(db: D1Database, deviceId: string, report: WifiReport): Promise<void> {
  const t = now();
  await db.prepare("UPDATE devices SET wifi = ?, wifi_at = ? WHERE id = ?").bind(JSON.stringify(report), t, deviceId).run();
  for (const r of await wifiRows(db, deviceId)) {
    if (r.sent_at === null || t - r.sent_at < GRACE_MS) continue;
    const there = report.profiles.includes(r.ssid);
    if (!there) {
      await db.prepare("DELETE FROM wifi_profiles WHERE device_id = ? AND ssid = ?").bind(deviceId, r.ssid).run();
    } else if (r.action === "remove" && there) {
      // Did not arrive: try again with the next connection.
      await db.prepare("UPDATE wifi_profiles SET sent_at = NULL WHERE device_id = ? AND ssid = ?").bind(deviceId, r.ssid).run();
    }
  }
}
