import type { MemberRow } from "./db";

export interface Bindings {
  DB: D1Database;
  ASSETS: Fetcher;
  /** One-time token that allows creating the first family. Set as a secret. */
  SETUP_TOKEN?: string;
}

export interface Variables {
  member: MemberRow;
  sessionId: string;
}

export type AppEnv = { Bindings: Bindings; Variables: Variables };
