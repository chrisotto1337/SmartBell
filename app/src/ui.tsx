import type { ComponentChildren } from "preact";
import { useEffect, useState } from "preact/hooks";
import { ApiError } from "./api";
import { errorText, locale } from "./i18n";

/** The round face of a SmartBell, showing the real time. */
export function Dial({ caption }: { caption?: string }) {
  const [time, setTime] = useState(() => new Date());
  useEffect(() => {
    const id = setInterval(() => setTime(new Date()), 1000);
    return () => clearInterval(id);
  }, []);
  const parts = new Intl.DateTimeFormat(locale.value, {
    hour: locale.value === "de" ? "2-digit" : "numeric",
    minute: "2-digit",
  }).formatToParts(time);
  const hhmm = parts.filter((p) => p.type !== "dayPeriod").map((p) => p.value).join("").trim();
  const period = parts.find((p) => p.type === "dayPeriod")?.value;
  const day = new Intl.DateTimeFormat(locale.value, { weekday: "long", day: "numeric", month: "long" }).format(time);
  const seconds = time.getSeconds();
  const hourOfDay = time.getHours() + time.getMinutes() / 60;
  // The sun rides along the rim: at the bottom at midnight, at the top at noon.
  const sunAngle = ((hourOfDay / 24) * 360 + 180) % 360;

  return (
    <figure class="dial" aria-label={`${hhmm}${period ? ` ${period}` : ""}, ${day}`}>
      <svg viewBox="0 0 200 200" aria-hidden="true">
        <defs>
          <radialGradient id="glass" cx="50%" cy="35%" r="70%">
            <stop offset="0%" stop-color="#26306a" />
            <stop offset="100%" stop-color="#0f1430" />
          </radialGradient>
        </defs>
        <circle cx="100" cy="100" r="98" class="dial-bezel" />
        <circle cx="100" cy="100" r="90" fill="url(#glass)" />
        {Array.from({ length: 60 }, (_, i) => (
          <line
            key={i}
            x1="100"
            y1="16"
            x2="100"
            y2={i % 5 === 0 ? 23 : 19}
            class={i <= seconds ? "tick tick-on" : "tick"}
            transform={`rotate(${i * 6} 100 100)`}
          />
        ))}
        <circle cx="100" cy="11" r="5" class="dial-sun" transform={`rotate(${sunAngle} 100 100)`} />
      </svg>
      <div class="dial-face">
        <span class="dial-time">
          {hhmm}
          {period && <small class="dial-period">{period}</small>}
        </span>
        <span class="dial-day">{day}</span>
      </div>
      {caption && <figcaption>{caption}</figcaption>}
    </figure>
  );
}

const AVATAR_COLORS = ["#ffb547", "#8ec5ff", "#ff7a8a", "#7fe0c2", "#c3a6ff"];

export function Avatar({ nickname, size = 44 }: { nickname: string; size?: number }) {
  let hash = 0;
  for (const ch of nickname) hash = (hash * 31 + ch.codePointAt(0)!) >>> 0;
  const color = AVATAR_COLORS[hash % AVATAR_COLORS.length];
  return (
    <span class="avatar" style={{ background: color, width: `${size}px`, height: `${size}px`, fontSize: `${Math.round(size * 0.42)}px` }} aria-hidden="true">
      {[...nickname][0]?.toUpperCase()}
    </span>
  );
}

export function Screen({ children, narrow }: { children: ComponentChildren; narrow?: boolean }) {
  return <main class={narrow ? "screen screen-narrow" : "screen"}>{children}</main>;
}

export function Notice({ error }: { error: unknown }) {
  if (!error) return null;
  return (
    <p class="notice" role="alert">
      {errorText(codeOf(error))}
    </p>
  );
}

export function codeOf(error: unknown): string {
  if (error instanceof ApiError) return error.code;
  if (error instanceof Error && (error.name === "NotAllowedError" || error.name === "AbortError")) return "cancelled";
  if (error instanceof Error && error.name === "NotSupportedError") return "unsupported";
  return "server_error";
}

/** Runs an async action and keeps track of busy state and errors. */
export function useAction() {
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<unknown>(null);
  async function run(action: () => Promise<void>) {
    setBusy(true);
    setError(null);
    try {
      await action();
    } catch (e) {
      setError(e);
    } finally {
      setBusy(false);
    }
  }
  return { busy, error, run, setError };
}

let fieldCount = 0;

/** A labelled input with an optional hint that is linked for screen readers. */
export function Field({ label, hint, children }: { label: string; hint?: string; children: (props: { id: string; "aria-describedby"?: string }) => ComponentChildren }) {
  const [id] = useState(() => `field-${++fieldCount}`);
  return (
    <div class="field">
      <label for={id}>{label}</label>
      {children({ id, "aria-describedby": hint ? `${id}-hint` : undefined })}
      {hint && <small id={`${id}-hint`}>{hint}</small>}
    </div>
  );
}
