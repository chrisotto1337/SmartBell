import { env } from "cloudflare:test";
import { describe, expect, it } from "vitest";
import { Client, inviteAndJoin, setupMaintainer } from "./client";
import { FakeDevice } from "./device";

async function pairedDevice(client: Client) {
  const device = await new FakeDevice().connect();
  device.hello();
  const { code } = await device.next("pairing");
  const res = await client.post("/api/devices/pair", { code, name: "Nachttisch" });
  expect(res.status).toBe(201);
  const { config } = await device.next("config");
  return { device, config, id: res.body.device.id as string };
}

/** Waits until the server has handled a message the device sent. */
async function settle(check: () => Promise<boolean>) {
  for (let i = 0; i < 40; i++) {
    if (await check()) return;
    await new Promise((r) => setTimeout(r, 25));
  }
  throw new Error("timeout");
}

describe("night mode", () => {
  it("a new clock gets the default night and the app can change it", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const { device, config, id } = await pairedDevice(kid);
    expect(config.night).toEqual({ enabled: true, from: "19:30", to: "06:30", brightness: 15 });

    const night = { enabled: true, from: "20:15", to: "07:00", brightness: 30 };
    expect((await kid.patch(`/api/devices/${id}`, { night })).status).toBe(200);
    expect((await device.next("config")).config.night).toEqual(night);
    expect((await kid.get(`/api/devices/${id}`)).body.device.night).toEqual(night);

    // A parent can switch it off for the kid.
    const off = { ...night, enabled: false };
    expect((await papa.patch(`/api/devices/${id}`, { night: off })).status).toBe(200);
    expect((await device.next("config")).config.night.enabled).toBe(false);
  });

  it("rejects broken night settings", async () => {
    const papa = await setupMaintainer();
    const { id } = await pairedDevice(papa);
    const good = { enabled: true, from: "20:00", to: "06:00", brightness: 20 };
    for (const night of [
      { ...good, from: "25:00" },
      { ...good, to: "6:00" },
      { ...good, brightness: 2 },
      { ...good, brightness: 101 },
      { ...good, brightness: 20.5 },
      { ...good, enabled: "yes" },
      "night",
    ]) {
      expect((await papa.patch(`/api/devices/${id}`, { night })).status).toBe(400);
    }
  });

  it("another family cannot change it", async () => {
    const papa = await setupMaintainer();
    const { id } = await pairedDevice(papa);
    const tante = await otherFamily(papa);
    const night = { enabled: false, from: "20:00", to: "06:00", brightness: 20 };
    expect((await tante.patch(`/api/devices/${id}`, { night })).status).toBe(404);
    expect((await tante.get(`/api/devices/${id}`)).status).toBe(404);
  });
});

async function otherFamily(maintainer: Client) {
  const created = await maintainer.post("/api/admin/families", { name: "Freunde", adminNickname: "Tante" });
  const tante = new Client();
  await tante.acceptInvite(created.body.invite.token);
  return tante;
}

describe("battery", () => {
  it("the clock reports its battery and the app shows it", async () => {
    const papa = await setupMaintainer();
    const { device, id } = await pairedDevice(papa);
    expect((await papa.get(`/api/devices/${id}`)).body.device.battery).toBeNull();

    device.send({ type: "status", battery: 42, charging: true });
    await settle(async () => (await papa.get(`/api/devices/${id}`)).body.device.battery !== null);
    const { battery } = (await papa.get(`/api/devices/${id}`)).body.device;
    expect(battery).toMatchObject({ percent: 42, charging: true });
  });

  it("ignores nonsense and status from clocks that are not logged in", async () => {
    const papa = await setupMaintainer();
    const { device, id } = await pairedDevice(papa);
    device.send({ type: "status", battery: 250 });
    device.send({ type: "status", battery: "full" });
    // A stranger on the same id without hello.
    const sneaky = await new FakeDevice().connect(device.id);
    sneaky.send({ type: "status", battery: 1, charging: false });
    device.send({ type: "status", battery: 77, charging: false });
    await settle(async () => (await papa.get(`/api/devices/${id}`)).body.device.battery !== null);
    const row = await env.DB.prepare("SELECT battery FROM devices WHERE id = ?").bind(id).first<{ battery: number }>();
    expect(row?.battery).toBe(77);
  });
});
