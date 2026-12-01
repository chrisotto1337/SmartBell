# SmartBell

> English version: [README.md](README.md)

Ein Wecker, den Kinder zu ihrem eigenen machen.

Jeder SmartBell hat ein rundes Touch-Display und gehört einem Kind. Es richtet ihn auf seinem iPhone oder iPad ein, wählt oder gestaltet Skins und baut gemeinsam mit Claude eigene kleine Apps, ohne programmieren zu müssen. Der Wecker selbst ist geschützt: Egal was dazukommt, er klingelt immer.

## Stand

Gebaut sind: Familien, Anmeldung mit Face ID, Wecker per Code verbinden, Weckzeiten aus der App, Nachtmodus, Skins und Skript-Apps, die Kinder bauen und teilen, und die Projektseite. Der Firmware-Kern läuft im Browser-Simulator unter `/sim/`. Die Firmware für das Waveshare 1.43C kompiliert und wartet auf ihr erstes Board. Erweiterungen, Wecken mit Spotify und Reden mit Claude sind auch gebaut; siehe `docs/ROADMAP.de.md`.

## Dokumentation

- Projektseite mit der öffentlichen Galerie: `/welcome/` auf der ausgerollten Adresse
- [Architektur](docs/ARCHITECTURE.de.md)
- [Fahrplan](docs/ROADMAP.de.md)
- [Einrichtung: GitHub und Cloudflare](docs/SETUP.de.md)
- [Skins](docs/SKINS.de.md)
- [Skript-Apps](docs/APPS.de.md)

## Hardware

- Prototyp: Waveshare ESP32-S3-Touch-AMOLED-1.43C
- Ziel: Waveshare ESP32-S3-Touch-AMOLED-1.75C
