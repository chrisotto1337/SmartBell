import { SELF } from "cloudflare:test";
import { afterEach, describe, expect, it } from "vitest";
import { ORIGIN, setupMaintainer } from "./client";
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
      firmware: { version: "0.8.0", url: `${ORIGIN}/api/device/firmware/0.8.0/smartbell-waveshare-1.75c.bin` },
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

/** The HTTP client on the clock sends requests from a 512 byte buffer, so a long address never leaves it. */
describe("firmware download for clocks", () => {
  afterEach(() => setFirmwareFetch(null));

  it("offers a short address on this server that delivers the release file", async () => {
    setFirmwareFetch(releases(["firmware-v0.8.0"]).f);
    const device = await pairedDevice();
    device.send({ type: "update_check" });
    const { firmware } = await device.next("update");
    expect(firmware.url.length).toBeLessThan(200); /* firmware_url in sb_config.h */

    const asked: string[] = [];
    setFirmwareFetch((async (url: string) => {
      asked.push(url);
      return new Response("firmware bytes", { headers: { "content-length": "14" } });
    }) as unknown as typeof fetch);
    const res = await SELF.fetch(firmware.url);
    expect(res.status).toBe(200);
    expect(res.headers.get("content-length")).toBe("14");
    expect(await res.text()).toBe("firmware bytes");
    expect(asked[0]).toMatch(/^https:\/\/github\.com\/.+\/releases\/download\/firmware-v0\.8\.0\/smartbell-waveshare-1\.75c\.bin$/);
  });

  it("delivers nothing but firmware releases", async () => {
    let calls = 0;
    setFirmwareFetch((async () => {
      calls++;
      return new Response("x");
    }) as unknown as typeof fetch);
    for (const path of ["0.8.0/other.bin", "main/smartbell-waveshare-1.75c.bin", "0.8.0%2F..%2Fx/smartbell-waveshare-1.75c.bin"]) {
      expect((await SELF.fetch(`${ORIGIN}/api/device/firmware/${path}`)).status).toBe(404);
    }
    expect(calls).toBe(0);
  });

  it("answers 404 when GitHub does not have the file", async () => {
    setFirmwareFetch((async () => new Response("no", { status: 404 })) as unknown as typeof fetch);
    const res = await SELF.fetch(`${ORIGIN}/api/device/firmware/0.8.0/smartbell-waveshare-1.75c.bin`);
    expect(res.status).toBe(404);
  });
});
