import { useEffect, useState } from "preact/hooks";
import { api, type Device, type Skin } from "../api";
import { t } from "../i18n";
import { go } from "../router";
import { SkinThumb } from "../skin-preview";
import { Notice, Screen, useAction } from "../ui";

export function statusText(skin: Skin): string | null {
  if (skin.review === "pending") return t("skins.pending");
  if (skin.review === "rejected") return t("skins.rejected");
  if (skin.visibility === "public") return t("skins.public");
  if (skin.visibility === "family") return t("skins.familyVis");
  if (skin.visibility === "private") return t("skins.private");
  return null;
}

/** All skins. With a device, tapping a skin puts it on that clock. */
export function SkinsScreen({ deviceId }: { deviceId: string | null }) {
  const [lists, setLists] = useState<{ mine: Skin[]; family: Skin[]; gallery: Skin[] } | null>(null);
  const [device, setDevice] = useState<Device | null>(null);
  const action = useAction();

  useEffect(() => {
    api.skins().then(setLists).catch(action.setError);
    if (deviceId) api.device(deviceId).then((r) => setDevice(r.device)).catch(action.setError);
  }, [deviceId]);

  const pick = (skinId: string | null) =>
    action.run(async () => {
      await api.setDeviceSkin(deviceId!, skinId);
      go(`/device/${deviceId}`);
    });

  const open = (skin: Skin) => (deviceId ? pick(skin.id) : go(`/skin/${skin.id}`));

  const grid = (skins: Skin[], empty: string) =>
    skins.length === 0 ? (
      <p class="quiet">{empty}</p>
    ) : (
      <ul class="skin-grid">
        {skins.map((s) => (
          <li key={s.id}>
            <button class={device?.skin?.id === s.id ? "skin-card current" : "skin-card"} onClick={() => open(s)}>
              <SkinThumb theme={s.theme} />
              <strong>{s.name}</strong>
              <span class="quiet">{s.mine ? statusText(s) : t("skins.by", { author: s.author })}</span>
            </button>
          </li>
        ))}
      </ul>
    );

  return (
    <Screen>
      <a href={deviceId ? `#/device/${deviceId}` : "#/"} class="back">{t("family.back")}</a>
      <h1>{device ? t("skins.pickFor", { name: device.name }) : t("skins.title")}</h1>
      <Notice error={action.error} />

      {deviceId && (
        <ul class="skin-grid">
          <li>
            <button class={device && !device.skin ? "skin-card current" : "skin-card"} onClick={() => pick(null)}>
              <SkinThumb theme={null} />
              <strong>{t("skins.default")}</strong>
              <span class="quiet">{t("skins.defaultHint")}</span>
            </button>
          </li>
        </ul>
      )}

      {!deviceId && (
        <a href="#/skin/new" class="button primary">
          {t("skins.new")}
        </a>
      )}

      {lists && (
        <>
          <section>
            <h2>{t("skins.mine")}</h2>
            {grid(lists.mine, t("skins.emptyMine"))}
          </section>
          {lists.family.length > 0 && (
            <section>
              <h2>{t("skins.family")}</h2>
              {grid(lists.family, t("skins.emptyFamily"))}
            </section>
          )}
          <section>
            <h2>{t("skins.gallery")}</h2>
            <p class="quiet">{t("skins.galleryHint")}</p>
            {grid(lists.gallery, t("skins.emptyGallery"))}
          </section>
        </>
      )}
    </Screen>
  );
}
