# Mit Claude reden

> English version: [AI.md](AI.md)

Ein Kind tippt am Wecker auf **Frag Claude**, hält den Knopf, stellt eine Frage und lässt los. Die Antwort erscheint auf dem Wecker und wird vorgelesen, wenn eine Stimme eingerichtet ist. Eltern entscheiden pro Mitglied, ob, wann und wie viel, und lesen jedes Gespräch in der App.

## Der Weg einer Frage

1. **Wecker:** nimmt mit 16 kHz mono auf, solange der Knopf gehalten wird (höchstens 10 Sekunden), und schickt eine WAV-Datei an `POST /api/device/voice`. Er weist sich mit seinem Geräte-Geheimnis aus.
2. **Regeln:** Für dieses Mitglied eingeschaltet? Ruhezeit? Noch Fragen übrig heute? Wenn nicht, eine freundliche feste Antwort, sonst passiert nichts.
3. **Sprache zu Text:** Whisper (`@cf/openai/whisper-large-v3-turbo` auf Workers AI). Die Aufnahme wird nicht gespeichert.
4. **Sicherheitsprüfung:** Llama Guard (`@cf/meta/llama-guard-3-8b`) prüft die Frage. Lehnt er ab, wird Claude gar nicht gefragt. Kann die Prüfung nicht laufen, gibt es keine Antwort.
5. **Claude:** Anthropic-API mit dem Schlüssel des Maintainers, Modell `AI_MODEL` (Standard `claude-haiku-5-5`). Der System-Prompt enthält Altersgruppe, Sprache, die Notiz der Eltern und die Regeln unten. Die letzten 15 Minuten des Gesprächs gehen mit.
6. **Noch einmal Sicherheitsprüfung** der Antwort, dann für den Wecker aufbereitet (kurz, ohne Markdown, nur Zeichen, die der Wecker zeigen kann).
7. **Stimme (optional):** Nennt `TTS_MODEL` ein Text-zu-Sprache-Modell auf Workers AI, kommt die Antwort auch als Sprache zurück. Das Board spielt 16-kHz-WAV; der Simulator spielt jedes Format und nimmt sonst die Stimme des Browsers. Ohne Stimme zeigt der Wecker Text.

Klingeln geht immer vor: Ein Wecker stoppt Aufnahme, Upload und Sprache, bevor er klingelt, und in der Hauptschleife des Weckers wartet nichts auf das Netz.

## Schutz für Minderjährige

Anthropic erlaubt Produkte für Minderjährige auf Basis seiner API nur mit zusätzlichen Schutzmaßnahmen. SmartBell hat diese, und der Maintainer sollte Anthropics aktuelle Nutzungsrichtlinien prüfen, bevor er es für Kinder einschaltet:

- **KI-Hinweis.** Der Wecker zeigt immer „Claude ist eine KI, kein Mensch“, und die erste Antwort jedes Tages beginnt damit.
- **Inhaltsprüfung** jeder Frage und jeder Antwort, unabhängig von Claude.
- **Altersgerechter Prompt:** kurz und freundlich, nichts Gruseliges, keine Romantik, fragt nie nach persönlichen Daten, keine Geheimnisse vor Eltern, schickt Kinder bei Problemen zu einem vertrauten Erwachsenen (oder zur 112), keine medizinischen Ratschläge.
- **Eltern entscheiden:** standardmäßig aus, pro Mitglied von einem Familien-Admin eingeschaltet, mit Fragen pro Tag und Ruhezeit. Kinder können ihre Einstellungen nicht ändern.
- **Gespräche sichtbar** für den Familien-Admin in der App (und für das Kind), gestoppte Nachrichten markiert. Nach 30 Tagen gelöscht, oder früher durch den Admin.

## Einrichten (Maintainer)

1. Anthropic-API-Schlüssel aus der [Claude Console](https://console.anthropic.com/) als GitHub-Secret `ANTHROPIC_API_KEY` speichern. Die Nutzung wird diesem Konto berechnet.
2. Das Cloudflare-API-Token für Deploys braucht die Berechtigung **Workers AI** (das `AI`-Binding steht in `server/wrangler.json`).
3. Optionale Stimme: `TTS_MODEL` (und `TTS_VOICE_DE`, `TTS_VOICE_EN`) als Variablen in `server/wrangler.json` setzen, mit einem Text-zu-Sprache-Modell auf Workers AI, das Deutsch spricht. Vorher die Modellliste prüfen; Modelle und Sprachen ändern sich.
4. Ausrollen, dann in der App: **Familie → Mitglied → Mit Claude reden**, einschalten und per Tippen ausprobieren.

`npm run dev` läuft ohne Workers AI (`wrangler dev --local`): Fragen bekommen die Antwort „nicht verstanden“. Um die echte Kette lokal zu testen, mit `npx wrangler login` anmelden und in `server/` `npx wrangler dev` starten.

## Anbieter

| Schritt | Anbieter | Warum |
|---|---|---|
| Sprache zu Text | Whisper auf Workers AI | Deutsch und Englisch, kein extra Konto |
| Sicherheit | Llama Guard auf Workers AI | unabhängig vom Modell, das antwortet |
| Antwort | Claude (Anthropic-API) | Qualität und Sicherheit für Kinder |
| Stimme | beliebiges TTS-Modell auf Workers AI, optional | deutsche Stimmen unterscheiden sich; per Konfiguration gewählt, nicht im Code |

Gemini wurde erwogen und weggelassen: ein Modellanbieter hält das Sicherheitskonzept einfach.
