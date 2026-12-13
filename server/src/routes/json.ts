import type { Context } from "hono";
import type { MemberRow, PasskeyRow } from "../db";

/** Parses a JSON object body, or returns null. */
export async function readJson<T extends object>(c: Context): Promise<Partial<T> | null> {
  try {
    const body: unknown = await c.req.json();
    return body && typeof body === "object" && !Array.isArray(body) ? (body as Partial<T>) : null;
  } catch {
    return null;
  }
}

export function memberJson(m: MemberRow) {
  return {
    id: m.id,
    nickname: m.nickname,
    role: m.role,
    isMaintainer: m.is_maintainer === 1,
    locale: m.locale,
    createdAt: m.created_at,
  };
}

export function passkeyJson(p: PasskeyRow) {
  return {
    id: p.id,
    label: p.label,
    createdAt: p.created_at,
    lastUsedAt: p.last_used_at,
    synced: p.backed_up === 1,
  };
}
