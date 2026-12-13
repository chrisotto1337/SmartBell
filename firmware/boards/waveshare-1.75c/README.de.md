# Waveshare ESP32-S3-Touch-AMOLED-1.75C

> English version: [README.md](README.md)

Das Zielboard: runder 1,75-Zoll-AMOLED (466 × 466, CO5300), Touch CST9217, Lautsprecher-Codec ES8311, Mikrofone über ES7210, Power-Chip AXP2101 mit Akku-Ladung. In diesem Ordner liegt nur, was an diesem Board besonders ist: `board.h` (Pins), `touch.c` und `battery.c`. Alles andere teilt es sich mit dem 1.43C in `../common/`.

**Stand:** baut in der CI (ESP-IDF 5.4). Die Pins stammen aus Waveshares eigener Konfiguration für das 1.75C. Auf dem Board lief es noch nicht.

## Windows: ein Skript macht alles

`firmware/tools/smartbell-windows.ps1` installiert Git, Python und ESP-IDF, holt SmartBell, fragt nach WLAN-Name und Passwort, sichert die Werks-Firmware, baut, spielt auf und zeigt das Protokoll des Weckers. Datei speichern, PowerShell (nicht als Administrator) in ihrem Ordner öffnen und ausführen:

```powershell
powershell -ExecutionPolicy Bypass -File .\smartbell-windows.ps1
```

Der erste Lauf dauert 20 bis 40 Minuten und braucht etwa 4 GB in `C:\esp`. Spätere Läufe aktualisieren und spielen in wenigen Minuten neu auf. `-NewWifi` fragt das WLAN neu ab, `-Server <adresse>` setzt den Server, `-Port COM5` überspringt die Suche. Das WLAN-Passwort bleibt in `sdkconfig.wifi` auf deinem Rechner, git ignoriert die Datei.

## Aufspielen mit Visual Studio Code

Einmalig einrichten:

1. [Visual Studio Code](https://code.visualstudio.com/) installieren, darin die Erweiterung **ESP-IDF** von Espressif.
2. Die Einrichtung der Erweiterung starten (**ESP-IDF: Configure ESP-IDF Extension**), **Express** wählen und ESP-IDF **v5.4.2**. Das dauert eine Weile.
3. Dieses Repository klonen (in VS Code: **Git: Clone**) und auf den Branch mit diesem Board wechseln, solange er nicht gemergt ist.
4. Einmal in einem Terminal im Repository: `./firmware/third_party/fetch.sh` (unter Windows in Git Bash). Das holt LVGL, cJSON und Lua.

Jedes Mal:

5. **Datei → Ordner öffnen** und `firmware/boards/waveshare-1.75c` öffnen. Es muss dieser Ordner sein, nicht das ganze Repository.
6. In der Statusleiste unten (oder mit `Strg/Cmd+Umschalt+P`):
   - **ESP-IDF: Set Espressif Device Target** → `esp32s3`, über eingebautes USB-JTAG.
   - **ESP-IDF: Select Port to Use** → das Board (macOS `/dev/cu.usbmodem…`, Windows `COM…`).
   - **ESP-IDF: SDK Configuration Editor**, Abschnitt **SmartBell**: Server und Zeitzone. Speichern. Das landet in `sdkconfig`, das git ignoriert. Nie committen. Das WLAN richtest du am Wecker selbst ein (oder in der App); WLAN-Name und Passwort hier sind freiwillig und kommen nur als Profil dazu.
7. **ESP-IDF: Build, Flash and Monitor** (das Flammen-Symbol). Der erste Build dauert einige Minuten.

Das Board hat nur zwei Tasten, **PWR** und **BOOT**, kein RESET. Meldet das Flashen „port is busy“, belegt ein anderes Programm (etwa ein noch offener Monitor) den Anschluss: schließen. Startet das Flashen trotzdem nicht: **BOOT** gedrückt halten, USB-Kabel ab- und wieder anstecken (mit Akku vorher **PWR** lange drücken zum Ausschalten), **BOOT** loslassen, erneut flashen, danach USB einmal ab- und anstecken.

## Zurück zur Werks-Firmware

Waveshare stellt sie bereit: in [waveshareteam/ESP32-S3-Touch-AMOLED-1.75C](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C), Ordner `firmware`, die Datei mit `FactoryOnly` im Namen. Wer vor dem ersten Flashen eine eigene Kopie will, im **ESP-IDF: Open ESP-IDF Terminal**:

```sh
esptool.py -p <port> read_flash 0 ALL werks-backup.bin
```

## Was beim ersten Start zu prüfen ist

- Ohne WLAN zeigt der Wecker „Verbinde …“ mit einem Knopf **WLAN**. **Mit Handy** zeigt einen QR-Code: mit der Handy-Kamera scannen, verbinden und auf der Seite, die sich öffnet, das Netz wählen. **Hier tippen** nimmt die Tastatur am Wecker. Später: auf die Uhrzeit tippen, dann **WLAN**. Bis zu 10 Netze; der Wecker nimmt das dort gewählte.
- Menü → **Batterie**: Stromsparmodi. **Automatik** läuft am Kabel immer an, spart auf Akku (schwarzes Ziffernblatt, WLAN nur alle 15 Minuten) und schläft unter 20 % (Display aus nach 15 s, der Chip macht Pause; Tippen oder die PWR-Taste weckt ihn, Alarme klingeln immer). Während der Chip pausiert, kann der USB-Monitor die Verbindung verlieren; das ist normal.
- Beim ersten Start schreibt der Wecker ein zufälliges Geheimnis in einen freien eFuse-Schlüsselplatz (einmalig, dauerhaft; im Protokoll steht `wrote the Wi-Fi key into eFuse`). Damit sind die WLAN-Passwörter verschlüsselt. Aufspielen per USB und die Werksfirmware gehen weiter.
- Der serielle Monitor zeigt `CST9217 touch ready` und `AXP2101 ready`. Reagiert der Touch gespiegelt, in `touch.c` die Achsen umdrehen.
- Ohne ausgerollten Server zeigt der Wecker die Uhrzeit und bleibt offline. Koppeln und Weckzeiten aus der App brauchen den Server (`docs/SETUP.de.md`), danach dessen Adresse in den SmartBell-Einstellungen.
