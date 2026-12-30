# SmartBell Architecture

> German version: [ARCHITECTURE.de.md](ARCHITECTURE.de.md)

## 1. What SmartBell is

SmartBell is an alarm clock platform for kids. Every kid owns a clock with a round touch display, controls it from their own iPhone or iPad, and builds their own ideas for it together with Claude, without having to program.

It starts as a family project. It is designed from day one so that friends and other families can join later, for example when a SmartBell is given as a birthday present.

## 2. Principles

1. **The alarm always rings.** Nothing a user, skin, script app or plugin does can stop the core alarm. Alarms are stored on the device and work without Wi-Fi or server.
2. **One protected core, three ways to extend it.** Skins, script apps and plugins sit on top of the core and never modify it (section 6).
3. **Software first, hardware second.** Everything except the device firmware can be built and tested in a browser simulator before any board exists.
4. **Multi-family from day one.** Users always belong to a family. A family has its own admin.
5. **Capability-driven.** Every device reports what it can do. The server only offers skins, apps and plugins that fit the device.
6. **Kids' privacy by default.** Public content shows a nickname only. No real names, no personal data in public places, including this repository.
7. **Bilingual.** Everything user-facing exists in German and English. Docs are English with a German `.de.md` next to them.

## 3. System overview

```mermaid
flowchart LR
  subgraph Device["SmartBell device (ESP32-S3)"]
    Core["Core: time, alarm, sound, OTA, server link"]
    Script["Script runtime (sandbox)"]
    PluginHost["Plugin host (ELF loader)"]
    Board["Board layer: display, touch, audio, power"]
  end

  subgraph Cloud["Server (Cloudflare)"]
    API["API (Workers)"]
    Live["Device connections (Durable Objects)"]
    DB[("D1 database")]
    Files[("R2: skins, apps, plugins, firmware")]
  end

  App["SmartBell app (PWA on iPhone/iPad)"]
  Web["Project website + public gallery"]
  Sim["Browser simulator"]
  Ext["External services: Spotify, Anthropic API"]

  Core <-->|WebSocket| Live
  Sim <-->|WebSocket| Live
  App <--> API
  Web --> API
  API --> DB
  API --> Files
  Live --> DB
  API <--> Ext
```

| Part | Technology | Notes |
|---|---|---|
| Firmware | ESP-IDF, LVGL 9.6, cJSON | ESP-IDF is needed for the runtime plugin loader. |
| Simulator | The firmware core and LVGL UI compiled to WebAssembly with zig | One codebase for device and browser. Built with `make -C firmware sim`. |
| Server | Cloudflare Workers, Durable Objects, D1, R2 | Same platform as DoorSign. Deployed from GitHub, never from a laptop. |
| App | PWA (installable web app) | Same approach as DoorSign. Works on iPhone and iPad. |
| Website | Static page served by the same Worker at `/welcome/` | Describes the project, shows the public gallery (`/api/public/gallery`, nicknames only) with the real clock as preview. |

## 4. Domain model

```mermaid
erDiagram
  FAMILY ||--o{ MEMBER : has
  MEMBER ||--o{ PASSKEY : "logs in with"
  MEMBER ||--o{ DEVICE : owns
  DEVICE ||--o{ ALARM : stores
  DEVICE ||--o{ INSTALLATION : has
  MEMBER ||--o{ ASSET : creates
  ASSET ||--o{ ASSET_VERSION : versions
  INSTALLATION }o--|| ASSET_VERSION : installs
  MEMBER ||--o{ LINKED_ACCOUNT : links
  MEMBER ||--o| AI_PROFILE : "set by family admin"
```

