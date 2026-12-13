import { Hono, type Context } from "hono";
import { readabilityProblems, validateTheme, type Theme } from "../../../sdk/skin.js";
import { getMember, type MemberRow } from "../db";
import { configChanged } from "../devices";
import type { AppEnv } from "../env";
import { requireMaintainer, requireSession } from "../session";
import {
  canEdit,
  getSkin,
  nameFor,
  removeFromOtherFamilies,
  skinChanged,
  themeFor,
  visibleTo,
  type SkinRow,
} from "../skins";
import { newId, now } from "../util";
import { readJson } from "./json";

export const skins = new Hono<AppEnv>();
skins.use("*", requireSession);

const MAX_SKINS_PER_MEMBER = 50;
const VISIBILITIES = ["private", "family", "public"] as const;
type Visibility = (typeof VISIBILITIES)[number];

function isValidSkinName(v: unknown): v is string {
  return typeof v === "string" && v.trim().length >= 1 && v.trim().length <= 30;
}

async function skinJson(c: Context<AppEnv>, skin: SkinRow & { author?: string }) {
  const me = c.get("member");
  const author = skin.member_id === me.id ? me : await getMember(c.env.DB, skin.member_id);
  const theme = themeFor(skin, me);
  return {
    id: skin.id,
    name: nameFor(skin, me),
    theme,
    author: skin.author ?? author?.nickname ?? "",
    mine: skin.member_id === me.id,
    canEdit: canEdit(me, skin, author),
    // Visibility and review only matter inside the family.
    ...(skin.family_id === me.family_id && { visibility: skin.visibility, review: skin.review }),
    problems: readabilityProblems(theme),
    updatedAt: skin.updated_at,
  };
}

/** Mine, my family's, and the public gallery. */
skins.get("/", async (c) => {
  const me = c.get("member");
  const db = c.env.DB;
  const mine = await db
    .prepare("SELECT * FROM skins WHERE member_id = ? ORDER BY updated_at DESC")
    .bind(me.id)
    .all<SkinRow>();
  const family = await db
    .prepare(
      `SELECT s.*, m.nickname AS author FROM skins s JOIN members m ON m.id = s.member_id
       WHERE s.family_id = ? AND s.member_id != ? AND s.visibility != 'private' ORDER BY s.updated_at DESC`,
    )
    .bind(me.family_id, me.id)
    .all<SkinRow & { author: string }>();
  const gallery = await db
    .prepare(
      `SELECT s.*, m.nickname AS author FROM skins s JOIN members m ON m.id = s.member_id
       WHERE s.visibility = 'public' AND s.public_theme IS NOT NULL ORDER BY s.reviewed_at DESC LIMIT 100`,
    )
    .all<SkinRow & { author: string }>();
  return c.json({
    mine: await Promise.all(mine.results.map((s) => skinJson(c, s))),
    family: await Promise.all(family.results.map((s) => skinJson(c, s))),
    gallery: await Promise.all(gallery.results.map((s) => skinJson(c, s))),
  });
});

skins.get("/:id", async (c) => {
  const skin = await getSkin(c.env.DB, c.req.param("id"));
  if (!skin || !visibleTo(skin, c.get("member"))) return c.json({ error: "not_found" }, 404);
  return c.json({ skin: await skinJson(c, skin) });
});

/** Public skins must be easy to read: they end up on other kids' bedside tables. */
function publicBlocked(theme: Theme) {
  return readabilityProblems(theme).length > 0;
}

skins.post("/", async (c) => {
  const me = c.get("member");
  const body = await readJson<{ name?: unknown; theme?: unknown; visibility?: unknown }>(c);
  if (!body || !isValidSkinName(body.name)) return c.json({ error: "invalid_input" }, 400);
  const result = validateTheme(body.theme);
  if (!result.ok) return c.json({ error: "invalid_skin", details: result.errors }, 400);
  const visibility: Visibility = VISIBILITIES.includes(body.visibility as Visibility)
    ? (body.visibility as Visibility)
    : "private";
  if (visibility === "public" && publicBlocked(result.theme)) return c.json({ error: "not_readable" }, 400);

  const count = await c.env.DB.prepare("SELECT COUNT(*) AS n FROM skins WHERE member_id = ?")
    .bind(me.id)
    .first<{ n: number }>();
  if ((count?.n ?? 0) >= MAX_SKINS_PER_MEMBER) return c.json({ error: "too_many_skins" }, 409);

  const skin: SkinRow = {
    id: newId(),
    member_id: me.id,
    family_id: me.family_id,
    name: body.name.trim(),
    theme: JSON.stringify(result.theme),
    visibility,
    review: visibility === "public" ? "pending" : "none",
    public_name: null,
    public_theme: null,
    reviewed_at: null,
    created_at: now(),
    updated_at: now(),
  };
  await c.env.DB.prepare(
    "INSERT INTO skins (id, member_id, family_id, name, theme, visibility, review, created_at, updated_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
  )
    .bind(skin.id, skin.member_id, skin.family_id, skin.name, skin.theme, skin.visibility, skin.review, skin.created_at, skin.updated_at)
    .run();
  return c.json({ skin: await skinJson(c, skin) }, 201);
});

