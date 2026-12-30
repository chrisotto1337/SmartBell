import { useEffect, useRef, useState } from "preact/hooks";
import {
  api,
  type Alarm,
  type AlarmInput,
  type AlarmMusic,
  type Device,
  type Night,
  type Plugin,
  type Sound,
  type WifiProfile,
} from "../api";
import { daysText, t, timeIn, zoneText } from "../i18n";
import { go } from "../router";
import { previewSound } from "../sim/audio";
import { Field, Notice, Screen, useAction } from "../ui";
import { canonicalTimeZone, TIME_ZONES, timeZoneRule } from "../../../sdk/timezones.js";

const SOUNDS: Sound[] = ["chime", "birds", "beep"];
const SNOOZE = [5, 9, 10, 15];

export function DeviceScreen({ id, isAdmin, meId }: { id: string; isAdmin: boolean; meId: string }) {
  const [device, setDevice] = useState<Device | null>(null);
  const [alarms, setAlarms] = useState<Alarm[]>([]);
  const [editing, setEditing] = useState<Alarm | "new" | null>(null);
  const [name, setName] = useState("");
  const action = useAction();

  const load = () =>
    api.device(id).then((r) => {
      setDevice(r.device);
      setAlarms(r.alarms);
      setName(r.device.name);
    });
  useEffect(() => {
    load().catch(action.setError);
    const timer = setInterval(() => void load().catch(() => {}), 15000);
    return () => clearInterval(timer);
  }, [id]);

  if (!device) {
    return (
      <Screen>
        <a href="#/" class="back">{t("family.back")}</a>
        <Notice error={action.error} />
      </Screen>
    );
  }

  return (
    <Screen>
      <a href="#/" class="back">{t("family.back")}</a>
      <header class="device-head">
        <h1>{device.name}</h1>
        <p class="clock-row quiet">
          <span class={device.online ? "dot dot-on" : "dot"} aria-hidden="true" />
          {device.owner.nickname}, {device.online ? t("clocks.online") : t("clocks.offline")}
        </p>
        {device.battery && (
          <p class={device.battery.percent <= 15 && !device.battery.charging ? "quiet battery-low" : "quiet"}>
            {device.battery.percent <= 15 && !device.battery.charging
              ? t("device.batteryLow")
              : t(device.battery.charging ? "device.batteryCharging" : "device.battery", {
                  percent: String(device.battery.percent),
                })}
          </p>
        )}
      </header>

      <TimeZoneQuestion key={device.id} device={device} reload={load} />

      <section>
        <h2>{t("device.alarms")}</h2>
        {alarms.length === 0 && <p class="quiet">{t("device.noAlarms")}</p>}
        <ul class="rows">
          {alarms.map((a) => (
            <li key={a.id} class={a.enabled ? "alarm" : "alarm alarm-off"}>
              <button class="alarm-main" onClick={() => setEditing(a)}>
                <span class="alarm-time">{a.time}</span>
                <span class="alarm-meta">
                  {daysText(a.days)}
                  {a.label && <span class="block">{a.label}</span>}
                </span>
              </button>
              <label class="switch">
                <input
                  type="checkbox"
                  role="switch"
                  aria-label={`${a.time} ${t("alarm.on")}`}
                  checked={a.enabled}
                  onChange={(e) => {
                    const enabled = e.currentTarget.checked;
                    setAlarms(alarms.map((x) => (x.id === a.id ? { ...x, enabled } : x)));
                    action.run(async () => {
                      await api.updateAlarm(id, a.id, { enabled });
                    });
                  }}
                />
                <span aria-hidden="true" />
              </label>
            </li>
          ))}
        </ul>
        {alarms.length < 16 && (
          <button class="primary add" onClick={() => setEditing("new")}>
            {t("device.add")}
          </button>
        )}
        <Notice error={action.error} />
      </section>

      <section>
        <h2>{t("device.skin")}</h2>
        <a href={`#/skins?device=${id}`} class="link-row links">
          <span>{device.skin?.name ?? t("skins.default")}</span>
          <span class="quiet">{t("device.changeSkin")}</span>
        </a>
      </section>

      <NightSection
        night={device.night}
        onSave={(night) =>
          action.run(async () => {
            await api.setNight(id, night);
            await load();
          })
        }
      />

      <TimeZoneSection device={device} reload={load} />

      <section>
        <h2>{t("device.apps")}</h2>
        {device.apps.length === 0 && <p class="quiet">{t("device.noApps")}</p>}
        <ul class="rows">
          {device.apps.map((a) => (
            <li key={a.id} class="row">
              <a href={`#/app/${a.id}`}>{a.name}</a>
              <button
                class="text danger"
                onClick={() =>
                  action.run(async () => {
                    await api.setDeviceApps(id, device.apps.map((x) => x.id).filter((x) => x !== a.id));
                    await load();
                  })
                }
              >
                {t("device.removeApp")}
              </button>
            </li>
          ))}
        </ul>
        {device.appLimit.minutes !== null && (
          <p class="quiet">
            {t(device.appLimit.supported ? "appTime.limit" : "appTime.notSupported", { count: device.appLimit.minutes })}
          </p>
        )}
        {device.apps.length < 4 && (
          <a href={`#/apps?device=${id}`} class="button secondary add">
            {t("device.addApp")}
          </a>
        )}
      </section>

      <WifiSection device={device} reload={load} />

      <PluginSection device={device} isAdmin={isAdmin} reload={load} />

      <section>
        <h2>{t("device.settings")}</h2>
        <form
          class="form inline-form"
          onSubmit={(e) => {
            e.preventDefault();
            action.run(async () => {
              await api.renameDevice(id, name.trim());
              await load();
            });
          }}
        >
          <Field label={t("pair.name")}>
            {(p) => <input {...p} required maxLength={40} value={name} onInput={(e) => setName(e.currentTarget.value)} />}
          </Field>
          <button class="secondary" disabled={name.trim() === device.name}>
            {t("device.rename")}
          </button>
        </form>
        {device.firmware && <p class="quiet">{t("device.version", { version: device.firmware })}</p>}
        <button
          class="text danger"
          onClick={() =>
            confirm(t("device.unpairConfirm")) &&
            action.run(async () => {
              await api.unpair(id);
              go("/");
            })
          }
        >
          {t("device.unpair")}
        </button>
      </section>

      {editing && (
        <AlarmEditor
          alarm={editing === "new" ? null : editing}
          ownerId={device.owner.id}
          ownerName={device.owner.nickname}
          ownClock={device.owner.id === meId}
          onClose={() => setEditing(null)}
          onSave={async (input, music) => {
            const { alarm } = editing === "new" ? await api.addAlarm(id, input) : await api.updateAlarm(id, editing.id, input);
            if (music !== undefined) await api.setAlarmMusic(id, alarm.id, music);
            await load();
          }}
          onDelete={
            editing === "new"
              ? undefined
              : async () => {
                  await api.deleteAlarm(id, editing.id);
                  await load();
                }
          }
        />
      )}
    </Screen>
  );
}

