# Waveshare ESP32-S3-Touch-AMOLED-1.43C

> German version: [README.de.md](README.de.md)

The prototype board. This folder is the board layer: display, touch, sound, Wi-Fi, storage, battery and updates. The protected core in `firmware/core/` runs unchanged on top of it.

**Status:** builds in CI (ESP-IDF 5.4). Not yet tested on a real board, because none has arrived. Expect small fixes on first boot.

## What to check on the first board

The pins come from third-party sources, not from the Waveshare schematic. Check them against the schematic before flashing, and fix `main/board.h` if they differ:

| What | Pins in `board.h` |
|---|---|
| Display QSPI (CO5300) | CS 15, CLK 14, D0 to D3 9 to 12, RST 13, TE 8, X offset 6 |
| I2C (touch, codecs) | SDA 47, SCL 48 |
| Touch CST820 | address 0x15, RST 16, INT 17 |
| I2S (ES8311, ES7210) | MCLK 38, BCLK 39, LRCK 40, DOUT 41, DIN 42 |
| Codec enable, speaker amplifier | 18, 46 |
| Battery | ADC on GPIO 4, divider `BAT_DIVIDER` 2 |

Measure the battery voltage once with a multimeter and compare it with the log line `battery` to fix `BAT_DIVIDER`.

The 1.43C has no power chip that reports the cable. For the power modes (menu → Battery) the clock counts as "on the cable" while it charges or while the cell is above 4.15 V. With **Automatic**, a full battery without cable therefore stays in "Always on" until it drops below 4.15 V.

## Build and flash

You need [ESP-IDF 5.4](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32s3/get-started/). Then:

```sh
cd firmware && ./third_party/fetch.sh          # LVGL, cJSON, Lua
cd boards/waveshare-1.43c
idf.py set-target esp32s3
idf.py menuconfig                               # SmartBell: Wi-Fi, server, time zone
idf.py -p /dev/cu.usbmodem* flash monitor
```

`menuconfig` writes your Wi-Fi name and password into `sdkconfig`. That file is ignored by git on purpose: **never commit it**, the repository is public.

The server host is your Cloudflare Worker, for example `smartbell.<account>.workers.dev`, without `https://`.

## Updates over Wi-Fi

1. Raise `SB_FIRMWARE_VERSION` in `firmware/core/include/sb_core.h` in a pull request. After the merge CI tests everything, builds both boards and publishes the release `firmware-vX.Y.Z` by itself. Merges without a new version do not reach the clocks.
2. The server offers the newest release to every clock with an older version. The clock installs it only when nothing rings and the next alarm is at least an hour away.
3. A new image has to run for a minute without crashing, otherwise the board goes back to the old one on the next start.

## What works without Wi-Fi

Alarms, snooze, night mode, the skin and installed apps are stored on the board. Only the time needs Wi-Fi once after a power cut, because the 1.43C has no clock chip with a battery. The 1.75C will have one.
