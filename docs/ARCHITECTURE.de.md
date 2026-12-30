# SmartBell Architektur

> English version: [ARCHITECTURE.md](ARCHITECTURE.md)

## 1. Was SmartBell ist

SmartBell ist eine Wecker-Plattform für Kinder. Jedes Kind hat einen eigenen Wecker mit rundem Touch-Display, steuert ihn von seinem iPhone oder iPad und setzt gemeinsam mit Claude eigene Ideen um, ohne programmieren zu müssen.

Es beginnt als Familienprojekt. Von Anfang an ist es so gebaut, dass später Freunde und andere Familien dazukommen können, zum Beispiel wenn ein SmartBell als Geburtstagsgeschenk verschenkt wird.

## 2. Grundsätze

1. **Der Wecker klingelt immer.** Nichts, was ein Benutzer, Skin, Skript-App oder Plugin tut, kann den Alarm im Kern stoppen. Weckzeiten liegen auf dem Gerät und funktionieren ohne WLAN und ohne Server.
2. **Ein geschützter Kern, drei Wege zur Erweiterung.** Skins, Skript-Apps und Plugins liegen über dem Kern und verändern ihn nie (Abschnitt 6).
3. **Erst Software, dann Hardware.** Alles außer der Firmware lässt sich in einem Browser-Simulator bauen und testen, bevor ein Board da ist.
4. **Mehrere Familien von Anfang an.** Benutzer gehören immer zu einer Familie. Jede Familie hat einen eigenen Admin.
5. **Nach Fähigkeiten.** Jedes Gerät meldet, was es kann. Der Server bietet nur Skins, Apps und Plugins an, die dazu passen.
6. **Schutz der Kinder als Standard.** Öffentliche Inhalte zeigen nur einen Spitznamen. Keine echten Namen und keine persönlichen Daten an öffentlichen Orten, auch nicht in diesem Repository.
7. **Zweisprachig.** Alles, was Benutzer sehen, gibt es auf Deutsch und Englisch. Die Dokumentation ist englisch, mit einer deutschen `.de.md` daneben.

## 3. Systemüberblick

```mermaid
flowchart LR
  subgraph Device["SmartBell-Gerät (ESP32-S3)"]
    Core["Kern: Zeit, Alarm, Ton, Updates, Serververbindung"]
    Script["Skript-Laufzeit (abgeschottet)"]
    PluginHost["Plugin-Lader (ELF Loader)"]
    Board["Board-Schicht: Display, Touch, Audio, Strom"]
  end

  subgraph Cloud["Server (Cloudflare)"]
    API["API (Workers)"]
    Live["Geräteverbindungen (Durable Objects)"]
    DB[("D1-Datenbank")]
    Files[("R2: Skins, Apps, Plugins, Firmware")]
  end

  App["SmartBell-App (PWA auf iPhone/iPad)"]
  Web["Projektseite + öffentliche Galerie"]
  Sim["Browser-Simulator"]
  Ext["Externe Dienste: Spotify, Anthropic API"]

  Core <-->|WebSocket| Live
  Sim <-->|WebSocket| Live
  App <--> API
  Web --> API
  API --> DB
  API --> Files
  Live --> DB
  API <--> Ext
```

| Teil | Technik | Hinweis |
|---|---|---|
| Firmware | ESP-IDF, LVGL 9.6, cJSON | ESP-IDF wird für den Plugin-Lader zur Laufzeit gebraucht. |
| Simulator | Der Firmware-Kern und die LVGL-Oberfläche, mit zig zu WebAssembly kompiliert | Ein Code für Gerät und Browser. Gebaut mit `make -C firmware sim`. |
| Server | Cloudflare Workers, Durable Objects, D1, R2 | Gleiche Plattform wie DoorSign. Ausgerollt über GitHub, nie vom eigenen Rechner. |
| App | PWA (installierbare Web-App) | Gleicher Weg wie bei DoorSign. Läuft auf iPhone und iPad. |
| Projektseite | Statische Seite vom selben Worker unter `/welcome/` | Beschreibt das Projekt, zeigt die öffentliche Galerie (`/api/public/gallery`, nur Spitznamen) mit dem echten Wecker als Vorschau. |

