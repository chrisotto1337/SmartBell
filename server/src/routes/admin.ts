import { Hono } from "hono";
import { createFamily, createInvitation, createMember, NicknameTakenError, type MemberRow } from "../db";
import type { AppEnv } from "../env";
import { requireMaintainer, requireSession } from "../session";
import { isValidFamilyName, isValidNickname } from "../util";
import { memberJson, readJson } from "./json";

/** Maintainer area: families across the whole platform. */
export const admin = new Hono<AppEnv>();

admin.use("*", requireSession, requireMaintainer);

admin.get("/families", async (c) => {
  const { results } = await c.env.DB.prepare(
    `SELECT f.id, f.name, f.created_at, COUNT(m.id) AS member_count
     FROM families f LEFT JOIN members m ON m.family_id = f.id
     GROUP BY f.id ORDER BY f.created_at`,
  ).all<{ id: string; name: string; created_at: number; member_count: number }>();
  return c.json({
    families: results.map((f) => ({
      id: f.id,
      name: f.name,
      createdAt: f.created_at,
      memberCount: f.member_count,
    })),
  });
});

/** Creates a new family with its admin, e.g. for a SmartBell given as a present. */
admin.post("/families", async (c) => {
  const body = await readJson<{ name?: unknown; adminNickname?: unknown }>(c);
  if (!body || !isValidFamilyName(body.name) || !isValidNickname(body.adminNickname)) {
    return c.json({ error: "invalid_input" }, 400);
  }
  const taken = await c.env.DB.prepare("SELECT 1 FROM members WHERE nickname = ? COLLATE NOCASE")
    .bind(body.adminNickname.trim())
    .first();
  if (taken) return c.json({ error: "nickname_taken" }, 409);
  const family = await createFamily(c.env.DB, body.name);
  let member: MemberRow;
  try {
    member = await createMember(c.env.DB, {
      familyId: family.id,
      nickname: body.adminNickname,
      role: "admin",
    });
  } catch (error) {
    await c.env.DB.prepare("DELETE FROM families WHERE id = ?").bind(family.id).run();
    if (error instanceof NicknameTakenError) return c.json({ error: "nickname_taken" }, 409);
    throw error;
  }
  const { token, invitation } = await createInvitation(c.env.DB, member.id, c.get("member").id);
  return c.json(
    {
      family: { id: family.id, name: family.name },
      admin: memberJson(member),
      invite: { token, expiresAt: invitation.expires_at },
    },
    201,
  );
});
