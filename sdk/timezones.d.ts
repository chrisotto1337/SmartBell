export const DEFAULT_TIME_ZONE: string;
export const TIME_ZONES: { name: string; country: string }[];
export function canonicalTimeZone(name: unknown): string | null;
export function timeZoneRule(name: unknown): string | null;
export function zoneForRule(rule: string): string | null;
