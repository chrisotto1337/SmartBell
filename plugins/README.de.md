# SmartBell-Plugins

> English version: [README.md](README.md)

Plugins sind native C-Programme für den Wecker, für Dinge, die Skript-Apps nicht können (Ton streamen, mit anderen Geräten reden). In der App heißen sie **Erweiterungen**. Die CI baut und unterschreibt sie, ein Familien-Admin schaltet sie pro Wecker frei, und der Wecker lädt sie mit Espressifs ELF-Loader. Der geschützte Kern ändert sich nicht.

Plugins sind Arbeit für den Maintainer. Kinder bauen keine Plugins (siehe `CLAUDE.md`).

## Wie der Wecker sicher bleibt

Plugins laufen nicht in einer Sandbox, deshalb schützt der Kern den Wecker (`firmware/core/include/sb_plugin.h`):

- **Unterschrieben.** Der Wecker lädt nur Dateien, die mit dem Schlüssel aus `public-key.txt` unterschrieben sind. Die Unterschrift umfasst Name, Version, Chip und Prüfsumme und wird vor dem Speichern und noch einmal vor dem Laden geprüft. Der Server prüft sie auch.
- **Freigegeben.** Nur ein Familien-Admin kann ein Plugin einschalten, für jeden Wecker einzeln. Kinder können es nicht, auch nicht auf ihrem eigenen Wecker. Neue unterschriebene Versionen kommen automatisch auf freigegebene Wecker.
- **Aus dem Weg.** Plugins laden 5 Sekunden nach dem Start, nie wenn ein Wecker in weniger als 2 Minuten klingelt, und pausieren, während er klingelt oder schlummert. Sie zeichnen nur auf ihrem eigenen Bildschirm.
- **Sicherer Modus.** Startet der Wecker zweimal neu, bevor seine Plugins 10 Minuten ohne Probleme liefen, startet er ohne Plugins und meldet das an die App. Eine neue Version oder andere Plugins bekommen eine neue Chance.
- **Bei Fehlern gestoppt.** Ein Callback, der false zurückgibt, stoppt das Plugin bis zum nächsten Start.

## Ein Plugin schreiben

Ein Plugin ist ein ESP-IDF-Projekt in `plugins/<name>/`, das mit `project_elf()` eine ELF-Datei baut. Als Start `nightlight/` kopieren:

| Datei | Was |
|---|---|
| `plugin.json` | Titel und Beschreibung auf Deutsch und Englisch, erscheinen in der App |
| `main/plugin.c` | `int app_main(int argc, char *argv[])`: `argv[0]` ist die `sb_plugin_api_t`. Einmal `api->register_plugin(api, &ops)` aufrufen. |
| `CMakeLists.txt`, `main/CMakeLists.txt`, `main/idf_component.yml`, `sdkconfig.defaults` | Build-Dateien, wie in `nightlight/` |

Nur die Schnittstelle aus `sb_plugin.h` nutzen: Zeichnen (`api->draw`, wie bei Skript-Apps), Uhrzeit, Sprache, Spitzname des Besitzers und ein kleiner Speicher. Plugins klein halten: ein Flash-Platz fasst 108 KB. Den Ordner in die `plugins`-Matrix in `.github/workflows/ci.yml` eintragen.

`crash-test/` bringt den Wecker absichtlich zum Absturz, um den sicheren Modus zu prüfen. Nur für einen Test einschalten, mit einem Erwachsenen dabei, und danach wieder aus.

## Veröffentlichen

1. Einmalig: Schlüssel anlegen, siehe `docs/SETUP.de.md` Abschnitt 5.
2. Commit taggen: `git tag plugin-nightlight-v1.0.0 && git push origin plugin-nightlight-v1.0.0`.
3. Die CI baut, unterschreibt (`tools/sign.mjs`) und veröffentlicht `nightlight.elf` und `nightlight.json` als GitHub-Release.
4. In der App als Maintainer: **Plattform → Erweiterungen → Neue Versionen von GitHub holen**. Dort zurückgezogen verschwindet ein Plugin von allen Weckern.

`node plugins/tools/selftest.mjs` prüft, dass Unterschreiben und Prüfen zusammenpassen; die CI führt ihn aus.

## Stand

Der Plugin-Host kompiliert in der CI, seine Logik ist mit Host-Tests abgedeckt (`firmware/tests/test_core.c`). Auf einem echten Board lief er noch nicht.
