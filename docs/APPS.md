# Script apps

> German version: [APPS.de.md](APPS.de.md)

A script app is a small Lua 5.4 program that runs on the clock. Kids describe an idea, Claude writes the code, a parent approves it, and it appears on the clock: tap the time to open the app list.

Examples: [`sdk/apps/`](../sdk/apps/) (dice, sleep countdown, toothbrush timer).

## What an app can do

```lua
function on_start()            -- once, when the app opens
  screen.clear("#141a3a")
  screen.text("Hallo " .. app.owner, 233, 233, {size = "title"})
end

function on_tick()             -- four times a second
end

function on_tap(x, y)          -- a finger touched the screen at x, y
end
```

| Function | What it does |
|---|---|
| `screen.clear(color)` | fills the screen |
| `screen.text(text, x, y, {size, color, align})` | `y` is the middle of the line. `size`: `"small"`, `"normal"`, `"title"`, `"big"` (big has digits and `: . , + - / % ! ?` only). `align`: `"center"` (default), `"left"`, `"right"` |
| `screen.circle(x, y, r, color, filled)` | `filled` defaults to `true` |
| `screen.rect(x, y, w, h, color, radius)` | |
| `screen.line(x1, y1, x2, y2, color, width)` | `width` defaults to 4 |
| `screen.width`, `screen.height` | 466, 466. The screen is round: keep things inside a circle of radius 220 around (233, 233). |
| `clock.now()` | `{year, month, day, weekday, hour, minute, second}`, `weekday` 1 = Monday. `nil` while the time is unknown. |
| `clock.next_alarm()` | minutes until the next alarm, or `nil` |
| `store.get(key)`, `store.set(key, value)` | a few strings that survive a restart (2 KB per app) |
| `app.owner`, `app.language` | the owner's nickname, `"de"` or `"en"` |
| `print(...)` | writes to the device log |

Colors are `"#rrggbb"`. Lua's `string`, `table`, `math` and `utf8` libraries are there.

## The sandbox

- No files, no network, no `os`, `io`, `load`, `require`, `debug` or metatables.
- 256 KB of memory and 2 million Lua steps per call. An endless loop stops with "too slow".
- If the app breaks, the clock shows the error and the app stops. The alarm is never affected: when an alarm rings, the app closes. After three minutes without a tap, the clock goes back to the time.

## Approval and sharing

| Step | Who |
|---|---|
| Write and try in the app's editor (live preview with the real core) | everyone |
| Let it run on a clock | a parent approves; parents' own apps need no approval |
| Later changes | wait for a new approval; the clock keeps running the approved version |
| Share in the family | visibility "Family" |
| Share with everyone | visibility "Everyone": the maintainer reviews the family-approved version |

At most 4 apps per clock, 16 KB of code per app.

## Building apps with Claude

In a kid session Claude writes `creations/<nickname>/apps/<name>.lua`, keeps it inside this API, and the kid pastes it into the app editor ("Build apps" → "New app"), tries it in the preview and saves. A parent then approves it.

## Not in version 1

Network access (through a server allowlist) and sounds for apps.
