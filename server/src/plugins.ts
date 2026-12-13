/**
 * Plugins: signed native code for the clock. CI builds each plugin from
 * plugins/<name>/ and signs it with the maintainer key. The server keeps a
 * catalog, family admins approve plugins per clock, and the clock checks the
 * signature itself before anything runs. The server checks it too, so a
 * wrong file never gets into the catalog.
 */
import type { MemberRow } from "./db";

export const PLUGIN_API_VERSION = 1; // SB_PLUGIN_API_VERSION in firmware/core/include/sb_plugin.h
export const MAX_PLUGINS_PER_DEVICE = 4; // SB_MAX_PLUGINS
export const MAX_PLUGIN_SIZE = 0x1c000 - 0x1000; // one flash slot on the board
export const PLUGIN_NAME = /^[a-z0-9-]{2,31}$/;
const VERSION = /^\d+\.\d+\.\d+$/;
const HEX = (n: number) => new RegExp(`^[0-9a-f]{${n}}$`);

export interface PluginRow {
  name: string;
  version: string;
  arch: string;
  api_version: number;
  title_de: string;
  title_en: string;
  description_de: string;
  description_en: string;
  url: string;
  sha256: string;
  signature: string;
  size: number;
  published_at: number;
}

/** The manifest CI writes next to each plugin file. */
export interface Manifest {
  name: string;
  version: string;
  arch: string;
  apiVersion: number;
  title: { de: string; en: string };
  description: { de: string; en: string };
  url: string;
  sha256: string;
  signature: string;
  size: number;
}

/** What the signature covers. Must match plugins/tools/sign.mjs and the board's plugins.c. */
export function signedMessage(m: Pick<Manifest, "name" | "version" | "arch" | "sha256">): string {
  return `smartbell-plugin-v1\n${m.name}\n${m.version}\n${m.arch}\n${m.sha256}`;
}

function fromHex(hex: string): Uint8Array {
  const out = new Uint8Array(hex.length / 2);
  for (let i = 0; i < out.length; i++) out[i] = parseInt(hex.slice(i * 2, i * 2 + 2), 16);
  return out;
}

function shortText(v: unknown, max: number): v is string {
  return typeof v === "string" && v.trim().length > 0 && v.length <= max;
}

/** Checks the shape of a manifest. Returns it cleaned up, or null. */
export function parseManifest(v: unknown): Manifest | null {
  if (!v || typeof v !== "object") return null;
  const m = v as Record<string, any>;
  if (typeof m.name !== "string" || !PLUGIN_NAME.test(m.name)) return null;
  if (typeof m.version !== "string" || !VERSION.test(m.version)) return null;
  if (m.arch !== "xtensa") return null;
  if (m.apiVersion !== PLUGIN_API_VERSION) return null;
  if (!shortText(m.title?.de, 40) || !shortText(m.title?.en, 40)) return null;
  if (!shortText(m.description?.de, 300) || !shortText(m.description?.en, 300)) return null;
  if (typeof m.url !== "string" || !m.url.startsWith("https://") || m.url.length >= 200) return null;
  if (typeof m.sha256 !== "string" || !HEX(64).test(m.sha256)) return null;
  if (typeof m.signature !== "string" || !HEX(128).test(m.signature)) return null;
  if (!Number.isInteger(m.size) || m.size <= 0 || m.size > MAX_PLUGIN_SIZE) return null;
  return {
    name: m.name,
    version: m.version,
    arch: m.arch,
    apiVersion: m.apiVersion,
    title: { de: m.title.de.trim(), en: m.title.en.trim() },
    description: { de: m.description.de.trim(), en: m.description.en.trim() },
    url: m.url,
    sha256: m.sha256,
    signature: m.signature,
    size: m.size,
  };
}