function AlarmEditor({
  alarm,
  ownerId,
  ownerName,
  ownClock,
  onClose,
  onSave,
  onDelete,
}: {
  alarm: Alarm | null;
  ownerId: string;
  ownerName: string;
  ownClock: boolean;
  onClose: () => void;
  /** music: undefined = unchanged, null = none */
  onSave: (input: AlarmInput, music: AlarmMusic | null | undefined) => Promise<void>;
  onDelete?: () => Promise<void>;
}) {
  const [music, setMusic] = useState<AlarmMusic | null | undefined>(undefined);
  const [time, setTime] = useState(alarm?.time ?? "07:00");
  const [days, setDays] = useState(alarm?.days ?? 0x1f);
  const [label, setLabel] = useState(alarm?.label ?? "");
  const [sound, setSound] = useState<Sound>(alarm?.sound ?? "chime");
  const [snooze, setSnooze] = useState(alarm?.snooze ?? 9);
  const dialog = useRef<HTMLDialogElement>(null);
  const { busy, error, run } = useAction();
  const longNames = t("days.long").split(",");
  const shortNames = t("days.short").split(",");

  useEffect(() => dialog.current?.showModal(), []);
  const close = () => dialog.current?.close();

  return (
    <dialog ref={dialog} class="sheet editor" onClose={onClose}>
      <form
        class="form"
        onSubmit={(e) => {
          e.preventDefault();
          run(async () => {
            await onSave({ time, days, label, sound, snooze, enabled: alarm?.enabled ?? true }, music);
            close();
          });
        }}
      >
        <h2>{alarm ? t("alarm.edit") : t("alarm.new")}</h2>

        <Field label={t("alarm.time")}>
          {(p) => <input {...p} type="time" class="time-input" required value={time} onInput={(e) => setTime(e.currentTarget.value)} />}
        </Field>

        <fieldset class="days">
          <legend>{t("alarm.days")}</legend>
          <div class="day-chips">
            {shortNames.map((short, i) => (
              <label key={short} class="chip">
                <input
                  type="checkbox"
                  aria-label={longNames[i]}
                  checked={(days & (1 << i)) !== 0}
                  onChange={() => setDays(days ^ (1 << i))}
                />
                <span>{short}</span>
              </label>
            ))}
          </div>
          <div class="presets">
            <button type="button" class="text" onClick={() => setDays(0x1f)}>{t("alarm.schooldays")}</button>
            <button type="button" class="text" onClick={() => setDays(0x7f)}>{t("alarm.everyday")}</button>
          </div>
          <small class="quiet">{days === 0 ? t("alarm.daysHint") : daysText(days)}</small>
        </fieldset>

        <Field label={t("alarm.label")} hint={t("alarm.labelHint")}>
          {(p) => <input {...p} maxLength={30} value={label} onInput={(e) => setLabel(e.currentTarget.value)} />}
        </Field>

        <fieldset class="segmented">
          <legend>{t("alarm.sound")}</legend>
          {SOUNDS.map((s) => (
            <label key={s}>
              <input
                type="radio"
                name="sound"
                checked={sound === s}
                onChange={() => {
                  setSound(s);
                  previewSound(s);
                }}
              />
              <span>{t(`sound.${s}`)}</span>
            </label>
          ))}
        </fieldset>

        <fieldset class="segmented">
          <legend>{t("alarm.snooze")}</legend>
          {SNOOZE.map((m) => (
            <label key={m}>
              <input type="radio" name="snooze" checked={snooze === m} onChange={() => setSnooze(m)} />
              <span>{t("alarm.snoozeMinutes", { count: m })}</span>
            </label>
          ))}
        </fieldset>

        <MusicPicker
          current={music === undefined ? alarm?.music ?? null : music}
          ownerId={ownerId}
          ownerName={ownerName}
          ownClock={ownClock}
          onChange={setMusic}
        />

        <button class="primary" disabled={busy}>{t("alarm.save")}</button>
        <Notice error={error} />
        <div class="editor-actions">
          <button type="button" class="text" onClick={close}>{t("alarm.cancel")}</button>
          {onDelete && (
            <button
              type="button"
              class="text danger"
              onClick={() =>
                run(async () => {
                  await onDelete();
                  close();
                })
              }
            >
              {t("alarm.delete")}
            </button>
          )}
        </div>
      </form>
    </dialog>
  );
}

