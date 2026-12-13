import { startAuthentication, startRegistration } from "@simplewebauthn/browser";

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
  removeMember: (memberId: string) => call("DELETE", `/family/members/${memberId}`),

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
