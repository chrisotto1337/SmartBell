// SmartBell skin format, version 1. Shared by the server, the app and the
// command line check (sdk/validate-skin.mjs). No dependencies.
//
// A skin only describes looks: colors, a pattern, the time style and what
// to show. No code and no pictures, so skins are safe to share.

export const SKIN_VERSION = 1;

/** Every color a skin sets, with what it colors. */
export const COLORS = {
  background: "Clock face",
  time: "Time digits",
  text: "Date, nickname, offline note",
  accent: "Next alarm line",
  ring: "Seconds ring, filled part",
  ringTrack: "Seconds ring, empty part",
  sun: "Sun on the rim (shows the hour)",
  pattern: "Background pattern",
  alarm: "Ringing screen background",
  alarmText: "Ringing screen text",
  button: "Snooze button",
  buttonText: "Snooze button text",
};

export const PATTERNS = ["none", "stars", "dots", "rings", "rays"];
export const TIME_STYLES = ["light", "bold"];
export const SHOW = ["seconds", "sun", "date", "owner"];
export const SHAPES = ["round", "rect"];

/** The look SmartBell ships with. Same colors as the app. */
export const DEFAULT_THEME = Object.freeze({
  version: 1,
  colors: {
    background: "#141a3a",
    time: "#eef1fb",
    text: "#9aa3c7",
    accent: "#ffb547",
    ring: "#8ec5ff",
    ringTrack: "#1e2652",
    sun: "#ffb547",
    pattern: "#2e3870",
    alarm: "#ffb547",
    alarmText: "#2b1a00",
    button: "#141a3a",
    buttonText: "#eef1fb",
  },
  pattern: "none",
  timeStyle: "light",
  show: { seconds: true, sun: true, date: true, owner: true },
});

/** Starting points for new skins. */
export const PRESETS = [
  { id: "night", name: { de: "Nacht", en: "Night" }, theme: DEFAULT_THEME },
  {
    id: "sunrise",
    name: { de: "Sonnenaufgang", en: "Sunrise" },
    theme: {
      colors: {
        background: "#3b1f4a", time: "#ffe7c2", text: "#f2b8a2", accent: "#ffd166", ring: "#ff8c69",
        ringTrack: "#4f2a5e", sun: "#ffd166", pattern: "#5a3166", alarm: "#ff8c69", alarmText: "#2a0f12",
        button: "#3b1f4a", buttonText: "#ffe7c2",
      },
      pattern: "rays",
      timeStyle: "bold",
    },
  },
  {
    id: "forest",
    name: { de: "Wald", en: "Forest" },
    theme: {
      colors: {
        background: "#0f2a1f", time: "#e6f4e0", text: "#9cc4a4", accent: "#c6e86b", ring: "#7fd18b",
        ringTrack: "#1b3d2d", sun: "#f4d35e", pattern: "#1f4632", alarm: "#c6e86b", alarmText: "#142409",
        button: "#0f2a1f", buttonText: "#e6f4e0",
      },
      pattern: "dots",
    },
  },
  {
    id: "ocean",
    name: { de: "Ozean", en: "Ocean" },
    theme: {
      colors: {
        background: "#062a3d", time: "#e0f7ff", text: "#8cc4d8", accent: "#5ee6d0", ring: "#4cc3ff",
        ringTrack: "#0c3c55", sun: "#ffe08a", pattern: "#0f4a66", alarm: "#5ee6d0", alarmText: "#03241f",
        button: "#062a3d", buttonText: "#e0f7ff",
      },
      pattern: "rings",
    },
  },
  {
    id: "candy",
    name: { de: "Bonbon", en: "Candy" },
    theme: {
      colors: {
        background: "#ffe4ef", time: "#5b1a4a", text: "#a4507f", accent: "#d6336c", ring: "#ff6fa8",
        ringTrack: "#ffc9dc", sun: "#ffb000", pattern: "#ffb3cf", alarm: "#ff6fa8", alarmText: "#3a0a2a",
        button: "#5b1a4a", buttonText: "#ffe4ef",
      },
      pattern: "stars",
      timeStyle: "bold",
    },
  },
];

const HEX = /^#[0-9a-fA-F]{6}$/;
const MAX_BYTES = 1500;

function isObject(v) {
  return v !== null && typeof v === "object" && !Array.isArray(v);
}

