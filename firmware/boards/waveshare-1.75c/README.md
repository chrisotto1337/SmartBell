# Waveshare ESP32-S3-Touch-AMOLED-1.75C

> German version: [README.de.md](README.de.md)

The target board: 1.75-inch round AMOLED (466 × 466, CO5300), CST9217 touch, ES8311 speaker codec, ES7210 microphones, AXP2101 power chip with battery charging. This folder holds only what is special about this board: `board.h` (pins), `touch.c` and `battery.c`. Everything else is shared with the 1.43C in `../common/`.

**Status:** builds in CI (ESP-IDF 5.4). Pins come from Waveshare's own 1.75C configuration. Not yet run on the board.

## Windows: one script does everything

`firmware/tools/smartbell-windows.ps1` installs Git, Python and ESP-IDF, fetches SmartBell, asks for Wi-Fi name and password, saves the factory firmware, builds, flashes and shows the clock's log. Save the file, open PowerShell (not as administrator) in its folder and run:

```powershell
powershell -ExecutionPolicy Bypass -File .\smartbell-windows.ps1
```

The first run takes 20 to 40 minutes and about 4 GB in `C:\esp`. Later runs update and flash again in a few minutes. `-NewWifi` asks for Wi-Fi again, `-Server <host>` sets the server, `-Port COM5` skips the search. The Wi-Fi password stays in `sdkconfig.wifi` on your computer, which git ignores.

## Flashing with Visual Studio Code

One-time setup:

1. Install [Visual Studio Code](https://code.visualstudio.com/) and in it the extension **ESP-IDF** by Espressif.
2. Run the extension's setup (**ESP-IDF: Configure ESP-IDF Extension**), choose **Express** and ESP-IDF **v5.4.2**. This takes a while.
3. Clone this repository (in VS Code: **Git: Clone**) and switch to the branch with this board until it is merged.
4. Once, in a terminal in the repository: `./firmware/third_party/fetch.sh` (on Windows in Git Bash). It fetches LVGL, cJSON and Lua.

Each time:

5. **File → Open Folder** and open `firmware/boards/waveshare-1.75c`. It has to be this folder, not the repository root.
6. In the status bar at the bottom (or with `Ctrl/Cmd+Shift+P`):
   - **ESP-IDF: Set Espressif Device Target** → `esp32s3`, via built-in USB-JTAG.
   - **ESP-IDF: Select Port to Use** → the board (macOS `/dev/cu.usbmodem…`, Windows `COM…`).
   - **ESP-IDF: SDK Configuration Editor**, section **SmartBell**: server and time zone. Save. This lands in `sdkconfig`, which git ignores. Never commit it. Wi-Fi is set up on the clock itself (or in the app); a Wi-Fi name and password here are optional and only added as a profile.
7. **ESP-IDF: Build, Flash and Monitor** (the flame icon). The first build takes several minutes.

The board has only two buttons, **PWR** and **BOOT**, no RESET. If flashing says "port is busy", another program (such as a monitor still open) holds the port: close it. If flashing still does not start: hold **BOOT**, unplug and replug USB (with a battery, first switch off with a long press on **PWR**), release **BOOT**, flash again, then unplug and replug USB once.

## Back to the factory firmware

Waveshare publishes it: in [waveshareteam/ESP32-S3-Touch-AMOLED-1.75C](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C), folder `firmware`, the file with `FactoryOnly` in its name. To keep your own copy before the first flash, in **ESP-IDF: Open ESP-IDF Terminal**:

```sh
esptool.py -p <port> read_flash 0 ALL factory-backup.bin
```

## What to check on the first boot

- Without Wi-Fi the clock shows "Connecting" with a **Wi-Fi** button. **With phone** shows a QR code: scan it with the phone camera, join, and pick the network on the page that opens. **Type here** uses the keyboard on the clock. Later: tap the time, then **Wi-Fi**. Up to 10 networks; the clock uses the one chosen there.
- Menu → **Battery**: power modes. **Automatic** runs always on with a cable, saves on battery (black face, Wi-Fi only every 15 minutes) and sleeps below 20 % (display off after 15 s, the chip naps; a touch or the PWR key wakes it, alarms always ring). While the chip naps, the USB monitor can lose the connection; that is expected.
- On the first start the clock writes a random secret into a free eFuse key block (once, permanently; the log says `wrote the Wi-Fi key into eFuse`). Wi-Fi passwords are encrypted with it. Flashing over USB and the factory firmware keep working.
- The serial monitor shows `CST9217 touch ready` and `AXP2101 ready`. If touch reacts mirrored, flip the axes in `touch.c`.
- Without a deployed server the clock shows the time and stays offline. Pairing and alarms from the app need the server (`docs/SETUP.md`), then its host in the SmartBell settings.
