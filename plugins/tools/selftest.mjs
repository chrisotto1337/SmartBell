// Checks that keygen, sign and the verification the server does fit together.
// Runs in CI without any real key: node plugins/tools/selftest.mjs
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { signedMessage } from "./message.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const dir = mkdtempSync(join(tmpdir(), "smartbell-plugin-"));
const { publicKey, privateKey } = await crypto.subtle.generateKey({ name: "ECDSA", namedCurve: "P-256" }, true, [
  "sign",
  "verify",
]);
writeFileSync(join(dir, "test.elf"), "not really an elf");
execFileSync(
  process.execPath,
  [join(here, "sign.mjs"), "nightlight", "1.2.3", join(dir, "test.elf"), "owner/SmartBell", join(dir, "m.json")],
  { env: { ...process.env, SMARTBELL_PLUGIN_KEY: JSON.stringify(await crypto.subtle.exportKey("jwk", privateKey)) } },
);
const m = JSON.parse(readFileSync(join(dir, "m.json"), "utf8"));
const raw = await crypto.subtle.exportKey("raw", publicKey);
const key = await crypto.subtle.importKey("raw", raw, { name: "ECDSA", namedCurve: "P-256" }, false, ["verify"]);
const ok = await crypto.subtle.verify(
  { name: "ECDSA", hash: "SHA-256" },
  key,
  Buffer.from(m.signature, "hex"),
  new TextEncoder().encode(signedMessage(m)),
);
const tampered = await crypto.subtle.verify(
  { name: "ECDSA", hash: "SHA-256" },
  key,
  Buffer.from(m.signature, "hex"),
  new TextEncoder().encode(signedMessage({ ...m, version: "9.9.9" })),
);
if (!ok || tampered || m.signature.length !== 128 || m.url !== "https://github.com/owner/SmartBell/releases/download/plugin-nightlight-v1.2.3/nightlight.elf") {
  console.error("plugin signing self-test failed", { ok, tampered, m });
  process.exit(1);
}
console.log("plugin signing self-test ok");
