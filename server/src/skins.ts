import { resolveTheme, type ResolvedTheme, type Theme } from "../../sdk/skin.js";
import { canModify } from "./access";
import type { MemberRow } from "./db";
import { configChanged } from "./devices";
import type { Bindings } from "./env";

export interface SkinRow {
  id: string;
  member_id: string;
  family_id: string;
  name: string;
  theme: string;
  visibility: "private" | "family" | "public";
  review: "none" | "pending" | "approved" | "rejected";
  public_name: string | null;
  public_theme: string | null;
  reviewed_at: number | null;
  created_at: number;
  updated_at: number;
}

export async function getSkin(db: D1Database, id: string): Promise<SkinRow | null> {
  return db.prepare("SELECT * FROM skins WHERE id = ?").bind(id).first<SkinRow>();
}

/** Own family sees the live skin; everyone else only the approved copy. */
export function sameFamily(skin: SkinRow, member: MemberRow): boolean {
  return skin.family_id === member.family_id;
}

/** May this member see and use the skin? */
export function visibleTo(skin: SkinRow, member: MemberRow): boolean {
  if (skin.member_id === member.id) return true;
  if (sameFamily(skin, member)) return skin.visibility !== "private";
  // An approved copy stays visible while a newer version waits for review.
  return skin.visibility === "public" && skin.public_theme !== null;
}

/** Author, or an admin who manages the author. */
export function canEdit(actor: MemberRow, skin: SkinRow, author: MemberRow | null): boolean {
  if (skin.member_id === actor.id) return true;
  return author !== null && canModify(actor, author);
}

export function themeFor(skin: SkinRow, member: MemberRow): Theme {
  const json = sameFamily(skin, member) ? skin.theme : (skin.public_theme ?? skin.theme);
  return JSON.parse(json) as Theme;
}

export function nameFor(skin: SkinRow, member: MemberRow): string {
  return sameFamily(skin, member) ? skin.name : (skin.public_name ?? skin.name);
}

/** The resolved skin for a device owned by `owner`, or undefined for the default look. */
export async function deviceSkin(
  db: D1Database,
  skinId: string | null,
  owner: MemberRow,
  capabilities: string | null,
): Promise<ResolvedTheme | undefined> {
  if (!skinId) return undefined;
  const skin = await getSkin(db, skinId);
  if (!skin || !visibleTo(skin, owner)) return undefined;
  let shape = "round";
  try {
    shape = (JSON.parse(capabilities ?? "{}") as { display?: { shape?: string } }).display?.shape ?? "round";
  } catch {
    // keep round
  }
  return resolveTheme(themeFor(skin, owner), shape);
}

/** Pushes the new look to every clock that wears this skin. */
export async function skinChanged(env: Bindings, skinId: string): Promise<void> {
  const { results } = await env.DB.prepare("SELECT id FROM devices WHERE skin_id = ?")
    .bind(skinId)
    .all<{ id: string }>();
  await Promise.all(results.map((d) => configChanged(env, d.id)));
}

/** A skin is no longer public: clocks in other families go back to the default look. */
export async function removeFromOtherFamilies(env: Bindings, skin: SkinRow): Promise<void> {
  const { results } = await env.DB.prepare(
    `SELECT d.id FROM devices d JOIN members m ON m.id = d.member_id
     WHERE d.skin_id = ? AND m.family_id != ?`,
  )
    .bind(skin.id, skin.family_id)
    .all<{ id: string }>();
  for (const d of results) {
    await env.DB.prepare("UPDATE devices SET skin_id = NULL WHERE id = ?").bind(d.id).run();
    await configChanged(env, d.id);
  }
}
