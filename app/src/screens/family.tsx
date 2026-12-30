import { useEffect, useState } from "preact/hooks";
import { api, type FamilyMember, type Invite, type Me, type ScriptApp } from "../api";
import { formatDate, t } from "../i18n";
import { Avatar, Field, Notice, Screen, useAction } from "../ui";
import { ClockList } from "./clocks";
import { InviteSheet } from "./invite-sheet";

export function FamilyScreen({ me }: { me: Me }) {
  const [familyName, setFamilyName] = useState(me.family?.name ?? "");
  const [members, setMembers] = useState<FamilyMember[]>([]);
  const [sheet, setSheet] = useState<{ nickname: string; invite: Invite } | null>(null);
  const [pendingApps, setPendingApps] = useState<ScriptApp[]>([]);
  const [open, setOpen] = useState<string | null>(null);
  const [nickname, setNickname] = useState("");
  const [makeAdmin, setMakeAdmin] = useState(false);
  const add = useAction();
  const manage = useAction();

  const load = () => {
    api.apps().then((r) => setPendingApps([...r.mine, ...r.family].filter((a) => a.canApprove))).catch(() => {});
    return api.family().then((r) => {
      setFamilyName(r.family.name);
      setMembers(r.members);
    });
  };
  useEffect(() => void load(), []);

  function status(m: FamilyMember): string {
    if (m.pendingInvitation && m.passkeyCount === 0) return t("family.pending", { date: formatDate(m.pendingInvitation.expiresAt) });
    if (m.passkeyCount === 0) return t("family.noDevice");
    const logins = m.passkeyCount === 1 ? t("family.device") : t("family.devices", { count: m.passkeyCount });
    return m.deviceCount > 0 ? `${logins}, ${t("family.clocks", { count: m.deviceCount })}` : logins;
  }

  const self = me.member;
  const canModify = (m: FamilyMember) => m.id !== self.id && !m.isMaintainer && (m.role === "member" || self.isMaintainer);
  const canInvite = (m: FamilyMember) => m.id === self.id || canModify(m) || (!m.isMaintainer && m.passkeyCount === 0);

  return (
    <Screen>
      <a href="#/" class="back">{t("family.back")}</a>
      <h1>{t("family.title", { family: familyName })}</h1>

      <section>
        <h2>{t("family.members")}</h2>
        <ul class="rows">
          {members.map((m) => (
            <li key={m.id} class="member">
              <button
                class="member-head"
                aria-expanded={open === m.id}
                onClick={() => setOpen(open === m.id ? null : m.id)}
              >
                <Avatar nickname={m.nickname} />
                <span class="member-name">
                  <strong>{m.nickname}</strong>
                  {m.id === self.id && <span class="tag">{t("family.you")}</span>}
                  {m.role === "admin" && <span class="tag">{t("family.roleAdmin")}</span>}
                  <span class="quiet">{status(m)}</span>
                </span>
              </button>
              {open === m.id && m.id !== self.id && canModify(m) && (
                <div class="member-clocks">
                  <ClockList memberId={m.id} nickname={m.nickname} own={false} />
                </div>
              )}
              {open === m.id && (m.id === self.id || canModify(m)) && (
                <AppTime key={`${m.id}:${m.appMinutes}`} member={m} reload={load} />
              )}
              {open === m.id && (
                <div class="member-actions">
                  {(m.id === self.id || canModify(m)) && (
                    <a class="secondary button" href={`#/ai/${m.id}`}>
                      {t("ai.link")}
                    </a>
                  )}
                  {canInvite(m) && (
                    <button
                      class="secondary"
                      onClick={() =>
                        manage.run(async () => {
                          const { invite } = await api.newInvite(m.id);
                          setSheet({ nickname: m.nickname, invite });
                          await load();
                        })
                      }
                    >
                      {t("family.invite")}
                    </button>
                  )}
                  {m.pendingInvitation && canInvite(m) && (
                    <button class="text" onClick={() => manage.run(async () => { await api.cancelInvite(m.id); await load(); })}>
                      {t("family.cancelInvite")}
                    </button>
                  )}
                  {canModify(m) && (
                    <>
                      <button
                        class="text"
                        onClick={() => manage.run(async () => { await api.setRole(m.id, m.role === "admin" ? "member" : "admin"); await load(); })}
                      >
                        {m.role === "admin" ? t("family.toMember") : t("family.toAdmin")}
                      </button>
                      {m.passkeyCount > 0 && (
                        <button
                          class="text danger"
                          onClick={() =>
                            confirm(t("family.signOutConfirm", { nickname: m.nickname })) &&
                            manage.run(async () => { await api.signOutEverywhere(m.id); await load(); })
                          }
                        >
                          {t("family.signOut")}
                        </button>
                      )}
                      <button
                        class="text danger"
                        onClick={() =>
                          confirm(t("family.removeConfirm", { nickname: m.nickname })) &&
                          manage.run(async () => { await api.removeMember(m.id); setOpen(null); await load(); })
                        }
                      >
                        {t("family.remove")}
                      </button>
                    </>
                  )}
                </div>
              )}
            </li>
          ))}
        </ul>
        <Notice error={manage.error} />
      </section>

      {pendingApps.length > 0 && (
        <section>
          <h2>{t("family.pendingApps")}</h2>
          <nav class="links">
            {pendingApps.map((a) => (
              <a key={a.id} href={`#/app/${a.id}`} class="link-row">
                <span>
                  {a.name}
                  <span class="quiet block">{t("skins.by", { author: a.author })}</span>
                </span>
                <span class="quiet">{t("family.showCode")}</span>
              </a>
            ))}
          </nav>
        </section>
      )}

      <section>
        <h2>{t("family.add")}</h2>
        <form
          class="form"
          onSubmit={(e) => {
            e.preventDefault();
            add.run(async () => {
              const { member, invite } = await api.addMember(nickname.trim(), makeAdmin ? "admin" : "member");
              setSheet({ nickname: member.nickname, invite });
              setNickname("");
              setMakeAdmin(false);
              await load();
            });
          }}
        >
          <Field label={t("family.nickname")} hint={t("family.nicknameHint")}>
            {(p) => <input {...p} required minLength={2} maxLength={24} value={nickname} onInput={(e) => setNickname(e.currentTarget.value)} />}
          </Field>
          <label class="check">
            <input type="checkbox" checked={makeAdmin} onChange={(e) => setMakeAdmin(e.currentTarget.checked)} />
            <span>{t("family.makeAdmin")}</span>
          </label>
          <button class="primary" disabled={add.busy}>{t("family.addButton")}</button>
          <Notice error={add.error} />
        </form>
      </section>

      {sheet && <InviteSheet nickname={sheet.nickname} invite={sheet.invite} onClose={() => setSheet(null)} />}
    </Screen>
  );
}

