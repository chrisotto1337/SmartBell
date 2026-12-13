import { useEffect, useState } from "preact/hooks";
import { api, type Locale, type Me, type Passkey } from "../api";
import { formatDate, locale, setLocale, t } from "../i18n";
import { go } from "../router";
import { Avatar, Dial, Notice, Screen, useAction } from "../ui";
import { ClockList } from "./clocks";

function greeting(nickname: string): string {
  const hour = new Date().getHours();
  const key =
    hour < 5 ? "home.greeting.day" : hour < 11 ? "home.greeting.morning" : hour < 18 ? "home.greeting.day" : "home.greeting.evening";
  return t(key, { nickname });
}

export function HomeScreen({ me, onSignedOut }: { me: Me; onSignedOut: () => void }) {
  const [passkeys, setPasskeys] = useState<Passkey[]>([]);
  const { error, run } = useAction();

  const load = () => api.passkeys().then((r) => setPasskeys(r.passkeys));
  useEffect(() => void load(), []);

  const { member } = me;
  return (
    <Screen>
      <header class="home-head">
        <Dial />
        <h1>{greeting(member.nickname)}</h1>
      </header>

      {(member.role === "admin" || member.isMaintainer) && (
        <nav class="links">
          {member.role === "admin" && (
            <a href="#/family" class="link-row">
              <span>{t("home.family")}</span>
              <span class="quiet">{me.family?.name}</span>
            </a>
          )}
          {member.isMaintainer && (
            <a href="#/platform" class="link-row">
              <span>{t("home.platform")}</span>
            </a>
          )}
        </nav>
      )}

      <section>
        <h2>{t("clocks.title")}</h2>
        <ClockList nickname={member.nickname} own />
      </section>

      <nav class="links">
        <a href="#/skins" class="link-row">
          <span>{t("skins.link")}</span>
        </a>
        <a href="#/apps" class="link-row">
          <span>{t("apps.link")}</span>
        </a>
        <a href="#/spotify" class="link-row">
          <span>{t("spotify.link")}</span>
        </a>
        <a href={`#/ai/${member.id}`} class="link-row">
          <span>{t("ai.link")}</span>
        </a>
      </nav>

      <section>
        <h2>{t("home.profile")}</h2>
        <div class="profile-row">
          <Avatar nickname={member.nickname} size={56} />
          <div>
            <strong>{member.nickname}</strong>
            <div class="quiet">{member.role === "admin" ? t("family.roleAdmin") : t("family.roleMember")}</div>
          </div>
        </div>

        <fieldset class="segmented">
          <legend>{t("home.language")}</legend>
          {(["de", "en"] as Locale[]).map((code) => (
            <label key={code}>
              <input
                type="radio"
                name="locale"
                checked={locale.value === code}
                onChange={() =>
                  run(async () => {
                    setLocale(code);
                    await api.setLocale(code);
                  })
                }
              />
              <span>{code === "de" ? "Deutsch" : "English"}</span>
            </label>
          ))}
        </fieldset>
      </section>

      <section>
        <h2>{t("home.devices")}</h2>
        <p class="quiet">{t("home.devicesHint")}</p>
        <ul class="rows">
          {passkeys.map((p) => (
            <li key={p.id} class="row">
              <div>
                <strong>{p.label ?? "Passkey"}</strong>
                <div class="quiet">{t("home.deviceAdded", { date: formatDate(p.createdAt) })}</div>
              </div>
              {passkeys.length > 1 && (
                <button
                  class="text danger"
                  onClick={() =>
                    confirm(t("home.deviceRemoveConfirm")) &&
                    run(async () => {
                      await api.removePasskey(p.id);
                      await load();
                    })
                  }
                >
                  {t("home.deviceRemove")}
                </button>
              )}
            </li>
          ))}
        </ul>
        <Notice error={error} />
      </section>

      <button
        class="secondary"
        onClick={() =>
          run(async () => {
            await api.logout();
            go("/");
            onSignedOut();
          })
        }
      >
        {t("home.logout")}
      </button>
    </Screen>
  );
}
