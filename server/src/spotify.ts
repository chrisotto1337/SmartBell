/**
 * Spotify: each member links their own account. At an alarm the server tells
 * Spotify to play a playlist on a Spotify Connect device (a speaker, an iPad).
 * The clock still rings with its own sound: the alarm must never depend on
 * Spotify, the Wi-Fi or this server.
 *
 * Tokens are encrypted at rest with AES-GCM (TOKEN_KEY). Spotify's development
 * mode allows five authorised users per app and needs Premium, which fits one
 * family; see docs/SPOTIFY.md.
 */
import type { Bindings } from "./env";
import { now } from "./util";

const ACCOUNTS = "https://accounts.spotify.com";
const API = "https://api.spotify.com/v1";
export const SCOPES = "user-read-playback-state user-modify-playback-state playlist-read-private";
export const URI = /^spotify:(playlist|album|artist|show):[A-Za-z0-9]{22}$/;

/** Outbound requests go through here, so tests can stand in for Spotify. */
let send: (req: Request) => Promise<Response> = (req) => fetch(req);
export function setSpotifyFetch(fn: ((req: Request) => Promise<Response>) | null) {
  send = fn ?? ((req) => fetch(req));
}

export function spotifyConfigured(env: Bindings): boolean {
  return !!(env.SPOTIFY_CLIENT_ID && env.SPOTIFY_CLIENT_SECRET && env.TOKEN_KEY);
}

// ---- Encryption at rest

async function tokenKey(env: Bindings): Promise<CryptoKey> {
  const raw = Uint8Array.from(atob(env.TOKEN_KEY ?? ""), (ch) => ch.charCodeAt(0));
  if (raw.length !== 32) throw new Error("TOKEN_KEY must be 32 bytes, base64");
  return crypto.subtle.importKey("raw", raw, "AES-GCM", false, ["encrypt", "decrypt"]);
}

function b64(bytes: Uint8Array): string {
  let s = "";
  for (const b of bytes) s += String.fromCharCode(b);
  return btoa(s);
}

export async function encrypt(env: Bindings, text: string): Promise<string> {
  const iv = crypto.getRandomValues(new Uint8Array(12));
  const data = new Uint8Array(
    await crypto.subtle.encrypt({ name: "AES-GCM", iv }, await tokenKey(env), new TextEncoder().encode(text)),
  );
  const out = new Uint8Array(iv.length + data.length);
  out.set(iv);
  out.set(data, iv.length);
  return b64(out);
}

export async function decrypt(env: Bindings, stored: string): Promise<string> {
  const bytes = Uint8Array.from(atob(stored), (ch) => ch.charCodeAt(0));
  const plain = await crypto.subtle.decrypt(
    { name: "AES-GCM", iv: bytes.slice(0, 12) },
    await tokenKey(env),
    bytes.slice(12),
  );
  return new TextDecoder().decode(plain);
}

// ---- OAuth

export function authorizeUrl(env: Bindings, state: string, redirectUri: string): string {
  const q = new URLSearchParams({
    response_type: "code",
    client_id: env.SPOTIFY_CLIENT_ID!,
    scope: SCOPES,
    redirect_uri: redirectUri,
    state,
    show_dialog: "true", // a shared iPad: always ask which account
  });
  return `${ACCOUNTS}/authorize?${q}`;
}

interface TokenResponse {
  access_token: string;
  refresh_token?: string;
  expires_in: number;
}

async function tokenRequest(env: Bindings, form: Record<string, string>): Promise<TokenResponse | null> {
  const res = await send(
    new Request(`${ACCOUNTS}/api/token`, {
      method: "POST",
      headers: {
        "content-type": "application/x-www-form-urlencoded",
        authorization: `Basic ${btoa(`${env.SPOTIFY_CLIENT_ID}:${env.SPOTIFY_CLIENT_SECRET}`)}`,
      },
      body: new URLSearchParams(form),
    }),
  );
  if (!res.ok) return null;
  return (await res.json()) as TokenResponse;
}

/** Finishes the login: stores the encrypted tokens for the member. */
export async function linkAccount(env: Bindings, memberId: string, code: string, redirectUri: string): Promise<boolean> {
  const tokens = await tokenRequest(env, { grant_type: "authorization_code", code, redirect_uri: redirectUri });
  if (!tokens?.refresh_token) return false;
  const me = await send(new Request(`${API}/me`, { headers: { authorization: `Bearer ${tokens.access_token}` } }));
  if (!me.ok) return false;
  const profile = (await me.json()) as { id: string; display_name?: string | null };
  await env.DB.prepare(
    `INSERT INTO spotify_accounts (member_id, spotify_id, display_name, access_enc, refresh_enc, expires_at, linked_at)
     VALUES (?, ?, ?, ?, ?, ?, ?)
     ON CONFLICT (member_id) DO UPDATE SET spotify_id = excluded.spotify_id, display_name = excluded.display_name,
       access_enc = excluded.access_enc, refresh_enc = excluded.refresh_enc, expires_at = excluded.expires_at,
       linked_at = excluded.linked_at, last_error = NULL`,
  )
    .bind(
      memberId,
      profile.id,
      (profile.display_name ?? profile.id).slice(0, 60),
      await encrypt(env, tokens.access_token),
      await encrypt(env, tokens.refresh_token),
      now() + tokens.expires_in * 1000,
      now(),
    )
    .run();
  return true;
}

