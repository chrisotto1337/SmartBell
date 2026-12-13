import { describe, expect, it } from "vitest";
import { isNewer, pickFirmware } from "../src/firmware";

const BOARD = "waveshare-esp32-s3-touch-amoled-1.43c";
const release = (tag: string, extra = {}) => ({
  tag_name: tag,
  draft: false,
  prerelease: false,
  assets: [{ name: "smartbell-waveshare-1.43c.bin", browser_download_url: `https://github.com/x/releases/${tag}.bin` }],
  ...extra,
});

describe("firmware updates", () => {
  it("compares versions", () => {
    expect(isNewer("0.5.0", "0.4.9")).toBe(true);
    expect(isNewer("0.4.0", "0.4.0")).toBe(false);
    expect(isNewer("0.3.9", "0.4.0")).toBe(false);
    expect(isNewer("0.4.0", "0.0.0-dev.abc1234")).toBe(true);
    expect(isNewer("nonsense", "0.1.0")).toBe(false);
  });

  it("offers the newest release for the board, skipping drafts and others", () => {
    const list = [
      release("firmware-v0.6.0", { draft: true }),
      release("v9.9.9"),
      release("firmware-v0.5.0"),
      release("firmware-v0.4.0"),
    ];
    expect(pickFirmware(list, BOARD, "0.4.0")).toEqual({ version: "0.5.0", url: "https://github.com/x/releases/firmware-v0.5.0.bin" });
    expect(pickFirmware(list, BOARD, "0.5.0")).toBeNull();
    expect(pickFirmware(list, "simulator", "0.1.0")).toBeNull();
  });
});
