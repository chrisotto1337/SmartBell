import { Hono, type Context } from "hono";
import { canManageFor, canModify } from "../access";
import {
  AGE_GROUPS,
  aiConfigured,
  answer,
  base64,
  getProfile,
  inQuietHours,
  profileJson,
  speak,
  transcribe,
  type Locale,
} from "../ai";
import { getMember, type MemberRow } from "../db";
import { configChanged } from "../devices";
import type { AppEnv } from "../env";
import { requireSession } from "../session";
import { now, safeEqual, sha256 } from "../util";
import { readJson } from "./json";

const TIME = /^([01]\d|2[0-3]):[0-5]\d$/;
const MAX_AUDIO = 1024 * 1024;

/** Profiles, conversations and a text test, for the family. */
export const ai = new Hono<AppEnv>();
ai.use("*", requireSession);

/** You can see your own; parents see their kids'. */
async function visible(c: Context<AppEnv>, id: string): Promise<MemberRow | null> {
  const me = c.get("member");
  if (id === me.id) return me;
  const other = await getMember(c.env.DB, id);
  return other && canManageFor(me, other) ? other : null;
}

/** Only family admins change a profile or read a kid's conversations: for themselves, or for kids they manage. */
function mayControl(me: MemberRow, member: MemberRow): boolean {
  return me.role === "admin" && (me.id === member.id || canModify(me, member));
}

ai.get("/profiles/:memberId", async (c) => {
  const member = await visible(c, c.req.param("memberId"));
  if (!member) return c.json({ error: "not_found" }, 404);
  return c.json({
    configured: aiConfigured(c.env),
    profile: profileJson(await getProfile(c.env.DB, member.id)),
    canEdit: mayControl(c.get("member"), member),
  });
});

ai.put("/profiles/:memberId", async (c) => {
  const me = c.get("member");
  const member = await visible(c, c.req.param("memberId"));
  if (!member) return c.json({ error: "not_found" }, 404);
  if (!mayControl(me, member)) return c.json({ error: "forbidden" }, 403);
  const b = await readJson<Record<string, unknown>>(c);
  const ok =
    b &&
    typeof b.enabled === "boolean" &&
    AGE_GROUPS.includes(b.ageGroup as never) &&
    Number.isInteger(b.dailyQuestions) &&
    (b.dailyQuestions as number) >= 1 &&
    (b.dailyQuestions as number) <= 100 &&
    typeof b.quietFrom === "string" &&
    TIME.test(b.quietFrom) &&
    typeof b.quietTo === "string" &&
    TIME.test(b.quietTo) &&
    typeof b.notes === "string" &&
    b.notes.length <= 500;
  if (!ok) return c.json({ error: "invalid_input" }, 400);
  await c.env.DB.prepare(
    `INSERT INTO ai_profiles (member_id, enabled, age_group, daily_questions, quiet_from, quiet_to, notes, updated_by, updated_at)
     VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)
     ON CONFLICT (member_id) DO UPDATE SET enabled = excluded.enabled, age_group = excluded.age_group,
       daily_questions = excluded.daily_questions, quiet_from = excluded.quiet_from, quiet_to = excluded.quiet_to,
       notes = excluded.notes, updated_by = excluded.updated_by, updated_at = excluded.updated_at`,
  )
    .bind(member.id, b.enabled ? 1 : 0, b.ageGroup, b.dailyQuestions, b.quietFrom, b.quietTo, (b.notes as string).trim(), me.id, now())
    .run();
  // The clocks show or hide "Ask Claude".
  const { results } = await c.env.DB.prepare("SELECT id FROM devices WHERE member_id = ?").bind(member.id).all<{ id: string }>();
  for (const d of results) await configChanged(c.env, d.id);
  return c.json({ profile: profileJson(await getProfile(c.env.DB, member.id)) });
});

ai.get("/messages", async (c) => {
  const me = c.get("member");
  const member = await visible(c, c.req.query("member") ?? me.id);
  if (!member || (member.id !== me.id && !mayControl(me, member))) return c.json({ error: "not_found" }, 404);
  const { results } = await c.env.DB.prepare(
    "SELECT role, text, flagged, created_at FROM ai_messages WHERE member_id = ? ORDER BY created_at DESC LIMIT 200",
  )
    .bind(member.id)
    .all<{ role: string; text: string; flagged: number; created_at: number }>();
  return c.json({
    messages: results.reverse().map((m) => ({ role: m.role, text: m.text, flagged: m.flagged === 1, at: m.created_at })),
  });
});

ai.delete("/messages", async (c) => {
  const me = c.get("member");
  const member = await visible(c, c.req.query("member") ?? me.id);
  if (!member || !mayControl(me, member)) return c.json({ error: "not_found" }, 404);
  await c.env.DB.prepare("DELETE FROM ai_messages WHERE member_id = ?").bind(member.id).run();
  return c.json({ ok: true });
});

/** A parent tries the settings by typing, as the kid. It counts like a real question. */
ai.post("/try", async (c) => {
  const me = c.get("member");
  const b = await readJson<{ member?: unknown; text?: unknown }>(c);
  if (!b || typeof b.member !== "string" || typeof b.text !== "string" || !b.text.trim() || b.text.length > 500) {
    return c.json({ error: "invalid_input" }, 400);
  }
  const member = await visible(c, b.member);
  if (!member || !mayControl(me, member)) return c.json({ error: "not_found" }, 404);
  const result = await answer(c.env, member, b.text, { localTime: null, locale: member.locale === "en" ? "en" : "de", deviceId: null });
  return c.json(result);
});

/**
 * A clock asks by voice. It proves itself with its secret, like on the
 * WebSocket. The answer comes as text, plus speech if a voice is set up.
 */
export async function deviceVoice(c: Context<AppEnv>) {
  const id = c.req.header("x-device-id") ?? "";
  const secret = c.req.header("x-device-secret") ?? "";
  const device = await c.env.DB.prepare("SELECT id, member_id, secret_hash FROM devices WHERE id = ?")
    .bind(id)
    .first<{ id: string; member_id: string; secret_hash: string }>();
  if (!device || secret.length !== 64 || !safeEqual(device.secret_hash, await sha256(secret))) {
    return c.json({ error: "auth" }, 401);
  }
  const member = await getMember(c.env.DB, device.member_id);
  if (!member) return c.json({ error: "auth" }, 401);
  const audio = new Uint8Array(await c.req.arrayBuffer());
  if (audio.length < 44 || audio.length > MAX_AUDIO) return c.json({ error: "invalid_input" }, 400);
  const locale: Locale = c.req.query("locale") === "en" ? "en" : "de";
  const localTime = c.req.query("local") ?? null;

  // Rules first, so a clock in quiet time or off does not even get transcribed.
  const profile = await getProfile(c.env.DB, member.id);
  let question = "";
  if (profile.enabled === 1 && aiConfigured(c.env) && !inQuietHours(profile, localTime)) {
    try {
      question = await transcribe(c.env, audio, locale);
    } catch {
      question = "";
    }
  }
  const result = await answer(c.env, member, question, {
    localTime,
    locale,
    deviceId: device.id,
  });
  const speech = await speak(c.env, result.reply, locale);
  await c.env.DB.prepare("UPDATE devices SET last_seen_at = ? WHERE id = ?").bind(now(), device.id).run();
  return c.json({
    heard: result.heard,
    reply: result.reply,
    ...(speech ? { audio: base64(speech.audio), audioType: speech.type } : {}),
  });
}