## 4. Datenmodell

```mermaid
erDiagram
  FAMILY ||--o{ MEMBER : hat
  MEMBER ||--o{ PASSKEY : "meldet sich an mit"
  MEMBER ||--o{ DEVICE : besitzt
  DEVICE ||--o{ ALARM : speichert
  DEVICE ||--o{ INSTALLATION : hat
  MEMBER ||--o{ ASSET : erstellt
  ASSET ||--o{ ASSET_VERSION : Versionen
  INSTALLATION }o--|| ASSET_VERSION : installiert
  MEMBER ||--o{ LINKED_ACCOUNT : verknuepft
  MEMBER ||--o| AI_PROFILE : "vom Familien-Admin gesetzt"
```

- **Familie**: der Mandant. Alles Private gehört zu einer Familie.
- **Mitglied**: eine Person in einer Familie, Rolle `admin` (ein Elternteil) oder `member` (ein Kind). Hat einen öffentlichen Spitznamen.
- **Maintainer**: Rolle über allen Familien. Gibt öffentliche Inhalte frei und signiert Plugins.
- **Gerät**: ein SmartBell, gehört genau einem Mitglied. Speichert sein Fähigkeitsprofil (Abschnitt 7).
- **Alarm**: Plan nach Wochentagen, Ton, Snooze-Regeln. Wird auf das Gerät gespiegelt, und das Gerät entscheidet, wann es klingelt.
- **Asset**: ein Skin, eine Skript-App oder ein Plugin, mit Versionen. Sichtbarkeit `privat`, `familie` oder `öffentlich`. Öffentlich braucht die Freigabe des Maintainers.
- **Installation**: welche Asset-Version auf welchem Gerät läuft.
- **Verknüpftes Konto**: Verbindung eines Mitglieds zu einem externen Dienst, zum Beispiel Spotify. Zugangsdaten liegen verschlüsselt auf dem Server, nie auf dem Gerät.
- **KI-Profil**: pro Mitglied, vom Familien-Admin festgelegt: erlaubt oder nicht, Zeitlimits, erlaubte Themen.

Ein Mitglied sieht nur seine eigenen Geräte, Weckzeiten, Installationen und privaten Assets. Ein Familien-Admin sieht alles in seiner Familie. Niemand sieht in eine andere Familie.

## 5. Anmeldung und Zugriff

- **Anmeldung mit Passkeys (Face ID / Touch ID).** Keine Passwörter.
- **Einladungen.** Ein Familien-Admin lädt ein Mitglied per Link oder QR-Code ein, der nach einiger Zeit abläuft. Das Mitglied öffnet ihn auf seinem iPhone oder iPad und legt einen Passkey an. Geht ein Gerät verloren, gibt es eine neue Einladung.
- **Koppeln eines Geräts.** Ein neuer SmartBell zeigt einen kurzen Code auf dem Display. Der Besitzer gibt ihn in der App ein. Der Server stellt dann einen Geräteschlüssel aus, den das Gerät speichert.
- **Sitzungen** laufen über HTTP-only-Cookies. Jeder API-Aufruf wird gegen Familie und Mitglied geprüft.

## 6. SmartBell erweitern

