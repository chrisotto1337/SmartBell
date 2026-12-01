# Skript-Apps

> English version: [APPS.md](APPS.md)

Eine Skript-App ist ein kleines Lua-5.4-Programm, das auf dem Wecker läuft. Kinder beschreiben eine Idee, Claude schreibt den Code, ein Elternteil gibt ihn frei, und die App erscheint auf dem Wecker: ein Tipp auf die Uhrzeit öffnet die App-Liste.

Beispiele: [`sdk/apps/`](../sdk/apps/) (Würfel, Schlaf-Countdown, Zähneputz-Timer).

## Was eine App kann

```lua
function on_start()            -- einmal, wenn die App aufgeht
  screen.clear("#141a3a")
  screen.text("Hallo " .. app.owner, 233, 233, {size = "title"})
end

function on_tick()             -- viermal pro Sekunde
end

function on_tap(x, y)          -- ein Finger hat den Bildschirm bei x, y berührt
end
```

| Funktion | Was sie tut |
|---|---|
| `screen.clear(farbe)` | füllt den Bildschirm |
| `screen.text(text, x, y, {size, color, align})` | `y` ist die Mitte der Zeile. `size`: `"small"`, `"normal"`, `"title"`, `"big"` (big hat nur Ziffern und `: . , + - / % ! ?`). `align`: `"center"` (Standard), `"left"`, `"right"` |
| `screen.circle(x, y, r, farbe, gefüllt)` | `gefüllt` ist standardmäßig `true` |
| `screen.rect(x, y, w, h, farbe, radius)` | |
| `screen.line(x1, y1, x2, y2, farbe, breite)` | `breite` ist standardmäßig 4 |
| `screen.width`, `screen.height` | 466, 466. Der Bildschirm ist rund: alles innerhalb eines Kreises mit Radius 220 um (233, 233) halten. |
| `clock.now()` | `{year, month, day, weekday, hour, minute, second}`, `weekday` 1 = Montag. `nil`, solange die Uhrzeit unbekannt ist. |
| `clock.next_alarm()` | Minuten bis zum nächsten Wecker, oder `nil` |
| `store.get(key)`, `store.set(key, value)` | ein paar Texte, die einen Neustart überstehen (2 KB pro App) |
| `app.owner`, `app.language` | Spitzname des Besitzers, `"de"` oder `"en"` |
| `print(...)` | schreibt ins Geräte-Log |

Farben sind `"#rrggbb"`. Luas Bibliotheken `string`, `table`, `math` und `utf8` sind da.

## Die Sandbox

- Keine Dateien, kein Netzwerk, kein `os`, `io`, `load`, `require`, `debug` und keine Metatabellen.
- 256 KB Speicher und 2 Millionen Lua-Schritte pro Aufruf. Eine Endlosschleife stoppt mit „too slow".
- Geht die App kaputt, zeigt der Wecker den Fehler und die App stoppt. Der Alarm ist nie betroffen: Klingelt ein Wecker, schließt die App. Nach drei Minuten ohne Tippen zeigt der Wecker wieder die Uhrzeit.

## Freigabe und Teilen

| Schritt | Wer |
|---|---|
| Schreiben und im Editor der App ausprobieren (Live-Vorschau mit dem echten Kern) | alle |
| Auf einem Wecker laufen lassen | ein Elternteil gibt frei; Apps von Eltern brauchen keine Freigabe |
| Spätere Änderungen | warten auf eine neue Freigabe; der Wecker behält die freigegebene Version |
| In der Familie teilen | Sichtbarkeit „Familie" |
| Mit allen teilen | Sichtbarkeit „Für alle": der Maintainer prüft die von der Familie freigegebene Version |

Höchstens 4 Apps pro Wecker, 16 KB Code pro App.

## Apps mit Claude bauen

In einer Sitzung mit einem Kind schreibt Claude `creations/<spitzname>/apps/<name>.lua`, bleibt bei dieser Schnittstelle, und das Kind fügt den Code im App-Editor ein („Apps bauen" → „Neue App"), probiert ihn in der Vorschau aus und speichert. Danach gibt ein Elternteil die App frei.

## Nicht in Version 1

Netzwerkzugriff (über eine Freigabeliste auf dem Server) und Töne für Apps.