/** Wi-Fi profiles: the clock's own list plus what is on its way. Passwords never come back. */
function WifiSection({ device, reload }: { device: Device; reload: () => Promise<void> }) {
  const [ssid, setSsid] = useState("");
  const [password, setPassword] = useState("");
  const action = useAction();
  const wifi = device.wifi;
  const full = wifi.profiles.filter((p) => p.pending !== "remove").length >= wifi.max;
  const state = (p: WifiProfile) =>
    p.pending === "add"
      ? t(device.online ? "wifi.sending" : "wifi.waiting")
      : p.pending === "remove"
        ? t("wifi.removing")
        : p.active
          ? t("wifi.active")
          : t("wifi.saved");
  return (
    <section>
      <h2>{t("wifi.title")}</h2>
      <p class="quiet">{t("wifi.hint")}</p>
      {wifi.reportedAt === null && wifi.profiles.length === 0 && <p class="quiet">{t("wifi.unknown")}</p>}
      <ul class="rows">
        {wifi.profiles.map((p) => (
          <li key={p.ssid} class="row">
            <span>
              {p.ssid}
              <span class={p.active ? "quiet block wifi-active" : "quiet block"}>{state(p)}</span>
            </span>
            {!p.active && p.pending !== "remove" && (
              <button
                class="text danger"
                disabled={action.busy}
                onClick={() =>
                  action.run(async () => {
                    await api.removeWifi(device.id, p.ssid);
                    await reload();
                  })
                }
              >
                {t("wifi.remove")}
              </button>
            )}
          </li>
        ))}
      </ul>
      {!wifi.canAdd && <p class="quiet">{t("wifi.unavailable")}</p>}
      {wifi.canAdd && !full && (
        <form
          class="form"
          onSubmit={(e) => {
            e.preventDefault();
            action.run(async () => {
              await api.addWifi(device.id, ssid.trim(), password);
              setSsid("");
              setPassword("");
              await reload();
            });
          }}
        >
          <Field label={t("wifi.name")}>
            {(p) => (
              <input {...p} required maxLength={32} autocomplete="off" autocapitalize="off" spellcheck={false} value={ssid} onInput={(e) => setSsid(e.currentTarget.value)} />
            )}
          </Field>
          <Field label={t("wifi.password")} hint={t("wifi.passwordHint")}>
            {(p) => (
              <input
                {...p}
                type="password"
                minLength={8}
                maxLength={64}
                autocomplete="new-password"
                value={password}
                onInput={(e) => setPassword(e.currentTarget.value)}
              />
            )}
          </Field>
          <button class="secondary" disabled={action.busy || !ssid.trim() || (password.length > 0 && password.length < 8)}>
            {t("wifi.add")}
          </button>
        </form>
      )}
      {full && <p class="quiet">{t("wifi.full", { max: String(wifi.max) })}</p>}
      <Notice error={action.error} />
    </section>
  );
}

