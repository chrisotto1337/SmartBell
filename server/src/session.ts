import type { Context, MiddlewareHandler } from "hono";
import { deleteCookie, getCookie, setCookie } from "hono/cookie";
import { getMember } from "./db";
import type { AppEnv } from "./env";
import { DAY, now, randomToken, sha256 } from "./util";

export const SESSION_COOKIE = "sb_session";
const SESSION_TTL = 365 * DAY;
const REFRESH_AFTER = DAY;

function cookieOptions(c: Context, maxAgeSeconds: number) {
  const secure = new URL(c.req.url).protocol === "https:";
  return { httpOnly: true, secure, sameSite: "Strict" as const, path: "/", maxAge: maxAgeSeconds };
}

export async function startSession(c: Context<AppEnv>, memberId: string): Promise<void> {
  const token = randomToken();
  const createdAt = now();
  await c.env.DB.prepare(
    "INSERT INTO sessions (id, member_id, created_at, expires_at, last_seen_at, user_agent) VALUES (?, ?, ?, ?, ?, ?)",
  )
    .bind(
      await sha256(token),
      memberId,
      createdAt,
      createdAt + SESSION_TTL,
      createdAt,
      c.req.header("user-agent")?.slice(0, 200) ?? null,
    )
    .run();
  setCookie(c, SESSION_COOKIE, token, cookieOptions(c, SESSION_TTL / 1000));
}

export async function endSession(c: Context<AppEnv>): Promise<void> {
  const token = getCookie(c, SESSION_COOKIE);
  if (token) {
    await c.env.DB.prepare("DELETE FROM sessions WHERE id = ?").bind(await sha256(token)).run();
  }
  deleteCookie(c, SESSION_COOKIE, { path: "/" });
}

/** Loads the member behind the session cookie, or answers 401. */
export const requireSession: MiddlewareHandler<AppEnv> = async (c, next) => {
  const token = getCookie(c, SESSION_COOKIE);
  if (!token) return c.json({ error: "unauthorized" }, 401);
  const id = await sha256(token);
  const session = await c.env.DB.prepare(
    "SELECT member_id, expires_at, last_seen_at FROM sessions WHERE id = ?",
  )
    .bind(id)
    .first<{ member_id: string; expires_at: number; last_seen_at: number }>();
  if (!session || session.expires_at < now()) {
    if (session) await c.env.DB.prepare("DELETE FROM sessions WHERE id = ?").bind(id).run();
    deleteCookie(c, SESSION_COOKIE, { path: "/" });
    return c.json({ error: "unauthorized" }, 401);
  }
  const member = await getMember(c.env.DB, session.member_id);
  if (!member) return c.json({ error: "unauthorized" }, 401);

  // Sliding expiry: kids stay logged in as long as they use the app.
  if (now() - session.last_seen_at > REFRESH_AFTER) {
    await c.env.DB.prepare("UPDATE sessions SET last_seen_at = ?, expires_at = ? WHERE id = ?")
      .bind(now(), now() + SESSION_TTL, id)
      .run();
    setCookie(c, SESSION_COOKIE, token, cookieOptions(c, SESSION_TTL / 1000));
  }

  c.set("member", member);
  c.set("sessionId", id);
  await next();
};

export const requireFamilyAdmin: MiddlewareHandler<AppEnv> = async (c, next) => {
  if (c.get("member").role !== "admin") return c.json({ error: "forbidden" }, 403);
  await next();
};

export const requireMaintainer: MiddlewareHandler<AppEnv> = async (c, next) => {
  if (c.get("member").is_maintainer !== 1) return c.json({ error: "forbidden" }, 403);
  await next();
};

/**
 * Blocks cross-site writes. Cookies are SameSite=Strict already; this also
 * rejects requests whose Origin header points somewhere else.
 */
export const sameOriginWrites: MiddlewareHandler<AppEnv> = async (c, next) => {
  if (c.req.method !== "GET" && c.req.method !== "HEAD") {
    const origin = c.req.header("origin");
    if (origin && origin !== new URL(c.req.url).origin) {
      return c.json({ error: "forbidden" }, 403);
    }
  }
  await next();
};
