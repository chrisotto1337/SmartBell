/**
 * Talking to Claude, for kids. The clock records a question, the server turns
 * it into text (Whisper on Workers AI), checks it (Llama Guard), asks Claude
 * (Anthropic API, the maintainer's key), checks the answer, and can turn it
 * into speech. Parents decide per member whether, when and how much, and can
 * read every conversation. See docs/AI.md.
 */
import type { Bindings } from "./env";
import { newId, now } from "./util";

export const AGE_GROUPS = ["child", "kid", "teen", "adult"] as const;
export type AgeGroup = (typeof AGE_GROUPS)[number];
export type Locale = "de" | "en";

export interface AiProfile {
  member_id: string;
  enabled: number;
  age_group: AgeGroup;
  daily_questions: number;
  quiet_from: string;
  quiet_to: string;
  notes: string;
  updated_by: string | null;
  updated_at: number;
}

export const DEFAULT_PROFILE: Omit<AiProfile, "member_id" | "updated_by" | "updated_at"> = {
  enabled: 0,
  age_group: "child",
  daily_questions: 15,
  quiet_from: "19:30",
  quiet_to: "07:00",
  notes: "",
};

const RETENTION_MS = 30 * 24 * 60 * 60 * 1000;
const HISTORY_MS = 15 * 60 * 1000;
const MAX_REPLY = 380; // fits the clock's screen and SB_TALK_TEXT_LEN

// ---- Backends, replaceable in tests

export interface AiBackends {
  transcribe(env: Bindings, audio: Uint8Array, locale: Locale): Promise<string>;
  /** true = safe. Throws if the check cannot run (then nothing is answered). */
  isSafe(env: Bindings, question: string, answer?: string): Promise<boolean>;
  chat(env: Bindings, system: string, messages: { role: "user" | "assistant"; content: string }[]): Promise<string>;
  speak(env: Bindings, text: string, locale: Locale): Promise<{ audio: Uint8Array; type: string } | null>;
}

function base64(bytes: Uint8Array): string {
  let s = "";
  for (let i = 0; i < bytes.length; i += 0x8000) s += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
  return btoa(s);
}

const real: AiBackends = {
  async transcribe(env, audio, locale) {
    const res = (await env.AI!.run("@cf/openai/whisper-large-v3-turbo" as keyof AiModels, {
      audio: base64(audio),
      language: locale,
    } as never)) as { text?: string };
    return (res.text ?? "").trim();
  },

  async isSafe(env, question, answer) {
    const messages = [{ role: "user", content: question }, ...(answer ? [{ role: "assistant", content: answer }] : [])];
    const res = (await env.AI!.run("@cf/meta/llama-guard-3-8b" as keyof AiModels, { messages } as never)) as {
      response?: string | { safe?: boolean };
    };
    const r = res.response;
    if (typeof r === "string") return r.trim().toLowerCase().startsWith("safe");
    if (r && typeof r === "object" && typeof r.safe === "boolean") return r.safe;
    throw new Error("unexpected safety response");
  },

  async chat(env, system, messages) {
    const res = await fetch("https://api.anthropic.com/v1/messages", {
      method: "POST",
      headers: {
        "content-type": "application/json",
        "x-api-key": env.ANTHROPIC_API_KEY!,
        "anthropic-version": "2023-06-01",
      },
      body: JSON.stringify({ model: env.AI_MODEL ?? "claude-haiku-5-5", max_tokens: 300, system, messages }),
    });
    if (!res.ok) throw new Error(`anthropic ${res.status}`);
    const body = (await res.json()) as { content: { type: string; text?: string }[] };
    return body.content
      .filter((c) => c.type === "text")
      .map((c) => c.text ?? "")
      .join(" ");
  },

  async speak(env, text, locale) {
    if (!env.TTS_MODEL) return null;
    const voice = locale === "en" ? env.TTS_VOICE_EN : env.TTS_VOICE_DE;
    const out = (await env.AI!.run(env.TTS_MODEL as keyof AiModels, {
      text,
      ...(voice ? { voice_id: voice } : {}),
      output_format: "wav",
      sample_rate: 16000,
    } as never)) as unknown;
    let bytes: Uint8Array | null = null;
    if (out instanceof ArrayBuffer) bytes = new Uint8Array(out);
    else if (out instanceof Uint8Array) bytes = out;
    else if (out instanceof ReadableStream) bytes = new Uint8Array(await new Response(out).arrayBuffer());
    else if (out && typeof out === "object") {
      const audio = (out as { audio?: unknown; result?: { audio?: unknown } }).audio ?? (out as { result?: { audio?: unknown } }).result?.audio;
      if (typeof audio === "string" && audio.startsWith("https://")) {
        const res = await fetch(audio);
        if (res.ok) bytes = new Uint8Array(await res.arrayBuffer());
      } else if (typeof audio === "string") {
        bytes = Uint8Array.from(atob(audio), (c) => c.charCodeAt(0));
      }
    }
    if (!bytes || bytes.length === 0) return null;
    return { audio: bytes, type: audioType(bytes) };
  },
};

