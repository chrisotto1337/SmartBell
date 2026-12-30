import { Hono } from "hono";
import {
  createInvitation,
  createMember,
  getFamily,
  NicknameTakenError,
  type MemberRow,
  type Role,
} from "../db";
import { canModify, mayControl } from "../access";
import { configChanged, notifyDevice } from "../devices";
import type { AppEnv } from "../env";
import { requireFamilyAdmin, requireSession } from "../session";
import { isValidNickname, now } from "../util";
import { memberJson, readJson } from "./json";

/** Family admin area. Every query is scoped to the admin's own family. */
export const family = new Hono<AppEnv>();

family.use("*", requireSession, requireFamilyAdmin);

async function memberInFamily(db: D1Database, familyId: string, memberId: string) {
  return db
    .prepare("SELECT * FROM members WHERE id = ? AND family_id = ?")
    .bind(memberId, familyId)
    .first<MemberRow>();
}

/** An invitation logs someone in, so it follows the same rules, plus self and not-yet-joined admins. */
async function canInvite(db: D1Database, admin: MemberRow, target: MemberRow): Promise<boolean> {
  if (target.id === admin.id || canModify(admin, target)) return true;
  if (target.is_maintainer === 1) return false;
  const row = await db
    .prepare("SELECT COUNT(*) AS n FROM passkeys WHERE member_id = ?")
    .bind(target.id)
    .first<{ n: number }>();
  return (row?.n ?? 0) === 0;
}

family.get("/", async (c) => {
  const admin = c.get("member");
  const fam = await getFamily(c.env.DB, admin.family_id);
  const { results } = await c.env.DB.prepare(
    `SELECT m.*,
       (SELECT COUNT(*) FROM passkeys p WHERE p.member_id = m.id) AS passkey_count,
       (SELECT COUNT(*) FROM devices d WHERE d.member_id = m.id) AS device_count,
       (SELECT i.id FROM invitations i WHERE i.member_id = m.id AND i.used_at IS NULL AND i.expires_at > ?1
          ORDER BY i.created_at DESC LIMIT 1) AS invitation_id,
       (SELECT i.expires_at FROM invitations i WHERE i.member_id = m.id AND i.used_at IS NULL AND i.expires_at > ?1
          ORDER BY i.created_at DESC LIMIT 1) AS invitation_expires_at
     FROM members m WHERE m.family_id = ?2 ORDER BY m.created_at`,
  )
    .bind(now(), admin.family_id)
    .all<
      MemberRow & {
        passkey_count: number;
        device_count: number;
        invitation_id: string | null;
        invitation_expires_at: number | null;
      }
    >();
  return c.json({
    family: fam ? { id: fam.id, name: fam.name } : null,
    members: results.map((m) => ({
      ...memberJson(m),
      appMinutes: m.app_minutes,
      passkeyCount: m.passkey_count,
      deviceCount: m.device_count,
      pendingInvitation: m.invitation_id
        ? { id: m.invitation_id, expiresAt: m.invitation_expires_at }
        : null,
    })),
  });
});

family.post("/members", async (c) => {
  const admin = c.get("member");
  const body = await readJson<{ nickname?: unknown; role?: unknown }>(c);
  const role: Role = body?.role === "admin" ? "admin" : "member";
  if (!body || !isValidNickname(body.nickname)) return c.json({ error: "invalid_input" }, 400);
  let member: MemberRow;
  try {
    member = await createMember(c.env.DB, { familyId: admin.family_id, nickname: body.nickname, role });
  } catch (error) {
    if (error instanceof NicknameTakenError) return c.json({ error: "nickname_taken" }, 409);
    throw error;
  }
  const { token, invitation } = await createInvitation(c.env.DB, member.id, admin.id);
  return c.json(
    { member: memberJson(member), invite: { token, expiresAt: invitation.expires_at } },
    201,
  );
});

/** New invitation link, for a new member or for a lost device. */
family.post("/members/:id/invitations", async (c) => {
  const admin = c.get("member");
  const member = await memberInFamily(c.env.DB, admin.family_id, c.req.param("id"));
  if (!member) return c.json({ error: "not_found" }, 404);
  if (!(await canInvite(c.env.DB, admin, member))) return c.json({ error: "forbidden" }, 403);
  const { token, invitation } = await createInvitation(c.env.DB, member.id, admin.id);
  return c.json({ invite: { token, expiresAt: invitation.expires_at } }, 201);
});

