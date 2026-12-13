# Setting up SmartBell

> German version: [SETUP.de.md](SETUP.de.md)

SmartBell deploys itself from GitHub to Cloudflare. You only do this once.

**On Windows, one script does steps 1 to 3:** `scripts/smartbell-server.ps1` logs in to GitHub, opens Cloudflare's token page already filled in (you only create and copy the token), stores the secrets, merges the open pull requests after asking, waits for the deploy and can flash the clock with the server address afterwards (with `firmware/tools/smartbell-windows.ps1` in the same folder):

```powershell
powershell -ExecutionPolicy Bypass -File .\smartbell-server.ps1
```

The setup code for step 4 lands on your desktop as `SmartBell-Einrichtungscode.txt`.

## 1. Cloudflare API token

In the Cloudflare dashboard: **My Profile → API Tokens → Create Token**.

Start from the template **Edit Cloudflare Workers** and add one permission:

| Scope | Permission | Access |
|---|---|---|
| Account | D1 | Edit |

Restrict it to your account and create the token. Copy it right away, Cloudflare shows it only once.

Your **Account ID** is on the right side of the Workers & Pages overview.

## 2. GitHub secrets

In this repository: **Settings → Secrets and variables → Actions → New repository secret**.

| Name | Value |
|---|---|
| `CLOUDFLARE_API_TOKEN` | the token from step 1 |
| `CLOUDFLARE_ACCOUNT_ID` | your account ID |
| `SMARTBELL_SETUP_TOKEN` | a long random password you make up, for example from your password manager |

The setup token is only used once, to create the first family. After that, setup is switched off automatically.

## 3. Deploy

Merge a pull request into `main` (or re-run the workflow). The **Deploy to Cloudflare** job:

1. creates the database on the first run, stored in the EU,
2. applies database changes,
3. deploys the server and the app,
4. stores the setup token as a Cloudflare secret.

The job log shows the address, usually `https://smartbell.<your-subdomain>.workers.dev`.

## 4. First family

1. Open the address on your iPhone. SmartBell shows **Set up SmartBell**.
2. Enter the setup token, a family name and your nickname.
3. Tap **Set up access** and confirm with Face ID.
4. In Safari: **Share → Add to Home Screen**. From now on SmartBell opens like an app.
5. **Manage family → Invite someone**: one invitation per kid. Open the link or scan the QR code on their iPhone or iPad.

## 5. Plugins (optional)

Plugins are signed with your own key, so only plugins you built run on the clocks.

1. On your computer, in this repository: `node plugins/tools/keygen.mjs`.
2. Commit `plugins/public-key.txt` (the public half, not secret). Clocks need a firmware built after this commit.
3. Store the printed private key as the GitHub secret `SMARTBELL_PLUGIN_KEY`. Do not save it anywhere else in the repository.
4. Release a plugin with a tag, for example `plugin-nightlight-v1.0.0`. Then in the app: **Platform → Add-ons → Get new versions from GitHub**.

Details: `plugins/README.md`.

## 6. Spotify (optional)

See `docs/SPOTIFY.md`: a Spotify app with Premium, then the GitHub secrets `SPOTIFY_CLIENT_ID`, `SPOTIFY_CLIENT_SECRET` and `SMARTBELL_TOKEN_KEY`.

## 7. Wi-Fi from the app (optional)

Wi-Fi can always be set up on the clock itself. To add Wi-Fi profiles in the app as well, the server needs the GitHub secret `SMARTBELL_TOKEN_KEY` (32 random bytes as base64, `openssl rand -base64 32`), the same key Spotify uses. It encrypts the passwords on the server.

## 8. Talking to Claude (optional)

See `docs/AI.md`: the GitHub secret `ANTHROPIC_API_KEY`, and Workers AI permission on the Cloudflare API token. It stays off for every member until a family admin switches it on.

## Good to know

- **Passkeys belong to the address.** If you later move SmartBell to your own domain, everyone needs a new invitation once. If you want your own domain, it is easiest to set it up before inviting the kids.
- **A lost iPhone or iPad:** in **Manage family**, choose **Sign out everywhere**, then **New invitation**.
- **Local development:** see `CLAUDE.md`.