function NightSection({ night, onSave }: { night: Night; onSave: (night: Night) => void }) {
  const [draft, setDraft] = useState(night);
  useEffect(() => setDraft(night), [night.enabled, night.from, night.to, night.brightness]);
  const changed = JSON.stringify(draft) !== JSON.stringify(night);
  return (
    <section>
      <h2>{t("device.night")}</h2>
      <p class="quiet">{t("device.nightHint")}</p>
      <form
        class="form"
        onSubmit={(e) => {
          e.preventDefault();
          onSave(draft);
        }}
      >
        <label class="switch-row">
          <span>{t("device.nightOn")}</span>
          <span class="switch">
            <input
              type="checkbox"
              role="switch"
              checked={draft.enabled}
              onChange={(e) => setDraft({ ...draft, enabled: e.currentTarget.checked })}
            />
            <span aria-hidden="true" />
          </span>
        </label>
        {draft.enabled && (
          <>
            <div class="night-times">
              <Field label={t("device.nightFrom")}>
                {(p) => (
                  <input {...p} type="time" required value={draft.from} onInput={(e) => setDraft({ ...draft, from: e.currentTarget.value })} />
                )}
              </Field>
              <Field label={t("device.nightTo")}>
                {(p) => (
                  <input {...p} type="time" required value={draft.to} onInput={(e) => setDraft({ ...draft, to: e.currentTarget.value })} />
                )}
              </Field>
            </div>
            <Field label={`${t("device.nightBrightness")}: ${draft.brightness} %`}>
              {(p) => (
                <input
                  {...p}
                  type="range"
                  min={5}
                  max={60}
                  step={5}
                  value={draft.brightness}
                  onInput={(e) => setDraft({ ...draft, brightness: Number(e.currentTarget.value) })}
                />
              )}
            </Field>
          </>
        )}
        <button class="secondary" disabled={!changed}>
          {t("device.save")}
        </button>
      </form>
    </section>
  );
}

function zoneLabel(name: string): string {
  return zoneText(name, TIME_ZONES.find((z) => z.name === name)?.country ?? "");
}

/**
 * On a trip: the phone follows the new time zone by itself, the clock only when
 * someone says so here. The clock may well be at home.
 */
function TimeZoneQuestion({ device, reload }: { device: Device; reload: () => Promise<void> }) {
  const key = `smartbell.zone.${device.id}`;
  const phone = canonicalTimeZone(Intl.DateTimeFormat().resolvedOptions().timeZone);
  const [declined, setDeclined] = useState(() => localStorage.getItem(key));
  const action = useAction();
  const same = !phone || timeZoneRule(phone) === timeZoneRule(device.timeZone.name);
  // Back in the clock's zone: the next trip may ask again.
  useEffect(() => {
    if (!same || declined === null) return;
    localStorage.removeItem(key);
    setDeclined(null);
  }, [same]);
  if (!phone || same || declined === phone || !device.timeZone.supported) return null;
  return (
    <section class="approve-box">
      <p>{t("zone.ask", { phone: timeIn(phone), zone: zoneLabel(phone), clock: timeIn(device.timeZone.name) })}</p>
      <p class="quiet">{t("zone.askHint")}</p>
      <button
        class="primary"
        disabled={action.busy}
        onClick={() =>
          action.run(async () => {
            await api.setTimeZone(device.id, phone);
            await reload();
          })
        }
      >
        {t("zone.yes")}
      </button>
      <button
        class="text"
        disabled={action.busy}
        onClick={() => {
          localStorage.setItem(key, phone);
          setDeclined(phone);
        }}
      >
        {t("zone.no")}
      </button>
      <Notice error={action.error} />
    </section>
  );
}