| | Skin | Skript-App | Plugin |
|---|---|---|---|
| Was es ist | Eine Beschreibung, wie der Wecker aussieht | Ein kleines Programm für den Wecker | Eine neue Funktion in echtem Code |
| Format | JSON-Beschreibung + Bilder/Schriften | Skript + Beschreibung | Signiertes ELF-Modul |
| Läuft | Wird vom Kern dargestellt | Abgeschottet auf dem Gerät und im Simulator | Wird zur Laufzeit aus dem PSRAM geladen |
| Wer kann es bauen | Jeder | Jeder, mit Claude | Wird von der CI aus diesem Repo gebaut |
| Installation braucht | Besitzer | Besitzer | Freigabe des Familien-Admins |
| Öffentlich braucht | Freigabe des Maintainers | Freigabe des Maintainers | Signatur des Maintainers |
| Kann es den Alarm stören? | Nein | Nein | Abgesichert, siehe unten |

### Skins
Nur Beschreibung, kein Code und (in Version 1) keine Bilder: Farben, ein Muster, das der Kern zeichnet, der Stil der Uhrzeit und was angezeigt wird. Ein Skin kann Varianten für runde und eckige Displays haben; der Server schickt jedem Gerät die aufgelöste Fassung. Andere Familien bekommen immer die Kopie, die der Maintainer freigegeben hat. Details: [SKINS.de.md](SKINS.de.md).

### Skript-Apps
Lua 5.4 in einer Sandbox im Kern (`firmware/core/src/sb_app.c`): Zeichnen, die Uhrzeit, der nächste Wecker und ein kleiner Speicher, sonst nichts. 256 KB Speicher und eine Schrittgrenze pro Aufruf. Ein Elternteil gibt eine App frei, bevor sie auf einem Wecker läuft; Wecker führen die freigegebene Kopie aus. Netzwerkzugriff gehört nicht zu Version 1. Details: [APPS.de.md](APPS.de.md).

### Plugins
Plugins bringen Funktionen, die Skripte nicht können, zum Beispiel Audio-Streaming oder Sprache. Sie werden zur Laufzeit mit Espressifs Komponente `elf_loader` geladen, die auf dem ESP32-S3 Code aus dem PSRAM ausführen kann. Die Firmware im Kern bleibt unverändert.

Plugins laufen nicht abgeschottet, deshalb sind sie abgesichert:
- **Signiert.** Die CI baut jedes Plugin aus `plugins/` und signiert es mit dem Maintainer-Schlüssel (ECDSA P-256 über Name, Version, Chip und SHA-256). Das Gerät lädt nur Plugins mit gültiger Signatur, geprüft vor dem Speichern und vor dem Laden.
- **Freigegeben.** Ein Familien-Admin muss jedes Plugin pro Wecker freigeben. Kinder können das nicht, auch nicht auf ihrem eigenen Wecker.
- **Aus dem Weg.** Plugins laden nie kurz vor einem Wecker und pausieren, während er klingelt oder schlummert.
- **Sicherer Modus.** Startet das Gerät zweimal neu, bevor seine Plugins 10 Minuten stabil liefen, startet es ohne Plugins und meldet das. Der Alarm funktioniert weiter.
- **Versionierte Schnittstelle.** `firmware/core/include/sb_plugin.h`. Ein Plugin gibt an, für welche Version es gebaut ist.

Details und Veröffentlichen: `plugins/README.de.md`.

### Updates der Kern-Firmware
Selten und nur durch den Maintainer. Über WLAN mit zwei Partitionen: Besteht ein neues Image seinen Selbsttest nicht, springt das Gerät von selbst auf die alte Version zurück. Die Wecker laden das Image über den Server (`/api/device/firmware/…`), weil die Weiterleitungsadresse von GitHub zu lang für ihren HTTP-Client ist.

## 7. Geräte: Fähigkeiten und Verbindung

Jedes Gerät meldet beim Koppeln ein Fähigkeitsprofil:

```json
{
  "board": "waveshare-esp32-s3-touch-amoled-1.43c",
  "arch": "xtensa",
  "display": { "shape": "round", "width": 466, "height": 466 },
  "touch": true,
  "audioOut": true,
  "mic": true,
  "imu": false,
  "rtc": false,
  "battery": true,
  "timeZone": true,
  "appLimit": true,
  "psramMB": 8
}
```

