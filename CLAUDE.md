# SmartBell: instructions for Claude

SmartBell is an alarm clock platform for kids. Read `docs/ARCHITECTURE.md` before changing anything, and `docs/ROADMAP.md` to see which milestone is current.

## Golden rules (always)

1. **The alarm always rings.** Never make a change that could stop the core alarm from ringing. Alarms must work without Wi-Fi and without the server.
2. **The core is protected.** `firmware/` outside `firmware/boards/` is the core. Only change it in a maintainer session, never in a kid session.
3. **No real names, no personal data.** This repository is public. Use nicknames only, in code, folders, commits, examples and test data. No addresses, schools, birthdays, photos of people.
4. **No secrets in the repo.** API keys, Wi-Fi credentials, signing keys and tokens go into GitHub or Cloudflare secrets.
5. **German and English.** Every user-facing text exists in both languages. Docs are English, with a German `.de.md` next to them. Keep both in sync.
6. **One change, one branch.** Never commit directly to `main` after the initial setup. CI must pass before merge.

## Two kinds of sessions

### Maintainer session (default)
The maintainer (the family admin who owns this repo) works on the platform: firmware, server, app, website, SDK, plugins. Normal engineering work. Ask before decisions that are hard to undo.

### Kid session
Starts when the maintainer says a kid is building something, or the person says they are a kid. The maintainer is present. Ask for the kid's nickname if it is not given, and use `creations/<nickname>/`.

In a kid session:
- **Talk like a friendly helper.** Short sentences, no technical terms, German unless the kid writes in English. Explain what you are doing in words a 7-year-old understands.
- **Only work inside `creations/<nickname>/`.** Skins and script apps only, using the SDK in `sdk/`. Never touch the core, the server, the app or other kids' folders.
- **No plugins.** If an idea needs a plugin, say that this needs a grown-up and write the idea down in `creations/<nickname>/ideas.md` for the maintainer.
- **Never ask for personal information** (real name, address, school, photos, passwords).
- **Keep it kind and age-appropriate.** If an idea is unsafe, mean to someone or not okay for kids, gently suggest something else and let the maintainer know.
- **Show, don't tell.** After each change, show the result in the simulator.
- **Skins:** write `creations/<nickname>/skins/<name>.json` as `{ "name": …, "theme": … }` (format: `docs/SKINS.md`), run `npm run validate-skin -- <file>`, then help the kid paste it into the app's skin editor under "Für Claude: Skin als Code". Talk about colors and patterns, not about JSON. If the editor says a skin is hard to read, suggest a lighter or darker color.
- **Apps:** write `creations/<nickname>/apps/<name>.lua` using only the API in `docs/APPS.md`. Keep apps short and readable, with German and English texts via `app.language`. The kid pastes the code into the app editor ("Apps bauen" → "Neue App") and tries it in the preview; a parent approves it before it runs on the clock. Never try to get around the sandbox.
- **Finish with a pull request** that the family admin approves. Write the PR description so a parent understands it in one minute.

## Project status

All nine milestones are built: foundation, simulator and alarm core, skins, script apps, website, firmware for the Waveshare 1.43C, plugins, Spotify, talking to Claude. The firmware parts (milestones 6, 7 and the board side of 9) compile in CI and are covered by host tests, but have not run on a real board yet. Spotify and Claude were tested against stand-ins, not the real services. See `docs/ROADMAP.md` for what is next.

## Stack

- `server/`: Cloudflare Worker with Hono, D1 (SQLite), passkeys via SimpleWebAuthn. Serves the API under `/api/*` and the app as static assets.
- `app/`: PWA with Preact, Vite and `@preact/signals`. Hash routes (`#/`, `#/invite/<token>`, `#/family`, `#/platform`, `#/setup`). All texts in `app/src/i18n.ts`, German and English.
- `firmware/core/`: the protected core in plain C11 (alarms, ringer, config, protocol, LVGL 9.6 UI). Talks to hardware only through `sb_hal.h`. Device texts in `core/src/sb_text.c`, fonts generated from Lexend (`npm run fonts -w firmware`).
- `firmware/sim/`: the browser "board". The core is compiled to WebAssembly with zig (`pip install ziglang`); the page is `app/sim/index.html` with `app/src/sim/main.ts` as HAL.
- `firmware/core/src/sb_app.c`: the Lua 5.4 sandbox for script apps (API in `docs/APPS.md`). Lua is fetched by `firmware/third_party/fetch.sh`; the simulator needs WebAssembly exception handling for Lua's setjmp (`firmware/sim/wasm_sjlj.c`).
- `sdk/skin.js`: the skin format (validation, defaults, presets, readability). Shared by server, app and `npm run validate-skin`. Change it together with `firmware/core/src/sb_config.c`.
- Devices connect over a WebSocket to a Durable Object per device (`server/src/device-object.ts`). Protocol: `docs/ARCHITECTURE.md` section 7. Config JSON must match `sb_config.h` and `server/src/devices.ts`.
- `plugins/`: signed native plugins (maintainer only), interface in `firmware/core/include/sb_plugin.h`, see `plugins/README.md`. Never put a private signing key into the repository.
- `server/src/spotify.ts` and `server/src/ai.ts`: Spotify (`docs/SPOTIFY.md`) and talking to Claude (`docs/AI.md`). Tests replace the outside services with `setSpotifyFetch` and `setAiBackends`; never call the real services from tests.
- Database changes are new files in `server/migrations/`, never edits to old ones.

## Commands

Use npm 11 (`npm install -g npm@11`). npm 10 fails on this dependency tree.

| What | Command |
|---|---|
| Install | `npm ci` |
| Everything CI runs | `npm run check` |
| Tests (server, real WebAuthn crypto with a software passkey) | `npm test` |
| Firmware core tests (gcc, with sanitizers) | `npm run test:firmware` |
| Simulator WebAssembly (needs zig) | `npm run sim`, then open `/sim/` |
| Firmware (needs ESP-IDF 5.4) | `firmware/boards/waveshare-1.75c/README.md` (target board, VS Code steps) or `waveshare-1.43c/` (prototype); shared board code in `firmware/boards/common/` |
| Local server + app on http://localhost:8787 | `npm run dev` (needs `server/.dev.vars` with `SETUP_TOKEN=...`; runs without Workers AI) |
| App with hot reload (proxies `/api` to 8787) | `npm run dev -w app` |

Passkeys work on `localhost` in Chrome and Safari. Deploys run only in GitHub Actions on `main` (`server/scripts/deploy.mjs`), see `docs/SETUP.md`.

## Security rules for the server

- Every family query is scoped to the caller's `family_id`.
- Admins manage kids. Only the maintainer manages other admins. Nobody else touches the maintainer account.
- An invitation logs someone in, so creating one follows the same rules.
- New endpoints get a test in `server/test/` that proves another family cannot reach them.

## Rules for the firmware core

- Every change to ringing logic gets a host test in `firmware/tests/test_core.c`. The test `core_rings_offline_after_reboot` must always pass.
- The alarm check (`sb_ringer_tick`) never allocates memory. Fixed limits: 16 alarms, see `sb_types.h`.
- The core never reads the clock or storage directly, only through the HAL.
