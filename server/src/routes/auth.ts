import { Hono } from "hono";
import { countMembers, createFamily, createInvitation, createMember, findInvitation } from "../db";
import type { AppEnv } from "../env";
import {
  authenticationOptions,
  finishAuthentication,
  finishRegistration,
  registrationOptions,
} from "../passkeys";
import { endSession, startSession } from "../session";
import { isValidFamilyName, isValidNickname, now, safeEqual } from "../util";
import { readJson } from "./json";

export const auth = new Hono<AppEnv>();

// ---- First-time setup: creates the first family and its admin (the maintainer).

auth.get("/setup", async (c) => {
  return c.json({ needed: (await countMembers(c.env.DB)) === 0 });
});

auth.post("/setup", async (c) => {
  const body = await readJson<{ token?: unknown; familyName?: unknown; nickname?: unknown }>(c);
  if (!body) return c.json({ error: "invalid_input" }, 400);
  if ((await countMembers(c.env.DB)) > 0) return c.json({ error: "setup_done" }, 409);
  const expected = c.env.SETUP_TOKEN;
  if (!expected || typeof body.token !== "string" || !safeEqual(body.token, expected)) {
    return c.json({ error: "setup_token_invalid" }, 403);
  }
  if (!isValidFamilyName(body.familyName) || !isValidNickname(body.nickname)) {
    return c.json({ error: "invalid_input" }, 400);
  }
  const family = await createFamily(c.env.DB, body.familyName);
  const member = await createMember(c.env.DB, {
    familyId: family.id,
    nickname: body.nickname,
    role: "admin",
    isMaintainer: true,
  });
  const { token, invitation } = await createInvitation(c.env.DB, member.id, null);
  return c.json({ inviteToken: token, expiresAt: invitation.expires_at }, 201);
});

// ---- Invitations: open the link, create a passkey, done.

auth.get("/invitations/:token", async (c) => {
  const lookup = await findInvitation(c.env.DB, c.req.param("token"));
  if (lookup.status !== "valid") return c.json({ error: `invitation_${lookup.status}` }, 410);
  return c.json({
    nickname: lookup.member.nickname,
    familyName: lookup.family.name,
    expiresAt: lookup.invitation.expires_at,
  });
});

auth.post("/invitations/:token/options", async (c) => {
  const lookup = await findInvitation(c.env.DB, c.req.param("token"));
  if (lookup.status !== "valid") return c.json({ error: `invitation_${lookup.status}` }, 410);
  return c.json(await registrationOptions(c, lookup.member, lookup.invitation.id));
});

auth.post("/invitations/:token/verify", async (c) => {
  const lookup = await findInvitation(c.env.DB, c.req.param("token"));
  if (lookup.status !== "valid") return c.json({ error: `invitation_${lookup.status}` }, 410);
  const body = await readJson<{ response?: unknown; label?: unknown }>(c);
  if (!body?.response) return c.json({ error: "invalid_input" }, 400);
  const label = typeof body.label === "string" ? body.label.slice(0, 60) : null;
  const ok = await finishRegistration(
    c,
    lookup.member,
    lookup.invitation.id,
    body.response as Parameters<typeof finishRegistration>[3],
    label,
  );
  if (!ok) return c.json({ error: "verification_failed" }, 400);
  await c.env.DB.prepare("UPDATE invitations SET used_at = ? WHERE id = ?")
    .bind(now(), lookup.invitation.id)
    .run();
  await startSession(c, lookup.member.id);
  return c.json({ ok: true });
});

// ---- Login with an existing passkey.

auth.post("/auth/login/options", async (c) => {
  return c.json(await authenticationOptions(c));
});

auth.post("/auth/login/verify", async (c) => {
  const body = await readJson<{ response?: unknown }>(c);
  if (!body?.response) return c.json({ error: "invalid_input" }, 400);
  const memberId = await finishAuthentication(
    c,
    body.response as Parameters<typeof finishAuthentication>[1],
  );
  if (!memberId) return c.json({ error: "verification_failed" }, 401);
  await startSession(c, memberId);
  return c.json({ ok: true });
});

auth.post("/auth/logout", async (c) => {
  await endSession(c);
  return c.json({ ok: true });
});
