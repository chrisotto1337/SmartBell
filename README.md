# SmartBell

> Deutsche Version: [README.de.md](README.de.md)

An alarm clock that kids make their own.

Every SmartBell has a round touch display and belongs to one kid. They set it up from their own iPhone or iPad, pick or design skins, and build their own small apps together with Claude, without having to program. The alarm itself is protected: whatever gets added, it always rings.

## Status

Milestones 1 to 4 are built: families, login with Face ID, connecting a clock with a code, alarms set in the app, skins and script apps that kids build and share. The device firmware core already runs, in a browser simulator at `/sim/`, until the hardware arrives.

## Documentation

- Website with the public gallery: `/welcome/` on the deployed address
- [Architecture](docs/ARCHITECTURE.md)
- [Roadmap](docs/ROADMAP.md)
- [Setup: GitHub and Cloudflare](docs/SETUP.md)
- [Skins](docs/SKINS.md)
- [Script apps](docs/APPS.md)

## Hardware

- Prototype: Waveshare ESP32-S3-Touch-AMOLED-1.43C
- Target: Waveshare ESP32-S3-Touch-AMOLED-1.75C