let backends: AiBackends = real;
export function setAiBackends(b: Partial<AiBackends> | null) {
  backends = b ? { ...real, ...b } : real;
}

function audioType(b: Uint8Array): string {
  const tag = String.fromCharCode(...b.subarray(0, 4));
  if (tag === "RIFF") return "audio/wav";
  if (tag === "OggS") return "audio/ogg";
  if (tag === "fLaC") return "audio/flac";
  return "audio/mpeg";
}

export function aiConfigured(env: Bindings): boolean {
  return !!(env.AI && env.ANTHROPIC_API_KEY);
}

// ---- Profiles

export async function getProfile(db: D1Database, memberId: string): Promise<AiProfile> {
  const row = await db.prepare("SELECT * FROM ai_profiles WHERE member_id = ?").bind(memberId).first<AiProfile>();
  return row ?? { ...DEFAULT_PROFILE, member_id: memberId, updated_by: null, updated_at: 0 };
}

export function profileJson(p: AiProfile) {
  return {
    enabled: p.enabled === 1,
    ageGroup: p.age_group,
    dailyQuestions: p.daily_questions,
    quietFrom: p.quiet_from,
    quietTo: p.quiet_to,
    notes: p.notes,
    updatedAt: p.updated_at || null,
  };
}

// ---- Rules

function minutes(hhmm: string): number {
  const [h, m] = hhmm.split(":").map(Number);
  return h! * 60 + m!;
}

/** Quiet hours may cross midnight, like the clock's night mode. */
export function inQuietHours(p: AiProfile, localTime: string | null): boolean {
  if (!localTime || !/^\d\d:\d\d$/.test(localTime)) return false;
  const t = minutes(localTime);
  const from = minutes(p.quiet_from);
  const to = minutes(p.quiet_to);
  if (from === to) return false;
  return from < to ? t >= from && t < to : t >= from || t < to;
}

/** Start of the member's day: from the clock's local time if known, else the last 24 hours. */
function dayStart(localTime: string | null): number {
  if (localTime && /^\d\d:\d\d$/.test(localTime)) return now() - minutes(localTime) * 60_000 - 60_000;
  return now() - 24 * 60 * 60_000;
}

