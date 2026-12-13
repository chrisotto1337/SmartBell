// What a plugin signature covers. Must match server/src/plugins.ts and
// firmware/boards/*/main/plugins.c.
export const ARCH = "xtensa";
export const API_VERSION = 1;

export function signedMessage({ name, version, arch, sha256 }) {
  return `smartbell-plugin-v1\n${name}\n${version}\n${arch}\n${sha256}`;
}

export const hex = (bytes) => Buffer.from(bytes).toString("hex");
