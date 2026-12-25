# Waveshare ESP32-S3-Touch-AMOLED-1.43C

> English version: [README.md](README.md)

Das Prototyp-Board. Dieser Ordner ist die Board-Schicht: Display, Touch, Ton, WLAN, Speicher, Akku und Updates. Der geschützte Kern in `firmware/core/` läuft unverändert darauf.

**Stand:** baut in der CI (ESP-IDF 5.4). Noch nicht auf einem echten Board getestet, weil noch keins da ist. Beim ersten Start sind kleine Korrekturen zu erwarten.

## Was am ersten Board zu prüfen ist

Die Pins stammen aus Quellen Dritter, nicht aus dem Schaltplan von Waveshare. Vor dem Flashen mit dem Schaltplan vergleichen und `main/board.h` anpassen, falls sie abweichen:

| Was | Pins in `board.h` |
|---|---|
| Display QSPI (CO5300) | CS 15, CLK 14, D0 bis D3 9 bis 12, RST 13, TE 8, X-Versatz 6 |
| I2C (Touch, Codecs) | SDA 47, SCL 48 |
| Touch CST820 | Adresse 0x15, RST 16, INT 17 |
| I2S (ES8311, ES7210) | MCLK 38, BCLK 39, LRCK 40, DOUT 41, DIN 42 |
| Codec an, Lautsprecher-Verstärker | 18, 46 |
| Akku | ADC an GPIO 4, Teiler `BAT_DIVIDER` 2 |

Die Akkuspannung einmal mit dem Multimeter messen und mit der Logzeile `battery` vergleichen, um `BAT_DIVIDER` zu korrigieren.

Der 1.43C hat keinen Power-Chip, der das Kabel meldet. Für die Stromsparmodi (Menü → Batterie) gilt der Wecker als "am Kabel", solange er lädt oder der Akku über 4,15 V liegt. Mit **Automatik** bleibt ein voller Akku ohne Kabel deshalb auf "Immer an", bis er unter 4,15 V fällt.

## Bauen und flashen

Du brauchst [ESP-IDF 5.4](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32s3/get-started/). Dann:

```sh
cd firmware && ./third_party/fetch.sh          # LVGL, cJSON, Lua
cd boards/waveshare-1.43c
idf.py set-target esp32s3
idf.py menuconfig                               # SmartBell: WLAN, Server, Zeitzone
idf.py -p /dev/cu.usbmodem* flash monitor
```

`menuconfig` schreibt WLAN-Name und Passwort in `sdkconfig`. Git ignoriert diese Datei absichtlich: **nie committen**, das Repository ist öffentlich.

Der Server ist dein Cloudflare Worker, zum Beispiel `smartbell.<account>.workers.dev`, ohne `https://`.

## Updates über WLAN

1. In einem Pull Request `SB_FIRMWARE_VERSION` in `firmware/core/include/sb_core.h` erhöhen. Nach dem Merge testet die CI alles, baut beide Boards und veröffentlicht das Release `firmware-vX.Y.Z` selbst. Merges ohne neue Version erreichen die Wecker nicht.
2. Der Server bietet jedem Wecker mit älterer Version das neueste Release an. Der Wecker installiert es nur, wenn nichts klingelt und der nächste Wecker mindestens eine Stunde entfernt ist.
3. Ein neues Image muss eine Minute ohne Absturz laufen, sonst kehrt das Board beim nächsten Start zum alten zurück.

## Was ohne WLAN geht

Weckzeiten, Schlummern, Nachtmodus, Skin und installierte Apps liegen auf dem Board. Nur die Uhrzeit braucht nach einem Stromausfall einmal WLAN, weil das 1.43C keinen Uhrenchip mit Batterie hat. Das 1.75C wird einen haben.
