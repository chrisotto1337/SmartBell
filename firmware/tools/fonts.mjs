// Generates the LVGL fonts for the device from Lexend (same typeface as the app).
// Output is committed, so builds do not need this step. Run: npm run fonts -w firmware
import { execFileSync } from "node:child_process";
import { readFileSync, writeFileSync } from "node:fs";
import { createRequire } from "node:module";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const require = createRequire(import.meta.url);
const here = dirname(fileURLToPath(import.meta.url));
const out = join(here, "..", "core", "ui", "fonts");
const lexend = (weight) =>
  require.resolve(`@fontsource/lexend/files/lexend-latin-${weight}-normal.woff`);

// Latin-1 covers German umlauts and ß. Plus … „ “ ‘ ’ –.
const TEXT = "0x20-0x7E,0xA0-0xFF,0x2026,0x201E,0x201C,0x2018,0x2019,0x2013";

const fonts = [
  { name: "sb_font_time", weight: 300, size: 132, range: "0x20,0x2D,0x30-0x3A" },
  { name: "sb_font_time_bold", weight: 700, size: 132, range: "0x20,0x2D,0x30-0x3A" },
  { name: "sb_font_code", weight: 400, size: 84, range: "0x20,0x21,0x25,0x2B-0x3A,0x3F" },
  { name: "sb_font_title", weight: 600, size: 34, range: TEXT },
  { name: "sb_font_text", weight: 400, size: 26, range: TEXT },
  { name: "sb_font_small", weight: 400, size: 21, range: TEXT },
];

for (const f of fonts) {
  execFileSync(
    "npx",
    [
      "lv_font_conv",
      "--font", lexend(f.weight),
      "--range", f.range,
      "--size", String(f.size),
      "--bpp", "4",
      "--format", "lvgl",
      "--no-compress",
      "--lv-include", "lvgl.h",
      "--lv-font-name", f.name,
      "-o", join(out, `${f.name}.c`),
    ],
    { stdio: "inherit" },
  );
  // Keep build paths out of the committed files.
  const file = join(out, `${f.name}.c`);
  writeFileSync(file, readFileSync(file, "utf8").replace(/--font \S+\/(lexend-[^ ]+)/, "--font $1").replace(/ -o \S+/, ""));
  console.log(`${f.name}: Lexend ${f.weight}, ${f.size}px`);
}