- **Family**: the tenant. Everything private belongs to a family.
- **Member**: a person in a family, role `admin` (a parent) or `member` (a kid). Has a public nickname.
- **Maintainer**: platform role above families. Approves public content and signs plugins.
- **Device**: one SmartBell, owned by exactly one member. Stores its capability profile (section 7).
- **Alarm**: weekday schedule, sound, snooze rules. Mirrored to the device, which is the source of truth for ringing.
- **Asset**: a skin, script app or plugin, with versions. Visibility is `private`, `family` or `public`. `public` requires maintainer approval.
- **Installation**: which asset version runs on which device.
- **Linked account**: a member's connection to an external service, for example Spotify. Tokens are stored encrypted on the server, never on the device.
- **AI profile**: per member, set by the family admin: allowed or not, time limits, allowed topics.

A member only sees their own devices, alarms, installations and private assets. A family admin sees everything inside their family. Nobody sees inside another family.

## 5. Identity and access

- **Login with passkeys (Face ID / Touch ID).** No passwords.
- **Invitations.** A family admin invites a member with a link or QR code that expires. The member opens it on their own iPhone or iPad and creates a passkey. A lost device means a new invitation.
- **Device pairing.** A new SmartBell shows a short code on its display. The owner enters it in the app. The server then issues a device token, which the device stores.
- **Sessions** use HTTP-only cookies. Every API call is checked against family and member.

## 6. Extending SmartBell

| | Skin | Script app | Plugin |
|---|---|---|---|
| What it is | A description of how the clock looks | A small program for the clock | A new feature in native code |
| Format | JSON manifest + images/fonts | Script + manifest | Signed ELF shared object |
| Runs | Rendered by the core | In a sandbox on the device and in the simulator | Loaded at runtime from PSRAM |
| Who can create | Everyone | Everyone, with Claude | Built from this repo by CI |
| Install needs | Owner | Owner | Family admin approval |
| Public needs | Maintainer approval | Maintainer approval | Maintainer signature |
| Can it break the alarm? | No | No | Guarded, see below |

### Skins
Declarative only, no code and (in version 1) no pictures: colors, a pattern drawn by the core, the time style and what to show. A skin can define variants for round and rectangular displays; the server sends each device the resolved version. Other families always get the copy the maintainer approved. Details: [SKINS.md](SKINS.md).

### Script apps
Lua 5.4 in a sandbox inside the core (`firmware/core/src/sb_app.c`): drawing, the clock, the next alarm and a small store, nothing else. 256 KB memory and a step limit per call. A parent approves an app before it runs on a clock; clocks run the approved copy. Network access is not part of version 1. Details: [APPS.md](APPS.md).

### Plugins
Plugins add features that scripts cannot, for example audio streaming or voice. They are loaded at runtime with Espressif's `elf_loader` component, which supports running ELF code from PSRAM on the ESP32-S3. The core firmware stays unchanged.

Plugins are not sandboxed, so they are guarded:
- **Signed.** CI builds each plugin from `plugins/` and signs it with the maintainer key (ECDSA P-256 over name, version, chip and SHA-256). The device only loads plugins with a valid signature, checked before storing and before loading.
- **Approved.** A family admin has to approve each plugin per clock. Kids cannot, not even on their own clock.
- **Out of the way.** Plugins never load shortly before an alarm and pause while it rings or snoozes.
- **Safe mode.** If the device restarts twice before its plugins ran stable for 10 minutes, the next boot starts without plugins and reports it. The alarm keeps working.
- **Versioned API.** `firmware/core/include/sb_plugin.h`. A plugin declares the version it was built for.

Details and how to release: `plugins/README.md`.

### Core firmware updates
Rare and maintainer-only. Over the air with two partitions: if a new image fails its self-test, the device rolls back automatically. Clocks load the image through the server (`/api/device/firmware/…`), because GitHub's redirect address is too long for their HTTP client.

## 7. Devices: capabilities and connection

Each device reports a capability profile when it pairs:

```json
{
  "board": "waveshare-esp32-s3-touch-amoled-1.43c",
  "arch": "xtensa",
  "display": { "shape": "round", "width": 466, "height": 466 },
  "touch": true,
  "audioOut": true,
  "mic": true,
  "imu": false,
  "rtc": false,
  "battery": true,
  "timeZone": true,
  "appLimit": true,
  "psramMB": 8
}
```

