import { Hono } from "hono";
import { configChanged } from "../devices";
import type { AppEnv } from "../env";
import {
  isNewerVersion,
  manifestsFromGitHub,
  parseManifest,
  pluginJson,
  savePlugin,
  verifySignature,
  type PluginRow,
} from "../plugins";
import { requireMaintainer, requireSession } from "../session";
import { now } from "../util";
import { readJson } from "./json";

/** The catalog every member can see. Approving happens per clock, see routes/devices.ts. */
export const plugins = new Hono<AppEnv>();
plugins.use("*", requireSession);

plugins.get("/", async (c) => {
  const { results } = await c.env.DB.prepare("SELECT * FROM plugins ORDER BY name").all<PluginRow>();
  const locale = c.get("member").locale;
  return c.json({ plugins: results.map((p) => pluginJson(p, locale)) });
});

/** Maintainer: adds signed plugins to the catalog, usually straight from GitHub releases. */
export const pluginAdmin = new Hono<AppEnv>();
pluginAdmin.use("*", requireSession, requireMaintainer);

async function devicesUsing(db: D1Database, name: string): Promise<string[]> {
  const { results } = await db
    .prepare("SELECT device_id FROM device_plugins WHERE plugin_name = ?")
    .bind(name)
    .all<{ device_id: string }>();
  return results.map((r) => r.device_id);
}

type AddResult = { name: string; version?: string; result: "added" | "updated" | "unchanged" | "invalid" | "bad_signature" };

async function add(c: { env: AppEnv["Bindings"] }, raw: unknown): Promise<AddResult> {
  const manifest = parseManifest(raw);
  const name = typeof (raw as { name?: unknown })?.name === "string" ? (raw as { name: string }).name : "?";
  if (!manifest) return { name, result: "invalid" };
  if (!(await verifySignature(manifest, c.env.PLUGIN_PUBLIC_KEY))) return { name, result: "bad_signature" };
  const existing = await c.env.DB.prepare("SELECT version FROM plugins WHERE name = ?")
    .bind(manifest.name)
    .first<{ version: string }>();
  if (existing && !isNewerVersion(manifest.version, existing.version)) {
    return { name: manifest.name, version: existing.version, result: "unchanged" };
  }
  await savePlugin(c.env.DB, manifest, now());
  // Approved clocks get the new version right away; the signature already says the maintainer built it.
  for (const id of await devicesUsing(c.env.DB, manifest.name)) await configChanged(c.env, id);
  return { name: manifest.name, version: manifest.version, result: existing ? "updated" : "added" };
}

pluginAdmin.get("/", async (c) => {
  const { results } = await c.env.DB.prepare(
    `SELECT p.*, (SELECT COUNT(*) FROM device_plugins dp WHERE dp.plugin_name = p.name) AS clocks
     FROM plugins p ORDER BY p.name`,
  ).all<PluginRow & { clocks: number }>();
  const locale = c.get("member").locale;
  return c.json({ plugins: results.map((p) => ({ ...pluginJson(p, locale), clocks: p.clocks })) });
});

pluginAdmin.post("/", async (c) => {
  const body = await readJson<Record<string, unknown>>(c);
  const result = await add(c, body);
  if (result.result === "invalid") return c.json({ error: "invalid_input" }, 400);
  if (result.result === "bad_signature") return c.json({ error: "bad_signature" }, 422);
  return c.json(result, result.result === "added" ? 201 : 200);
});

pluginAdmin.post("/sync", async (c) => {
  if (!c.env.FIRMWARE_REPO) return c.json({ error: "no_repository" }, 409);
  let manifests: unknown[];
  try {
    manifests = await manifestsFromGitHub(c.env.FIRMWARE_REPO);
  } catch {
    return c.json({ error: "github_unreachable" }, 502);
  }
  const results: AddResult[] = [];
  for (const m of manifests) results.push(await add(c, m));
  return c.json({ results });
});

/** Withdraws a plugin: it disappears from every clock. */
pluginAdmin.delete("/:name", async (c) => {
  const name = c.req.param("name");
  const devices = await devicesUsing(c.env.DB, name);
  const result = await c.env.DB.prepare("DELETE FROM plugins WHERE name = ?").bind(name).run();
  if (result.meta.changes === 0) return c.json({ error: "not_found" }, 404);
  for (const id of devices) await configChanged(c.env, id);
  return c.json({ ok: true });
});
