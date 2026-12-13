import { useEffect, useState } from "preact/hooks";
import { api, type Invite, type PendingSkin } from "../api";
import { SkinThumb } from "../skin-preview";
import { formatDate, t } from "../i18n";
import { Field, Notice, Screen, useAction } from "../ui";
import { InviteSheet } from "./invite-sheet";

type FamilyInfo = { id: string; name: string; createdAt: number; memberCount: number };

export function PlatformScreen() {
  const [families, setFamilies] = useState<FamilyInfo[]>([]);
  const [name, setName] = useState("");
  const [adminNickname, setAdminNickname] = useState("");
  const [sheet, setSheet] = useState<{ nickname: string; invite: Invite } | null>(null);
  const { busy, error, run } = useAction();

  const [pending, setPending] = useState<PendingSkin[]>([]);
  const review = useAction();
  const load = () => {
    api.pendingSkins().then((r) => setPending(r.skins)).catch(() => {});
    return api.families().then((r) => setFamilies(r.families));
  };
  useEffect(() => void load(), []);

  return (
    <Screen>
      <a href="#/" class="back">{t("family.back")}</a>
      <h1>{t("platform.title")}</h1>

      <section>
        <ul class="rows">
          {families.map((f) => (
            <li key={f.id} class="row">
              <div>
                <strong>{f.name}</strong>
                <div class="quiet">{t("platform.members", { count: f.memberCount })}</div>
              </div>
              <span class="quiet">{formatDate(f.createdAt)}</span>
            </li>
          ))}
        </ul>
      </section>

      <section>
        <h2>{t("review.title")}</h2>
        {pending.length === 0 && <p class="quiet">{t("review.empty")}</p>}
        <ul class="rows">
          {pending.map((s) => (
            <li key={s.id} class="row review-row">
              <SkinThumb theme={s.theme} size={72} />
              <div class="review-info">
                <strong>{s.name}</strong>
                <div class="quiet">{t("review.from", { author: s.author, family: s.family })}</div>
                <div class="review-actions">
                  <button class="secondary" disabled={s.problems.length > 0} onClick={() => review.run(async () => { await api.reviewSkin(s.id, "approve"); await load(); })}>
                    {t("review.approve")}
                  </button>
                  <button class="text danger" onClick={() => review.run(async () => { await api.reviewSkin(s.id, "reject"); await load(); })}>
                    {t("review.reject")}
                  </button>
                </div>
              </div>
            </li>
          ))}
        </ul>
        <Notice error={review.error} />
      </section>

      <section>
        <h2>{t("platform.add")}</h2>
        <p class="quiet">{t("platform.addHint")}</p>
        <form
          class="form"
          onSubmit={(e) => {
            e.preventDefault();
            run(async () => {
              const { invite } = await api.createFamily(name.trim(), adminNickname.trim());
              setSheet({ nickname: adminNickname.trim(), invite });
              setName("");
              setAdminNickname("");
              await load();
            });
          }}
        >
          <Field label={t("platform.name")}>
            {(p) => <input {...p} required maxLength={60} value={name} onInput={(e) => setName(e.currentTarget.value)} />}
          </Field>
          <Field label={t("platform.adminNickname")} hint={t("family.nicknameHint")}>
            {(p) => <input {...p} required minLength={2} maxLength={24} value={adminNickname} onInput={(e) => setAdminNickname(e.currentTarget.value)} />}
          </Field>
          <button class="primary" disabled={busy}>{t("platform.addButton")}</button>
          <Notice error={error} />
        </form>
      </section>

      {sheet && <InviteSheet nickname={sheet.nickname} invite={sheet.invite} onClose={() => setSheet(null)} />}
    </Screen>
  );
}
