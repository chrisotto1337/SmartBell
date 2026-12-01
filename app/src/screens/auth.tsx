import { browserSupportsWebAuthn } from "@simplewebauthn/browser";
import { useEffect, useState } from "preact/hooks";
import { api, ApiError } from "../api";
import { formatDate, t } from "../i18n";
import { go } from "../router";
import { Dial, Field, Notice, Screen, useAction } from "../ui";

export function LoginScreen({ onSignedIn }: { onSignedIn: () => void }) {
  const { busy, error, run, setError } = useAction();
  return (
    <Screen narrow>
      <Dial />
      <h1>{t("login.title")}</h1>
      <p class="lead">{t("login.text")}</p>
      <button
        class="primary"
        disabled={busy}
        onClick={() => {
          if (!browserSupportsWebAuthn()) return setError(new ApiError(0, "unsupported"));
          run(async () => {
            await api.login();
            onSignedIn();
          });
        }}
      >
        {t("login.button")}
      </button>
      <Notice error={error} />
      <p class="quiet">{t("login.noAccount")}</p>
      <a href="/welcome/" class="quiet">{t("login.about")}</a>
    </Screen>
  );
}

type InviteState =
  | { status: "loading" }
  | { status: "valid"; nickname: string; familyName: string; expiresAt: number }
  | { status: "invalid" | "used" | "expired" };

export function InviteScreen({ token, onSignedIn }: { token: string; onSignedIn: () => void }) {
  const [state, setState] = useState<InviteState>({ status: "loading" });
  const { busy, error, run, setError } = useAction();

  useEffect(() => {
    api
      .invitation(token)
      .then((info) => setState({ status: "valid", ...info }))
      .catch((e) => {
        const code = e instanceof ApiError ? e.code.replace("invitation_", "") : "invalid";
        setState({ status: code === "used" || code === "expired" ? code : "invalid" });
      });
  }, [token]);

  if (state.status === "loading") return <Screen narrow><p class="quiet">{t("app.loading")}</p></Screen>;

  if (state.status !== "valid") {
    return (
      <Screen narrow>
        <Dial />
        <p class="lead">{t(`invite.${state.status}`)}</p>
        <button class="secondary" onClick={() => go("/")}>{t("invite.toLogin")}</button>
      </Screen>
    );
  }

  return (
    <Screen narrow>
      <Dial />
      <h1>{t("invite.title", { nickname: state.nickname })}</h1>
      <p class="lead">{t("invite.text", { family: state.familyName })}</p>
      <button
        class="primary"
        disabled={busy}
        onClick={() => {
          if (!browserSupportsWebAuthn()) return setError(new ApiError(0, "unsupported"));
          run(async () => {
            await api.acceptInvitation(token);
            go("/");
            onSignedIn();
          });
        }}
      >
        {t("invite.button")}
      </button>
      <Notice error={error} />
      <p class="quiet">{t("invite.expires", { date: formatDate(state.expiresAt) })}</p>
    </Screen>
  );
}

export function SetupScreen() {
  const { busy, error, run } = useAction();
  const [token, setToken] = useState("");
  const [familyName, setFamilyName] = useState("");
  const [nickname, setNickname] = useState("");
  return (
    <Screen narrow>
      <h1>{t("setup.title")}</h1>
      <p class="lead">{t("setup.text")}</p>
      <form
        class="form"
        onSubmit={(e) => {
          e.preventDefault();
          run(async () => {
            const { inviteToken } = await api.setup(token.trim(), familyName, nickname);
            go(`/invite/${inviteToken}`);
          });
        }}
      >
        <Field label={t("setup.token")} hint={t("setup.tokenHint")}>
          {(p) => <input {...p} type="password" autocomplete="off" required value={token} onInput={(e) => setToken(e.currentTarget.value)} />}
        </Field>
        <Field label={t("setup.family")}>
          {(p) => <input {...p} required maxLength={60} value={familyName} onInput={(e) => setFamilyName(e.currentTarget.value)} />}
        </Field>
        <Field label={t("setup.nickname")}>
          {(p) => <input {...p} required minLength={2} maxLength={24} autocomplete="nickname" value={nickname} onInput={(e) => setNickname(e.currentTarget.value)} />}
        </Field>
        <button class="primary" disabled={busy}>{t("setup.button")}</button>
        <Notice error={error} />
      </form>
    </Screen>
  );
}