interface AccountRow {
  member_id: string;
  display_name: string;
  access_enc: string;
  refresh_enc: string;
  expires_at: number;
  linked_at: number;
  last_wake_at: number | null;
  last_error: string | null;
}

export async function getAccount(env: Bindings, memberId: string): Promise<AccountRow | null> {
  return env.DB.prepare("SELECT * FROM spotify_accounts WHERE member_id = ?").bind(memberId).first<AccountRow>();
}

/** A valid access token, refreshed when it is about to expire. Null if not linked or revoked. */
async function accessToken(env: Bindings, memberId: string): Promise<string | null> {
  const account = await getAccount(env, memberId);
  if (!account) return null;
  if (account.expires_at > now() + 60_000) return decrypt(env, account.access_enc);
  const refreshed = await tokenRequest(env, {
    grant_type: "refresh_token",
    refresh_token: await decrypt(env, account.refresh_enc),
  });
  if (!refreshed) {
    await setError(env, memberId, "login_expired");
    return null;
  }
  await env.DB.prepare(
    "UPDATE spotify_accounts SET access_enc = ?, refresh_enc = COALESCE(?, refresh_enc), expires_at = ? WHERE member_id = ?",
  )
    .bind(
      await encrypt(env, refreshed.access_token),
      refreshed.refresh_token ? await encrypt(env, refreshed.refresh_token) : null,
      now() + refreshed.expires_in * 1000,
      memberId,
    )
    .run();
  return refreshed.access_token;
}

async function setError(env: Bindings, memberId: string, error: string | null) {
  await env.DB.prepare("UPDATE spotify_accounts SET last_error = ?, last_wake_at = ? WHERE member_id = ?")
    .bind(error, now(), memberId)
    .run();
}

/** Calls the Web API as the member. */
export async function spotifyApi(
  env: Bindings,
  memberId: string,
  method: string,
  path: string,
  body?: unknown,
): Promise<Response | null> {
  const token = await accessToken(env, memberId);
  if (!token) return null;
  return send(
    new Request(`${API}${path}`, {
      method,
      headers: { authorization: `Bearer ${token}`, ...(body ? { "content-type": "application/json" } : {}) },
      body: body ? JSON.stringify(body) : undefined,
    }),
  );
}

export async function devices(env: Bindings, memberId: string) {
  const res = await spotifyApi(env, memberId, "GET", "/me/player/devices");
  if (!res?.ok) return null;
  const { devices } = (await res.json()) as { devices: { id: string | null; name: string; type: string; is_active: boolean }[] };
  return devices.filter((d) => d.id).map((d) => ({ id: d.id!, name: d.name, type: d.type, active: d.is_active }));
}

export async function playlists(env: Bindings, memberId: string) {
  const res = await spotifyApi(env, memberId, "GET", "/me/playlists?limit=50");
  if (!res?.ok) return null;
  const { items } = (await res.json()) as { items: ({ uri: string; name: string } | null)[] };
  return items.filter((p): p is { uri: string; name: string } => !!p && URI.test(p.uri)).map((p) => ({ uri: p.uri, name: p.name }));
}

export interface AlarmMusic {
  uri: string;
  name: string;
  device_id: string | null;
  device_name: string;
  volume: number;
}

function errorCode(status: number): string {
  if (status === 404) return "device_not_found";
  if (status === 403) return "premium_required";
  if (status === 401) return "login_expired";
  if (status === 429) return "rate_limited";
  return "spotify_error";
}

/** The alarm started: play its music. Errors are stored for the app, never thrown. */
export async function wakeWithMusic(env: Bindings, memberId: string, music: AlarmMusic): Promise<void> {
  try {
    const device = music.device_id ? `?device_id=${encodeURIComponent(music.device_id)}` : "";
    const sep = device ? "&" : "?";
    // Volume first, so the playlist does not start at full blast. A device that is asleep may refuse it.
    await spotifyApi(env, memberId, "PUT", `/me/player/volume${device}${sep}volume_percent=${music.volume}`);
    const res = await spotifyApi(env, memberId, "PUT", `/me/player/play${device}`, { context_uri: music.uri });
    if (!res) return; // not linked or login expired, already noted
    await setError(env, memberId, res.ok ? null : errorCode(res.status));
  } catch {
    await setError(env, memberId, "spotify_error");
  }
}

/** Snooze or timeout: pause. */
export async function pauseMusic(env: Bindings, memberId: string, music: AlarmMusic): Promise<void> {
  try {
    const device = music.device_id ? `?device_id=${encodeURIComponent(music.device_id)}` : "";
    await spotifyApi(env, memberId, "PUT", `/me/player/pause${device}`);
  } catch {
    // nothing to do, the clock rings anyway
  }
}
