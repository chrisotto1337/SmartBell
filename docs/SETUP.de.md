# SmartBell einrichten

> English version: [SETUP.md](SETUP.md)

SmartBell rollt sich selbst von GitHub zu Cloudflare aus. Das richtest du nur einmal ein.

**Unter Windows erledigt ein Skript die Schritte 1 bis 3:** `scripts/smartbell-server.ps1` meldet dich bei GitHub an, öffnet Cloudflares Schlüssel-Seite fertig ausgefüllt (du klickst nur auf Erstellen und kopierst den Schlüssel), speichert die Secrets, mergt nach Rückfrage die offenen Pull Requests, wartet auf das Ausrollen und kann danach den Wecker mit der Serveradresse neu aufspielen (mit `firmware/tools/smartbell-windows.ps1` im selben Ordner):

```powershell
powershell -ExecutionPolicy Bypass -File .\smartbell-server.ps1
```

Den Einrichtungscode für Schritt 4 legt es als `SmartBell-Einrichtungscode.txt` auf den Desktop.

## 1. Cloudflare-API-Token

Im Cloudflare-Dashboard: **My Profile → API Tokens → Create Token**.

Nimm die Vorlage **Edit Cloudflare Workers** und füge eine Berechtigung hinzu:

| Bereich | Berechtigung | Zugriff |
|---|---|---|
| Account | D1 | Edit |

Beschränke den Token auf dein Konto und erstelle ihn. Kopier ihn sofort, Cloudflare zeigt ihn nur einmal.

Deine **Account ID** steht rechts in der Übersicht von Workers & Pages.

## 2. GitHub-Secrets

In diesem Repository: **Settings → Secrets and variables → Actions → New repository secret**.

| Name | Wert |
|---|---|
| `CLOUDFLARE_API_TOKEN` | der Token aus Schritt 1 |
| `CLOUDFLARE_ACCOUNT_ID` | deine Account ID |
| `SMARTBELL_SETUP_TOKEN` | ein langes, zufälliges Passwort, das du dir ausdenkst, zum Beispiel aus deinem Passwort-Manager |

Der Einrichtungscode wird nur einmal gebraucht, um die erste Familie anzulegen. Danach ist die Einrichtung automatisch abgeschaltet.

## 3. Ausrollen

Führe einen Pull Request in `main` zusammen (oder starte den Workflow neu). Der Job **Deploy to Cloudflare**:

1. legt beim ersten Mal die Datenbank an, gespeichert in der EU,
2. spielt Änderungen an der Datenbank ein,
3. rollt Server und App aus,
4. speichert den Einrichtungscode als Cloudflare-Secret.

Im Log des Jobs steht die Adresse, meistens `https://smartbell.<deine-subdomain>.workers.dev`.

## 4. Erste Familie

1. Öffne die Adresse auf deinem iPhone. SmartBell zeigt **SmartBell einrichten**.
2. Gib den Einrichtungscode, einen Familiennamen und deinen Spitznamen ein.
3. Tippe auf **Zugang anlegen** und bestätige mit Face ID.
4. In Safari: **Teilen → Zum Home-Bildschirm**. Ab dann öffnet sich SmartBell wie eine App.
5. **Familie verwalten → Jemanden einladen**: eine Einladung pro Kind. Öffne den Link oder scanne den QR-Code auf seinem iPhone oder iPad.

## 5. Plugins (optional)

Plugins werden mit deinem eigenen Schlüssel unterschrieben, damit nur Plugins von dir auf den Weckern laufen.

1. Auf deinem Rechner, in diesem Repository: `node plugins/tools/keygen.mjs`.
2. `plugins/public-key.txt` committen (der öffentliche Teil, nicht geheim). Die Wecker brauchen eine Firmware, die nach diesem Commit gebaut wurde.
3. Den ausgegebenen privaten Schlüssel als GitHub-Secret `SMARTBELL_PLUGIN_KEY` speichern. Nirgends sonst im Repository ablegen.
4. Ein Plugin mit einem Tag veröffentlichen, zum Beispiel `plugin-nightlight-v1.0.0`. Dann in der App: **Plattform → Erweiterungen → Neue Versionen von GitHub holen**.

Details: `plugins/README.de.md`.

## 6. Spotify (optional)

Siehe `docs/SPOTIFY.de.md`: eine Spotify-App mit Premium, dann die GitHub-Secrets `SPOTIFY_CLIENT_ID`, `SPOTIFY_CLIENT_SECRET` und `SMARTBELL_TOKEN_KEY`.

## 7. WLAN aus der App (optional)

WLAN lässt sich immer am Wecker selbst einrichten. Damit WLAN-Profile auch in der App hinzukommen, braucht der Server das GitHub-Secret `SMARTBELL_TOKEN_KEY` (32 zufällige Bytes als Base64, `openssl rand -base64 32`), denselben Schlüssel wie Spotify. Er verschlüsselt die Passwörter auf dem Server.

## 8. Mit Claude reden (optional)

Siehe `docs/AI.de.md`: das GitHub-Secret `ANTHROPIC_API_KEY` und die Berechtigung Workers AI am Cloudflare-API-Token. Es bleibt für jedes Mitglied aus, bis ein Familien-Admin es einschaltet.

## Gut zu wissen

- **Passkeys gehören zur Adresse.** Ziehst du SmartBell später auf eine eigene Domain um, braucht jeder einmal eine neue Einladung. Wenn du eine eigene Domain willst, richtest du sie am besten ein, bevor du die Kinder einlädst.
- **iPhone oder iPad verloren:** In **Familie verwalten** auf **Überall abmelden** tippen, dann **Neue Einladung**.
- **Lokale Entwicklung:** siehe `CLAUDE.md`.
