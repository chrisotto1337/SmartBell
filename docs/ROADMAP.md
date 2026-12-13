# SmartBell Roadmap

> German version: [ROADMAP.de.md](ROADMAP.de.md)

Milestones 1 to 5 need no hardware. Each milestone has a clear "done when".

## Without hardware

### M1 Foundation (built)
Repository structure, CI, server on Cloudflare with database, families, members and invitations, login with passkeys, admin view, app shell in German and English. Deployed from GitHub.

**Done when:** the family admin creates the family, invites three members, each logs in with Face ID on their own iPhone or iPad and sees only their own profile.

### M2 Simulator and alarm core (built)
The device UI (round, 466 × 466) running in the browser. The simulator pairs like a real device, with a code. Alarms per weekday, set in the app.

**Done when:** a member sets an alarm in the app and their simulator rings at that time.

### M3 Skins (built)
Skin format for round and rectangular displays, private and public skins, sharing, preview in the app.

**Done when:** a member creates a skin, uses it on their simulator and, after maintainer approval, another member can install it.

### M4 Script apps (built)
Script runtime in a sandbox, core API, permissions, rules for Claude in kid sessions, approval by the family admin. Decide the script language.

**Done when:** a kid builds a small app together with Claude, without writing code themselves, and it runs on their simulator after approval.

### M5 Website and gallery (built)
Project website describing SmartBell, with a gallery of public skins and apps (nicknames only).

**Done when:** the website is live and shows the public skins and apps from the server.

## With hardware

### M6 Firmware on the prototype board (built, not yet tested on hardware)
Core firmware on the Waveshare 1.43C: board layer, pairing, alarm without Wi-Fi, night mode, battery, updates over Wi-Fi with automatic rollback.

**Done when:** the board rings reliably for a week, also after a Wi-Fi outage, and receives an update from GitHub.

**Built:** board layer in `firmware/boards/waveshare-1.43c/` (compiles in CI), night mode and battery in core, server and app, firmware releases from GitHub tags with update offers from the server. **Still open:** the first board. Pins and the battery divider need checking, see the board README.

### M7 Plugins (built, not yet tested on hardware)
Plugin host with `elf_loader`, signing in CI, admin approval, safe mode.

**Done when:** a signed plugin is installed after approval, and a deliberately broken plugin does not stop the alarm.

**Built:** plugin interface and safe mode in the core (host tests), ELF loader with signature check on the board (compiles in CI), signing in CI, catalog, approval per clock and status in server and app, two example plugins (night light, crash test). **Still open:** running it on the first board.

### M8 Spotify (built)
Linking Spotify accounts per member, wake up to a playlist. Evaluate playback on the device.

**Built:** Spotify login per member with encrypted tokens, a playlist and speaker per alarm, playback starts when the clock rings and pauses on snooze, errors shown in the app. Playback on the clock itself: not possible without Spotify's partner SDK, see `docs/SPOTIFY.md`. **Still open:** a real Spotify app (needs Premium), tested here against a stand-in for Spotify.

### M9 Talking to AI (built)
Voice pipeline with Claude, AI profile per member, safeguards for minors.

**Built:** push-to-talk on the clock (core, simulator, board), server pipeline (Whisper, Llama Guard before and after, Claude, optional voice), AI profile per member set by a family admin (on/off, age group, questions per day, quiet time, note), AI notice, conversations visible to parents for 30 days. See `docs/AI.md`. **Still open:** a run with real models (needs the Anthropic key and Workers AI) and the microphone on the first board.

## Later
- Other families and friends join, birthday SmartBells
- Target board Waveshare 1.75C (RTC, IMU, built-in speaker)
- Cheaper hardware with skins and script apps only
- Wake from the "Sleep" power mode by lifting the clock (IMU on the 1.75C)
