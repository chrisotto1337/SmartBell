import { useState } from "preact/hooks";
import { api } from "../api";
import { t } from "../i18n";
import { go } from "../router";
import { Field, Notice, Screen, useAction } from "../ui";

export function PairScreen({ memberId }: { memberId: string | null }) {
  const [code, setCode] = useState("");
  const [name, setName] = useState("SmartBell");
  const { busy, error, run } = useAction();

  return (
    <Screen>
      <a href="#/" class="back">{t("family.back")}</a>
      <h1>{t("pair.title")}</h1>
      <p class="lead">{t("pair.text")}</p>
      <form
        class="form"
        onSubmit={(e) => {
          e.preventDefault();
          run(async () => {
            const { device } = await api.pair(code, name.trim() || "SmartBell", memberId ?? undefined);
            go(`/device/${device.id}`);
          });
        }}
      >
        <Field label={t("pair.code")}>
          {(p) => (
            <input
              {...p}
              class="code-input"
              inputMode="numeric"
              autocomplete="one-time-code"
              pattern="[0-9 ]{6,7}"
              maxLength={7}
              required
              value={code}
              onInput={(e) => setCode(e.currentTarget.value.replace(/[^0-9]/g, ""))}
            />
          )}
        </Field>
        <Field label={t("pair.name")} hint={t("pair.nameHint")}>
          {(p) => <input {...p} required maxLength={40} value={name} onInput={(e) => setName(e.currentTarget.value)} />}
        </Field>
        <button class="primary" disabled={busy || code.length !== 6}>
          {t("pair.button")}
        </button>
        <Notice error={error} />
      </form>
      <a href="/sim/" target="_blank" rel="noopener" class="quiet">
        {t("pair.simulator")}
      </a>
    </Screen>
  );
}
