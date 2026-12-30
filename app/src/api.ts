import { startAuthentication, startRegistration } from "@simplewebauthn/browser";
import type { ColorKey, Theme } from "../../sdk/skin.js";

export type Role = "admin" | "member";
export type Locale = "de" | "en";

export interface Member {
  id: string;
  nickname: string;
  role: Role;
  isMaintainer: boolean;
  locale: Locale | null;
  createdAt: number;
}

export interface FamilyMember extends Member {
  passkeyCount: number;
  deviceCount: number;
  /** Minutes of apps per day on their clocks, null: no limit. */
  appMinutes: number | null;
  pendingInvitation: { id: string; expiresAt: number } | null;
}

export interface Me {
  member: Member;
  family: { id: string; name: string } | null;
}

export interface Passkey {
  id: string;
  label: string | null;
  createdAt: number;
  lastUsedAt: number | null;
  synced: boolean;
}

export interface Invite {
  token: string;
  expiresAt: number;
}

export type Sound = "chime" | "birds" | "beep";

export interface Device {
  id: string;
  name: string;
  owner: { id: string; nickname: string };
  firmware: string | null;
  pairedAt: number;
  lastSeenAt: number | null;
  online: boolean;
  skin: { id: string; name: string } | null;
  apps: { id: string; name: string }[];
  appLimit: { minutes: number | null; supported: boolean };
  night: Night;
  timeZone: { name: string; supported: boolean };
  battery: { percent: number; charging: boolean; at: number } | null;
  wifi: WifiState;
  plugins: {
    supported: boolean;
    installed: { name: string; version: string; title: string }[];
    status: { safeMode: boolean; plugins: { name: string; version: string; state: string; error: string }[] } | null;
    statusAt: number | null;
  };
}

export interface Plugin {
  name: string;
  version: string;
  title: string;
  description: string;
  size: number;
  publishedAt: number;
  clocks?: number;
}

export interface Night {
  enabled: boolean;
  from: string;
  to: string;
  brightness: number;
}

export interface ScriptApp {
  id: string;
  name: string;
  description: string;
  code: string;
  author: string;
  mine: boolean;
  canEdit: boolean;
  canApprove: boolean;
  installable: boolean;
  visibility?: Visibility;
  familyStatus?: "pending" | "approved";
  review?: Review;
  approvedCode?: string | null;
  updatedAt: number;
}

export interface PendingApp {
  id: string;
  name: string;
  description: string;
  code: string;
  author: string;
  family: string;
}

export type Visibility = "private" | "family" | "public";
export type Review = "none" | "pending" | "approved" | "rejected";

export interface Skin {
  id: string;
  name: string;
  theme: Theme;
  author: string;
  mine: boolean;
  canEdit: boolean;
  visibility?: Visibility;
  review?: Review;
  problems: { fg: ColorKey; bg: ColorKey; ratio: number }[];
  updatedAt: number;
}

export interface PendingSkin {
  id: string;
  name: string;
  theme: Theme;
  author: string;
  family: string;
  problems: Skin["problems"];
}

export interface Alarm {
  id: string;
  time: string;
  /** bit 0 = Monday .. bit 6 = Sunday, 0 = once */
  days: number;
  enabled: boolean;
  snooze: number;
  sound: Sound;
  label: string;
  music: AlarmMusic | null;
}

export type AlarmInput = Omit<Alarm, "id" | "music">;

/** A Spotify playlist for an alarm, played on a Spotify Connect device. */
export interface AlarmMusic {
  uri: string;
  name: string;
  deviceId: string | null;
  deviceName: string;
  volume: number;
}

export type AgeGroup = "child" | "kid" | "teen" | "adult";

export interface AiProfile {
  enabled: boolean;
  ageGroup: AgeGroup;
  dailyQuestions: number;
  quietFrom: string;
  quietTo: string;
  notes: string;
  updatedAt?: number | null;
}

export interface AiMessage {
  role: "user" | "assistant";
  text: string;
  flagged: boolean;
  at: number;
}

export interface SpotifyStatus {
  configured: boolean;
  linked: boolean;
  displayName: string | null;
  lastWakeAt: number | null;
  lastError: string | null;
}

export class ApiError extends Error {
  constructor(
    readonly status: number,
    readonly code: string,
  ) {
    super(code);
  }
}

async function call<T>(method: string, path: string, body?: unknown): Promise<T> {
  const res = await fetch(`/api${path}`, {
    method,
    credentials: "same-origin",
    headers: body !== undefined ? { "content-type": "application/json" } : undefined,
    body: body !== undefined ? JSON.stringify(body) : undefined,
  });
  const data = (await res.json().catch(() => ({}))) as { error?: string };
  if (!res.ok) throw new ApiError(res.status, data.error ?? "server_error");
  return data as T;
}

