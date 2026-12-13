import { Hono } from "hono";
import type { Theme } from "../../../sdk/skin.js";
import type { AppEnv } from "../env";

/**
 * Public gallery for the website. No login. Only what the maintainer
 * approved, and only nicknames: no family names, no ids of people.
 */
export const publicApi = new Hono<AppEnv>();

publicApi.get("/gallery", async (c) => {
  const db = c.env.DB;
  const skins = await db
    .prepare(
      `SELECT s.id, s.public_name AS name, s.public_theme AS theme, m.nickname AS author, s.reviewed_at
       FROM skins s JOIN members m ON m.id = s.member_id
       WHERE s.visibility = 'public' AND s.public_theme IS NOT NULL ORDER BY s.reviewed_at DESC LIMIT 60`,
    )
    .all<{ id: string; name: string; theme: string; author: string; reviewed_at: number }>();
  const apps = await db
    .prepare(
      `SELECT a.id, a.public_name AS name, a.description, a.public_code AS code, m.nickname AS author, a.reviewed_at
       FROM apps a JOIN members m ON m.id = a.member_id
       WHERE a.visibility = 'public' AND a.public_code IS NOT NULL ORDER BY a.reviewed_at DESC LIMIT 60`,
    )
    .all<{ id: string; name: string; description: string; code: string; author: string; reviewed_at: number }>();
  c.header("Cache-Control", "public, max-age=300");
  return c.json({
    skins: skins.results.map((s) => ({ id: s.id, name: s.name, author: s.author, theme: JSON.parse(s.theme) as Theme })),
    apps: apps.results.map((a) => ({ id: a.id, name: a.name, author: a.author, description: a.description, code: a.code })),
  });
});