Der Server bietet damit nur passende Assets an. Günstigere Boards ohne PSRAM können voraussichtlich Skins und Skript-Apps, aber keine Plugins.

### Zeitzone

Jeder Wecker hat seine eigene Zeitzone, gewählt in der App (`devices.time_zone`, ein Name wie `Atlantic/Canary`). Ist das Handy in einer anderen Zeitzone, fragt die App, ob der Wecker umgestellt werden soll. Von selbst stellt sie ihn nie um, denn er kann zu Hause stehen. Die Konfiguration enthält die Zeitzone als POSIX-Regel (`"timeZone":"WET0WEST,M3.5.0/1,M10.5.0"`). Der Wecker speichert sie, also funktionieren Zeitumstellung und Wecken ohne Netz. Ohne Angabe gilt `SMARTBELL_TZ` aus dem Build (Deutschland). Weckzeiten und Nachtmodus gelten immer in der Ortszeit des Weckers. Wecker, die das können, melden `"timeZone": true` in ihren Fähigkeiten.

Namen und Regeln stehen in `sdk/timezones-data.js`, erzeugt von `sdk/tools/timezones.py`. Neu ausführen, wenn ein Land seine Regeln ändert. Zeitzonen mit einer Ausnahme, die keine Regel ausdrücken kann, fehlen (Havanna, Stand 2026f).

### App-Zeit

Ein Familien-Admin kann begrenzen, wie lange alle Apps auf den Weckern eines Mitglieds pro Tag benutzt werden dürfen (`members.app_minutes`, 1 bis 240 Minuten, auf der Familienseite). Die Grenze gehört zum Mitglied, neu koppeln hebt sie also nicht auf. In der Config steht sie als `"appMinutes":10`; fehlt sie, gibt es keine Grenze. Der Wecker zählt selbst, auch offline: jede offene Skript-App und jede Plugin-Seite, mindestens einmal pro Minute gespeichert, damit ein Neustart nichts zurückgibt. Ist das Budget verbraucht, schließt sich die App, und die App-Liste bleibt bis Mitternacht (Ortszeit des Weckers) gesperrt. Das Klingeln ist nicht betroffen. Jeder Wecker zählt für sich. Wecker, die das können, melden `"appLimit": true`.

### Verbindung und Koppeln

Ein Gerät hält eine WebSocket-Verbindung zu `/api/device/ws?id=<Geräte-ID>` offen. Der Server gibt jedem Gerät ein eigenes Durable Object. Das beantwortet Keep-alive-Pings, ohne aufzuwachen, und schickt Änderungen sofort weiter.

