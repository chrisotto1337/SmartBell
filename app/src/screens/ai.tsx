import { useEffect, useState } from "preact/hooks";
import { api, type AgeGroup, type AiMessage, type AiProfile } from "../api";
import { formatDate, t } from "../i18n";
import { Field, Notice, Screen, useAction } from "../ui";

const AGES: AgeGroup[] = ["child", "kid", "teen", "adult"];

/** Talking to Claude, for one member: a parent sets it up, everyone sees the conversation. */
export function AiScreen({ memberId }: { memberId: string }) {
  const [data, setData] = useState<{ configured: boolean; canEdit: boolean; profile: AiProfile } | null>(null);
  const [draft, setDraft] = useState<AiProfile | null>(null);
  const [messages, setMessages] = useState<AiMessage[]>([]);
  const [question, setQuestion] = useState("");
  const [answer, setAnswer] = useState("");
  const action = useAction();
  const load = async () => {
    const d = await api.aiProfile(memberId);
    setData(d);
    setDraft(d.profile);
    setMessages((await api.aiMessages(memberId)).messages);
  };
  useEffect(() => void load().catch(action.setError), [memberId]);
  if (!data || !draft) {
    return (
      <Screen>
        <a href="#/" class="back">{t("family.back")}</a>
        <Notice error={action.error} />
      </Screen>
    );
  }
  const changed = JSON.stringify({ ...draft, updatedAt: null }) !== JSON.stringify({ ...data.profile, updatedAt: null });
  const set = (patch: Partial<AiProfile>) => setDraft({ ...draft, ...patch });

  return (
    <Screen>
      <a href="#/" class="back">{t("family.back")}</a>
      <h1>{t("ai.title")}</h1>
      <p>{t("ai.intro")}</p>
      {!data.configured && <p class="notice">{t("ai.notConfigured")}</p>}

      <section>
        <h2>{t("ai.settings")}</h2>
        {!data.canEdit && <p class="quiet">{t(data.profile.enabled ? "ai.onForYou" : "ai.offForYou")}</p>}
        <fieldset class="form" disabled={!data.canEdit}>
          <label class="switch-row">
            <span>{t("ai.enabled")}</span>
            <span class="switch">
              <input type="checkbox" role="switch" checked={draft.enabled} onChange={(e) => set({ enabled: e.currentTarget.checked })} />
              <span aria-hidden="true" />
            </span>
          </label>
          <fieldset class="segmented">
            <legend>{t("ai.age")}</legend>
            {AGES.map((a) => (
              <label key={a}>
                <input type="radio" name="age" checked={draft.ageGroup === a} onChange={() => set({ ageGroup: a })} />
                <span>{t(`ai.age.${a}`)}</span>
              </label>
            ))}
          </fieldset>
          <Field label={t("ai.daily", { count: draft.dailyQuestions })}>
            {(p) => (
              <input
                {...p}
                type="range"
                min={1}
                max={50}
                value={draft.dailyQuestions}
                onInput={(e) => set({ dailyQuestions: Number(e.currentTarget.value) })}
              />
            )}
          </Field>
          <div class="night-times">
            <Field label={t("ai.quietFrom")}>
              {(p) => <input {...p} type="time" required value={draft.quietFrom} onInput={(e) => set({ quietFrom: e.currentTarget.value })} />}
            </Field>
            <Field label={t("ai.quietTo")}>
              {(p) => <input {...p} type="time" required value={draft.quietTo} onInput={(e) => set({ quietTo: e.currentTarget.value })} />}
            </Field>
          </div>
          <Field label={t("ai.notes")} hint={t("ai.notesHint")}>
            {(p) => <textarea {...p} rows={3} maxLength={500} value={draft.notes} onInput={(e) => set({ notes: e.currentTarget.value })} />}
          </Field>
          {data.canEdit && (
            <button
              type="button"
              class="primary"
              disabled={!changed || action.busy}
              onClick={() =>
                action.run(async () => {
                  await api.saveAiProfile(memberId, draft);
                  await load();
                })
              }
            >
              {t("device.save")}
            </button>
          )}
        </fieldset>
        <details class="safeguards">
          <summary>{t("ai.safeguards")}</summary>
          <ul>
            {(["notice", "check", "prompt", "limits", "log", "privacy"] as const).map((k) => (
              <li key={k}>{t(`ai.safeguard.${k}`)}</li>
            ))}
          </ul>
        </details>
      </section>

      {data.canEdit && data.configured && data.profile.enabled && (
        <section>
          <h2>{t("ai.try")}</h2>
          <form
            class="form"
            onSubmit={(e) => {
              e.preventDefault();
              action.run(async () => {
                const r = await api.tryAi(memberId, question);
                setAnswer(r.reply);
                setQuestion("");
                setMessages((await api.aiMessages(memberId)).messages);
              });
            }}
          >
            <Field label={t("ai.question")} hint={t("ai.tryHint")}>
              {(p) => <input {...p} required maxLength={500} value={question} onInput={(e) => setQuestion(e.currentTarget.value)} />}
            </Field>
            <button class="secondary" disabled={action.busy || !question.trim()}>{t("ai.ask")}</button>
          </form>
          {answer && <p class="ai-answer">{answer}</p>}
        </section>
      )}

      <section>
        <h2>{t("ai.log")}</h2>
        <p class="quiet">{t("ai.logHint")}</p>
        {messages.length === 0 && <p class="quiet">{t("ai.logEmpty")}</p>}
        <ol class="ai-log">
          {messages.map((m, i) => (
            <li key={i} class={m.role === "user" ? "from-kid" : "from-ai"}>
              <span class="quiet">
                {m.role === "user" ? t("ai.fromKid") : "Claude"}, {formatDate(m.at)}
                {m.flagged && <strong class="danger-text"> {t("ai.flagged")}</strong>}
              </span>
              <span class="block">{m.text}</span>
            </li>
          ))}
        </ol>
        {data.canEdit && messages.length > 0 && (
          <button
            class="text danger"
            onClick={() =>
              confirm(t("ai.clearConfirm")) &&
              action.run(async () => {
                await api.clearAiMessages(memberId);
                setMessages([]);
              })
            }
          >
            {t("ai.clear")}
          </button>
        )}
      </section>
      <Notice error={action.error} />
    </Screen>
  );
}
