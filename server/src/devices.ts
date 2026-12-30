import { getMember } from "./db";
import type { Bindings } from "./env";
import { deviceApps } from "./apps";
import { deviceSkin } from "./skins";
import { now } from "./util";
import { devicePlugins, supportsPlugins } from "./plugins";
import { getProfile } from "./ai";
import { timeZoneRule } from "../../sdk/timezones.js";

export interface DeviceRow {
  id: string;
  member_id: string;
  name: string;
  secret_hash: string;
  capabilities: string | null;
  firmware: string | null;
  config_version: number;
  paired_at: number;
  last_seen_at: number | null;
  skin_id: string | null;
  night_enabled: number;
  night_from: string;
  night_to: string;
  night_brightness: number;
  battery: number | null;
  charging: number | null;
  battery_at: number | null;
  plugin_status: string | null;
  plugin_status_at: number | null;
  wifi: string | null;
  wifi_at: number | null;
  time_zone: string | null;
}

export interface AlarmRow {
  id: string;
  device_id: string;
  time: string;
  days: number;
  enabled: number;
  snooze: number;
  sound: string;
  label: string;
  created_at: number;
  updated_at: number;
}

export const SOUNDS = ["chime", "birds", "beep"] as const;
export const MAX_ALARMS = 16; // firmware limit, SB_MAX_ALARMS
export const PAIRING_TTL = 10 * 60 * 1000;
export const UUID = /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/;

export async function getDevice(db: D1Database, id: string): Promise<DeviceRow | null> {
  return db.prepare("SELECT * FROM devices WHERE id = ?").bind(id).first<DeviceRow>();
}

export async function listAlarms(db: D1Database, deviceId: string): Promise<AlarmRow[]> {
  const { results } = await db
    .prepare("SELECT * FROM alarms WHERE device_id = ? ORDER BY time, created_at")
    .bind(deviceId)
    .all<AlarmRow>();
  return results;
}

/** What the device receives. Must match firmware/core/include/sb_config.h. */
export async function deviceConfig(db: D1Database, device: DeviceRow, aiReady = false) {
  const owner = await getMember(db, device.member_id);
  const alarms = await listAlarms(db, device.id);
  const skin = owner ? await deviceSkin(db, device.skin_id, owner, device.capabilities) : undefined;
  const apps = owner ? await deviceApps(db, device.id, owner) : [];
  const timeZone = timeZoneRule(device.time_zone);
  return {
    owner: owner?.nickname ?? "",
    locale: owner?.locale === "en" ? "en" : "de",
    version: device.config_version,
    alarms: alarms.map((a) => ({
      id: a.id,
      time: a.time,
      days: a.days,
      enabled: a.enabled === 1,
      snooze: a.snooze,
      sound: a.sound,
      label: a.label,
    })),
    ...(skin ? { skin } : {}),
    night: nightJson(device),
    ...(timeZone ? { timeZone } : {}),
    ai: { enabled: aiReady && (await getProfile(db, device.member_id)).enabled === 1 },
    ...(owner?.app_minutes ? { appMinutes: owner.app_minutes } : {}),
    apps: apps.map((a) => ({ id: a.id, name: a.name, version: a.version })),
    plugins: (await devicePlugins(db, device.id))
      .filter((p) => supportsPlugins(device.capabilities, p.arch))
      .map((p) => ({
        name: p.name,
        version: p.version,
        title: owner?.locale === "en" ? p.title_en : p.title_de,
        url: p.url,
        sha256: p.sha256,
        signature: p.signature,
      })),
  };
}

export function nightJson(d: DeviceRow) {
  return { enabled: d.night_enabled === 1, from: d.night_from, to: d.night_to, brightness: d.night_brightness };
}

/** Marks the config as changed and tells the device right away if it is online. */
export async function configChanged(env: Bindings, deviceId: string): Promise<void> {
  await env.DB.prepare("UPDATE devices SET config_version = ? WHERE id = ?").bind(now(), deviceId).run();
  await notifyDevice(env, deviceId);
}

export async function notifyDevice(env: Bindings, deviceId: string): Promise<void> {
  const stub = env.DEVICE.get(env.DEVICE.idFromName(deviceId));
  await stub.refresh();
}

export async function isOnline(env: Bindings, deviceId: string): Promise<boolean> {
  const stub = env.DEVICE.get(env.DEVICE.idFromName(deviceId));
  return stub.online();
}

/** Six digits, not starting with 0, so it reads well on the display. */
export function newPairingCode(): string {
  const n = crypto.getRandomValues(new Uint32Array(1))[0]! % 900000;
  return String(100000 + n);
}
