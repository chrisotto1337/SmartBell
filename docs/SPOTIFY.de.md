# Spotify

> English version: [SPOTIFY.md](SPOTIFY.md)

Jedes Mitglied verbindet sein eigenes Spotify-Konto. Ein Wecker kann eine Playlist haben: Wenn er zu klingeln beginnt, sagt der Server Spotify, sie auf einem Spotify-Connect-Gerät abzuspielen (Lautsprecher, iPad, Handy). Schlummern pausiert sie, das nächste Klingeln spielt weiter. Der Wecker klingelt immer zusätzlich mit seinem eigenen Ton, damit ein ausgeschalteter Lautsprecher oder eine Spotify-Störung nie Verschlafen bedeutet.

## Warum nicht auf dem Wecker selbst

Spotify direkt auf dem ESP32 abzuspielen bräuchte Spotifys Embedded-SDK, das nur kommerzielle Hardware-Partner bekommen. Inoffizielle Player verstoßen gegen Spotifys Bedingungen. Deshalb nutzt SmartBell Spotify Connect: Der Wecker bestimmt wann, ein Spotify-Gerät spielt. Das kann sich ändern, falls Spotify die Wiedergabe auf eigener Hardware öffnet.

## Grenzen von Spotifys Entwicklungsmodus (Stand 2026)

- Der Besitzer der Spotify-App braucht **Premium**, sonst hört die App auf zu funktionieren. Wiedergabe starten braucht auch beim verbundenen Konto Premium.
- Höchstens **fünf** Spotify-Konten pro App, jedes von Hand im Spotify-Dashboard eingetragen. Das passt für eine Familie. Andere Familien brauchen ihre eigene Spotify-App.
- Nur für persönliche, nicht kommerzielle Nutzung.

## Einrichten (Maintainer)

1. Das [Spotify-Developer-Dashboard](https://developer.spotify.com/dashboard) mit deinem Premium-Konto öffnen und eine App anlegen. API: **Web API**.
2. Redirect-URI: `https://<deine SmartBell-Adresse>/api/spotify/callback`. Für lokale Tests akzeptiert Spotify `http://127.0.0.1:8787/api/spotify/callback` (nicht `localhost`).
3. Unter **User Management** die Spotify-Konten der Familie eintragen (Name und E-Mail), höchstens fünf.
4. GitHub-Secrets anlegen: `SPOTIFY_CLIENT_ID`, `SPOTIFY_CLIENT_SECRET` und `SMARTBELL_TOKEN_KEY` mit 32 zufälligen Bytes als Base64 (`openssl rand -base64 32`). Der Token-Schlüssel verschlüsselt alle gespeicherten Anmeldungen; ändert er sich, verbinden alle Spotify neu.
5. Ausrollen. In der App: **Spotify → Mit Spotify verbinden**, dann pro Wecker eine Playlist wählen.

## Datenschutz

- Tokens werden vor dem Speichern mit AES-GCM verschlüsselt. SmartBell fragt nur nach Wiedergabesteuerung und den Playlists des Mitglieds.
- Eltern sehen, ob ein Kind Spotify verbunden hat, und können es trennen. Sonst sieht es niemand.
