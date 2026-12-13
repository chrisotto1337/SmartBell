# SmartBell plugins

> German version: [README.de.md](README.de.md)

Plugins are native C programs for the clock, for things script apps cannot do (sound streaming, talking to other devices). In the app they are called **add-ons**. They are built and signed by CI, a family admin switches them on per clock, and the clock loads them with Espressif's ELF loader. The protected core does not change.

Plugins are maintainer work. Kids do not build plugins (see `CLAUDE.md`).

## How the alarm stays safe

Plugins are not sandboxed, so the core guards the alarm instead (`firmware/core/include/sb_plugin.h`):

- **Signed.** The clock loads only files signed with the key in `public-key.txt`. The signature covers name, version, chip and checksum, and is checked before storing and again before loading. The server checks it too.
- **Approved.** Only a family admin can switch a plugin on, for each clock. Kids cannot, not even on their own clock. New signed versions reach approved clocks automatically.
- **Out of the way.** Plugins load 5 seconds after start, never when an alarm is less than 2 minutes away, and pause while an alarm rings or snoozes. They draw only on their own screen.
- **Safe mode.** If the clock restarts twice before its plugins ran 10 minutes without trouble, it starts without plugins and tells the app. A new version or another set of plugins gets a new chance.
- **Stopped on error.** A callback that returns false stops the plugin until the next start.

## Writing a plugin

A plugin is an ESP-IDF project in `plugins/<name>/` that builds an ELF file with `project_elf()`. Copy `nightlight/` as a start:

| File | What |
|---|---|
| `plugin.json` | title and description in German and English, shown in the app |
| `main/plugin.c` | `int app_main(int argc, char *argv[])`: `argv[0]` is the `sb_plugin_api_t`. Call `api->register_plugin(api, &ops)` once. |
| `CMakeLists.txt`, `main/CMakeLists.txt`, `main/idf_component.yml`, `sdkconfig.defaults` | build files, same as in `nightlight/` |

Use only the interface in `sb_plugin.h`: drawing (`api->draw`, same as script apps), time, language, owner nickname and a small storage. Keep plugins small: one flash slot holds 108 KB. Add the folder to the `plugins` matrix in `.github/workflows/ci.yml`.

`crash-test/` crashes the clock on purpose to check safe mode. Switch it on only for a test, with a grown-up watching, and off again.

## Releasing

1. One time: create the key, see `docs/SETUP.md` section 5.
2. Tag the commit: `git tag plugin-nightlight-v1.0.0 && git push origin plugin-nightlight-v1.0.0`.
3. CI builds, signs (`tools/sign.mjs`) and publishes `nightlight.elf` and `nightlight.json` as a GitHub release.
4. In the app, as maintainer: **Platform → Add-ons → Get new versions from GitHub**. Withdrawing a plugin there removes it from every clock.

`node plugins/tools/selftest.mjs` checks that signing and verifying fit together; CI runs it.

## Status

The plugin host compiles in CI and its logic is covered by host tests (`firmware/tests/test_core.c`). It has not run on a real board yet.
