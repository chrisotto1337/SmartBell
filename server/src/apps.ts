import { canModify } from "./access";
import type { MemberRow } from "./db";
import { configChanged } from "./devices";
import type { Bindings } from "./env";

export interface AppRow {
  id: string;
  member_id: string;
  family_id: string;
  name: string;
  description: string;
  code: string;
  visibility: "private" | "family" | "public";
  family_status: "pending" | "approved";
  approved_name: string | null;
  approved_code: string | null;
  approved_at: number | null;
  review: "none" | "pending" | "approved" | "rejected";
  public_name: string | null;
  public_code: string | null;
  reviewed_at: number | null;
  created_at: number;
  updated_at: number;
}

export const MAX_APPS_PER_DEVICE = 4; // SB_MAX_APPS in the firmware
export const MAX_CODE_BYTES = 16 * 1024; // SB_APP_CODE_MAX

export async function getApp(db: D1Database, id: string): Promise<AppRow | null> {
  return db.prepare("SELECT * FROM apps WHERE id = ?").bind(id).first<AppRow>();
}

export function visibleTo(app: AppRow, member: MemberRow): boolean {
  if (app.member_id === member.id) return true;
  if (app.family_id === member.family_id) return app.visibility !== "private";
  return app.visibility === "public" && app.public_code !== null;
}

/** The code a clock of this member runs: the family-approved or the publicly approved copy. */
export function runnable(app: AppRow, member: MemberRow): { name: string; code: string; version: number } | null {
  if (!visibleTo(app, member)) return null;
  if (app.family_id === member.family_id) {
    return app.approved_code !== null
      ? { name: app.approved_name ?? app.name, code: app.approved_code, version: app.approved_at ?? 0 }
      : null;
  }
  return app.public_code !== null
    ? { name: app.public_name ?? app.name, code: app.public_code, version: app.reviewed_at ?? 0 }
    : null;
}

export function canEditApp(actor: MemberRow, app: AppRow, author: MemberRow | null): boolean {
  if (app.member_id === actor.id) return true;
  return author !== null && canModify(actor, author);
}

/** A parent who manages the author. Admins' own apps are approved right away. */
export function canApprove(actor: MemberRow, author: MemberRow): boolean {
  if (actor.role !== "admin" || actor.family_id !== author.family_id) return false;
  return actor.id === author.id || canModify(actor, author);
}

/** Apps installed on a device, ready for the config message. */
export async function deviceApps(db: D1Database, deviceId: string, owner: MemberRow) {
  const { results } = await db
    .prepare(
      "SELECT a.* FROM device_apps d JOIN apps a ON a.id = d.app_id WHERE d.device_id = ? ORDER BY d.position",
    )
    .bind(deviceId)
    .all<AppRow>();
  return results.flatMap((app) => {
    const run = runnable(app, owner);
    return run ? [{ id: app.id, ...run }] : [];
  });
}

export async function appChanged(env: Bindings, appId: string): Promise<void> {
  const { results } = await env.DB.prepare("SELECT device_id FROM device_apps WHERE app_id = ?")
    .bind(appId)
    .all<{ device_id: string }>();
  await Promise.all(results.map((d) => configChanged(env, d.device_id)));
}