| Richtung | Nachricht | Bedeutung |
|---|---|---|
| Gerät → Server | `{"type":"hello","deviceId","secret","fw","caps","configVersion"}` | Erste Nachricht nach dem Verbinden. Das Gerät erzeugt seine ID und ein 256-Bit-Geheimnis beim ersten Start; der Server speichert nur einen Hash des Geheimnisses. |
| Server → Gerät | `{"type":"pairing","code":"482913"}` | Unbekanntes Gerät: zeigt diesen Code. Codes gelten 10 Minuten und werden erneuert, solange das Gerät wartet. |
| Server → Gerät | `{"type":"config","config":{…}}` | Gekoppelt: Besitzer, Sprache, Weckzeiten, Skin, Nachtmodus, Zeitzone, App-Liste, App-Zeit und, falls vorhanden, eine neuere Firmware. Kommt nach hello und nach jeder Änderung. Das Gerät speichert sie, damit Weckzeiten ohne WLAN funktionieren. |
| Server → Gerät | `{"type":"app","id","version","code"}` | Code einer freigegebenen App, nach jeder Config. |
| Gerät → Server | `{"type":"status","battery","charging"}` | Akku in Prozent, nach hello und bei Änderungen ab 5 Prozentpunkten. |
| Gerät → Server | `{"type":"plugins","safeMode","plugins":[{"name","version","state","error"}]}` | Sicherer Modus und Zustand jedes Plugins, wenn er sich ändert. |
| Server → Gerät | `{"type":"wifi_add","ssid","password"}` / `{"type":"wifi_remove","ssid"}` | WLAN-Profile aus der App, vor der Config. Das Passwort reist nur über diese TLS-Verbindung; der Server hält es mit `TOKEN_KEY` verschlüsselt. |
| Gerät → Server | `{"type":"wifi","profiles":[Namen],"active"}` | Die WLAN-Profile des Weckers (nur Namen, nie Passwörter), nach jeder Config und nach jeder Änderung. |
| Gerät → Server | `{"type":"ring","alarmId","event"}` | `started`, `resumed`, `snoozed`, `dismissed`, `timeout`. Ein einmaliger Wecker wird nach dem Klingeln ausgeschaltet. |
| Server → Gerät | `{"type":"unpaired"}` | Das Gerät vergisst seine Weckzeiten und fragt mit einem neuen `hello` nach einem Code. Kommt beim Trennen, und einmal pro Verbindung an ein Gerät, das der Server nicht kennt, denn es war beim Trennen vielleicht offline. |
| Server → Gerät | `{"type":"error","code":"auth"}` | Falsches Geheimnis, die Verbindung wird geschlossen. |

Koppeln: Der Besitzer tippt den Code in die App. Zehn falsche Codes in 15 Minuten sperren weitere Versuche. Eltern können einen Wecker für ihr Kind koppeln.

WLAN: Ein Wecker merkt sich bis zu 10 Profile und nimmt das zuletzt am Wecker gewählte; er wechselt nie von selbst. Das Board speichert sie AES-256-GCM-verschlüsselt. Der Schlüssel kommt aus der HMAC-Einheit des Chips und einem zufälligen Geheimnis, das der Wecker beim ersten Start einmalig in einen freien eFuse-Schlüsselplatz schreibt. Eine Kopie des Flash-Speichers allein verrät also kein Passwort. Profile kommen am Wecker dazu (Netze in der Nähe, Tastatur mit fünf großen Tasten pro Reihe), mit dem Handy (der Wecker öffnet einen Hotspot, geschützt mit einem Code auf dem Display und als QR-Code; das Handy bekommt eine Einrichtungsseite) oder in der App.

Das Format von `config` ist in `firmware/core/include/sb_config.h` und `server/src/devices.ts` festgelegt. Beide müssen sich zusammen ändern.

## 8. Kinder bauen mit Claude

- Claude-Konten gibt es erst ab 18. Kinder arbeiten über das Konto eines Elternteils mit Claude, und der Elternteil ist dabei.
- `CLAUDE.md` enthält die Regeln für diese Sitzungen: einfache Sprache, nur im eigenen Ordner des Kindes unter `creations/` arbeiten, nie den Kern anfassen, nie nach persönlichen Daten fragen.
- Jede Änderung kommt in einen eigenen Branch. Die CI baut und prüft sie. Der Familien-Admin gibt sie frei, bevor sie auf ein Gerät kommt.
- Ordner in `creations/` tragen den Spitznamen des Kindes, nie den echten Namen.

## 9. Externe Dienste und KI

