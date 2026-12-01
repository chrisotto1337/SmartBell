import { useEffect, useState } from "preact/hooks";
import { DEFAULT_THEME, type Theme } from "../../../sdk/skin.js";
import dice from "../../../sdk/apps/dice.lua?raw";
import sleepCountdown from "../../../sdk/apps/sleep-countdown.lua?raw";
import toothbrush from "../../../sdk/apps/toothbrush.lua?raw";
import { api, type Device, type Me, type ScriptApp, type Visibility } from "../api";
import { t } from "../i18n";
import { go } from "../router";
import { LivePreview } from "../skin-preview";
import { Field, Notice, Screen, useAction } from "../ui";
import { appStatus } from "./apps";

const EXAMPLES = [
  { id: "dice", name: { de: "Würfel", en: "Dice" }, description: { de: "Tippen zum Würfeln", en: "Tap to roll" }, code: dice },
  {
    id: "sleep",
    name: { de: "Schlaf-Countdown", en: "Sleep countdown" },
    description: { de: "Wie lange noch bis zum Wecker", en: "How long until the alarm" },
    code: sleepCountdown,
  },
  {
    id: "teeth",
    name: { de: "Zähneputzen", en: "Brush teeth" },
    description: { de: "Zwei Minuten, jede Ecke 30 Sekunden", en: "Two minutes, 30 seconds per corner" },
    code: toothbrush,
  },
];

