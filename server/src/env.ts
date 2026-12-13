import type { MemberRow } from "./db";
import type { DeviceConnection } from "./device-object";

export interface Bindings {
  DB: D1Database;
  ASSETS: Fetcher;
  DEVICE: DurableObjectNamespace<DeviceConnection>;
  /** One-time token that allows creating the first family. Set as a secret. */
  SETUP_TOKEN?: string;
  /** GitHub repository with firmware releases, e.g. "owner/SmartBell". */
  FIRMWARE_REPO?: string;
}

export interface Variables {
  member: MemberRow;
  sessionId: string;
}

export type AppEnv = { Bindings: Bindings; Variables: Variables };
