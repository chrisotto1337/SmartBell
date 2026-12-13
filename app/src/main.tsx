import "@fontsource-variable/lexend";
import "./styles.css";
import { render } from "preact";
import { useEffect, useState } from "preact/hooks";
import { api, ApiError, type Me } from "./api";
import { setLocale, t } from "./i18n";
import { route } from "./router";
import { InviteScreen, LoginScreen, SetupScreen } from "./screens/auth";
import { FamilyScreen } from "./screens/family";
import { HomeScreen } from "./screens/home";
import { SpotifyScreen } from "./screens/spotify";
import { AiScreen } from "./screens/ai";
import { DeviceScreen } from "./screens/device";
import { PairScreen } from "./screens/pair";
import { PlatformScreen } from "./screens/platform";
import { AppEditor } from "./screens/app-editor";
import { AppsScreen } from "./screens/apps";
import { SkinEditor } from "./screens/skin-editor";
import { SkinsScreen } from "./screens/skins";
import { Screen } from "./ui";

type Session = { status: "loading" } | { status: "out"; setupNeeded: boolean } | { status: "in"; me: Me };

function App() {
  const [session, setSession] = useState<Session>({ status: "loading" });

  async function refresh() {
    try {
      const me = await api.me();
      setLocale(me.member.locale);
      setSession({ status: "in", me });
    } catch (e) {
      if (!(e instanceof ApiError && e.status === 401)) console.error(e);
      const { needed } = await api.setupNeeded().catch(() => ({ needed: false }));
      setSession({ status: "out", setupNeeded: needed });
    }
  }
  useEffect(() => void refresh(), []);

  const r = route.value;
  if (r.name === "invite") return <InviteScreen token={r.token} onSignedIn={refresh} />;
  if (session.status === "loading") {
    return (
      <Screen narrow>
        <p class="quiet">{t("app.loading")}</p>
      </Screen>
    );
  }
  if (session.status === "out") {
    return session.setupNeeded || r.name === "setup" ? <SetupScreen /> : <LoginScreen onSignedIn={refresh} />;
  }
  const { me } = session;
  if (r.name === "family" && me.member.role === "admin") return <FamilyScreen me={me} />;
  if (r.name === "platform" && me.member.isMaintainer) return <PlatformScreen />;
  if (r.name === "pair") return <PairScreen memberId={r.memberId} />;
  if (r.name === "device") return <DeviceScreen id={r.id} isAdmin={me.member.role === "admin"} meId={me.member.id} />;
  if (r.name === "apps") return <AppsScreen deviceId={r.deviceId} />;
  if (r.name === "app") return <AppEditor key={r.id ?? `new-${r.example}`} id={r.id} example={r.example} me={me} />;
  if (r.name === "ai") return <AiScreen key={r.memberId} memberId={r.memberId} />;
  if (r.name === "spotify") return <SpotifyScreen result={r.result} />;
  if (r.name === "skins") return <SkinsScreen deviceId={r.deviceId} />;
  if (r.name === "skin") return <SkinEditor key={r.id ?? `new-${r.preset}`} id={r.id} presetId={r.preset} me={me} />;
  return <HomeScreen me={me} onSignedOut={refresh} />;
}

setLocale(null);
render(<App />, document.getElementById("app")!);

if ("serviceWorker" in navigator && import.meta.env.PROD) {
  navigator.serviceWorker.register("/sw.js").catch(() => {});
}
