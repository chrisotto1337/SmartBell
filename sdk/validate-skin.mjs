#!/usr/bin/env node
// Checks skin files: node sdk/validate-skin.mjs creations/<nickname>/skins/*.json
import { readFileSync } from "node:fs";
import { readabilityProblems, validateTheme } from "./skin.js";

const files = process.argv.slice(2);
if (files.length === 0) {
  console.error("usage: node sdk/validate-skin.mjs <skin.json> [...]");
  process.exit(2);
}

let failed = false;
for (const file of files) {
  let data;
  try {
    data = JSON.parse(readFileSync(file, "utf8"));
  } catch (error) {
    console.log(`✗ ${file}: not valid JSON (${error.message})`);
    failed = true;
    continue;
  }
  // A skin file has a name and a theme.
  const problems = [];
  if (typeof data.name !== "string" || data.name.trim().length < 1 || data.name.length > 30) {
    problems.push("name: 1 to 30 characters");
  }
  const result = validateTheme(data.theme);
  if (!result.ok) problems.push(...result.errors.map((e) => `theme.${e}`));
  if (problems.length) {
    failed = true;
    console.log(`✗ ${file}`);
    for (const p of problems) console.log(`    ${p}`);
    continue;
  }
  const hard = readabilityProblems(result.theme);
  console.log(`✓ ${file}`);
  for (const h of hard) console.log(`    hint: ${h.fg} on ${h.bg} is hard to read (contrast ${h.ratio}, needs 3 for public skins)`);
}
process.exit(failed ? 1 : 0);