async function loadEditable(c: Context<AppEnv>): Promise<SkinRow | null> {
  const me = c.get("member");
  const skin = await getSkin(c.env.DB, c.req.param("id")!);
  if (!skin || skin.family_id !== me.family_id) return null;
  const author: MemberRow | null = skin.member_id === me.id ? me : await getMember(c.env.DB, skin.member_id);
  return canEdit(me, skin, author) ? skin : null;
}

skins.patch("/:id", async (c) => {
  const skin = await loadEditable(c);
  if (!skin) return c.json({ error: "not_found" }, 404);
  const body = await readJson<{ name?: unknown; theme?: unknown; visibility?: unknown }>(c);
  if (!body) return c.json({ error: "invalid_input" }, 400);

  const next = { ...skin, updated_at: now() };
  if (body.name !== undefined) {
    if (!isValidSkinName(body.name)) return c.json({ error: "invalid_input" }, 400);
    next.name = body.name.trim();
  }
  if (body.theme !== undefined) {
    const result = validateTheme(body.theme);
    if (!result.ok) return c.json({ error: "invalid_skin", details: result.errors }, 400);
    next.theme = JSON.stringify(result.theme);
  }
  if (body.visibility !== undefined) {
    if (!VISIBILITIES.includes(body.visibility as Visibility)) return c.json({ error: "invalid_input" }, 400);
    next.visibility = body.visibility as Visibility;
  }
  const contentChanged = next.name !== skin.name || next.theme !== skin.theme;
  if (next.visibility === "public") {
    if (publicBlocked(JSON.parse(next.theme))) return c.json({ error: "not_readable" }, 400);
    // New or changed public skins wait for the maintainer. The approved copy stays live meanwhile.
    if (skin.visibility !== "public" || contentChanged || skin.review === "rejected") next.review = "pending";
  } else {
    next.review = "none";
    next.public_name = null;
    next.public_theme = null;
  }

  await c.env.DB.prepare(
    "UPDATE skins SET name = ?, theme = ?, visibility = ?, review = ?, public_name = ?, public_theme = ?, updated_at = ? WHERE id = ?",
  )
    .bind(next.name, next.theme, next.visibility, next.review, next.public_name, next.public_theme, next.updated_at, skin.id)
    .run();
  if (skin.public_theme && !next.public_theme) await removeFromOtherFamilies(c.env, skin);
  await skinChanged(c.env, skin.id);
  return c.json({ skin: await skinJson(c, next) });
});

skins.delete("/:id", async (c) => {
  const skin = await loadEditable(c);
  if (!skin) return c.json({ error: "not_found" }, 404);
  const { results } = await c.env.DB.prepare("SELECT id FROM devices WHERE skin_id = ?")
    .bind(skin.id)
    .all<{ id: string }>();
  await c.env.DB.prepare("DELETE FROM skins WHERE id = ?").bind(skin.id).run();
  // Those clocks go back to the default look (skin_id was set to NULL).
  await Promise.all(results.map((d) => configChanged(c.env, d.id)));
  return c.json({ ok: true });
});

// ---- Maintainer review

export const skinReview = new Hono<AppEnv>();
skinReview.use("*", requireSession, requireMaintainer);

skinReview.get("/", async (c) => {
  const { results } = await c.env.DB.prepare(
    `SELECT s.*, m.nickname AS author, f.name AS family_name FROM skins s
     JOIN members m ON m.id = s.member_id JOIN families f ON f.id = s.family_id
     WHERE s.review = 'pending' ORDER BY s.updated_at`,
  ).all<SkinRow & { author: string; family_name: string }>();
  return c.json({
    skins: results.map((s) => ({
      id: s.id,
      name: s.name,
      theme: JSON.parse(s.theme) as Theme,
      author: s.author,
      family: s.family_name,
      problems: readabilityProblems(JSON.parse(s.theme)),
      updatedAt: s.updated_at,
    })),
  });
});

skinReview.post("/:id", async (c) => {
  const skin = await getSkin(c.env.DB, c.req.param("id"));
  if (!skin || skin.review !== "pending") return c.json({ error: "not_found" }, 404);
  const body = await readJson<{ decision?: unknown }>(c);
  if (body?.decision === "approve") {
    if (publicBlocked(JSON.parse(skin.theme))) return c.json({ error: "not_readable" }, 400);
    await c.env.DB.prepare(
      "UPDATE skins SET review = 'approved', public_name = name, public_theme = theme, reviewed_at = ? WHERE id = ?",
    )
      .bind(now(), skin.id)
      .run();
    await skinChanged(c.env, skin.id);
  } else if (body?.decision === "reject") {
    await c.env.DB.prepare("UPDATE skins SET review = 'rejected', reviewed_at = ? WHERE id = ?").bind(now(), skin.id).run();
  } else {
    return c.json({ error: "invalid_input" }, 400);
  }
  return c.json({ ok: true });
});
