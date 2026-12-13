# Skins

> English version: [SKINS.md](SKINS.md)

Ein Skin verändert, wie ein SmartBell aussieht. Er ist eine kleine JSON-Beschreibung: Farben, ein Hintergrundmuster, der Stil der Uhrzeit und was angezeigt wird. Kein Code und keine Bilder, deshalb können Familien Skins gefahrlos teilen. Das Format steht in [`sdk/skin.js`](../sdk/skin.js); Server, App und die Prüfung auf der Kommandozeile benutzen alle diese Datei.

## Format, Version 1

```json
{
  "version": 1,
  "colors": {
    "background": "#062a3d",
    "time": "#e0f7ff",
    "text": "#8cc4d8",
    "accent": "#5ee6d0",
    "ring": "#4cc3ff",
    "ringTrack": "#0c3c55",
    "sun": "#ffe08a",
    "pattern": "#0f4a66",
    "alarm": "#5ee6d0",
    "alarmText": "#03241f",
    "button": "#062a3d",
    "buttonText": "#e0f7ff"
  },
  "pattern": "rings",
  "timeStyle": "light",
  "show": { "seconds": true, "sun": true, "date": true, "owner": true },
  "variants": { "rect": { "pattern": "dots" } }
}
```

Jedes Feld ist optional; was fehlt, kommt aus dem Standard-Aussehen.

| Feld | Werte |
|---|---|
| `colors.background` | Zifferblatt |
| `colors.time` | Ziffern der Uhrzeit |
| `colors.text` | Datum, Spitzname, Offline-Hinweis |
| `colors.accent` | Zeile mit dem nächsten Wecker |
| `colors.ring`, `colors.ringTrack` | Sekundenring, gefüllter und leerer Teil |
| `colors.sun` | die Sonne am Rand, sie zeigt die Stunde |
| `colors.pattern` | Hintergrundmuster |
| `colors.alarm`, `colors.alarmText` | Bildschirm beim Klingeln |
| `colors.button`, `colors.buttonText` | Schlummer-Knopf |
| `pattern` | `none`, `stars`, `dots`, `rings`, `rays` |
| `timeStyle` | `light`, `bold` |
| `show` | `seconds`, `sun`, `date`, `owner`: `true` oder `false` |
| `variants` | `round` oder `rect`: dieselben Felder noch einmal, nur für Geräte mit dieser Displayform |

Farben sind immer `#rrggbb`. Der Server löst die Variante für jedes Gerät auf, das Gerät sieht `variants` nie.

## Lesbarkeit

Vier Paare brauchen einen Kontrast von mindestens 3:1, bevor ein Skin für alle freigegeben werden kann: Uhrzeit auf Hintergrund, nächster Wecker auf Hintergrund, Klingel-Schrift auf Klingel-Hintergrund, Knopf-Schrift auf Knopf. Der Editor zeigt einen Hinweis, sobald ein Paar zu schwach ist. Private Skins und Familien-Skins dürfen diese Regel brechen.

## Wer einen Skin sieht

| Sichtbarkeit | Wer ihn benutzen kann |
|---|---|
| `private` | der Autor (und die Eltern, die ihn verwalten) |
| `family` | alle in der Familie |
| `public` | sofort alle in der Familie; andere Familien, nachdem der Maintainer ihn freigegeben hat |

Bei der Freigabe speichert der Server eine Kopie. Andere Familien bekommen immer diese freigegebene Kopie. Ändert der Autor den Skin später, sieht seine eigene Familie die Änderung sofort, andere Familien erst nach einer neuen Freigabe. Wird ein Skin wieder privat, verschwindet er von den Weckern anderer Familien.

## Auf dem Gerät

Die Config-Nachricht enthält den aufgelösten Skin als `"skin"`. Der Kern speichert ihn zusammen mit den Weckzeiten, damit das Aussehen einen Neustart ohne WLAN übersteht. Falsche oder fehlende Werte fallen auf den Standard zurück; ein kaputter Skin kann den Alarm nie stoppen. Die Muster zeichnet der Kern (`firmware/core/ui/sb_ui.c`).

## Skins mit Claude bauen

In einer Sitzung mit einem Kind schreibt Claude `creations/<spitzname>/skins/<name>.json` mit `{ "name": …, "theme": … }`, prüft die Datei mit `npm run validate-skin -- <datei>`, und das Kind fügt sie im Editor der App ein („Für Claude: Skin als Code"), um sie live zu sehen und zu speichern.

## Später

Bilder in Skins müssten vor dem Teilen geprüft werden. Sie gehören nicht zu Version 1.