function TimeZoneSection({ device, reload }: { device: Device; reload: () => Promise<void> }) {
  const { name, supported } = device.timeZone;
  const [chosen, setChosen] = useState(name);
  const action = useAction();
  useEffect(() => setChosen(name), [name]);
  const options = TIME_ZONES.map((z) => ({ name: z.name, label: zoneText(z.name, z.country) })).sort((a, b) =>
    a.label.localeCompare(b.label),
  );
  return (
    <section>
      <h2>{t("zone.title")}</h2>
      {!supported && <p class="quiet">{t("zone.notSupported")}</p>}
      {supported && (
        <form
          class="form"
          onSubmit={(e) => {
            e.preventDefault();
            action.run(async () => {
              await api.setTimeZone(device.id, chosen);
              await reload();
            });
          }}
        >
          <Field label={t("zone.now", { time: timeIn(name) })} hint={t("zone.hint")}>
            {(p) => (
              <select {...p} value={chosen} onChange={(e) => setChosen(e.currentTarget.value)}>
                {options.map((o) => (
                  <option key={o.name} value={o.name}>
                    {o.label}
                  </option>
                ))}
              </select>
            )}
          </Field>
          <button class="secondary" disabled={action.busy || chosen === name}>
            {t("device.save")}
          </button>
          <Notice error={action.error} />
        </form>
      )}
    </section>
  );
}

/** Plugins are native code: only a grown-up switches them on, per clock. */
function PluginSection({ device, isAdmin, reload }: { device: Device; isAdmin: boolean; reload: () => Promise<unknown> }) {
  const [catalog, setCatalog] = useState<Plugin[]>([]);
  const [chosen, setChosen] = useState<string[]>([]);
  const action = useAction();
  const installed = device.plugins.installed.map((p) => p.name);
  useEffect(() => {
    if (isAdmin && device.plugins.supported) api.plugins().then((r) => setCatalog(r.plugins)).catch(() => {});
  }, [isAdmin, device.plugins.supported]);
  useEffect(() => setChosen(installed), [installed.join(",")]);

  const status = device.plugins.status;
  if (!device.plugins.supported && installed.length === 0) {
    return (
      <section>
        <h2>{t("plugins.title")}</h2>
        <p class="quiet">{t("plugins.notSupported")}</p>
      </section>
    );
  }
  const stateOf = (name: string) => status?.plugins.find((p) => p.name === name);
  const changed = [...chosen].sort().join(",") !== [...installed].sort().join(",");
  return (
    <section>
      <h2>{t("plugins.title")}</h2>
      {status?.safeMode && <p class="notice" role="alert">{t("plugins.safeMode")}</p>}
      {!isAdmin && (
        <>
          {installed.length === 0 && <p class="quiet">{t("plugins.none")}</p>}
          <ul class="rows">
            {device.plugins.installed.map((p) => (
              <li key={p.name} class="row">
                <span>{p.title}</span>
                <PluginState state={stateOf(p.name)?.state} />
              </li>
            ))}
          </ul>
          <p class="quiet">{t("plugins.askGrownUp")}</p>
        </>
      )}
      {isAdmin && (
        <>
          <p class="quiet">{t("plugins.hint")}</p>
          {catalog.length === 0 && <p class="quiet">{t("plugins.catalogEmpty")}</p>}
          <ul class="rows">
            {catalog.map((p) => (
              <li key={p.name} class="plugin-row">
                <label class="switch-row">
                  <span>
                    <strong>{p.title}</strong>
                    <span class="block quiet">{p.description}</span>
                    {installed.includes(p.name) && <PluginState state={stateOf(p.name)?.state} />}
                  </span>
                  <span class="switch">
                    <input
                      type="checkbox"
                      role="switch"
                      aria-label={p.title}
                      checked={chosen.includes(p.name)}
                      onChange={(e) =>
                        setChosen(e.currentTarget.checked ? [...chosen, p.name] : chosen.filter((n) => n !== p.name))
                      }
                    />
                    <span aria-hidden="true" />
                  </span>
                </label>
              </li>
            ))}
          </ul>
          {catalog.length > 0 && (
            <button
              class="secondary add"
              disabled={!changed || action.busy}
              onClick={() =>
                action.run(async () => {
                  await api.setDevicePlugins(device.id, chosen);
                  await reload();
                })
              }
            >
              {t("device.save")}
            </button>
          )}
          <Notice error={action.error} />
        </>
      )}
    </section>
  );
}

