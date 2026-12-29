/**
 * Time zones a clock can use. Shared by the server, the app and the simulator.
 * People and phones use names ("Atlantic/Canary"), clocks only get the rule
 * ("WET0WEST,M3.5.0/1,M10.5.0"), so they need no database and work offline.
 */
import { ALIASES, RULES } from "./timezones-data.js";

/** What a clock uses when nobody chose a zone (SMARTBELL_TZ in the firmware). */
export const DEFAULT_TIME_ZONE = "Europe/Berlin";

/** @type {Map<string, { country: string, rule: string }>} */
const zones = new Map();
for (const [rule, list] of Object.entries(RULES)) {
  for (const entry of list.split(" ")) {
    const [country, name] = entry.split(":");
    zones.set(name, { country, rule });
  }
}

/** All zones with their country code. */
export const TIME_ZONES = [...zones].map(([name, { country }]) => ({ name, country }));

/** The current name of a zone (phones may use an older one), or null if unknown. */
export function canonicalTimeZone(name) {
  if (typeof name !== "string") return null;
  const current = Object.hasOwn(ALIASES, name) ? ALIASES[name] : name;
  return zones.has(current) ? current : null;
}

/** The rule for the clock, or null if the zone is unknown. */
export function timeZoneRule(name) {
  const current = canonicalTimeZone(name);
  return current && zones.get(current).rule;
}

/** Some zone that follows this rule, or null. */
export function zoneForRule(rule) {
  return Object.hasOwn(RULES, rule) ? RULES[rule].split(" ")[0].split(":")[1] : null;
}
