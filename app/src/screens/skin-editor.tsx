import { useEffect, useMemo, useState } from "preact/hooks";
import {
  DEFAULT_THEME,
  PATTERNS,
  PRESETS,
  readabilityProblems,
  SHOW,
  validateTheme,
  type ColorKey,
  type Theme,
} from "../../../sdk/skin.js";
import { api, type Device, type Me, type Skin, type Visibility } from "../api";
import { locale, t } from "../i18n";
import { go } from "../router";
import { LivePreview } from "../skin-preview";
import { Field, Notice, Screen, useAction } from "../ui";
import { statusText } from "./skins";

function preset(id: string | null): Theme {
  const p = PRESETS.find((x) => x.id === id) ?? PRESETS[0]!;
  const result = validateTheme(p.theme);
  return result.ok ? result.theme : (DEFAULT_THEME as Theme);
}

/** Groups so a kid finds the right color: the clock first, then ringing. */
const COLOR_GROUPS: ColorKey[][] = [
  ["background", "time", "text", "accent"],
  ["ring", "ringTrack", "sun", "pattern"],
  ["alarm", "alarmText", "button", "buttonText"],
];

export function SkinEditor({ id, presetId, me }: { id: string | null; presetId: string | null; me: Me }) {
  const [skin, setSkin] = useState<Skin | null>(null);
  const [name, setName] = useState("");
  const [theme, setTheme] = useState<Theme>(() => preset(presetId));
  const [visibility, setVisibility] = useState<Visibility>("private");
  const [ringing, setRinging] = useState(false);
  const [devices, setDevices] = useState<Device[]>([]);
  const [saved, setSaved] = useState(false);
  const [code, setCode] = useState("");
  const [codeError, setCodeError] = useState("");
  const action = useAction();

  useEffect(() => {
    api.devices().then((r) => setDevices(r.devices)).catch(() => {});
    if (!id) return;
    api
      .skin(id)
      .then(({ skin }) => {
        setSkin(skin);
        setName(skin.name);
        setTheme(skin.theme);
        setVisibility(skin.visibility ?? "private");
      })
      .catch(action.setError);
  }, [id]);

  const editable = !id || skin?.canEdit === true;
  const problems = useMemo(() => readabilityProblems(theme), [theme]);
  const update = (change: Partial<Theme>) => {
    setTheme({ ...theme, ...change });
    setSaved(false);
  };
  const setColor = (key: ColorKey, value: string) => update({ colors: { ...theme.colors, [key]: value } });

  async function save(): Promise<Skin> {
    const result = id
      ? await api.updateSkin(id, { name: name.trim(), theme, visibility })
      : await api.createSkin(name.trim(), theme, visibility);
    setSkin(result.skin);
    setSaved(true);
    if (!id) go(`/skin/${result.skin.id}`);
    return result.skin;
  }

  const title = !id ? t("editor.new") : editable ? t("editor.edit") : t("editor.view");

  return (
    <Screen>
      <a href="#/skins" class="back">{t("family.back")}</a>
      <h1>{title}</h1>

      <div class="preview-wrap">
        <LivePreview theme={theme} owner={me.member.nickname} ringing={ringing} />
        <fieldset class="segmented preview-mode">
          <legend class="sr-only">{t("editor.clock")}</legend>
          {[false, true].map((r) => (
            <label key={String(r)}>
              <input type="radio" name="mode" checked={ringing === r} onChange={() => setRinging(r)} />
              <span>{r ? t("editor.ringing") : t("editor.clock")}</span>
            </label>
          ))}
        </fieldset>
      </div>

      {!editable && skin && (
        <section class="view-only">
          <p class="lead">
            {skin.name} <span class="quiet">{t("skins.by", { author: skin.author })}</span>
          </p>
          <UseOnClock devices={devices} skinId={skin.id} />
          <button
            class="secondary"
            onClick={() =>
              action.run(async () => {
                const copy = await api.createSkin(t("editor.copyName", { name: skin.name }).slice(0, 30), theme, "private");
                go(`/skin/${copy.skin.id}`);
              })
            }
          >
            {t("editor.copy")}
          </button>
          <Notice error={action.error} />
        </section>
      )}

      {editable && (
        <form
          class="form"
          onSubmit={(e) => {
            e.preventDefault();
            action.run(async () => void (await save()));
          }}
        >
          {!id && (
            <fieldset class="presets-row">
              <legend>{t("editor.start")}</legend>
              {PRESETS.map((p) => (
                <button type="button" key={p.id} class="chip-button" onClick={() => setTheme(preset(p.id))}>
                  {p.name[locale.value]}
                </button>
              ))}
            </fieldset>
          )}

          <Field label={t("editor.name")}>
            {(p) => <input {...p} required maxLength={30} value={name} onInput={(e) => { setName(e.currentTarget.value); setSaved(false); }} />}
          </Field>

          <fieldset class="colors">
            <legend>{t("editor.colors")}</legend>
            {COLOR_GROUPS.map((group, gi) => (
              <div class="color-group" key={gi}>
                {group.map((key) => (
                  <label key={key} class="color-field">
                    <input type="color" value={theme.colors[key]} onInput={(e) => setColor(key, e.currentTarget.value)} />
                    <span>{t(`color.${key}`)}</span>
                  </label>
                ))}
              </div>
            ))}
          </fieldset>
          {problems.length > 0 && (
            <p class="notice" role="status">
              {t("editor.hard", { fg: t(`color.${problems[0]!.fg}`), bg: t(`color.${problems[0]!.bg}`) })}
            </p>
          )}

          <fieldset class="segmented">
            <legend>{t("editor.pattern")}</legend>
            {PATTERNS.map((p) => (
              <label key={p}>
                <input type="radio" name="pattern" checked={theme.pattern === p} onChange={() => update({ pattern: p })} />
                <span>{t(`pattern.${p}`)}</span>
              </label>
            ))}
          </fieldset>

          <fieldset class="segmented">
            <legend>{t("editor.timeStyle")}</legend>
            {(["light", "bold"] as const).map((s) => (
              <label key={s}>
                <input type="radio" name="timeStyle" checked={theme.timeStyle === s} onChange={() => update({ timeStyle: s })} />
                <span class={s === "bold" ? "bold-sample" : "light-sample"}>{t(`editor.${s}`)}</span>
              </label>
            ))}
          </fieldset>

          <fieldset class="toggles">
            <legend>{t("editor.show")}</legend>
            {SHOW.map((key) => (
              <label key={key} class="toggle-row">
                <span>{t(`show.${key}`)}</span>
                <span class="switch">
                  <input
                    type="checkbox"
                    role="switch"
                    checked={theme.show[key]}
                    onChange={(e) => update({ show: { ...theme.show, [key]: e.currentTarget.checked } })}
                  />
                  <span aria-hidden="true" />
                </span>
              </label>
            ))}
          </fieldset>

          <fieldset class="segmented">
            <legend>{t("editor.visibility")}</legend>
            {(["private", "family", "public"] as const).map((v) => (
              <label key={v}>
                <input type="radio" name="visibility" checked={visibility === v} onChange={() => { setVisibility(v); setSaved(false); }} />
                <span>{v === "private" ? t("skins.private") : v === "family" ? t("skins.familyVis") : t("skins.public")}</span>
              </label>
            ))}
          </fieldset>
          <small class="quiet">
            {t("editor.visibilityHint")}
            {skin && skin.review !== "none" && ` ${statusText(skin)}.`}
          </small>

          <button class="primary" disabled={action.busy || saved}>
            {saved ? t("editor.saved") : t("editor.save")}
          </button>
          <Notice error={action.error} />

          {skin && <UseOnClock devices={devices} skinId={skin.id} />}

          <details class="code">
            <summary>{t("editor.code")}</summary>
            <p class="quiet">{t("editor.codeHint")}</p>
            <textarea
              rows={8}
              spellcheck={false}
              value={code || JSON.stringify({ name: name || "Skin", theme }, null, 2)}
              onInput={(e) => setCode(e.currentTarget.value)}
            />
            <div class="editor-actions">
              <button
                type="button"
                class="text"
                onClick={() => navigator.clipboard.writeText(JSON.stringify({ name: name || "Skin", theme }, null, 2))}
              >
                {t("editor.codeCopy")}
              </button>
              <button
                type="button"
                class="text"
                onClick={() => {
                  try {
                    const data = JSON.parse(code);
                    const result = validateTheme(data.theme ?? data);
                    if (!result.ok) return setCodeError(result.errors.join("; "));
                    setTheme(result.theme);
                    if (typeof data.name === "string") setName(data.name.slice(0, 30));
                    setCode("");
                    setCodeError("");
                    setSaved(false);
                  } catch (e) {
                    setCodeError((e as Error).message);
                  }
                }}
              >
                {t("editor.codeLoad")}
              </button>
            </div>
            {codeError && <p class="notice">{t("editor.codeError", { error: codeError })}</p>}
          </details>

          {skin && (
            <button
              type="button"
              class="text danger"
              onClick={() =>
                confirm(t("editor.deleteConfirm")) &&
                action.run(async () => {
                  await api.deleteSkin(skin.id);
                  go("/skins");
                })
              }
            >
              {t("editor.delete")}
            </button>
          )}
        </form>
      )}
    </Screen>
  );
}

/** One button per own clock: wear this skin. */
function UseOnClock({ devices, skinId }: { devices: Device[]; skinId: string }) {
  const [current, setCurrent] = useState<Record<string, string | null>>({});
  const { error, run } = useAction();
  if (devices.length === 0) return null;
  return (
    <div class="use-on">
      {devices.map((d) => {
        const wearing = (current[d.id] ?? d.skin?.id) === skinId;
        return (
          <button
            type="button"
            key={d.id}
            class="secondary"
            disabled={wearing}
            onClick={() =>
              run(async () => {
                await api.setDeviceSkin(d.id, skinId);
                setCurrent({ ...current, [d.id]: skinId });
              })
            }
          >
            {wearing ? t("editor.inUse", { name: d.name }) : t("editor.use", { name: d.name })}
          </button>
        );
      })}
      <Notice error={error} />
    </div>
  );
}

