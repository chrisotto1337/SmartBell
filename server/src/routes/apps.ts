import { Hono, type Context } from "hono";
import {
  appChanged,
  canApprove,
  canEditApp,
  getApp,
  MAX_CODE_BYTES,
  runnable,
  visibleTo,
  type AppRow,
} from "../apps";
import { canModify } from "../access";
import { getMember, type MemberRow } from "../db";
import { configChanged } from "../devices";
import type { AppEnv } from "../env";
import { requireMaintainer, requireSession } from "../session";
import { newId, now } from "../util";
import { readJson } from "./json";

export const apps = new Hono<AppEnv>();
apps.use("*", requireSession);

const MAX_APPS_PER_MEMBER = 30;
const VISIBILITIES = ["private", "family", "public"] as const;
type Visibility = (typeof VISIBILITIES)[number];
const bytes = (s: string) => new TextEncoder().encode(s).length;

function isName(v: unknown): v is string {
  return typeof v === "string" && v.trim().length >= 1 && v.trim().length <= 30 && bytes(v.trim()) <= 60;
}
function isDescription(v: unknown): v is string {
  return typeof v === "string" && v.length <= 300;
}
function isCode(v: unknown): v is string {
  return typeof v === "string" && v.trim().length > 0 && bytes(v) <= MAX_CODE_BYTES;
}

async function appJson(c: Context<AppEnv>, app: AppRow & { author?: string }) {
  const me = c.get("member");
  const sameFamily = app.family_id === me.family_id;
  const author = app.member_id === me.id ? me : await getMember(c.env.DB, app.member_id);
  const run = runnable(app, me);
  return {
    id: app.id,
    name: sameFamily ? app.name : (app.public_name ?? app.name),
    description: app.description,
    // Inside the family you see the draft; other families only the approved copy.
    code: sameFamily ? app.code : (app.public_code ?? ""),
    author: app.author ?? author?.nickname ?? "",
    mine: app.member_id === me.id,
    canEdit: sameFamily && canEditApp(me, app, author),
    canApprove: sameFamily && author !== null && canApprove(me, author) && app.family_status === "pending",
    installable: run !== null,
    ...(sameFamily && {
      visibility: app.visibility,
      familyStatus: app.family_status,
      review: app.review,
      approvedCode: app.approved_code,
    }),
    updatedAt: app.updated_at,
  };
}

apps.get("/", async (c) => {
  const me = c.get("member");
  const db = c.env.DB;
  const mine = await db.prepare("SELECT * FROM apps WHERE member_id = ? ORDER BY updated_at DESC").bind(me.id).all<AppRow>();
  const family = await db
    .prepare(
      `SELECT a.*, m.nickname AS author FROM apps a JOIN members m ON m.id = a.member_id
       WHERE a.family_id = ? AND a.member_id != ? ORDER BY a.updated_at DESC`,
    )
    .bind(me.family_id, me.id)
    .all<AppRow & { author: string }>();
  // Private apps of kids are visible to the parents who approve them.
  const familyVisible = [];
  for (const a of family.results) {
    if (a.visibility !== "private") familyVisible.push(a);
    else {
      const author = await getMember(db, a.member_id);
      if (author && canModify(me, author)) familyVisible.push(a);
    }
  }
  const gallery = await db
    .prepare(
      `SELECT a.*, m.nickname AS author FROM apps a JOIN members m ON m.id = a.member_id
       WHERE a.visibility = 'public' AND a.public_code IS NOT NULL ORDER BY a.reviewed_at DESC LIMIT 100`,
    )
    .all<AppRow & { author: string }>();
  return c.json({
    mine: await Promise.all(mine.results.map((a) => appJson(c, a))),
    family: await Promise.all(familyVisible.map((a) => appJson(c, a))),
    gallery: await Promise.all(gallery.results.map((a) => appJson(c, a))),
  });
});

async function loadVisible(c: Context<AppEnv>): Promise<AppRow | null> {
  const me = c.get("member");
  const app = await getApp(c.env.DB, c.req.param("id")!);
  if (!app) return null;
  if (visibleTo(app, me)) return app;
  const author = await getMember(c.env.DB, app.member_id);
  return author && app.family_id === me.family_id && canModify(me, author) ? app : null;
}

