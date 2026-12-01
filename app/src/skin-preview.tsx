import { useEffect, useMemo, useRef, useState } from "preact/hooks";
import { resolveTheme, type Theme } from "../../sdk/skin.js";
import { locale } from "./i18n";

/**
 * The real clock: the simulator (firmware core as WebAssembly) in preview
 * mode. What you see here is exactly what the display shows.
 */
export function LivePreview({
  theme,
  owner,
  ringing,
  app,
  restart = 0,
}: {
  theme: Theme;
  owner: string;
  ringing: boolean;
  app?: string;
  restart?: number;
}) {
  const frame = useRef<HTMLIFrameElement>(null);
  const [ready, setReady] = useState(false);

  useEffect(() => {
    const onMessage = (e: MessageEvent) => {
      if (e.origin === location.origin && e.source === frame.current?.contentWindow && e.data?.type === "smartbell-preview-ready") {
        setReady(true);
      }
    };
    addEventListener("message", onMessage);
    return () => removeEventListener("message", onMessage);
  }, []);

  const skin = useMemo(() => resolveTheme(theme), [theme]);
  useEffect(() => {
    if (!ready) return;
    const timer = setTimeout(() => {
      frame.current?.contentWindow?.postMessage(
        { type: "smartbell-preview", skin, owner, locale: locale.value, ring: ringing, app },
        location.origin,
      );
    }, app === undefined ? 80 : 600);
    return () => clearTimeout(timer);
  }, [ready, skin, owner, ringing, locale.value, app, restart]);

  return (
    <div class="live-preview">
      <iframe ref={frame} src="/sim/?preview=1" title="SmartBell" tabIndex={-1} />
    </div>
  );
}

/** A small drawing of a skin for lists. Close to the clock, not exact. */
export function SkinThumb({ theme, size = 96 }: { theme: Theme | null; size?: number }) {
  const t = theme ? resolveTheme(theme) : null;
  const c = t?.colors;
  const bold = t?.timeStyle === "bold";
  const pattern = t?.pattern ?? "none";
  return (
    <svg width={size} height={size} viewBox="0 0 100 100" aria-hidden="true" class="thumb">
      <circle cx="50" cy="50" r="49" fill={c?.background ?? "#141a3a"} />
      {pattern === "rings" && [18, 29, 40].map((r) => <circle key={r} cx="50" cy="50" r={r} fill="none" stroke={c!.pattern} stroke-width="1.2" />)}
      {pattern === "dots" &&
        Array.from({ length: 81 }, (_, i) => [((i % 9) - 4) * 9, (Math.floor(i / 9) - 4) * 9])
          .filter(([x, y]) => x! * x! + y! * y! < 42 * 42)
          .map(([x, y]) => <circle key={`${x},${y}`} cx={50 + x!} cy={50 + y!} r="1.4" fill={c!.pattern} />)}
      {pattern === "stars" &&
        [[22, 30], [70, 22], [80, 60], [30, 75], [55, 85], [15, 55], [62, 40], [40, 18]].map(([x, y]) => (
          <circle key={`${x}`} cx={x} cy={y} r="1.6" fill={c!.pattern} />
        ))}
      {pattern === "rays" &&
        Array.from({ length: 16 }, (_, i) => {
          const a = (i / 16) * Math.PI * 2;
          return (
            <line key={i} x1={50 + Math.sin(a) * 32} y1={50 - Math.cos(a) * 32} x2={50 + Math.sin(a) * 47} y2={50 - Math.cos(a) * 47} stroke={c!.pattern} stroke-width="2" stroke-linecap="round" />
          );
        })}
      {(t?.show.seconds ?? true) && (
        <path d="M50 3 A47 47 0 0 1 90 26" fill="none" stroke={c?.ring ?? "#8ec5ff"} stroke-width="1.6" />
      )}
      {(t?.show.sun ?? true) && <circle cx="6" cy="50" r="3" fill={c?.sun ?? "#ffb547"} />}
      <text x="50" y="56" text-anchor="middle" font-size="24" font-weight={bold ? 700 : 300} fill={c?.time ?? "#eef1fb"} font-family="Lexend Variable, sans-serif">
        07:12
      </text>
      <rect x="32" y="66" width="36" height="3" rx="1.5" fill={c?.accent ?? "#ffb547"} />
    </svg>
  );
}
