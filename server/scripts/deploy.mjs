// Deploys SmartBell to Cloudflare. Runs in GitHub Actions, not on a laptop.
//
// Needs CLOUDFLARE_API_TOKEN and CLOUDFLARE_ACCOUNT_ID. Optional SETUP_TOKEN.
// Creates the D1 database on the first run (stored in the EU), applies
// migrations, deploys the Worker and sets the setup secret.

import { execFileSync } from "node:child_process";
import { readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const DB_NAME = "smartbell";
const deployConfig = join(root, "wrangler.deploy.json");

function wrangler(args, input) {
  return execFileSync("npx", ["wrangler", ...args], {
    cwd: root,
    input,
    stdio: [input === undefined ? "inherit" : "pipe", "pipe", "inherit"],
    encoding: "utf8",
  });
}

function findDatabase() {
  const list = JSON.parse(wrangler(["d1", "list", "--json"]));
  return list.find((db) => db.name === DB_NAME);
}

for (const name of ["CLOUDFLARE_API_TOKEN", "CLOUDFLARE_ACCOUNT_ID"]) {
  if (!process.env[name]) {
    console.error(`Missing ${name}. Add it as a GitHub secret, see docs/SETUP.md.`);
    process.exit(1);
  }
}

let db = findDatabase();
if (!db) {
  console.log(`Creating D1 database "${DB_NAME}" in the EU jurisdiction …`);
  wrangler(["d1", "create", DB_NAME, "--jurisdiction", "eu"]);
  db = findDatabase();
  if (!db) throw new Error("Database was created but cannot be found.");
}
console.log(`Using D1 database ${db.uuid}`);

const config = JSON.parse(readFileSync(join(root, "wrangler.json"), "utf8"));
config.d1_databases[0].database_id = db.uuid;
// The plugin signing key's public half, so the server only accepts plugins the maintainer signed.
config.vars = { ...config.vars, PLUGIN_PUBLIC_KEY: readFileSync(join(root, "..", "plugins", "public-key.txt"), "utf8").trim() };
writeFileSync(deployConfig, JSON.stringify(config, null, 2));

try {
  console.log("Applying migrations …");
  console.log(wrangler(["d1", "migrations", "apply", DB_NAME, "--remote", "--config", deployConfig]));

  console.log("Deploying Worker …");
  console.log(wrangler(["deploy", "--config", deployConfig]));

  if (process.env.SETUP_TOKEN) {
    console.log("Setting SETUP_TOKEN secret …");
    wrangler(["secret", "put", "SETUP_TOKEN", "--config", deployConfig], process.env.SETUP_TOKEN);
  }
  // Optional services: each secret is set only when the GitHub secret exists.
  for (const [name, value] of [
    ["SPOTIFY_CLIENT_ID", process.env.SPOTIFY_CLIENT_ID],
    ["SPOTIFY_CLIENT_SECRET", process.env.SPOTIFY_CLIENT_SECRET],
    ["TOKEN_KEY", process.env.TOKEN_KEY],
    ["ANTHROPIC_API_KEY", process.env.ANTHROPIC_API_KEY],
  ]) {
    if (!value) continue;
    console.log(`Setting ${name} secret …`);
    wrangler(["secret", "put", name, "--config", deployConfig], value);
  }
} finally {
  rmSync(deployConfig, { force: true });
}
