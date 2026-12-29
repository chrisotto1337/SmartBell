/**
 * Firmware updates come from GitHub releases tagged firmware-vX.Y.Z, built by
 * CI. The server points clocks to the right file; the clock decides when it is
 * safe to update (never close to an alarm).
 *
 * Clocks load the file through this server, not from GitHub: GitHub redirects to
 * an address of about 900 characters, and the clock's HTTP client (512 byte
 * buffer) gives up on it.
 */

/** Board id (capabilities.board) to release asset name. */
const ASSETS: Record<string, string> = {
  "waveshare-esp32-s3-touch-amoled-1.43c": "smartbell-waveshare-1.43c.bin",
  "waveshare-esp32-s3-touch-amoled-1.75c": "smartbell-waveshare-1.75c.bin",
};

interface Release {
  tag_name: string;
  draft: boolean;
  prerelease: boolean;
  assets: { name: string; browser_download_url: string }[];
}

function parse(v: string): number[] | null {
  const m = /^(\d+)\.(\d+)\.(\d+)$/.exec(v);
  return m ? [Number(m[1]), Number(m[2]), Number(m[3])] : null;
}

/** True if `a` is a newer release than `b`. Dev builds count as older than any release. */
export function isNewer(a: string, b: string | null): boolean {
  const pa = parse(a);
  if (!pa) return false;
  const pb = b ? parse(b) : null;
  if (!pb) return true;
  for (let i = 0; i < 3; i++) if (pa[i] !== pb[i]) return pa[i]! > pb[i]!;
  return false;
}

export function pickFirmware(
  releases: Release[],
  board: string | undefined,
  current: string | null,
): { version: string; url: string } | null {
  const asset = board ? ASSETS[board] : undefined;
  if (!asset) return null;
  for (const r of releases) {
    if (r.draft || r.prerelease || !r.tag_name.startsWith("firmware-v")) continue;
    const file = r.assets.find((a) => a.name === asset);
    if (!file) continue;
    const version = r.tag_name.slice("firmware-v".length);
    return isNewer(version, current) ? { version, url: file.browser_download_url } : null;
  }
  return null;
}

let cache: { at: number; releases: Release[] } | null = null;
let fetcher: typeof fetch = (...args) => fetch(...args);

/** Tests replace GitHub with a stand-in. */
export function setFirmwareFetch(f: typeof fetch | null): void {
  fetcher = f ?? ((...args) => fetch(...args));
  cache = null;
}

/** Releases, cached for an hour. `fresh` (a clock asked on its info screen) allows one look per minute. */
async function releases(repo: string, fresh = false): Promise<Release[]> {
  const age = cache ? Date.now() - cache.at : Infinity;
  if (cache && age < (fresh ? 60 * 1000 : 60 * 60 * 1000)) return cache.releases;
  try {
    const res = await fetcher(`https://api.github.com/repos/${repo}/releases?per_page=10`, {
      headers: { "user-agent": "smartbell-server", accept: "application/vnd.github+json" },
    });
    const list = res.ok ? ((await res.json()) as Release[]) : [];
    cache = { at: Date.now(), releases: list };
    return list;
  } catch {
    return cache?.releases ?? [];
  }
}

/** The release file, for a clock. Only our own assets, so this is no open proxy. */
export async function firmwareFile(repo: string | undefined, version: string, asset: string): Promise<Response | null> {
  if (!repo || !parse(version) || !Object.values(ASSETS).includes(asset)) return null;
  const res = await fetcher(`https://github.com/${repo}/releases/download/firmware-v${version}/${asset}`, {
    headers: { "user-agent": "smartbell-server" },
  });
  if (!res.ok) {
    await res.body?.cancel();
    return null;
  }
  const headers = new Headers({ "content-type": "application/octet-stream" });
  const length = res.headers.get("content-length");
  if (length) headers.set("content-length", length);
  return new Response(res.body, { headers });
}

/** `origin` is this server as the clock reaches it, e.g. https://smartbell.example. */
export async function firmwareFor(
  origin: string | undefined,
  repo: string | undefined,
  capabilities: string | null,
  current: string | null,
  fresh = false,
): Promise<{ version: string; url: string } | null> {
  if (!repo || !origin) return null;
  let board: string | undefined;
  try {
    board = (JSON.parse(capabilities ?? "{}") as { board?: string }).board;
  } catch {
    return null;
  }
  if (!board || !ASSETS[board]) return null;
  const found = pickFirmware(await releases(repo, fresh), board, current);
  return found && { version: found.version, url: `${origin}/api/device/firmware/${found.version}/${ASSETS[board]}` };
}
