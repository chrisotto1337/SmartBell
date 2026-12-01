export type ColorKey =
  | "background"
  | "time"
  | "text"
  | "accent"
  | "ring"
  | "ringTrack"
  | "sun"
  | "pattern"
  | "alarm"
  | "alarmText"
  | "button"
  | "buttonText";
export type Pattern = "none" | "stars" | "dots" | "rings" | "rays";
export type TimeStyle = "light" | "bold";
export type ShowKey = "seconds" | "sun" | "date" | "owner";
export type Shape = "round" | "rect";

export interface SkinStyle {
  colors: Record<ColorKey, string>;
  pattern: Pattern;
  timeStyle: TimeStyle;
  show: Record<ShowKey, boolean>;
}

export interface Theme extends SkinStyle {
  version: 1;
  variants?: Partial<Record<Shape, Partial<Omit<SkinStyle, "colors" | "show">> & {
    colors?: Partial<Record<ColorKey, string>>;
    show?: Partial<Record<ShowKey, boolean>>;
  }>>;
}

export type ResolvedTheme = SkinStyle & { version: 1 };

export const SKIN_VERSION: 1;
export const COLORS: Record<ColorKey, string>;
export const PATTERNS: Pattern[];
export const TIME_STYLES: TimeStyle[];
export const SHOW: ShowKey[];
export const SHAPES: Shape[];
export const DEFAULT_THEME: Theme;
export const PRESETS: { id: string; name: { de: string; en: string }; theme: Partial<Theme> }[];
export const READABLE_PAIRS: [ColorKey, ColorKey][];

export function validateTheme(input: unknown): { ok: true; theme: Theme } | { ok: false; errors: string[] };
export function resolveTheme(theme: Theme, shape?: Shape | string): ResolvedTheme;
export function contrast(a: string, b: string): number;
export function readabilityProblems(theme: Theme): { fg: ColorKey; bg: ColorKey; ratio: number }[];
