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
  /** Public key for plugin signatures: uncompressed P-256 point as hex (plugins/public-key.txt). */
  PLUGIN_PUBLIC_KEY?: string;
  /** Spotify app (developer dashboard). The secret and TOKEN_KEY are Cloudflare secrets. */
  SPOTIFY_CLIENT_ID?: string;
  SPOTIFY_CLIENT_SECRET?: string;
  /** 32 random bytes as base64: encrypts tokens of other services at rest. */
  TOKEN_KEY?: string;
  /** Workers AI: speech-to-text, safety check, optional text-to-speech. */
  AI?: Ai;
  /** Talking to Claude: the maintainer's Anthropic API key (Cloudflare secret) and the model. */
  ANTHROPIC_API_KEY?: string;
  AI_MODEL?: string;
  /** Optional Workers AI text-to-speech model, e.g. one that speaks German. Without it the clock shows text. */
  TTS_MODEL?: string;
  TTS_VOICE_DE?: string;
  TTS_VOICE_EN?: string;
}

export interface Variables {
  member: MemberRow;
  sessionId: string;
}

export type AppEnv = { Bindings: Bindings; Variables: Variables };