/** Checks the style part (shared by the theme and its variants). */
function checkStyle(input, path, errors, partial) {
  const out = {};
  for (const key of Object.keys(input)) {
    if (!["colors", "pattern", "timeStyle", "show"].includes(key)) errors.push(`${path}${key}: unknown field`);
  }
  if (input.colors !== undefined) {
    if (!isObject(input.colors)) errors.push(`${path}colors: must be an object`);
    else {
      out.colors = {};
      for (const [k, v] of Object.entries(input.colors)) {
        if (!(k in COLORS)) errors.push(`${path}colors.${k}: unknown color, use one of ${Object.keys(COLORS).join(", ")}`);
        else if (typeof v !== "string" || !HEX.test(v)) errors.push(`${path}colors.${k}: must look like #12ab9f`);
        else out.colors[k] = v.toLowerCase();
      }
    }
  }
  if (input.pattern !== undefined) {
    if (!PATTERNS.includes(input.pattern)) errors.push(`${path}pattern: use one of ${PATTERNS.join(", ")}`);
    else out.pattern = input.pattern;
  }
  if (input.timeStyle !== undefined) {
    if (!TIME_STYLES.includes(input.timeStyle)) errors.push(`${path}timeStyle: use one of ${TIME_STYLES.join(", ")}`);
    else out.timeStyle = input.timeStyle;
  }
  if (input.show !== undefined) {
    if (!isObject(input.show)) errors.push(`${path}show: must be an object`);
    else {
      out.show = {};
      for (const [k, v] of Object.entries(input.show)) {
        if (!SHOW.includes(k)) errors.push(`${path}show.${k}: unknown, use one of ${SHOW.join(", ")}`);
        else if (typeof v !== "boolean") errors.push(`${path}show.${k}: must be true or false`);
        else out.show[k] = v;
      }
    }
  }
  if (!partial) {
    out.colors = { ...DEFAULT_THEME.colors, ...out.colors };
    out.pattern ??= DEFAULT_THEME.pattern;
    out.timeStyle ??= DEFAULT_THEME.timeStyle;
    out.show = { ...DEFAULT_THEME.show, ...out.show };
  }
  return out;
}

/**
 * Validates a skin theme. Missing fields get the default. Returns the full,
 * normalized theme, or a list of errors written for people (and Claude).
 */
export function validateTheme(input) {
  const errors = [];
  if (!isObject(input)) return { ok: false, errors: ["the skin must be a JSON object"] };
  for (const key of Object.keys(input)) {
    if (!["version", "colors", "pattern", "timeStyle", "show", "variants"].includes(key)) {
      errors.push(`${key}: unknown field`);
    }
  }
  if (input.version !== undefined && input.version !== SKIN_VERSION) errors.push(`version: must be ${SKIN_VERSION}`);
  const { colors, pattern, timeStyle, show } = input;
  const theme = { version: SKIN_VERSION, ...checkStyle({ colors, pattern, timeStyle, show }, "", errors, false) };

  if (input.variants !== undefined) {
    if (!isObject(input.variants)) errors.push("variants: must be an object");
    else {
      theme.variants = {};
      for (const [shape, style] of Object.entries(input.variants)) {
        if (!SHAPES.includes(shape)) errors.push(`variants.${shape}: use one of ${SHAPES.join(", ")}`);
        else if (!isObject(style)) errors.push(`variants.${shape}: must be an object`);
        else theme.variants[shape] = checkStyle(style, `variants.${shape}.`, errors, true);
      }
    }
  }
  if (new TextEncoder().encode(JSON.stringify(theme)).length > MAX_BYTES) errors.push("the skin is too large");
  return errors.length ? { ok: false, errors } : { ok: true, theme };
}

/** The theme a device of this shape gets: variant merged in, variants removed. */
export function resolveTheme(theme, shape = "round") {
  const variant = theme.variants?.[shape] ?? {};
  return {
    version: SKIN_VERSION,
    colors: { ...theme.colors, ...variant.colors },
    pattern: variant.pattern ?? theme.pattern,
    timeStyle: variant.timeStyle ?? theme.timeStyle,
    show: { ...theme.show, ...variant.show },
  };
}

function luminance(hex) {
  const [r, g, b] = [1, 3, 5].map((i) => {
    const c = parseInt(hex.slice(i, i + 2), 16) / 255;
    return c <= 0.03928 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4;
  });
  return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

/** WCAG contrast ratio between two colors, 1 to 21. */
export function contrast(a, b) {
  const [hi, lo] = [luminance(a), luminance(b)].sort((x, y) => y - x);
  return (hi + 0.05) / (lo + 0.05);
}

/** Text that would be hard to read from the bed. Public skins must have none. */
export const READABLE_PAIRS = [
  ["time", "background"],
  ["accent", "background"],
  ["alarmText", "alarm"],
  ["buttonText", "button"],
];

export function readabilityProblems(theme) {
  const resolved = resolveTheme(theme);
  return READABLE_PAIRS.filter(([fg, bg]) => contrast(resolved.colors[fg], resolved.colors[bg]) < 3).map(
    ([fg, bg]) => ({ fg, bg, ratio: Math.round(contrast(resolved.colors[fg], resolved.colors[bg]) * 10) / 10 }),
  );
}