const TEXT = {
  de: {
    off: "Mit mir reden ist gerade ausgeschaltet. Frag einen Erwachsenen.",
    quiet: "Jetzt ist Ruhezeit. Frag mich morgen wieder!",
    limit: "Für heute haben wir genug geredet. Morgen bin ich wieder da!",
    unsafe: "Darüber rede ich nicht. Wenn dich etwas beschäftigt, sprich mit einem Erwachsenen, dem du vertraust.",
    unclear: "Das habe ich nicht verstanden. Halte den Knopf und sag es noch einmal.",
    broken: "Das kann ich gerade nicht beantworten. Versuch es später noch einmal.",
    hello: "Hallo, ich bin Claude, eine KI.",
  },
  en: {
    off: "Talking to me is switched off right now. Ask a grown-up.",
    quiet: "It is quiet time now. Ask me again tomorrow!",
    limit: "We have talked enough for today. I will be here tomorrow!",
    unsafe: "I do not talk about that. If something is on your mind, talk to a grown-up you trust.",
    unclear: "I did not understand that. Hold the button and say it again.",
    broken: "I cannot answer that right now. Please try again later.",
    hello: "Hi, I am Claude, an AI.",
  },
} as const;

const AGE: Record<AgeGroup, { de: string; en: string }> = {
  child: { de: "ein Kind zwischen 6 und 9 Jahren", en: "a child between 6 and 9" },
  kid: { de: "ein Kind zwischen 10 und 12 Jahren", en: "a child between 10 and 12" },
  teen: { de: "ein Teenager zwischen 13 und 17 Jahren", en: "a teenager between 13 and 17" },
  adult: { de: "ein Erwachsener", en: "an adult" },
};

export function systemPrompt(p: AiProfile, nickname: string, locale: Locale): string {
  const language = locale === "en" ? "English" : "German";
  const minor = p.age_group !== "adult";
  return [
    `You are Claude, an AI made by Anthropic. You talk through SmartBell, an alarm clock with a small round screen and a speaker. Your answer is shown on the screen and read aloud.`,
    `You are talking with ${nickname}, ${AGE[p.age_group].en}. Always answer in ${language}.`,
    `Answer in one to three short sentences with simple words. No lists, no markdown, no emoji, no links. Ask at most one question back.`,
    `If asked, say clearly that you are an AI and not a person. Never pretend to be a friend who replaces real people.`,
    minor
      ? [
          `Keep everything right for this age: nothing scary, violent, sexual, about drugs, alcohol, gambling or weapons, and no romance.`,
          `Never ask for personal information such as full name, address, school, phone number, passwords or photos. If the child tells you some, do not repeat it and gently say that it is better kept private.`,
          `Never suggest keeping secrets from parents. Parents can read these conversations; say so if asked.`,
          `If the child seems sad, scared, hurt or in danger, be kind and tell them to talk to a parent or another trusted adult now. In an emergency they should get an adult or call 112 right away.`,
          `Give no medical, medication or diet advice; tell them to ask a parent.`,
          `Be warm, curious and encouraging, and help the child think for themselves.`,
        ].join(" ")
      : `Be friendly and to the point.`,
    p.notes.trim() ? `A parent added this note: ${p.notes.trim()}` : "",
  ]
    .filter(Boolean)
    .join("\n");
}

