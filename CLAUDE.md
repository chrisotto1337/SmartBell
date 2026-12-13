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
- **Finish with a pull request** that the family admin approves. Write the PR description so a parent understands it in one minute.

## Project status

Milestone 1 (Foundation) is built. Milestone 2 (simulator and alarm core) is next.

## Stack

- `server/`: Cloudflare Worker with Hono, D1 (SQLite), passkeys via SimpleWebAuthn. Serves the API under `/api/*` and the app as static assets.
- `app/`: PWA with Preact, Vite and `@preact/signals`. Hash routes (`#/`, `#/invite/<token>`, `#/family`, `#/platform`, `#/setup`). All texts in `app/src/i18n.ts`, German and English.
- Database changes are new files in `server/migrations/`, never edits to old ones.

## Commands

Use npm 11 (`npm install -g npm@11`). npm 10 fails on this dependency tree.

| What | Command |
|---|---|
| Install | `npm ci` |
| Everything CI runs | `npm run check` |
| Tests (server, real WebAuthn crypto with a software passkey) | `npm test` |
| Local server + app on http://localhost:8787 | `npm run dev` (needs `server/.dev.vars` with `SETUP_TOKEN=...`) |
| App with hot reload (proxies `/api` to 8787) | `npm run dev -w app` |

Passkeys work on `localhost` in Chrome and Safari. Deploys run only in GitHub Actions on `main` (`server/scripts/deploy.mjs`), see `docs/SETUP.md`.

## Security rules for the server

- Every family query is scoped to the caller's `family_id`.
- Admins manage kids. Only the maintainer manages other admins. Nobody else touches the maintainer account.
- An invitation logs someone in, so creating one follows the same rules.
- New endpoints get a test in `server/test/` that proves another family cannot reach them.
