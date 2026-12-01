import "@fontsource-variable/lexend";
import "./welcome.css";
import { render } from "preact";
import { useEffect, useState } from "preact/hooks";
import { DEFAULT_THEME, type Theme } from "../../../sdk/skin.js";
import { setLocale, locale } from "../i18n";
import { LivePreview, SkinThumb } from "../skin-preview";

const TEXT = {
  de: {
    tagline: "Ein Wecker, den Kinder zu ihrem eigenen machen.",
    intro:
      "SmartBell ist ein runder Wecker mit eigener App. Kinder gestalten sein Aussehen und bauen kleine Apps zusammen mit Claude, ohne selbst programmieren zu müssen. Eins ändert sich dabei nie: Der Wecker klingelt.",
    open: "Zur App",
    gallery: "Galerie ansehen",
    howTitle: "So funktioniert es",
    how: [
      ["Verbinden", "Der Wecker zeigt einen Code mit sechs Ziffern. Das Kind tippt ihn auf seinem iPhone oder iPad ein, angemeldet wird mit Face ID."],
      ["Gestalten", "Farben, Muster und Schrift aussuchen. Die Vorschau zeigt den echten Wecker, so wie er auf dem Nachttisch aussieht."],
      ["Bauen", "Eine Idee beschreiben, Claude schreibt die kleine App dazu. Mama oder Papa schauen sie an und geben sie frei."],
    ],
    safeTitle: "Gebaut für Kinder",
    safe: [
      "Der Weckalarm ist geschützt. Keine App und kein Skin kann ihn stoppen, und ohne WLAN klingelt er trotzdem.",
      "Öffentlich sind nur Spitznamen. Keine echten Namen, keine Fotos, keine Adressen.",
      "Eltern geben Apps frei, bevor sie auf dem Wecker laufen. Apps können nichts ins Internet schicken.",
      "Was für alle geteilt wird, prüft vorher ein Erwachsener. Skins müssen gut lesbar sein.",
    ],
    galleryTitle: "Galerie",
    galleryIntro: "Skins und Apps, die Kinder gebaut und für alle freigegeben haben. Tippe auf einen Skin oder eine App, um sie oben am Wecker auszuprobieren.",
    skins: "Skins",
    apps: "Apps",
    by: "von",
    tryIt: "Ausprobieren",
    empty: "Noch nichts freigegeben. Bald gibt es hier mehr zu sehen.",
    hardwareTitle: "Hardware und Code",
    hardware:
      "SmartBell läuft auf einem ESP32-S3 mit rundem AMOLED-Display (Waveshare 1,43\" und 1,75\"). Der Code ist offen auf GitHub, die Firmware ist reines C, der Server läuft auf Cloudflare.",
    github: "Code auf GitHub",
    footer: "SmartBell ist ein Familienprojekt. Kinder melden sich nur über eine Einladung ihrer Eltern an.",
  },
  en: {
    tagline: "An alarm clock that kids make their own.",
    intro:
      "SmartBell is a round alarm clock with its own app. Kids design how it looks and build small apps together with Claude, without having to program. One thing never changes: the alarm rings.",
    open: "Open the app",
    gallery: "See the gallery",
    howTitle: "How it works",
    how: [
      ["Connect", "The clock shows a six-digit code. The kid types it in on their iPhone or iPad and signs in with Face ID."],
      ["Design", "Pick colors, a pattern and a typeface. The preview shows the real clock, exactly as it looks on the bedside table."],
      ["Build", "Describe an idea, Claude writes the small app for it. A parent looks at it and approves it."],
    ],
    safeTitle: "Built for kids",
    safe: [
      "The alarm is protected. No app and no skin can stop it, and it rings without Wi-Fi too.",
      "Only nicknames are public. No real names, no photos, no addresses.",
      "Parents approve apps before they run on the clock. Apps cannot send anything to the internet.",
      "Anything shared with everyone is checked by a grown-up first. Skins must be easy to read.",
    ],
    galleryTitle: "Gallery",
    galleryIntro: "Skins and apps that kids built and shared with everyone. Tap a skin or an app to try it on the clock at the top.",
    skins: "Skins",
    apps: "Apps",
    by: "by",
    tryIt: "Try it",
    empty: "Nothing shared yet. More to see here soon.",
    hardwareTitle: "Hardware and code",
    hardware:
      "SmartBell runs on an ESP32-S3 with a round AMOLED display (Waveshare 1.43\" and 1.75\"). The code is open on GitHub, the firmware is plain C, the server runs on Cloudflare.",
    github: "Code on GitHub",
    footer: "SmartBell is a family project. Kids only sign in through an invitation from their parents.",
  },
};

