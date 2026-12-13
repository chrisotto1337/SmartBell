import { applyD1Migrations, env } from "cloudflare:test";
import { beforeEach } from "vitest";

await applyD1Migrations(env.DB, env.TEST_MIGRATIONS);

beforeEach(async () => {
  await env.DB.batch(
    ["ai_messages", "ai_profiles", "alarm_music", "spotify_states", "spotify_accounts", "device_plugins", "plugins", "device_apps", "apps", "skins", "alarms", "pairing_attempts", "pairing_codes", "devices", "auth_challenges", "sessions", "invitations", "passkeys", "members", "families"].map((t) =>
      env.DB.prepare(`DELETE FROM ${t}`),
    ),
  );
});