export function AppEditor({ id, example, me }: { id: string | null; example: string | null; me: Me }) {
  const start = EXAMPLES.find((e) => e.id === example);
  const lang = me.member.locale === "en" ? "en" : "de";
  const [app, setApp] = useState<ScriptApp | null>(null);
  const [name, setName] = useState(start?.name[lang] ?? "");
  const [description, setDescription] = useState(start?.description[lang] ?? "");
  const [code, setCode] = useState(start?.code ?? "");
  const [visibility, setVisibility] = useState<Visibility>("private");
  const [devices, setDevices] = useState<Device[]>([]);
  const [restart, setRestart] = useState(0);
  const [theme, setTheme] = useState<Theme>(DEFAULT_THEME as Theme);
  const action = useAction();

  const load = async () => {
    const [{ devices }] = await Promise.all([api.devices()]);
    setDevices(devices);
    const skinId = devices[0]?.skin?.id;
    if (skinId) api.skin(skinId).then((r) => setTheme(r.skin.theme)).catch(() => {});
    if (!id) return;
    const { app } = await api.app(id);
    setApp(app);
    setName(app.name);
    setDescription(app.description);
    setCode(app.code);
    setVisibility(app.visibility ?? "private");
  };
  useEffect(() => void load().catch(action.setError), [id]);

  const editable = !id || app?.canEdit === true;
  const save = () =>
    action.run(async () => {
      const input = { name: name.trim(), description: description.trim(), code, visibility };
      const result = id ? await api.updateApp(id, input) : await api.createApp(input);
      if (!id) go(`/app/${result.app.id}`);
      else setApp(result.app);
    });

  const installedOn = (d: Device) => d.apps.some((a) => a.id === id);
  const toggleInstall = (d: Device) =>
    action.run(async () => {
      const ids = installedOn(d) ? d.apps.map((a) => a.id).filter((x) => x !== id) : [...d.apps.map((a) => a.id), id!];
      await api.setDeviceApps(d.id, ids);
      await load();
    });

  return (
    <Screen>
      <a href="#/apps" class="back">{t("family.back")}</a>
      <h1>{!id ? t("appEditor.new") : editable ? t("appEditor.edit") : t("appEditor.view")}</h1>

      <div class="preview-wrap">
        <LivePreview theme={theme} owner={me.member.nickname} ringing={false} app={code} restart={restart} />
        <button type="button" class="text" onClick={() => setRestart(restart + 1)}>
          {t("appEditor.try")}
        </button>
      </div>

      {app && app.familyStatus === "pending" && (
        <p class="notice-info">{app.approvedCode ? t("appEditor.changedSince") : t("appEditor.waiting")}</p>
      )}
      {app?.canApprove && (
        <section class="approve-box">
          <p class="quiet">{t("appEditor.approveHint")}</p>
          <button class="primary" onClick={() => action.run(async () => { await api.approveApp(app.id); await load(); })}>
            {t("appEditor.approve")}
          </button>
        </section>
      )}

      {!id && (
        <fieldset class="presets-row">
          <legend>{t("appEditor.examples")}</legend>
          {EXAMPLES.map((e) => (
            <button
              type="button"
              key={e.id}
              class="chip-button"
              onClick={() => {
                setName(e.name[lang]);
                setDescription(e.description[lang]);
                setCode(e.code);
              }}
            >
              {e.name[lang]}
            </button>
          ))}
        </fieldset>
      )}

      <form
        class="form"
        onSubmit={(e) => {
          e.preventDefault();
          save();
        }}
      >
        <Field label={t("appEditor.name")}>
          {(p) => <input {...p} required maxLength={30} readOnly={!editable} value={name} onInput={(e) => setName(e.currentTarget.value)} />}
        </Field>
        <Field label={t("appEditor.description")}>
          {(p) => <input {...p} maxLength={300} readOnly={!editable} value={description} onInput={(e) => setDescription(e.currentTarget.value)} />}
        </Field>
        <Field label={t("appEditor.code")} hint={editable ? t("appEditor.codeHint") : undefined}>
          {(p) => (
            <textarea
              {...p}
              class="code-area"
              rows={14}
              spellcheck={false}
              autocapitalize="off"
              readOnly={!editable}
              value={code}
              onInput={(e) => setCode(e.currentTarget.value)}
              onKeyDown={(e) => {
                if (e.key !== "Tab" || !editable) return;
                e.preventDefault();
                const el = e.currentTarget;
                const at = el.selectionStart;
                setCode(code.slice(0, at) + "  " + code.slice(el.selectionEnd));
                requestAnimationFrame(() => el.setSelectionRange(at + 2, at + 2));
              }}
            />
          )}
        </Field>

        {editable && (
          <>
            <fieldset class="segmented">
              <legend>{t("editor.visibility")}</legend>
              {(["private", "family", "public"] as const).map((v) => (
                <label key={v}>
                  <input type="radio" name="visibility" checked={visibility === v} onChange={() => setVisibility(v)} />
                  <span>{v === "private" ? t("skins.private") : v === "family" ? t("skins.familyVis") : t("skins.public")}</span>
                </label>
              ))}
            </fieldset>
            <small class="quiet">
              {t("appEditor.visibilityHint")}
              {app && ` ${appStatus(app)}.`}
            </small>
            <button class="primary" disabled={action.busy || !code.trim()}>
              {t("editor.save")}
            </button>
          </>
        )}
        <Notice error={action.error} />
      </form>

      {app?.installable && devices.length > 0 && (
        <section class="use-on">
          {devices.map((d) => (
            <button key={d.id} class="secondary" onClick={() => toggleInstall(d)}>
              {installedOn(d) ? t("appEditor.uninstall", { name: d.name }) : t("appEditor.install", { name: d.name })}
            </button>
          ))}
        </section>
      )}

      {app && !editable && (
        <button
          class="secondary"
          onClick={() =>
            action.run(async () => {
              const copy = await api.createApp({ name: app.name, description: app.description, code: app.code, visibility: "private" });
              go(`/app/${copy.app.id}`);
            })
          }
        >
          {t("appEditor.copy")}
        </button>
      )}

      {app?.canEdit && (
        <button
          class="text danger"
          onClick={() =>
            confirm(t("appEditor.deleteConfirm")) &&
            action.run(async () => {
              await api.deleteApp(app.id);
              go("/apps");
            })
          }
        >
          {t("appEditor.delete")}
        </button>
      )}
    </Screen>
  );
}
