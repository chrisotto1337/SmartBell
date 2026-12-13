import type { Bindings } from "./env";

/**
 * Encryption at rest with AES-GCM and TOKEN_KEY (32 random bytes, base64):
 * Spotify tokens and Wi-Fi passwords.
 */
export function canEncrypt(env: Bindings): boolean {
  return !!env.TOKEN_KEY;
}

async function tokenKey(env: Bindings): Promise<CryptoKey> {
  const raw = Uint8Array.from(atob(env.TOKEN_KEY ?? ""), (ch) => ch.charCodeAt(0));
  if (raw.length !== 32) throw new Error("TOKEN_KEY must be 32 bytes, base64");
  return crypto.subtle.importKey("raw", raw, "AES-GCM", false, ["encrypt", "decrypt"]);
}

function b64(bytes: Uint8Array): string {
  let s = "";
  for (const b of bytes) s += String.fromCharCode(b);
  return btoa(s);
}

export async function encrypt(env: Bindings, text: string): Promise<string> {
  const iv = crypto.getRandomValues(new Uint8Array(12));
  const data = new Uint8Array(
    await crypto.subtle.encrypt({ name: "AES-GCM", iv }, await tokenKey(env), new TextEncoder().encode(text)),
  );
  const out = new Uint8Array(iv.length + data.length);
  out.set(iv);
  out.set(data, iv.length);
  return b64(out);
}

export async function decrypt(env: Bindings, stored: string): Promise<string> {
  const bytes = Uint8Array.from(atob(stored), (ch) => ch.charCodeAt(0));
  const plain = await crypto.subtle.decrypt(
    { name: "AES-GCM", iv: bytes.slice(0, 12) },
    await tokenKey(env),
    bytes.slice(12),
  );
  return new TextDecoder().decode(plain);
}
