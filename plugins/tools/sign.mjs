// Signs a built plugin and writes its manifest. Runs in CI on a plugin tag:
//
//   SMARTBELL_PLUGIN_KEY=<jwk> node plugins/tools/sign.mjs <name> <version> <file.elf> <owner/repo> <out.json>
import { readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { API_VERSION, ARCH, hex, signedMessage } from "./message.mjs";

const [name, version, elfPath, repo, out] = process.argv.slice(2);
if (!out) {
  console.error("usage: sign.mjs <name> <version> <file.elf> <owner/repo> <out.json>");
  process.exit(2);
}
if (!process.env.SMARTBELL_PLUGIN_KEY) {
  console.error("SMARTBELL_PLUGIN_KEY is missing. Create it with plugins/tools/keygen.mjs, see plugins/README.md.");
  process.exit(1);
}
const info = JSON.parse(readFileSync(join(dirname(fileURLToPath(import.meta.url)), "..", name, "plugin.json"), "utf8"));
const elf = readFileSync(elfPath);
const sha256 = hex(await crypto.subtle.digest("SHA-256", elf));
const key = await crypto.subtle.importKey(
  "jwk",
  JSON.parse(process.env.SMARTBELL_PLUGIN_KEY),
  { name: "ECDSA", namedCurve: "P-256" },
  false,
  ["sign"],
);
const signature = hex(
  await crypto.subtle.sign(
    { name: "ECDSA", hash: "SHA-256" },
    key,
    new TextEncoder().encode(signedMessage({ name, version, arch: ARCH, sha256 })),
  ),
);
const manifest = {
  name,
  version,
  arch: ARCH,
  apiVersion: API_VERSION,
  title: info.title,
  description: info.description,
  url: `https://github.com/${repo}/releases/download/plugin-${name}-v${version}/${name}.elf`,
  sha256,
  signature,
  size: elf.length,
};
writeFileSync(out, JSON.stringify(manifest, null, 2) + "\n");
console.log(`Signed ${name} ${version} (${elf.length} bytes)`);