family.delete("/members/:id/invitations", async (c) => {
  const admin = c.get("member");
  const member = await memberInFamily(c.env.DB, admin.family_id, c.req.param("id"));
  if (!member) return c.json({ error: "not_found" }, 404);
  await c.env.DB.prepare("DELETE FROM invitations WHERE member_id = ? AND used_at IS NULL")
    .bind(member.id)
    .run();
  return c.json({ ok: true });
});

/** Signs a member out everywhere and removes their passkeys, e.g. after a lost iPad. */
family.delete("/members/:id/passkeys", async (c) => {
  const admin = c.get("member");
  const member = await memberInFamily(c.env.DB, admin.family_id, c.req.param("id"));
  if (!member) return c.json({ error: "not_found" }, 404);
  if (member.id === admin.id) return c.json({ error: "cannot_change_self" }, 409);
  if (!canModify(admin, member)) return c.json({ error: "forbidden" }, 403);
  await c.env.DB.batch([
    c.env.DB.prepare("DELETE FROM passkeys WHERE member_id = ?").bind(member.id),
    c.env.DB.prepare("DELETE FROM sessions WHERE member_id = ?").bind(member.id),
  ]);
  return c.json({ ok: true });
});

family.patch("/members/:id", async (c) => {
  const admin = c.get("member");
  const member = await memberInFamily(c.env.DB, admin.family_id, c.req.param("id"));
  if (!member) return c.json({ error: "not_found" }, 404);
  if (member.id === admin.id) return c.json({ error: "cannot_change_self" }, 409);
  if (!canModify(admin, member)) return c.json({ error: "forbidden" }, 403);
  const body = await readJson<{ role?: unknown }>(c);
  if (body?.role !== "admin" && body?.role !== "member") return c.json({ error: "invalid_input" }, 400);
  await c.env.DB.prepare("UPDATE members SET role = ? WHERE id = ?").bind(body.role, member.id).run();
  return c.json({ member: memberJson({ ...member, role: body.role }) });
});

/** Minutes of apps per day on this member's clocks, null for no limit. */
family.put("/members/:id/app-time", async (c) => {
  const admin = c.get("member");
  const member = await memberInFamily(c.env.DB, admin.family_id, c.req.param("id"));
  if (!member) return c.json({ error: "not_found" }, 404);
  if (!mayControl(admin, member)) return c.json({ error: "forbidden" }, 403);
  const minutes = (await readJson<{ minutes?: unknown }>(c))?.minutes;
  const valid = minutes === null || (typeof minutes === "number" && Number.isInteger(minutes) && minutes >= 1 && minutes <= 240);
  if (!valid) return c.json({ error: "invalid_input" }, 400);
  await c.env.DB.prepare("UPDATE members SET app_minutes = ? WHERE id = ?").bind(minutes, member.id).run();
  const { results } = await c.env.DB.prepare("SELECT id FROM devices WHERE member_id = ?").bind(member.id).all<{ id: string }>();
  await Promise.all(results.map((d) => configChanged(c.env, d.id)));
  return c.json({ ok: true });
});

family.delete("/members/:id", async (c) => {
  const admin = c.get("member");
  const member = await memberInFamily(c.env.DB, admin.family_id, c.req.param("id"));
  if (!member) return c.json({ error: "not_found" }, 404);
  if (member.id === admin.id) return c.json({ error: "cannot_change_self" }, 409);
  if (!canModify(admin, member)) return c.json({ error: "forbidden" }, 403);
  const { results: owned } = await c.env.DB.prepare("SELECT id FROM devices WHERE member_id = ?")
    .bind(member.id)
    .all<{ id: string }>();
  await c.env.DB.prepare("DELETE FROM members WHERE id = ?").bind(member.id).run();
  // Their clocks forget everything and show a pairing code again.
  await Promise.all(owned.map((d) => notifyDevice(c.env, d.id)));
  return c.json({ ok: true });
});