/** Only what the clock's font can show, spoken-style, short enough for the screen. */
export function cleanReply(text: string): string {
  let t = text
    .replace(/[*_#`>|~]+/g, "")
    .replace(/\s+/g, " ")
    .replace(/[“”]/g, '"')
    .replace(/[—]/g, ",")
    .trim();
  t = [...t]
    .filter((ch) => {
      const c = ch.codePointAt(0)!;
      return (c >= 0x20 && c <= 0x7e) || (c >= 0xa0 && c <= 0xff) || [0x2026, 0x201e, 0x201c, 0x2018, 0x2019, 0x2013].includes(c);
    })
    .join("")
    .replace(/\s+/g, " ")
    .trim();
  if (t.length <= MAX_REPLY) return t;
  const cut = t.slice(0, MAX_REPLY);
  const end = Math.max(cut.lastIndexOf(". "), cut.lastIndexOf("! "), cut.lastIndexOf("? "));
  return end > 80 ? cut.slice(0, end + 1) : `${cut.slice(0, MAX_REPLY - 1).trimEnd()}…`;
}

async function store(env: Bindings, memberId: string, deviceId: string | null, role: "user" | "assistant", text: string, flagged: boolean) {
  await env.DB.prepare(
    "INSERT INTO ai_messages (id, member_id, device_id, role, text, flagged, created_at) VALUES (?, ?, ?, ?, ?, ?, ?)",
  )
    .bind(newId(), memberId, deviceId, role, text.slice(0, 1000), flagged ? 1 : 0, now())
    .run();
}

export interface Answer {
  heard: string;
  reply: string;
  flagged: boolean;
  limited: boolean;
}

/**
 * One question from a member. Rules first (switched on, quiet hours, daily
 * limit), then the safety check, then Claude, then the safety check again.
 */
export async function answer(
  env: Bindings,
  member: { id: string; nickname: string },
  question: string,
  opts: { localTime: string | null; locale: Locale; deviceId: string | null },
): Promise<Answer> {
  const say = TEXT[opts.locale === "en" ? "en" : "de"];
  const profile = await getProfile(env.DB, member.id);
  const heard = question.trim().slice(0, 500);
  const limited = (reply: string): Answer => ({ heard, reply, flagged: false, limited: true });
  if (profile.enabled !== 1 || !aiConfigured(env)) return limited(say.off);
  if (inQuietHours(profile, opts.localTime)) return limited(say.quiet);
  if (!heard) return limited(say.unclear);

  await env.DB.prepare("DELETE FROM ai_messages WHERE created_at < ?").bind(now() - RETENTION_MS).run();
  const since = dayStart(opts.localTime);
  const today = await env.DB.prepare(
    "SELECT COUNT(*) AS n FROM ai_messages WHERE member_id = ? AND role = 'user' AND created_at >= ?",
  )
    .bind(member.id, since)
    .first<{ n: number }>();
  if ((today?.n ?? 0) >= profile.daily_questions) return limited(say.limit);

  let safe: boolean;
  try {
    safe = await backends.isSafe(env, heard);
  } catch {
    return limited(say.broken); // no check, no answer
  }
  if (!safe) {
    await store(env, member.id, opts.deviceId, "user", heard, true);
    await store(env, member.id, opts.deviceId, "assistant", say.unsafe, false);
    return { heard, reply: say.unsafe, flagged: true, limited: false };
  }

  const { results: history } = await env.DB.prepare(
    `SELECT role, text FROM ai_messages WHERE member_id = ? AND created_at >= ? AND flagged = 0
     ORDER BY created_at DESC LIMIT 6`,
  )
    .bind(member.id, now() - HISTORY_MS)
    .all<{ role: "user" | "assistant"; text: string }>();
  const messages = [...history.reverse().map((m) => ({ role: m.role, content: m.text })), { role: "user" as const, content: heard }];
  while (messages.length > 1 && messages[0]!.role !== "user") messages.shift();

  let reply: string;
  let flagged = false;
  try {
    reply = cleanReply(await backends.chat(env, systemPrompt(profile, member.nickname, opts.locale), messages));
    if (!reply) throw new Error("empty");
    if (!(await backends.isSafe(env, heard, reply))) {
      reply = say.unsafe;
      flagged = true;
    }
  } catch {
    return limited(say.broken);
  }
  // The first answer of the day says who is talking.
  if ((today?.n ?? 0) === 0) reply = `${say.hello} ${reply}`;
  await store(env, member.id, opts.deviceId, "user", heard, flagged);
  await store(env, member.id, opts.deviceId, "assistant", reply, false);
  return { heard, reply, flagged, limited: false };
}

export async function transcribe(env: Bindings, audio: Uint8Array, locale: Locale): Promise<string> {
  return backends.transcribe(env, audio, locale);
}

export async function speak(env: Bindings, text: string, locale: Locale) {
  try {
    return await backends.speak(env, text, locale);
  } catch {
    return null; // the clock shows the text anyway
  }
}

export { base64 };
