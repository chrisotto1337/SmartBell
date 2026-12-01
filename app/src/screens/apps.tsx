import { useEffect, useState } from "preact/hooks";
import { api, type Device, type ScriptApp } from "../api";
import { t } from "../i18n";
import { go } from "../router";
import { Notice, Screen, useAction } from "../ui";

export function appStatus(app: ScriptApp): string {
  if (app.familyStatus === "pending" && !app.approvedCode) return t("apps.waiting");
  if (app.review === "pending") return t("skins.pending");
  if (app.visibility === "public") return t("skins.public");
  if (app.familyStatus === "pending") return t("apps.waiting");
  return t("apps.approved");
}

/** All apps. With a device, tapping an app adds it to that clock. */
export function AppsScreen({ deviceId }: { deviceId: string | null }) {
  const [lists, setLists] = useState<{ mine: ScriptApp[]; family: ScriptApp[]; gallery: ScriptApp[] } | null>(null);
  const [device, setDevice] = useState<Device | null>(null);
  const action = useAction();

  useEffect(() => {
    api.apps().then(setLists).catch(action.setError);
    if (deviceId) api.device(deviceId).then((r) => setDevice(r.device)).catch(action.setError);
  }, [deviceId]);

  const open = (app: ScriptApp) => {
    if (!deviceId || !device) return go(`/app/${app.id}`);
    action.run(async () => {
      const ids = [...device.apps.map((a) => a.id).filter((id) => id !== app.id), app.id];
      await api.setDeviceApps(deviceId, ids);
      go(`/device/${deviceId}`);
    });
  };

  const list = (apps: ScriptApp[], empty: string) => {
    const shown = deviceId ? apps.filter((a) => a.installable) : apps;
    return shown.length === 0 ? (
      <p class="quiet">{empty}</p>
    ) : (
      <ul class="rows">
        {shown.map((a) => (
          <li key={a.id}>
            <button class="app-row" onClick={() => open(a)}>
              <span class="app-icon" aria-hidden="true">{[...a.name][0]}</span>
              <span>
                <strong>{a.name}</strong>
                <span class="quiet block">{a.mine ? appStatus(a) : t("skins.by", { author: a.author })}</span>
                {a.description && <span class="quiet block">{a.description}</span>}
              </span>
            </button>
          </li>
        ))}
      </ul>
    );
  };

  return (
    <Screen>
      <a href={deviceId ? `#/device/${deviceId}` : "#/"} class="back">{t("family.back")}</a>
      <h1>{device ? t("apps.pickFor", { name: device.name }) : t("apps.title")}</h1>
      <Notice error={action.error} />
      {!deviceId && (
        <a href="#/app/new" class="button primary">
          {t("apps.new")}
        </a>
      )}
      {lists && (
        <>
          <section>
            <h2>{t("apps.mine")}</h2>
            {list(lists.mine, t("apps.emptyMine"))}
          </section>
          {lists.family.length > 0 && (
            <section>
              <h2>{t("apps.family")}</h2>
              {list(lists.family, t("skins.emptyFamily"))}
            </section>
          )}
          <section>
            <h2>{t("apps.gallery")}</h2>
            <p class="quiet">{t("apps.galleryHint")}</p>
            {list(lists.gallery, t("apps.emptyGallery"))}
          </section>
        </>
      )}
    </Screen>
  );
}
