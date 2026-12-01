import { useEffect, useState } from "preact/hooks";
import { api, type SpotifyStatus } from "../api";
import { formatDate, t } from "../i18n";
import { Notice, Screen, useAction } from "../ui";

const ERRORS = ["device_not_found", "premium_required", "login_expired", "rate_limited"] as const;
function errorText(code: string): string {
  const known = (ERRORS as readonly string[]).includes(code) ? (code as (typeof ERRORS)[number]) : "spotify_error";
  return t(`spotify.error.${known}`);
}

/** Your own Spotify: link it here, then pick a playlist for an alarm. */
export function SpotifyScreen({ result }: { result: string | null }) {
  const [status, setStatus] = useState<SpotifyStatus | null>(null);
  const action = useAction();
  const load = () => api.spotifyStatus().then(setStatus);
  useEffect(() => void load().catch(action.setError), []);

  return (
    <Screen>
      <a href="#/" class="back">{t("family.back")}</a>
      <h1>{t("spotify.title")}</h1>
      {result === "linked" && <p class="quiet">{t("spotify.linkedNow")}</p>}
      {(result === "failed" || result === "cancelled") && (
        <p class="notice" role="alert">{t(result === "failed" ? "spotify.failed" : "spotify.cancelled")}</p>
      )}
      <p>{t("spotify.intro")}</p>
      {status && !status.configured && <p class="quiet">{t("spotify.notConfigured")}</p>}
      {status?.configured && !status.linked && (
        <button
          class="primary"
          disabled={action.busy}
          onClick={() =>
            action.run(async () => {
              const { url } = await api.spotifyLink();
              location.href = url;
            })
          }
        >
          {t("spotify.connect")}
        </button>
      )}
      {status?.linked && (
        <section>
          <p>{t("spotify.linkedAs", { name: status.displayName ?? "" })}</p>
          {status.lastWakeAt && (
            <p class={status.lastError ? "notice" : "quiet"}>
              {status.lastError
                ? t("spotify.lastError", { date: formatDate(status.lastWakeAt), error: errorText(status.lastError) })
                : t("spotify.lastOk", { date: formatDate(status.lastWakeAt) })}
            </p>
          )}
          <p class="quiet">{t("spotify.howTo")}</p>
          <button
            class="text danger"
            onClick={() =>
              confirm(t("spotify.disconnectConfirm")) &&
              action.run(async () => {
                await api.spotifyUnlink();
                await load();
              })
            }
          >
            {t("spotify.disconnect")}
          </button>
        </section>
      )}
      <p class="quiet">{t("spotify.premium")}</p>
      <Notice error={action.error} />
    </Screen>
  );
}