/** A short name for the passkey, so the admin knows which device it is. */
function deviceLabel(): string {
  const ua = navigator.userAgent;
  if (/iPad|Macintosh.*Mobile/.test(ua) || (/Macintosh/.test(ua) && navigator.maxTouchPoints > 1)) return "iPad";
  if (/iPhone/.test(ua)) return "iPhone";
  if (/Android/.test(ua)) return "Android";
  if (/Macintosh/.test(ua)) return "Mac";
  if (/Windows/.test(ua)) return "Windows";
  return "Browser";
}

export interface WifiProfile {
  ssid: string;
  active: boolean;
  onClock: boolean;
  pending: "add" | "remove" | null;
}
export interface WifiState {
  max: number;
  reportedAt: number | null;
  canAdd: boolean;
  profiles: WifiProfile[];
}

export const api = {
  me: () => call<Me>("GET", "/me"),
  setLocale: (locale: Locale) => call<{ member: Member }>("PATCH", "/me", { locale }),
  passkeys: () => call<{ passkeys: Passkey[] }>("GET", "/me/passkeys"),
  removePasskey: (id: string) => call("DELETE", `/me/passkeys/${encodeURIComponent(id)}`),
  logout: () => call("POST", "/auth/logout", {}),

  setupNeeded: () => call<{ needed: boolean }>("GET", "/setup"),
  setup: (token: string, familyName: string, nickname: string) =>
    call<{ inviteToken: string }>("POST", "/setup", { token, familyName, nickname }),

  invitation: (token: string) =>
    call<{ nickname: string; familyName: string; expiresAt: number }>(
      "GET",
      `/invitations/${encodeURIComponent(token)}`,
    ),

  async acceptInvitation(token: string): Promise<void> {
    const path = `/invitations/${encodeURIComponent(token)}`;
    const optionsJSON = await call<Parameters<typeof startRegistration>[0]["optionsJSON"]>(
      "POST",
      `${path}/options`,
      {},
    );
    const response = await startRegistration({ optionsJSON });
    await call("POST", `${path}/verify`, { response, label: deviceLabel() });
  },

  async login(): Promise<void> {
    const optionsJSON = await call<Parameters<typeof startAuthentication>[0]["optionsJSON"]>(
      "POST",
      "/auth/login/options",
      {},
    );
    const response = await startAuthentication({ optionsJSON });
    await call("POST", "/auth/login/verify", { response });
  },

  family: () =>
    call<{ family: { id: string; name: string }; members: FamilyMember[] }>("GET", "/family"),
  addMember: (nickname: string, role: Role) =>
    call<{ member: Member; invite: Invite }>("POST", "/family/members", { nickname, role }),
  newInvite: (memberId: string) =>
    call<{ invite: Invite }>("POST", `/family/members/${memberId}/invitations`, {}),
  cancelInvite: (memberId: string) => call("DELETE", `/family/members/${memberId}/invitations`),
  signOutEverywhere: (memberId: string) => call("DELETE", `/family/members/${memberId}/passkeys`),
  setRole: (memberId: string, role: Role) => call("PATCH", `/family/members/${memberId}`, { role }),
  setAppTime: (memberId: string, minutes: number | null) =>
    call("PUT", `/family/members/${memberId}/app-time`, { minutes }),
  removeMember: (memberId: string) => call("DELETE", `/family/members/${memberId}`),

  devices: (memberId?: string) =>
    call<{ devices: Device[] }>("GET", memberId ? `/devices?member=${encodeURIComponent(memberId)}` : "/devices"),
  pair: (code: string, name: string, memberId?: string) =>
    call<{ device: Device }>("POST", "/devices/pair", { code, name, ...(memberId ? { memberId } : {}) }),
  device: (id: string) => call<{ device: Device; alarms: Alarm[] }>("GET", `/devices/${id}`),
  renameDevice: (id: string, name: string) => call("PATCH", `/devices/${id}`, { name }),
  plugins: () => call<{ plugins: Plugin[] }>("GET", "/plugins"),
  setDevicePlugins: (id: string, names: string[]) => call("PUT", `/devices/${id}/plugins`, { names }),
  adminPlugins: () => call<{ plugins: Plugin[] }>("GET", "/admin/plugins"),
  syncPlugins: () =>
    call<{ results: { name: string; version?: string; result: string }[] }>("POST", "/admin/plugins/sync"),
  withdrawPlugin: (name: string) => call("DELETE", `/admin/plugins/${encodeURIComponent(name)}`),
  setTimeZone: (id: string, timeZone: string) => call("PATCH", `/devices/${id}`, { timeZone }),
  setNight: (id: string, night: Night) => call("PATCH", `/devices/${id}`, { night }),
  addWifi: (id: string, ssid: string, password: string) => call("POST", `/devices/${id}/wifi`, { ssid, password }),
  removeWifi: (id: string, ssid: string) => call("DELETE", `/devices/${id}/wifi?ssid=${encodeURIComponent(ssid)}`),
  setDeviceSkin: (id: string, skinId: string | null) => call("PATCH", `/devices/${id}`, { skinId }),

  skins: () => call<{ mine: Skin[]; family: Skin[]; gallery: Skin[] }>("GET", "/skins"),
  skin: (id: string) => call<{ skin: Skin }>("GET", `/skins/${id}`),
  createSkin: (name: string, theme: Theme, visibility: Visibility) =>
    call<{ skin: Skin }>("POST", "/skins", { name, theme, visibility }),
  updateSkin: (id: string, changes: { name?: string; theme?: Theme; visibility?: Visibility }) =>
    call<{ skin: Skin }>("PATCH", `/skins/${id}`, changes),
  deleteSkin: (id: string) => call("DELETE", `/skins/${id}`),
  apps: () => call<{ mine: ScriptApp[]; family: ScriptApp[]; gallery: ScriptApp[] }>("GET", "/apps"),
  app: (id: string) => call<{ app: ScriptApp }>("GET", `/apps/${id}`),
  createApp: (input: { name: string; description: string; code: string; visibility: Visibility }) =>
    call<{ app: ScriptApp }>("POST", "/apps", input),
  updateApp: (id: string, changes: Partial<{ name: string; description: string; code: string; visibility: Visibility }>) =>
    call<{ app: ScriptApp }>("PATCH", `/apps/${id}`, changes),
  approveApp: (id: string) => call("POST", `/apps/${id}/approve`, {}),
  deleteApp: (id: string) => call("DELETE", `/apps/${id}`),
  setDeviceApps: (deviceId: string, appIds: string[]) => call("PUT", `/devices/${deviceId}/apps`, { appIds }),
  pendingPublicApps: () => call<{ apps: PendingApp[] }>("GET", "/admin/apps"),
  reviewApp: (id: string, decision: "approve" | "reject") => call("POST", `/admin/apps/${id}`, { decision }),
  pendingSkins: () => call<{ skins: PendingSkin[] }>("GET", "/admin/skins"),
  reviewSkin: (id: string, decision: "approve" | "reject") => call("POST", `/admin/skins/${id}`, { decision }),
  unpair: (id: string) => call("DELETE", `/devices/${id}`),
  addAlarm: (deviceId: string, alarm: AlarmInput) =>
    call<{ alarm: Alarm }>("POST", `/devices/${deviceId}/alarms`, alarm),
  updateAlarm: (deviceId: string, alarmId: string, changes: Partial<AlarmInput>) =>
    call<{ alarm: Alarm }>("PATCH", `/devices/${deviceId}/alarms/${alarmId}`, changes),
  deleteAlarm: (deviceId: string, alarmId: string) => call("DELETE", `/devices/${deviceId}/alarms/${alarmId}`),
  setAlarmMusic: (deviceId: string, alarmId: string, music: AlarmMusic | null) =>
    music
      ? call("PUT", `/devices/${deviceId}/alarms/${alarmId}/music`, music)
      : call("DELETE", `/devices/${deviceId}/alarms/${alarmId}/music`),

  aiProfile: (memberId: string) =>
    call<{ configured: boolean; canEdit: boolean; profile: AiProfile }>("GET", `/ai/profiles/${memberId}`),
  saveAiProfile: (memberId: string, profile: AiProfile) => call("PUT", `/ai/profiles/${memberId}`, profile),
  aiMessages: (memberId: string) => call<{ messages: AiMessage[] }>("GET", `/ai/messages?member=${memberId}`),
  clearAiMessages: (memberId: string) => call("DELETE", `/ai/messages?member=${memberId}`),
  tryAi: (memberId: string, text: string) =>
    call<{ heard: string; reply: string; flagged: boolean; limited: boolean }>("POST", "/ai/try", { member: memberId, text }),
  spotifyStatus: (memberId?: string) =>
    call<SpotifyStatus>("GET", `/spotify/status${memberId ? `?member=${memberId}` : ""}`),
  spotifyLink: () => call<{ url: string }>("POST", "/spotify/link"),
  spotifyUnlink: (memberId?: string) => call("DELETE", `/spotify/link${memberId ? `?member=${memberId}` : ""}`),
  spotifyPlaylists: (memberId: string) =>
    call<{ playlists: { uri: string; name: string }[] }>("GET", `/spotify/playlists?member=${memberId}`),
  spotifyDevices: (memberId: string) =>
    call<{ devices: { id: string; name: string; type: string; active: boolean }[] }>(
      "GET",
      `/spotify/devices?member=${memberId}`,
    ),

  families: () =>
    call<{ families: { id: string; name: string; createdAt: number; memberCount: number }[] }>(
      "GET",
      "/admin/families",
    ),
  createFamily: (name: string, adminNickname: string) =>
    call<{ invite: Invite }>("POST", "/admin/families", { name, adminNickname }),
};

export function inviteUrl(token: string): string {
  return `${location.origin}/#/invite/${token}`;
}