- **Spotify.** Jedes Mitglied verbindet sein eigenes Spotify-Konto (OAuth, Tokens mit AES-GCM verschlüsselt). Ein Wecker kann eine Playlist auf einem Spotify-Connect-Gerät starten; der Wecker klingelt trotzdem mit seinem eigenen Ton. Der Entwicklungsmodus braucht Premium und erlaubt fünf Konten pro App, das passt für eine Familie. Abspielen auf dem Wecker selbst geht nicht ohne Spotifys Partner-SDK. Siehe `docs/SPOTIFY.de.md`.
- **Claude (Anthropic API).** Mitglieder melden sich nie bei Claude an. Der Server ruft die API mit dem Schlüssel des Maintainers auf. Anthropic erlaubt Produkte für Minderjährige nur mit zusätzlichen Schutzmaßnahmen, deshalb hat SmartBell: einen klaren Hinweis „du sprichst mit einer KI", Inhaltsfilter, einen altersgerechten Systemprompt pro Mitglied, Zeitlimits und Gespräche, die der Familien-Admin einsehen kann.
- **Gemini.** Wird für Kinder nicht genutzt: Die Bedingungen der Gemini API schließen Dienste aus, die sich an unter 18-Jährige richten oder wahrscheinlich von ihnen genutzt werden.
- **Stimme.** Push-to-talk am Wecker, dann Whisper, eine Sicherheitsprüfung mit Llama Guard, Claude, eine zweite Prüfung und optional Text-zu-Sprache, alles über `POST /api/device/voice`. Siehe `docs/AI.de.md`.

## 10. Datenschutz und Sicherheit

- Öffentliche Orte (Projektseite, Galerie, dieses Repository) zeigen nur Spitznamen.
- Kommt eine andere Familie dazu, legt ein Elternteil die Familie an und stimmt bei der Einrichtung zu.
- So wenig Daten wie möglich, Löschung auf Anfrage, Speicherung in der EU, soweit Cloudflare das erlaubt.
- Geheimnisse liegen in GitHub- und Cloudflare-Secrets, nie im Repository.
- Zugangsdaten für externe Dienste werden verschlüsselt gespeichert.

## 11. Hardware

| Rolle | Board | Hinweis |
|---|---|---|
| Prototyp | Waveshare ESP32-S3-Touch-AMOLED-1.43C | 466 × 466 rundes AMOLED, ES8311 Audio, 2 Mikrofone, Akkuanschluss. Keine RTC und kein Bewegungssensor angegeben. Lautsprecher wird per MX1.25 angeschlossen. |
| Ziel | Waveshare ESP32-S3-Touch-AMOLED-1.75C | Zusätzlich RTC, Bewegungssensor (umdrehen = Snooze), eingebauter Lautsprecher, 32 MB Flash. |
| Später | Günstigere Boards | Nur Skins und Skript-Apps. |

Alles, was vom Board abhängt, liegt in `firmware/boards/<board>/`. Ein neues Board heißt: einen Board-Ordner hinzufügen, nicht den Kern ändern.

## 12. Aufbau des Repositorys

```
firmware/        Firmware, reines C
  core/          der geschützte Kern: Zeit, Weckzeiten, Klingeln, Konfiguration, Geräteoberfläche
  boards/        ein Ordner pro unterstütztem Board
  sim/           das „Board" für den Browser-Simulator (WebAssembly)
  tests/         Tests für den Kern auf dem Rechner
server/          Cloudflare Worker, Datenbankschema
app/             PWA für iPhone und iPad
website/         Projektseite und öffentliche Galerie
sdk/             Skin-Schema, Skript-Schnittstelle, Plugin-Header
plugins/         Plugins, von der CI gebaut und signiert
creations/       Skins und Apps der Kinder, ein Ordner pro Spitzname
docs/            Architektur, Fahrplan, Anleitungen
```

## 13. Offene Entscheidungen

| Entscheidung | Wann |
|---|---|
| Spotify-Wiedergabe auf dem Gerät | In Meilenstein 8 entschieden: Spotify Connect, nicht auf dem Wecker (`docs/SPOTIFY.de.md`) |
| Anbieter für Spracherkennung und Sprachausgabe | Meilenstein 9 |
| Freigabeprozess für öffentliche Inhalte, wenn andere Familien dazukommen | Vor der ersten anderen Familie |
| Lizenz für dieses Repository | Bevor die Projektseite online geht |
