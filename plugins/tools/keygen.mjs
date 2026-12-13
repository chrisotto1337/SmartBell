// Creates the plugin signing key. Run once, on your own computer:
//
//   node plugins/tools/keygen.mjs
//
// The public key goes into plugins/public-key.txt (commit it, it is not secret).
// The private key is printed once: store it as the GitHub secret
// SMARTBELL_PLUGIN_KEY and nowhere else. Never commit it.
import { existsSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { hex } from "./message.mjs";

const file = join(dirname(fileURLToPath(import.meta.url)), "..", "public-key.txt");
if (existsSync(file) && readFileSync(file, "utf8").trim() && !process.argv.includes("--replace")) {
  console.error("plugins/public-key.txt already has a key. A new key makes every signed plugin invalid.");
  console.error("If that is what you want, run again with --replace.");
  process.exit(1);
}
const { publicKey, privateKey } = await crypto.subtle.generateKey({ name: "ECDSA", namedCurve: "P-256" }, true, [
  "sign",
  "verify",
]);
writeFileSync(file, hex(await crypto.subtle.exportKey("raw", publicKey)) + "\n");
console.log("Public key written to plugins/public-key.txt. Commit it.\n");
console.log("Private key, store it as the GitHub secret SMARTBELL_PLUGIN_KEY (then forget it here):\n");
console.log(JSON.stringify(await crypto.subtle.exportKey("jwk", privateKey)));