function PluginState({ state }: { state: string | undefined }) {
  const key = state === "loaded" ? "plugins.loaded" : state === "failed" || state === "off" ? "plugins.failed" : "plugins.waiting";
  return <span class={state === "failed" || state === "off" ? "block plugin-state danger-text" : "block plugin-state quiet"}>{t(key)}</span>;
}

/** Spotify playlist for an alarm. The clock rings with its own sound too. */
function MusicPicker({
  current,
  ownerId,
  ownerName,
  ownClock,
  onChange,
}: {
  current: AlarmMusic | null;
  ownerId: string;
  ownerName: string;
  ownClock: boolean;
  onChange: (music: AlarmMusic | null) => void;
}) {
  const [state, setState] = useState<"loading" | "off" | "unlinked" | "ready" | "error">("loading");
  const [playlists, setPlaylists] = useState<{ uri: string; name: string }[]>([]);
  const [speakers, setSpeakers] = useState<{ id: string; name: string }[]>([]);
  useEffect(() => {
    api
      .spotifyStatus(ownerId)
      .then(async (s) => {
        if (!s.configured) return setState("off");
        if (!s.linked) return setState("unlinked");
        const [p, d] = await Promise.all([api.spotifyPlaylists(ownerId), api.spotifyDevices(ownerId)]);
        setPlaylists(p.playlists);
        setSpeakers(d.devices);
        setState("ready");
      })
      .catch(() => setState("error"));
  }, [ownerId]);

  if (state === "off" || state === "loading") return null;
  const draft: AlarmMusic = current ?? { uri: "", name: "", deviceId: null, deviceName: "", volume: 40 };
  // Keep the chosen speaker visible even if it is switched off right now.
  const speakerList = current?.deviceId && !speakers.some((s) => s.id === current.deviceId)
    ? [...speakers, { id: current.deviceId, name: current.deviceName }]
    : speakers;
  return (
    <fieldset class="music">
      <legend>{t("music.title")}</legend>
      {state === "unlinked" &&
        (ownClock ? (
          <a href="#/spotify" class="text">{t("music.connect")}</a>
        ) : (
          <small class="quiet">{t("music.notLinked", { name: ownerName })}</small>
        ))}
      {state === "error" && <small class="notice">{t("music.error")}</small>}
      {state === "ready" && (
        <>
          <label class="field">
            <span>{t("music.playlist")}</span>
            <select
              value={current?.uri ?? ""}
              onChange={(e) => {
                const uri = e.currentTarget.value;
                if (!uri) return onChange(null);
                const name = playlists.find((p) => p.uri === uri)?.name ?? current?.name ?? "";
                onChange({ ...draft, uri, name });
              }}
            >
              <option value="">{t("music.none")}</option>
              {current && !playlists.some((p) => p.uri === current.uri) && <option value={current.uri}>{current.name}</option>}
              {playlists.map((p) => (
                <option key={p.uri} value={p.uri}>{p.name}</option>
              ))}
            </select>
          </label>
          {current && (
            <>
              <label class="field">
                <span>{t("music.speaker")}</span>
                <select
                  value={current.deviceId ?? ""}
                  onChange={(e) => {
                    const id = e.currentTarget.value || null;
                    onChange({ ...current, deviceId: id, deviceName: speakerList.find((s) => s.id === id)?.name ?? "" });
                  }}
                >
                  <option value="">{t("music.activeSpeaker")}</option>
                  {speakerList.map((s) => (
                    <option key={s.id} value={s.id}>{s.name}</option>
                  ))}
                </select>
              </label>
              <label class="field">
                <span>{t("music.volume", { volume: String(current.volume) })}</span>
                <input
                  type="range"
                  min={5}
                  max={100}
                  step={5}
                  value={current.volume}
                  onInput={(e) => onChange({ ...current, volume: Number(e.currentTarget.value) })}
                />
              </label>
              <small class="quiet">{t("music.hint")}</small>
            </>
          )}
        </>
      )}
    </fieldset>
  );
}
