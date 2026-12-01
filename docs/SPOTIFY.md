# Spotify

> German version: [SPOTIFY.de.md](SPOTIFY.de.md)

Each member links their own Spotify account. An alarm can have a playlist: when the clock starts ringing, the server tells Spotify to play it on a Spotify Connect device (a speaker, an iPad, a phone). Snooze pauses it, the next ring resumes it. The clock always rings with its own sound as well, so a speaker that is off or a Spotify outage never means oversleeping.

## Why not on the clock itself

Playing Spotify directly on the ESP32 would need Spotify's embedded SDK, which is only available to commercial hardware partners. Unofficial players break Spotify's terms. So SmartBell uses Spotify Connect: the clock decides when, a Spotify device plays. This can be revisited if Spotify opens embedded playback.

## Limits of Spotify's development mode (as of 2026)

- The owner of the Spotify app needs **Premium**, otherwise the app stops working. Starting playback also needs Premium on the linked account.
- At most **five** Spotify accounts per app, each added by hand in the Spotify dashboard. That fits one family. Other families need their own Spotify app.
- Only for personal, non-commercial use.

## Setting it up (maintainer)

1. Open the [Spotify developer dashboard](https://developer.spotify.com/dashboard) with your Premium account and create an app. API: **Web API**.
2. Redirect URI: `https://<your SmartBell address>/api/spotify/callback`. For local tests Spotify accepts `http://127.0.0.1:8787/api/spotify/callback` (not `localhost`).
3. Under **User Management** add the Spotify accounts of the family (name and email), at most five.
4. Add GitHub secrets: `SPOTIFY_CLIENT_ID`, `SPOTIFY_CLIENT_SECRET`, and `SMARTBELL_TOKEN_KEY` with 32 random bytes as base64 (`openssl rand -base64 32`). The token key encrypts all stored logins; if it changes, everyone links Spotify again.
5. Deploy. In the app: **Spotify → Connect Spotify**, then pick a playlist per alarm.

## Privacy

- Tokens are encrypted with AES-GCM before they are stored. SmartBell asks only for playback control and the member's playlists.
- Parents see whether a kid linked Spotify and can unlink it. Nobody else sees it.