apps.get("/:id", async (c) => {
  const app = await loadVisible(c);
  if (!app) return c.json({ error: "not_found" }, 404);
  return c.json({ app: await appJson(c, app) });
});

apps.post("/", async (c) => {
  const me = c.get("member");
  const body = await readJson<{ name?: unknown; description?: unknown; code?: unknown; visibility?: unknown }>(c);
  if (!body || !isName(body.name) || !isCode(body.code)) return c.json({ error: "invalid_input" }, 400);
  if (body.description !== undefined && !isDescription(body.description)) return c.json({ error: "invalid_input" }, 400);
  const count = await c.env.DB.prepare("SELECT COUNT(*) AS n FROM apps WHERE member_id = ?").bind(me.id).first<{ n: number }>();
  if ((count?.n ?? 0) >= MAX_APPS_PER_MEMBER) return c.json({ error: "too_many_apps" }, 409);

  const visibility: Visibility = VISIBILITIES.includes(body.visibility as Visibility) ? (body.visibility as Visibility) : "private";
  const t = now();
  // Parents' own apps need no approval; kids' apps wait for a parent.
  const approved = me.role === "admin";
  const app: AppRow = {
    id: newId(),
    member_id: me.id,
    family_id: me.family_id,
    name: body.name.trim(),
    description: (body.description as string | undefined)?.trim() ?? "",
    code: body.code,
    visibility,
    family_status: approved ? "approved" : "pending",
    approved_name: approved ? body.name.trim() : null,
    approved_code: approved ? body.code : null,
    approved_at: approved ? t : null,
    review: visibility === "public" ? "pending" : "none",
    public_name: null,
    public_code: null,
    reviewed_at: null,
    created_at: t,
    updated_at: t,
  };
  await c.env.DB.prepare(
    `INSERT INTO apps (id, member_id, family_id, name, description, code, visibility, family_status,
       approved_name, approved_code, approved_at, review, created_at, updated_at)
     VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)`,
  )
    .bind(app.id, app.member_id, app.family_id, app.name, app.description, app.code, app.visibility, app.family_status,
      app.approved_name, app.approved_code, app.approved_at, app.review, app.created_at, app.updated_at)
    .run();
  return c.json({ app: await appJson(c, app) }, 201);
});

async function loadEditable(c: Context<AppEnv>): Promise<{ app: AppRow; author: MemberRow } | null> {
  const me = c.get("member");
  const app = await getApp(c.env.DB, c.req.param("id")!);
  if (!app || app.family_id !== me.family_id) return null;
  const author = app.member_id === me.id ? me : await getMember(c.env.DB, app.member_id);
  return author && canEditApp(me, app, author) ? { app, author } : null;
}

apps.patch("/:id", async (c) => {
  const found = await loadEditable(c);
  if (!found) return c.json({ error: "not_found" }, 404);
  const { app } = found;
  const me = c.get("member");
  const body = await readJson<{ name?: unknown; description?: unknown; code?: unknown; visibility?: unknown }>(c);
  if (!body) return c.json({ error: "invalid_input" }, 400);
  const next = { ...app, updated_at: now() };
  if (body.name !== undefined) {
    if (!isName(body.name)) return c.json({ error: "invalid_input" }, 400);
    next.name = body.name.trim();
  }
  if (body.description !== undefined) {
    if (!isDescription(body.description)) return c.json({ error: "invalid_input" }, 400);
    next.description = body.description.trim();
  }
  if (body.code !== undefined) {
    if (!isCode(body.code)) return c.json({ error: "invalid_input" }, 400);
    next.code = body.code;
  }
  if (body.visibility !== undefined) {
    if (!VISIBILITIES.includes(body.visibility as Visibility)) return c.json({ error: "invalid_input" }, 400);
    next.visibility = body.visibility as Visibility;
  }
  const changed = next.code !== app.code || next.name !== app.name;
  if (changed) {
    if (canApprove(me, found.author)) {
      Object.assign(next, { family_status: "approved", approved_name: next.name, approved_code: next.code, approved_at: next.updated_at });
    } else {
      next.family_status = "pending";
    }
  }
  if (next.visibility === "public") {
    if (app.visibility !== "public" || changed || app.review === "rejected") next.review = "pending";
  } else {
    Object.assign(next, { review: "none", public_name: null, public_code: null });
  }
  await c.env.DB.prepare(
    `UPDATE apps SET name = ?, description = ?, code = ?, visibility = ?, family_status = ?, approved_name = ?,
       approved_code = ?, approved_at = ?, review = ?, public_name = ?, public_code = ?, updated_at = ? WHERE id = ?`,
  )
    .bind(next.name, next.description, next.code, next.visibility, next.family_status, next.approved_name,
      next.approved_code, next.approved_at, next.review, next.public_name, next.public_code, next.updated_at, app.id)
    .run();
  if (app.public_code && !next.public_code) {
    // No longer public: other families' clocks drop it.
    const { results: others } = await c.env.DB.prepare(
      `SELECT da.device_id FROM device_apps da JOIN devices d ON d.id = da.device_id
       JOIN members m ON m.id = d.member_id WHERE da.app_id = ? AND m.family_id != ?`,
    ).bind(app.id, app.family_id).all<{ device_id: string }>();
    for (const { device_id } of others) {
      await c.env.DB.prepare("DELETE FROM device_apps WHERE app_id = ? AND device_id = ?").bind(app.id, device_id).run();
      await configChanged(c.env, device_id);
    }
  }
  await appChanged(c.env, app.id);
  return c.json({ app: await appJson(c, next) });
});

