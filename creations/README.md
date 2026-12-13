# Creations

> Deutsche Version: [README.de.md](README.de.md)

Skins (and later script apps) that kids build together with Claude. One folder per nickname, never a real name:

```
creations/
  <nickname>/
    skins/<skin-name>.json
    apps/<app-name>.lua   see docs/APPS.md
    ideas.md          ideas that need a grown-up (plugins)
```

A skin file has a name and a theme, see [docs/SKINS.md](../docs/SKINS.md):

```json
{ "name": "Meeresblau", "theme": { "colors": { "background": "#062a3d" }, "pattern": "stars" } }
```

Check it with `npm run validate-skin -- creations/<nickname>/skins/*.json`. To use it, open the skin editor in the app, expand "For Claude: skin as code", paste the file and save.
