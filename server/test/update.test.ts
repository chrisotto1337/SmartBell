import { afterEach, describe, expect, it } from "vitest";
import { setupMaintainer } from "./client";
import { FakeDevice } from "./device";
import { setFirmwareFetch } from "../src/firmware";

const BOARD = "waveshare-esp32-s3-touch-amoled-1.75c";

function releases(tags: string[]) {
  let calls = 0;
  const f = (async () => {
    calls++;
    return Response.json(
      tags.map((t) => ({
        tag_name: t,
        draft: false,
        prerelease: false,
        assets: [{ name: "smartbell-waveshare-1.75c.bin", browser_download_url: `https://github.com/x/${t}.bin` }],
      })),
    );
  }) as unknown as typeof fetch;
  return { f, calls: () => calls };
}

/** FakeDevice says it runs firmware 0.2.0. */
async function pairedDevice() {
  const papa = await setupMaintainer();
  const device = await new FakeDevice().connect();
  device.hello(undefined, { board: BOARD });
  const { code } = await device.next("pairing");
  expect((await papa.post("/api/devices/pair", { code, name: "Nachttisch" })).status).toBe(201);
  await device.next("config");
  return device;
}

describe("update check from the clock", () => {
  afterEach(() => setFirmwareFetch(null));

  it("answers with the newer firmware for this board", async () => {
    setFirmwareFetch(releases(["firmware-v0.8.0", "firmware-v0.7.0"]).f);
    const device = await pairedDevice();
    device.send({ type: "update_check" });
    expect(await device.next("update")).toEqual({
      type: "update",
      firmware: { version: "0.8.0", url: "https://github.com/x/firmware-v0.8.0.bin" },
    });
  });

  it("says when there is nothing newer", async () => {
    setFirmwareFetch(releases(["firmware-v0.2.0"]).f);
    const device = await pairedDevice();
    device.send({ type: "update_check" });
    expect(await device.next("update")).toEqual({ type: "update", firmware: null });
  });

  it("ignores a clock that is not paired", async () => {
    setFirmwareFetch(releases(["firmware-v0.8.0"]).f);
    const device = await new FakeDevice().connect();
    device.hello(undefined, { board: BOARD });
    await device.next("pairing");
    device.send({ type: "update_check" });
    await expect(device.next("update", 300)).rejects.toThrow();
  });
});