interface Gallery {
  skins: { id: string; name: string; author: string; theme: Theme }[];
  apps: { id: string; name: string; author: string; description: string; code: string }[];
}

function Site() {
  const lang = locale.value;
  const T = TEXT[lang];
  const [gallery, setGallery] = useState<Gallery>({ skins: [], apps: [] });
  const [theme, setTheme] = useState<Theme>(DEFAULT_THEME as Theme);
  const [app, setApp] = useState<string | undefined>(undefined);

  useEffect(() => {
    fetch("/api/public/gallery")
      .then((r) => r.json())
      .then(setGallery)
      .catch(() => {});
  }, []);

  const showOnClock = (next: { theme?: Theme; app?: string }) => {
    if (next.theme) setTheme(next.theme);
    setApp(next.app);
    document.getElementById("top")?.scrollIntoView({ behavior: "smooth" });
  };

  return (
    <>
      <header class="bar">
        <span class="brand">SmartBell</span>
        <div class="lang" role="group" aria-label="Language">
          {(["de", "en"] as const).map((l) => (
            <button key={l} aria-pressed={lang === l} onClick={() => setLocale(l)}>
              {l.toUpperCase()}
            </button>
          ))}
        </div>
      </header>

      <main>
        <section class="hero" id="top">
          <div class="hero-text">
            <h1>{T.tagline}</h1>
            <p class="intro">{T.intro}</p>
            <div class="ctas">
              <a class="cta primary" href="/">{T.open}</a>
              <a class="cta" href="#gallery">{T.gallery}</a>
            </div>
          </div>
          <div class="hero-clock">
            <LivePreview theme={theme} owner="Blitz" ringing={false} app={app} />
          </div>
        </section>

        <section class="how">
          <h2>{T.howTitle}</h2>
          <ol>
            {T.how.map(([title, text]) => (
              <li key={title}>
                <h3>{title}</h3>
                <p>{text}</p>
              </li>
            ))}
          </ol>
        </section>

        <section class="safe">
          <h2>{T.safeTitle}</h2>
          <ul>
            {T.safe.map((s) => (
              <li key={s}>{s}</li>
            ))}
          </ul>
        </section>

        <section class="gallery" id="gallery">
          <h2>{T.galleryTitle}</h2>
          <p class="lead">{T.galleryIntro}</p>
          {gallery.skins.length === 0 && gallery.apps.length === 0 && <p class="muted">{T.empty}</p>}
          {gallery.skins.length > 0 && (
            <>
              <h3>{T.skins}</h3>
              <ul class="skins">
                {gallery.skins.map((s) => (
                  <li key={s.id}>
                    <button onClick={() => showOnClock({ theme: s.theme })}>
                      <SkinThumb theme={s.theme} size={112} />
                      <strong>{s.name}</strong>
                      <span class="muted">{T.by} {s.author}</span>
                    </button>
                  </li>
                ))}
              </ul>
            </>
          )}
          {gallery.apps.length > 0 && (
            <>
              <h3>{T.apps}</h3>
              <ul class="apps">
                {gallery.apps.map((a) => (
                  <li key={a.id}>
                    <div>
                      <strong>{a.name}</strong>
                      <span class="muted"> {T.by} {a.author}</span>
                      {a.description && <p>{a.description}</p>}
                    </div>
                    <button class="cta" onClick={() => showOnClock({ app: a.code })}>
                      {T.tryIt}
                    </button>
                  </li>
                ))}
              </ul>
            </>
          )}
        </section>

        <section class="hardware">
          <h2>{T.hardwareTitle}</h2>
          <p>{T.hardware}</p>
          <a class="cta" href="https://github.com/chrisotto1337/SmartBell" rel="noopener">{T.github}</a>
        </section>
      </main>

      <footer>
        <p>{T.footer}</p>
      </footer>
    </>
  );
}

setLocale(null);
render(<Site />, document.getElementById("site")!);
