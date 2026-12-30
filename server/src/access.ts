import type { MemberRow } from "./db";

/**
 * Can `actor` manage `target`? Admins manage kids in their family. Other
 * admins only if the actor is the maintainer. Nobody but the maintainer
 * touches the maintainer account. Nobody manages themselves through this.
 */
export function canModify(actor: MemberRow, target: MemberRow): boolean {
  if (actor.role !== "admin" || actor.family_id !== target.family_id) return false;
  if (target.id === actor.id || target.is_maintainer === 1) return false;
  return target.role === "member" || actor.is_maintainer === 1;
}

/** Parental settings: a family admin decides, for themselves or for someone they manage. */
export function mayControl(actor: MemberRow, target: MemberRow): boolean {
  return actor.role === "admin" && (actor.id === target.id || canModify(actor, target));
}

/** Can `actor` see and change things that belong to `owner` (devices, alarms)? */
export function canManageFor(actor: MemberRow, owner: MemberRow): boolean {
  return actor.id === owner.id || canModify(actor, owner);
}
