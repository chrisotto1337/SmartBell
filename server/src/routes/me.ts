import { Hono } from "hono";
import { getFamily, listPasskeys } from "../db";
import type { AppEnv } from "../env";
import { requireSession } from "../session";
import { isLocale } from "../util";
import { memberJson, passkeyJson, readJson } from "./json";

export const me = new Hono<AppEnv>();

me.use("*", requireSession);

me.get("/", async (c) => {
  const member = c.get("member");
  const family = await getFamily(c.env.DB, member.family_id);
  return c.json({
    member: memberJson(member),
    family: family ? { id: family.id, name: family.name } : null,
  });
});

me.patch("/", async (c) => {
  const body = await readJson<{ locale?: unknown }>(c);
  if (!body || !isLocale(body.locale)) return c.json({ error: "invalid_input" }, 400);
  const member = c.get("member");
  await c.env.DB.prepare("UPDATE members SET locale = ? WHERE id = ?")
    .bind(body.locale, member.id)
    .run();
  return c.json({ member: memberJson({ ...member, locale: body.locale }) });
});

me.get("/passkeys", async (c) => {
  const passkeys = await listPasskeys(c.env.DB, c.get("member").id);
  return c.json({ passkeys: passkeys.map(passkeyJson) });
});

me.delete("/passkeys/:id", async (c) => {
  const member = c.get("member");
  const passkeys = await listPasskeys(c.env.DB, member.id);
  if (!passkeys.some((p) => p.id === c.req.param("id"))) return c.json({ error: "not_found" }, 404);
  if (passkeys.length <= 1) return c.json({ error: "last_passkey" }, 409);
  await c.env.DB.prepare("DELETE FROM passkeys WHERE id = ? AND member_id = ?")
    .bind(c.req.param("id"), member.id)
    .run();
  return c.json({ ok: true });
});