The server uses it to offer only compatible assets. Cheaper boards without PSRAM will probably support skins and script apps, but not plugins.

### Time zone

Each clock has its own time zone, chosen in the app (`devices.time_zone`, a name such as `Atlantic/Canary`). When the phone is in another zone, the app asks whether the clock should follow; it never changes it by itself, because the clock may be at home. The config carries the zone as a POSIX rule (`"timeZone":"WET0WEST,M3.5.0/1,M10.5.0"`), which the clock stores, so changeovers and alarms work without network. Without one, the clock uses `SMARTBELL_TZ` from its build (Germany). Alarms and night mode are always in the clock's local time. Clocks that understand this report `"timeZone": true` in their capabilities.

Names and rules are in `sdk/timezones-data.js`, generated by `sdk/tools/timezones.py`. Run it again when a country changes its rules. Zones with an exception that no rule can express are left out (Havana, as of 2026f).

### App time

A family admin can limit how long all apps on a member's clocks may be used per day (`members.app_minutes`, 1 to 240 minutes, on the family page). It belongs to the member, so pairing a clock again does not lift it. The config carries it as `"appMinutes":10`; without it there is no limit. The clock counts by itself, also offline: every open script app or plugin screen, stored at least once a minute so a restart gives nothing back. When the budget is used up, the app closes and the app list stays locked until the clock's local midnight. Alarms are not affected. Each clock counts on its own. Clocks that understand this report `"appLimit": true`.

### Connection and pairing

A device keeps one WebSocket open to `/api/device/ws?id=<device id>`. The server gives each device its own Durable Object, which answers keep-alive pings without waking up and pushes changes right away.

| Direction | Message | Meaning |
|---|---|---|
| device → server | `{"type":"hello","deviceId","secret","fw","caps","configVersion"}` | First message after connecting. The device creates its id and a 256-bit secret on first boot; the server only stores a hash of the secret. |
| server → device | `{"type":"pairing","code":"482913"}` | Unknown device: shows this code. Codes last 10 minutes and are renewed while the device waits. |
| server → device | `{"type":"config","config":{…}}` | Paired: owner, language, alarms, skin, night mode, time zone, app list, app time and, if there is one, a newer firmware. Sent after hello and after every change. The device stores it, so alarms work without Wi-Fi. |
| server → device | `{"type":"app","id","version","code"}` | Code of one approved app, after each config. |
| device → server | `{"type":"status","battery","charging"}` | Battery in percent, after hello and when it changes by 5 or more. |
| device → server | `{"type":"plugins","safeMode","plugins":[{"name","version","state","error"}]}` | Safe mode and the state of each plugin, when it changes. |
| server → device | `{"type":"wifi_add","ssid","password"}` / `{"type":"wifi_remove","ssid"}` | Wi-Fi profiles from the app, sent before the config. The password travels only over this TLS connection; the server keeps it encrypted with `TOKEN_KEY`. |
| device → server | `{"type":"wifi","profiles":[names],"active"}` | The clock's Wi-Fi profiles (names only, never passwords), after each config and after every change. |
| device → server | `{"type":"ring","alarmId","event"}` | `started`, `resumed`, `snoozed`, `dismissed`, `timeout`. A one-time alarm is switched off after it rang. |
| server → device | `{"type":"unpaired"}` | The device forgets its alarms and says `hello` again for a new code. Sent when it is unpaired, and once per connection to a device the server does not know, because it may have been offline when it was unpaired. |
| server → device | `{"type":"error","code":"auth"}` | Wrong secret, the connection is closed. |

Pairing: the owner types the code into the app. Ten wrong codes within 15 minutes block further tries. A parent can pair a clock for their kid.

