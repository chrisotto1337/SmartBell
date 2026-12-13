# Creations

> English version: [README.md](README.md)

Skins (und später Skript-Apps), die Kinder gemeinsam mit Claude bauen. Ein Ordner pro Spitzname, nie ein echter Name:

```
creations/
  <spitzname>/
    skins/<skin-name>.json
    apps/<app-name>.lua   siehe docs/APPS.de.md
    ideas.md          Ideen, für die ein Erwachsener gebraucht wird (Plugins)
```

Eine Skin-Datei hat einen Namen und ein Theme, siehe [docs/SKINS.de.md](../docs/SKINS.de.md):

```json
{ "name": "Meeresblau", "theme": { "colors": { "background": "#062a3d" }, "pattern": "stars" } }
```

Prüfen mit `npm run validate-skin -- creations/<spitzname>/skins/*.json`. Zum Benutzen den Skin-Editor in der App öffnen, „Für Claude: Skin als Code" aufklappen, die Datei einfügen und speichern.
