# Skins

> German version: [SKINS.de.md](SKINS.de.md)

A skin changes how a SmartBell looks. It is a small JSON description: colors, a background pattern, the time style, and what to show. No code and no pictures, so skins are safe to share between families. The format lives in [`sdk/skin.js`](../sdk/skin.js), which the server, the app and the command line check all use.

## Format, version 1

```json
{
  "version": 1,
  "colors": {
    "background": "#062a3d",
    "time": "#e0f7ff",
    "text": "#8cc4d8",
    "accent": "#5ee6d0",
    "ring": "#4cc3ff",
    "ringTrack": "#0c3c55",
    "sun": "#ffe08a",
    "pattern": "#0f4a66",
    "alarm": "#5ee6d0",
    "alarmText": "#03241f",
    "button": "#062a3d",
    "buttonText": "#e0f7ff"
  },
  "pattern": "rings",
  "timeStyle": "light",
  "show": { "seconds": true, "sun": true, "date": true, "owner": true },
  "variants": { "rect": { "pattern": "dots" } }
}
```

Every field is optional; missing ones take the default look.

| Field | Values |
|---|---|
| `colors.background` | clock face |
| `colors.time` | time digits |
| `colors.text` | date, nickname, offline note |
| `colors.accent` | next alarm line |
| `colors.ring`, `colors.ringTrack` | seconds ring, filled and empty part |
| `colors.sun` | the sun on the rim, it shows the hour |
| `colors.pattern` | background pattern |
| `colors.alarm`, `colors.alarmText` | ringing screen |
| `colors.button`, `colors.buttonText` | snooze button |
| `pattern` | `none`, `stars`, `dots`, `rings`, `rays` |
| `timeStyle` | `light`, `bold` |
| `show` | `seconds`, `sun`, `date`, `owner`: `true` or `false` |
| `variants` | `round` or `rect`: the same fields again, only for devices with that display shape |

Colors are always `#rrggbb`. The server resolves the variant for each device, so the device never sees `variants`.

## Readability

Four pairs must have a contrast of at least 3:1 before a skin can be shared with everyone: time on background, next alarm on background, ringing text on ringing background, button text on button. The editor shows a hint as soon as a pair is too weak. Private and family skins may break this rule.

## Who sees a skin

| Visibility | Who can use it |
|---|---|
| `private` | the author (and the parents who manage them) |
| `family` | everyone in the family |
| `public` | everyone in the family right away; other families after the maintainer approved it |

When the maintainer approves, the server keeps a copy. Other families always get that approved copy. If the author changes the skin later, the change reaches their own family at once and other families only after a new approval. Making a skin private again removes it from other families' clocks.

## On the device

The config message carries the resolved skin as `"skin"`. The core stores it with the alarms, so the look survives a reboot without Wi-Fi. Wrong or missing values fall back to the default; a broken skin can never stop the alarm. Patterns are drawn by the core (`firmware/core/ui/sb_ui.c`).

## Building skins with Claude

In a kid session Claude writes `creations/<nickname>/skins/<name>.json` with `{ "name": …, "theme": … }`, checks it with `npm run validate-skin -- <file>`, and the kid pastes it into the editor in the app ("For Claude: skin as code") to see it live and save it.

## Later

Pictures in skins need moderation before they can be shared. They are not part of version 1.
