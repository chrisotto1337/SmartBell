import { useEffect, useState } from "preact/hooks";
import { api, type Device } from "../api";
import { t } from "../i18n";

const batteryLow = (d: Device) => !!d.battery && d.battery.percent <= 15 && !d.battery.charging;

/** The clocks of one member, with a way to connect another one. */
export function ClockList({ memberId, nickname, own }: { memberId?: string; nickname: string; own: boolean }) {
  const [devices, setDevices] = useState<Device[] | null>(null);

  useEffect(() => {
    api
      .devices(memberId)
      .then((r) => setDevices(r.devices))
      .catch(() => setDevices([]));
  }, [memberId]);

  if (devices === null) return null;
  const pairLink = memberId && !own ? `#/pair?member=${memberId}` : "#/pair";

  return (
    <div class="clocks">
      {devices.length === 0 && <p class="quiet">{t("clocks.empty")}</p>}
      {devices.length > 0 && (
        <nav class="links">
          {devices.map((d) => (
            <a key={d.id} href={`#/device/${d.id}`} class="link-row">
              <span class="clock-row">
                <span class={d.online ? "dot dot-on" : "dot"} aria-hidden="true" />
                <span>
                  {d.name}
                  <span class="quiet block">
                    {d.online ? t("clocks.online") : t("clocks.offline")}
                    {d.battery && (
                      <>
                        {", "}
                        <span class={batteryLow(d) ? "battery-low" : undefined}>
                          {t(d.battery.charging ? "device.batteryCharging" : "device.battery", {
                            percent: String(d.battery.percent),
                          })}
                        </span>
                      </>
                    )}
                  </span>
                </span>
              </span>
            </a>
          ))}
        </nav>
      )}
      <a href={pairLink} class={own ? "button secondary" : "text-link"}>
        {own ? t("clocks.connect") : t("clocks.connectFor", { nickname })}
      </a>
    </div>
  );
}