/** Daily budget for all apps on this member's clocks. */
function AppTime({ member, reload }: { member: FamilyMember; reload: () => Promise<void> }) {
  const [on, setOn] = useState(member.appMinutes !== null);
  const [minutes, setMinutes] = useState(String(member.appMinutes ?? 10));
  const action = useAction();
  const wanted = on ? Number(minutes) : null;
  return (
    <form
      class="form member-clocks"
      onSubmit={(e) => {
        e.preventDefault();
        action.run(async () => {
          await api.setAppTime(member.id, wanted);
          await reload();
        });
      }}
    >
      <h3>{t("appTime.title")}</h3>
      <label class="switch-row">
        <span>{t("appTime.on")}</span>
        <span class="switch">
          <input type="checkbox" role="switch" checked={on} onChange={(e) => setOn(e.currentTarget.checked)} />
          <span aria-hidden="true" />
        </span>
      </label>
      {on && (
        <Field label={t("appTime.minutes")} hint={t("appTime.hint")}>
          {(p) => (
            <input
              {...p}
              type="number"
              inputMode="numeric"
              required
              min={1}
              max={240}
              step={1}
              value={minutes}
              onInput={(e) => setMinutes(e.currentTarget.value)}
            />
          )}
        </Field>
      )}
      <button class="secondary" disabled={action.busy || wanted === member.appMinutes}>
        {t("device.save")}
      </button>
      <Notice error={action.error} />
    </form>
  );
}
