import {
  generateAuthenticationOptions,
  generateRegistrationOptions,
  verifyAuthenticationResponse,
  verifyRegistrationResponse,
  type AuthenticationResponseJSON,
  type AuthenticatorTransport,
  type RegistrationResponseJSON,
} from "@simplewebauthn/server";
import type { Context } from "hono";
import { deleteCookie, getCookie, setCookie } from "hono/cookie";
import { getPasskey, listPasskeys, type MemberRow, type PasskeyRow } from "./db";
import type { AppEnv } from "./env";
import { fromBase64Url, newId, now, toBase64Url } from "./util";

const CHALLENGE_COOKIE = "sb_challenge";
const CHALLENGE_TTL = 5 * 60 * 1000;
const RP_NAME = "SmartBell";

/** The relying party is the host the app is served from. */
function relyingParty(c: Context) {
  const url = new URL(c.req.url);
  return { rpID: url.hostname, origin: url.origin };
}

async function storeChallenge(
  c: Context<AppEnv>,
  challenge: string,
  purpose: "register" | "login",
  invitationId: string | null,
): Promise<void> {
  const id = newId();
  await c.env.DB.batch([
    c.env.DB.prepare("DELETE FROM auth_challenges WHERE expires_at < ?").bind(now()),
    c.env.DB.prepare(
      "INSERT INTO auth_challenges (id, challenge, purpose, invitation_id, expires_at) VALUES (?, ?, ?, ?, ?)",
    ).bind(id, challenge, purpose, invitationId, now() + CHALLENGE_TTL),
  ]);
  setCookie(c, CHALLENGE_COOKIE, id, {
    httpOnly: true,
    secure: new URL(c.req.url).protocol === "https:",
    sameSite: "Strict",
    path: "/api/",
    maxAge: CHALLENGE_TTL / 1000,
  });
}

/** Takes the pending challenge. Each challenge can only be used once. */
async function takeChallenge(
  c: Context<AppEnv>,
  purpose: "register" | "login",
  invitationId: string | null,
): Promise<string | null> {
  const id = getCookie(c, CHALLENGE_COOKIE);
  deleteCookie(c, CHALLENGE_COOKIE, { path: "/api/" });
  if (!id) return null;
  const row = await c.env.DB.prepare("DELETE FROM auth_challenges WHERE id = ? RETURNING *")
    .bind(id)
    .first<{ challenge: string; purpose: string; invitation_id: string | null; expires_at: number }>();
  if (!row || row.expires_at < now() || row.purpose !== purpose) return null;
  if (row.invitation_id !== invitationId) return null;
  return row.challenge;
}

function transportsOf(row: PasskeyRow): AuthenticatorTransport[] | undefined {
  return row.transports ? (JSON.parse(row.transports) as AuthenticatorTransport[]) : undefined;
}

export async function registrationOptions(
  c: Context<AppEnv>,
  member: MemberRow,
  invitationId: string,
) {
  const { rpID } = relyingParty(c);
  const existing = await listPasskeys(c.env.DB, member.id);
  const options = await generateRegistrationOptions({
    rpName: RP_NAME,
    rpID,
    userName: member.nickname,
    userDisplayName: member.nickname,
    userID: new Uint8Array(new TextEncoder().encode(member.id)),
    attestationType: "none",
    excludeCredentials: existing.map((p) => ({ id: p.id, transports: transportsOf(p) })),
    authenticatorSelection: { residentKey: "required", userVerification: "preferred" },
  });
  await storeChallenge(c, options.challenge, "register", invitationId);
  return options;
}

/** Verifies a new passkey and stores it. Returns false if verification fails. */
export async function finishRegistration(
  c: Context<AppEnv>,
  member: MemberRow,
  invitationId: string,
  response: RegistrationResponseJSON,
  label: string | null,
): Promise<boolean> {
  const expectedChallenge = await takeChallenge(c, "register", invitationId);
  if (!expectedChallenge) return false;
  const { rpID, origin } = relyingParty(c);
  let verification;
  try {
    verification = await verifyRegistrationResponse({
      response,
      expectedChallenge,
      expectedOrigin: origin,
      expectedRPID: rpID,
      requireUserVerification: false,
    });
  } catch {
    return false;
  }
  if (!verification.verified) return false;
  const info = verification.registrationInfo;
  await c.env.DB.prepare(
    "INSERT INTO passkeys (id, member_id, public_key, counter, transports, device_type, backed_up, label, created_at, last_used_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, NULL)",
  )
    .bind(
      info.credential.id,
      member.id,
      toBase64Url(info.credential.publicKey),
      info.credential.counter,
      info.credential.transports ? JSON.stringify(info.credential.transports) : null,
      info.credentialDeviceType,
      info.credentialBackedUp ? 1 : 0,
      label,
      now(),
    )
    .run();
  return true;
}

export async function authenticationOptions(c: Context<AppEnv>) {
  const { rpID } = relyingParty(c);
  // No allowCredentials: the device offers its passkeys for this site (discoverable login).
  const options = await generateAuthenticationOptions({ rpID, userVerification: "preferred" });
  await storeChallenge(c, options.challenge, "login", null);
  return options;
}

/** Verifies a login. Returns the member id, or null if it fails. */
export async function finishAuthentication(
  c: Context<AppEnv>,
  response: AuthenticationResponseJSON,
): Promise<string | null> {
  const expectedChallenge = await takeChallenge(c, "login", null);
  if (!expectedChallenge || typeof response?.id !== "string") return null;
  const passkey = await getPasskey(c.env.DB, response.id);
  if (!passkey) return null;
  const { rpID, origin } = relyingParty(c);
  let verification;
  try {
    verification = await verifyAuthenticationResponse({
      response,
      expectedChallenge,
      expectedOrigin: origin,
      expectedRPID: rpID,
      requireUserVerification: false,
      credential: {
        id: passkey.id,
        publicKey: fromBase64Url(passkey.public_key),
        counter: passkey.counter,
        transports: transportsOf(passkey),
      },
    });
  } catch {
    return null;
  }
  if (!verification.verified) return null;
  await c.env.DB.prepare("UPDATE passkeys SET counter = ?, last_used_at = ? WHERE id = ?")
    .bind(verification.authenticationInfo.newCounter, now(), passkey.id)
    .run();
  return passkey.member_id;
}
