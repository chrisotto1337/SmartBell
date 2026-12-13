import { generateKeyPairSync, randomBytes } from "node:crypto";
import path from "node:path";
import { cloudflareTest, readD1Migrations } from "@cloudflare/vitest-plugin";
import { defineConfig } from "vitest/config";

export default defineConfig(async () => {
  const migrations = await readD1Migrations(path.join(import.meta.dirname, "migrations"));
  // A throwaway plugin signing key for the tests only, made fresh on every run.
  const { publicKey, privateKey } = generateKeyPairSync("ec", { namedCurve: "prime256v1" });
  const jwk = publicKey.export({ format: "jwk" });
  const raw = Buffer.concat([Buffer.from([4]), Buffer.from(jwk.x!, "base64url"), Buffer.from(jwk.y!, "base64url")]);
  return {
    plugins: [
      cloudflareTest({
        wrangler: { configPath: "./wrangler.json" },
        // Workers AI would need a Cloudflare account; tests replace it (setAiBackends).
        remoteBindings: false,
        miniflare: {
          bindings: {
            TEST_MIGRATIONS: migrations,
            SETUP_TOKEN: "test-setup-token",
            PLUGIN_PUBLIC_KEY: raw.toString("hex"),
            TEST_PLUGIN_KEY: JSON.stringify(privateKey.export({ format: "jwk" })),
            SPOTIFY_CLIENT_ID: "test-client",
            SPOTIFY_CLIENT_SECRET: "test-secret",
            TOKEN_KEY: randomBytes(32).toString("base64"),
            ANTHROPIC_API_KEY: "test-anthropic-key",
          },
        },
      }),
    ],
    test: { setupFiles: ["./test/apply-migrations.ts"] },
  };
});