/** A parent lets the latest version run on clocks. */
apps.post("/:id/approve", async (c) => {
  const me = c.get("member");
  const app = await getApp(c.env.DB, c.req.param("id"));
  if (!app || app.family_id !== me.family_id) return c.json({ error: "not_found" }, 404);
  const author = await getMember(c.env.DB, app.member_id);
  if (!author || !canApprove(me, author)) return c.json({ error: "forbidden" }, 403);
  await c.env.DB.prepare(
    "UPDATE apps SET family_status = 'approved', approved_name = name, approved_code = code, approved_at = ? WHERE id = ?",
  ).bind(now(), app.id).run();
  await appChanged(c.env, app.id);
  return c.json({ ok: true });
});

apps.delete("/:id", async (c) => {
  const found = await loadEditable(c);
  if (!found) return c.json({ error: "not_found" }, 404);
  const { results } = await c.env.DB.prepare("SELECT device_id FROM device_apps WHERE app_id = ?")
    .bind(found.app.id)
    .all<{ device_id: string }>();
  await c.env.DB.prepare("DELETE FROM apps WHERE id = ?").bind(found.app.id).run();
  await Promise.all(results.map((d) => configChanged(c.env, d.device_id)));
  return c.json({ ok: true });
});

// ---- Maintainer: public review

export const appReview = new Hono<AppEnv>();
appReview.use("*", requireSession, requireMaintainer);

appReview.get("/", async (c) => {
  const { results } = await c.env.DB.prepare(
    `SELECT a.*, m.nickname AS author, f.name AS family_name FROM apps a
     JOIN members m ON m.id = a.member_id JOIN families f ON f.id = a.family_id
     WHERE a.review = 'pending' AND a.approved_code IS NOT NULL ORDER BY a.updated_at`,
  ).all<AppRow & { author: string; family_name: string }>();
  return c.json({
    apps: results.map((a) => ({
      id: a.id,
      name: a.approved_name ?? a.name,
      description: a.description,
      code: a.approved_code,
      author: a.author,
      family: a.family_name,
    })),
  });
});

/** Approving publishes the family-approved copy, never an unapproved draft. */
appReview.post("/:id", async (c) => {
  const app = await getApp(c.env.DB, c.req.param("id"));
  if (!app || app.review !== "pending" || app.approved_code === null) return c.json({ error: "not_found" }, 404);
  const body = await readJson<{ decision?: unknown }>(c);
  if (body?.decision === "approve") {
    await c.env.DB.prepare(
      "UPDATE apps SET review = 'approved', public_name = approved_name, public_code = approved_code, reviewed_at = ? WHERE id = ?",
    ).bind(now(), app.id).run();
    await appChanged(c.env, app.id);
  } else if (body?.decision === "reject") {
    await c.env.DB.prepare("UPDATE apps SET review = 'rejected', reviewed_at = ? WHERE id = ?").bind(now(), app.id).run();
  } else {
    return c.json({ error: "invalid_input" }, 400);
  }
  return c.json({ ok: true });
});
