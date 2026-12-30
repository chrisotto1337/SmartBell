import { DAY, newId, now, randomToken, sha256 } from "./util";

export type Role = "admin" | "member";

export interface FamilyRow {
  id: string;
  name: string;
  created_at: number;
}

export interface MemberRow {
  id: string;
  family_id: string;
  nickname: string;
  role: Role;
  is_maintainer: number;
  locale: string | null;
  created_at: number;
  /** Minutes of apps per day, null: no limit. */
  app_minutes: number | null;
}

export interface PasskeyRow {
  id: string;
  member_id: string;
  public_key: string;
  counter: number;
  transports: string | null;
  device_type: string | null;
  backed_up: number;
  label: string | null;
  created_at: number;
  last_used_at: number | null;
}

export interface InvitationRow {
  id: string;
  token_hash: string;
  member_id: string;
  created_by: string | null;
  created_at: number;
  expires_at: number;
  used_at: number | null;
}

export const INVITATION_TTL = 7 * DAY;

export class NicknameTakenError extends Error {}

function isUniqueViolation(error: unknown): boolean {
  return error instanceof Error && /UNIQUE constraint failed/i.test(error.message);
}

export async function countMembers(db: D1Database): Promise<number> {
  const row = await db.prepare("SELECT COUNT(*) AS n FROM members").first<{ n: number }>();
  return row?.n ?? 0;
}

export async function getMember(db: D1Database, id: string): Promise<MemberRow | null> {
  return db.prepare("SELECT * FROM members WHERE id = ?").bind(id).first<MemberRow>();
}

export async function getFamily(db: D1Database, id: string): Promise<FamilyRow | null> {
  return db.prepare("SELECT * FROM families WHERE id = ?").bind(id).first<FamilyRow>();
}

export async function createFamily(db: D1Database, name: string): Promise<FamilyRow> {
  const family: FamilyRow = { id: newId(), name: name.trim(), created_at: now() };
  await db
    .prepare("INSERT INTO families (id, name, created_at) VALUES (?, ?, ?)")
    .bind(family.id, family.name, family.created_at)
    .run();
  return family;
}

export async function createMember(
  db: D1Database,
  input: { familyId: string; nickname: string; role: Role; isMaintainer?: boolean },
): Promise<MemberRow> {
  const member: MemberRow = {
    id: newId(),
    family_id: input.familyId,
    nickname: input.nickname.trim(),
    role: input.role,
    is_maintainer: input.isMaintainer ? 1 : 0,
    locale: null,
    created_at: now(),
    app_minutes: null,
  };
  try {
    await db
      .prepare(
        "INSERT INTO members (id, family_id, nickname, role, is_maintainer, locale, created_at) VALUES (?, ?, ?, ?, ?, ?, ?)",
      )
      .bind(
        member.id,
        member.family_id,
        member.nickname,
        member.role,
        member.is_maintainer,
        member.locale,
        member.created_at,
      )
      .run();
  } catch (error) {
    if (isUniqueViolation(error)) throw new NicknameTakenError();
    throw error;
  }
  return member;
}

/**
 * Creates a fresh invitation for a member. Older unused invitations for the
 * same member stop working, so only the newest link is valid.
 */
export async function createInvitation(
  db: D1Database,
  memberId: string,
  createdBy: string | null,
): Promise<{ invitation: InvitationRow; token: string }> {
  const token = randomToken();
  const createdAt = now();
  const invitation: InvitationRow = {
    id: newId(),
    token_hash: await sha256(token),
    member_id: memberId,
    created_by: createdBy,
    created_at: createdAt,
    expires_at: createdAt + INVITATION_TTL,
    used_at: null,
  };
  await db.batch([
    db.prepare("DELETE FROM invitations WHERE member_id = ? AND used_at IS NULL").bind(memberId),
    db
      .prepare(
        "INSERT INTO invitations (id, token_hash, member_id, created_by, created_at, expires_at, used_at) VALUES (?, ?, ?, ?, ?, ?, NULL)",
      )
      .bind(
        invitation.id,
        invitation.token_hash,
        invitation.member_id,
        invitation.created_by,
        invitation.created_at,
        invitation.expires_at,
      ),
  ]);
  return { invitation, token };
}

export type InvitationLookup =
  | { status: "valid"; invitation: InvitationRow; member: MemberRow; family: FamilyRow }
  | { status: "invalid" }
  | { status: "expired" }
  | { status: "used" };

export async function findInvitation(db: D1Database, token: string): Promise<InvitationLookup> {
  const invitation = await db
    .prepare("SELECT * FROM invitations WHERE token_hash = ?")
    .bind(await sha256(token))
    .first<InvitationRow>();
  if (!invitation) return { status: "invalid" };
  if (invitation.used_at !== null) return { status: "used" };
  if (invitation.expires_at < now()) return { status: "expired" };
  const member = await getMember(db, invitation.member_id);
  const family = member ? await getFamily(db, member.family_id) : null;
  if (!member || !family) return { status: "invalid" };
  return { status: "valid", invitation, member, family };
}

export async function listPasskeys(db: D1Database, memberId: string): Promise<PasskeyRow[]> {
  const { results } = await db
    .prepare("SELECT * FROM passkeys WHERE member_id = ? ORDER BY created_at")
    .bind(memberId)
    .all<PasskeyRow>();
  return results;
}

export async function getPasskey(db: D1Database, id: string): Promise<PasskeyRow | null> {
  return db.prepare("SELECT * FROM passkeys WHERE id = ?").bind(id).first<PasskeyRow>();
}