export async function verifySignature(m: Manifest, publicKeyHex: string | undefined): Promise<boolean> {
  if (!publicKeyHex || !HEX(130).test(publicKeyHex.trim())) return false;
  try {
    const key = await crypto.subtle.importKey(
      "raw",
      fromHex(publicKeyHex.trim()),
      { name: "ECDSA", namedCurve: "P-256" },
      false,
      ["verify"],
    );
    return await crypto.subtle.verify(
      { name: "ECDSA", hash: "SHA-256" },
      key,
      fromHex(m.signature),
      new TextEncoder().encode(signedMessage(m)),
    );
  } catch {
    return false;
  }
}

export async function savePlugin(db: D1Database, m: Manifest, at: number): Promise<void> {
  await db
    .prepare(
      `INSERT INTO plugins (name, version, arch, api_version, title_de, title_en, description_de, description_en,
                            url, sha256, signature, size, published_at)
       VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
       ON CONFLICT (name) DO UPDATE SET version = excluded.version, arch = excluded.arch,
         api_version = excluded.api_version, title_de = excluded.title_de, title_en = excluded.title_en,
         description_de = excluded.description_de, description_en = excluded.description_en, url = excluded.url,
         sha256 = excluded.sha256, signature = excluded.signature, size = excluded.size,
         published_at = excluded.published_at`,
    )
    .bind(m.name, m.version, m.arch, m.apiVersion, m.title.de, m.title.en, m.description.de, m.description.en, m.url,
      m.sha256, m.signature, m.size, at)
    .run();
}

export function isNewerVersion(a: string, b: string): boolean {
  const pa = a.split(".").map(Number);
  const pb = b.split(".").map(Number);
  for (let i = 0; i < 3; i++) if (pa[i] !== pb[i]) return pa[i]! > pb[i]!;
  return false;
}

export function pluginJson(p: PluginRow, locale: MemberRow["locale"]) {
  const en = locale === "en";
  return {
    name: p.name,
    version: p.version,
    title: en ? p.title_en : p.title_de,
    description: en ? p.description_en : p.description_de,
    size: p.size,
    publishedAt: p.published_at,
  };
}

/** Can this clock run plugins at all? The simulator cannot. */
export function supportsPlugins(capabilities: string | null, arch: string): boolean {
  try {
    const caps = JSON.parse(capabilities ?? "{}") as { arch?: string; plugins?: boolean };
    return caps.plugins === true && caps.arch === arch;
  } catch {
    return false;
  }
}

export async function devicePlugins(db: D1Database, deviceId: string): Promise<PluginRow[]> {
  const { results } = await db
    .prepare(
      `SELECT p.* FROM device_plugins dp JOIN plugins p ON p.name = dp.plugin_name
       WHERE dp.device_id = ? ORDER BY dp.approved_at, p.name`,
    )
    .bind(deviceId)
    .all<PluginRow>();
  return results;
}

interface Release {
  tag_name: string;
  draft: boolean;
  prerelease: boolean;
  assets: { name: string; browser_download_url: string }[];
}

/** Manifests of the newest release per plugin, tagged plugin-<name>-vX.Y.Z on GitHub. */
export async function manifestsFromGitHub(repo: string): Promise<unknown[]> {
  const res = await fetch(`https://api.github.com/repos/${repo}/releases?per_page=50`, {
    headers: { "user-agent": "smartbell-server", accept: "application/vnd.github+json" },
  });
  if (!res.ok) throw new Error(`github ${res.status}`);
  const releases = (await res.json()) as Release[];
  const seen = new Set<string>();
  const out: unknown[] = [];
  for (const r of releases) {
    const m = /^plugin-([a-z0-9-]+)-v\d+\.\d+\.\d+$/.exec(r.tag_name);
    if (!m || r.draft || r.prerelease || seen.has(m[1]!)) continue;
    const asset = r.assets.find((a) => a.name === `${m[1]}.json`);
    if (!asset) continue;
    seen.add(m[1]!);
    const file = await fetch(asset.browser_download_url, { headers: { "user-agent": "smartbell-server" } });
    if (file.ok) out.push(await file.json());
  }
  return out;
}
