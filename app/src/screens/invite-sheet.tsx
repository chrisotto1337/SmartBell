import QRCode from "qrcode";
import { useEffect, useRef, useState } from "preact/hooks";
import { inviteUrl, type Invite } from "../api";
import { formatDate, t } from "../i18n";

/** Shows a fresh invitation: QR code to scan, plus share and copy. */
export function InviteSheet({ nickname, invite, onClose }: { nickname: string; invite: Invite; onClose: () => void }) {
  const url = inviteUrl(invite.token);
  const [svg, setSvg] = useState("");
  const [copied, setCopied] = useState(false);
  const dialog = useRef<HTMLDialogElement>(null);

  useEffect(() => {
    QRCode.toString(url, { type: "svg", margin: 1, color: { dark: "#141a3aff", light: "#ffffffff" } }).then(setSvg);
    dialog.current?.showModal();
  }, [url]);

  return (
    <dialog ref={dialog} class="sheet" onClose={onClose}>
      <h2>{t("sheet.title", { nickname })}</h2>
      <p>{t("sheet.text", { nickname })}</p>
      <div class="qr" dangerouslySetInnerHTML={{ __html: svg }} />
      <p class="quiet">{t("invite.expires", { date: formatDate(invite.expiresAt) })}</p>
      <div class="actions">
        {"share" in navigator && (
          <button class="primary" onClick={() => navigator.share({ title: "SmartBell", url }).catch(() => {})}>
            {t("sheet.share")}
          </button>
        )}
        <button
          class="secondary"
          onClick={async () => {
            await navigator.clipboard.writeText(url);
            setCopied(true);
          }}
        >
          {copied ? t("sheet.copied") : t("sheet.copy")}
        </button>
        <button class="text" onClick={() => dialog.current?.close()}>
          {t("sheet.close")}
        </button>
      </div>
    </dialog>
  );
}