Wi-Fi: a clock keeps up to 10 profiles and uses the one chosen last, on the clock; it never switches by itself. The board stores them AES-256-GCM encrypted. The key comes from the chip's HMAC unit and a random secret the clock writes once into a free eFuse key block on its first start, so a copy of the flash alone reveals no password. Profiles can be added on the clock (list of networks nearby, a keyboard with five big keys per row), with a phone (the clock opens a hotspot protected by a code on the display and a QR code; the phone gets a setup page) or in the app.

The format of `config` is defined in `firmware/core/include/sb_config.h` and `server/src/devices.ts`. Both must change together.

## 8. Kids building with Claude

- Claude accounts require users to be 18 or older. Kids work with Claude through a parent's account, with the parent present.
- `CLAUDE.md` contains the rules for these sessions: simple language, only touch the kid's own folder under `creations/`, never touch the core, never ask for personal data.
- Every change goes into its own branch. CI builds and checks it. The family admin approves it before it reaches a device.
- Folders in `creations/` use the kid's nickname, never a real name.

## 9. External services and AI

- **Spotify.** Each member links their own Spotify account (OAuth, tokens encrypted with AES-GCM). An alarm can start a playlist on a Spotify Connect device; the clock still rings with its own sound. Development mode needs Premium and allows five accounts per app, which fits one family. Playing on the clock itself is not possible without Spotify's partner SDK. See `docs/SPOTIFY.md`.
- **Claude (Anthropic API).** Members never log into Claude. The server calls the API with the maintainer's key. Anthropic allows products for minors only with additional safeguards, so SmartBell has: a clear "you are talking to an AI" notice, content moderation, an age-appropriate system prompt per member, time limits, and conversations visible to the family admin.
- **Gemini.** Not used for kids: the Gemini API terms exclude services aimed at or likely used by people under 18.
- **Voice.** Push-to-talk on the clock, then Whisper, a Llama Guard safety check, Claude, a second check, and optional text-to-speech, all through `POST /api/device/voice`. See `docs/AI.md`.

## 10. Privacy and security

- Public places (website, gallery, this repository) show nicknames only.
- When another family joins, a parent creates the family and gives consent during onboarding.
- Data minimisation, deletion on request, data stored in the EU where Cloudflare allows it.
- Secrets live in GitHub and Cloudflare secrets, never in the repository.
- Tokens for external services are encrypted at rest.

## 11. Hardware

| Role | Board | Notes |
|---|---|---|
| Prototype | Waveshare ESP32-S3-Touch-AMOLED-1.43C | 466 × 466 round AMOLED, ES8311 audio, 2 mics, battery header. No RTC or IMU listed. Speaker connects via MX1.25. |
| Target | Waveshare ESP32-S3-Touch-AMOLED-1.75C | Adds RTC, IMU (flip to snooze), built-in speaker, 32 MB flash. |
| Later | Cheaper boards | Skins and script apps only. |

All board-specific code lives in `firmware/boards/<board>/`. Switching boards means adding a board folder, not changing the core.

## 12. Repository layout

```
firmware/        firmware, plain C
  core/          the protected core: time, alarms, ringing, config, device UI
  boards/        one folder per supported board
  sim/           the "board" for the browser simulator (WebAssembly)
  tests/         host tests for the core
server/          Cloudflare Worker, database schema
app/             PWA for iPhone and iPad
website/         project website and public gallery
sdk/             skin schema, script API, plugin headers
plugins/         plugins built and signed by CI
creations/       kids' skins and apps, one folder per nickname
docs/            architecture, roadmap, guides
```

## 13. Open decisions

| Decision | When |
|---|---|
| Spotify playback on the device | Decided in milestone 8: Spotify Connect, not on the clock (`docs/SPOTIFY.md`) |
| Speech-to-text and text-to-speech providers | Milestone 9 |
| Moderation process for public content once other families join | Before the first other family |
| Licence for this repository | Before the website goes live |
