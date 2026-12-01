import { Hono, type Context } from "hono";
import { canManageFor, canModify } from "../access";
import { getMember, type MemberRow } from "../db";
import type { AppEnv } from "../env";
import { requireSession } from "../session";
import {
  authorizeUrl,
  devices,
  getAccount,
  linkAccount,
  playlists,
  spotifyConfigured,
} from "../spotify";
import { DAY, now, randomToken, sha256 } from "../util";

export const spotify = new Hono<AppEnv>();

const STATE_TTL = DAY / 144; // 10 minutes

function redirectUri(c: Context<AppEnv>): string {
  return `${new URL(c.req.url).origin}/api/spotify/callback`;
}

/**
 * Spotify sends the browser back here. The session cookie is SameSite=Strict
 * and does not come along on this cross-site redirect, so the state says who
 * started the login.
 */
spotify.get("/callback", async (c) => {
  const back = (result: string) => c.redirect(`/#/spotify?result=${result}`, 302);
  const state = c.req.query("state") ?? "";
  const code = c.req.query("code");
  if (!state || !spotifyConfigured(c.env)) return back("failed");
  const hash = await sha256(state);
  const row = await c.env.DB.prepare("DELETE FROM spotify_states WHERE state_hash = ? RETURNING member_id, expires_at")
    .bind(hash)
    .first<{ member_id: string; expires_at: number }>();
  if (!row || row.expires_at < now()) return back("failed");
  if (!code) return back("cancelled");
  return back((await linkAccount(c.env, row.member_id, code, redirectUri(c))) ? "linked" : "failed");
});

spotify.use("*", requireSession);

/** Whose Spotify? The caller's own, or a kid's they manage (?member=…). */
async function target(c: Context<AppEnv>): Promise<MemberRow | null> {
  const me = c.get("member");
  const id = c.req.query("member");
  if (!id || id === me.id) return me;
  const other = await getMember(c.env.DB, id);
  return other && canManageFor(me, other) ? other : null;
}

spotify.get("/status", async (c) => {
  const member = await target(c);
  if (!member) return c.json({ error: "not_found" }, 404);
  const account = spotifyConfigured(c.env) ? await getAccount(c.env, member.id) : null;
  return c.json({
    configured: spotifyConfigured(c.env),
    linked: !!account,
    displayName: account?.display_name ?? null,
    lastWakeAt: account?.last_wake_at ?? null,
    lastError: account?.last_error ?? null,
  });
});

/** Starts the login. Only for yourself: Spotify asks for your own password. */
spotify.post("/link", async (c) => {
  if (!spotifyConfigured(c.env)) return c.json({ error: "spotify_not_configured" }, 409);
  const state = randomToken();
  await c.env.DB.batch([
    c.env.DB.prepare("DELETE FROM spotify_states WHERE expires_at < ?").bind(now()),
    c.env.DB.prepare("INSERT INTO spotify_states (state_hash, member_id, expires_at) VALUES (?, ?, ?)").bind(
      await sha256(state),
      c.get("member").id,
      now() + STATE_TTL,
    ),
  ]);
  return c.json({ url: authorizeUrl(c.env, state, redirectUri(c)) });
});

/** Unlinks your own account, or a kid's as their parent. Their alarms lose the music. */
spotify.delete("/link", async (c) => {
  const me = c.get("member");
  const member = await target(c);
  if (!member || (member.id !== me.id && !canModify(me, member))) return c.json({ error: "not_found" }, 404);
  await c.env.DB.batch([
    c.env.DB.prepare("DELETE FROM spotify_accounts WHERE member_id = ?").bind(member.id),
    c.env.DB.prepare(
      "DELETE FROM alarm_music WHERE alarm_id IN (SELECT a.id FROM alarms a JOIN devices d ON d.id = a.device_id WHERE d.member_id = ?)",
    ).bind(member.id),
  ]);
  return c.json({ ok: true });
});

spotify.get("/devices", async (c) => {
  const member = await target(c);
  if (!member) return c.json({ error: "not_found" }, 404);
  const list = spotifyConfigured(c.env) ? await devices(c.env, member.id) : null;
  if (!list) return c.json({ error: "spotify_not_linked" }, 409);
  return c.json({ devices: list });
});

spotify.get("/playlists", async (c) => {
  const member = await target(c);
  if (!member) return c.json({ error: "not_found" }, 404);
  const list = spotifyConfigured(c.env) ? await playlists(c.env, member.id) : null;
  if (!list) return c.json({ error: "spotify_not_linked" }, 409);
  return c.json({ playlists: list });
});
