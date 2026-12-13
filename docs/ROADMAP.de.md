# SmartBell Fahrplan

> English version: [ROADMAP.md](ROADMAP.md)

Meilensteine 1 bis 5 brauchen keine Hardware. Jeder Meilenstein hat ein klares „fertig, wenn".

## Ohne Hardware

### M1 Fundament (gebaut)
Aufbau des Repositorys, CI, Server auf Cloudflare mit Datenbank, Familien, Mitglieder und Einladungen, Anmeldung mit Passkeys, Admin-Ansicht, Grundgerüst der App auf Deutsch und Englisch. Ausgerollt über GitHub.

**Fertig, wenn:** der Familien-Admin die Familie anlegt, drei Mitglieder einlädt und sich jedes mit Face ID auf seinem eigenen iPhone oder iPad anmeldet und nur sein eigenes Profil sieht.

### M2 Simulator und Wecker-Kern (gebaut)
Die Geräteoberfläche (rund, 466 × 466) läuft im Browser. Der Simulator wird wie ein echtes Gerät mit einem Code gekoppelt. Weckzeiten pro Wochentag, eingestellt in der App.

**Fertig, wenn:** ein Mitglied in der App eine Weckzeit einstellt und sein Simulator zu dieser Zeit klingelt.

### M3 Skins (gebaut)
Skin-Format für runde und eckige Displays, private und öffentliche Skins, Teilen, Vorschau in der App.

**Fertig, wenn:** ein Mitglied einen Skin erstellt, ihn auf seinem Simulator nutzt und ein anderes Mitglied ihn nach Freigabe durch den Maintainer installieren kann.

### M4 Skript-Apps (gebaut)
Abgeschottete Skript-Laufzeit, Schnittstelle zum Kern, Rechte, Regeln für Claude in Sitzungen mit Kindern, Freigabe durch den Familien-Admin. Entscheidung über die Skriptsprache.

**Fertig, wenn:** ein Kind gemeinsam mit Claude eine kleine App baut, ohne selbst Code zu schreiben, und sie nach Freigabe auf seinem Simulator läuft.

### M5 Projektseite und Galerie (gebaut)
Projektseite, die SmartBell beschreibt, mit einer Galerie öffentlicher Skins und Apps (nur Spitznamen).

**Fertig, wenn:** die Seite online ist und die öffentlichen Skins und Apps vom Server zeigt.

## Mit Hardware

### M6 Firmware auf dem Prototyp-Board (gebaut, noch nicht auf Hardware getestet)
Kern-Firmware auf dem Waveshare 1.43C: Board-Schicht, Koppeln, Alarm ohne WLAN, Nachtmodus, Akku, Updates über WLAN mit automatischem Rückfall.

**Fertig, wenn:** das Board eine Woche lang zuverlässig weckt, auch nach einem WLAN-Ausfall, und ein Update von GitHub erhält.

**Gebaut:** Board-Schicht in `firmware/boards/waveshare-1.43c/` (kompiliert in der CI), Nachtmodus und Akku in Kern, Server und App, Firmware-Releases aus GitHub-Tags mit Update-Angebot vom Server. **Noch offen:** das erste Board. Pins und Akku-Teiler müssen geprüft werden, siehe Board-README.

### M7 Plugins (gebaut, noch nicht auf Hardware getestet)
Plugin-Lader mit `elf_loader`, Signatur in der CI, Freigabe durch den Admin, Notfallmodus.

**Fertig, wenn:** ein signiertes Plugin nach Freigabe installiert wird und ein absichtlich fehlerhaftes Plugin den Alarm nicht stoppt.

**Gebaut:** Plugin-Schnittstelle und sicherer Modus im Kern (Host-Tests), ELF-Loader mit Signaturprüfung auf dem Board (kompiliert in der CI), Signieren in der CI, Katalog, Freigabe pro Wecker und Status in Server und App, zwei Beispiel-Plugins (Nachtlicht, Absturz-Test). **Noch offen:** der Lauf auf dem ersten Board.

### M8 Spotify (gebaut)
Spotify-Konten pro Mitglied verknüpfen, mit einer Playlist wecken. Wiedergabe direkt auf dem Gerät prüfen.

**Gebaut:** Spotify-Anmeldung pro Mitglied mit verschlüsselten Tokens, Playlist und Lautsprecher pro Wecker, Wiedergabe startet beim Klingeln und pausiert beim Schlummern, Fehler erscheinen in der App. Wiedergabe auf dem Wecker selbst: geht nicht ohne Spotifys Partner-SDK, siehe `docs/SPOTIFY.de.md`. **Noch offen:** eine echte Spotify-App (braucht Premium), getestet wurde gegen einen Spotify-Ersatz.

### M9 Mit der KI sprechen (gebaut)
Sprachweg mit Claude, KI-Profil pro Mitglied, Schutzmaßnahmen für Minderjährige.

**Gebaut:** Push-to-talk am Wecker (Kern, Simulator, Board), Server-Kette (Whisper, Llama Guard davor und danach, Claude, optionale Stimme), KI-Profil pro Mitglied, eingestellt von einem Familien-Admin (an/aus, Altersgruppe, Fragen pro Tag, Ruhezeit, Notiz), KI-Hinweis, Gespräche 30 Tage für Eltern sichtbar. Siehe `docs/AI.de.md`. **Noch offen:** ein Lauf mit echten Modellen (braucht den Anthropic-Schlüssel und Workers AI) und das Mikrofon auf dem ersten Board.

## Später
- Andere Familien und Freunde kommen dazu, SmartBell als Geburtstagsgeschenk
- Ziel-Board Waveshare 1.75C (RTC, Bewegungssensor, eingebauter Lautsprecher)
- Günstigere Hardware nur mit Skins und Skript-Apps
- Aus dem Stromsparmodus "Schlafen" aufwachen, wenn man den Wecker hochhebt (Bewegungssensor am 1.75C)
