import { describe, expect, it } from "vitest";
import { canonicalTimeZone, TIME_ZONES, timeZoneRule, zoneForRule } from "../../sdk/timezones.js";
import { Client, inviteAndJoin, setupMaintainer } from "./client";
import { FakeDevice } from "./device";

const CANARY = "WET0WEST,M3.5.0/1,M10.5.0";

async function pairedDevice(client: Client, caps: object = { board: "test", timeZone: true }) {
  const device = await new FakeDevice().connect();
  device.hello(undefined, caps);
  const { code } = await device.next("pairing");
  const res = await client.post("/api/devices/pair", { code, name: "Nachttisch" });
  expect(res.status).toBe(201);
  const { config } = await device.next("config");
  return { device, config, id: res.body.device.id as string };
}

describe("time zone", () => {
  it("a clock starts on German time and gets the rule once a zone is chosen", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const { device, config, id } = await pairedDevice(kid);
    expect(config.timeZone).toBeUndefined();
    const shown = async () => (await kid.get(`/api/devices/${id}`)).body.device.timeZone;
    expect(await shown()).toEqual({ name: "Europe/Berlin", supported: true });

    expect((await kid.patch(`/api/devices/${id}`, { timeZone: "Atlantic/Canary" })).status).toBe(200);
    expect((await device.next("config")).config.timeZone).toBe(CANARY);
    expect(await shown()).toEqual({ name: "Atlantic/Canary", supported: true });

    // A parent can change it back; a phone may use an older name.
    expect((await papa.patch(`/api/devices/${id}`, { timeZone: "Europe/Berlin" })).status).toBe(200);
    expect((await device.next("config")).config.timeZone).toBe("CET-1CEST,M3.5.0,M10.5.0/3");
    expect((await kid.patch(`/api/devices/${id}`, { timeZone: "Europe/Kiev" })).status).toBe(200);
    expect((await shown()).name).toBe("Europe/Kyiv");
  });

  it("tells the app when the clock's firmware is too old", async () => {
    const papa = await setupMaintainer();
    const { id } = await pairedDevice(papa, { board: "test" });
    expect((await papa.get(`/api/devices/${id}`)).body.device.timeZone.supported).toBe(false);
  });

  it("rejects unknown zones", async () => {
    const papa = await setupMaintainer();
    const { id } = await pairedDevice(papa);
    for (const timeZone of ["Europe/Entenhausen", CANARY, "", null, 1, "constructor"]) {
      expect((await papa.patch(`/api/devices/${id}`, { timeZone })).status).toBe(400);
    }
  });

  it("another family cannot change it", async () => {
    const papa = await setupMaintainer();
    const { id } = await pairedDevice(papa);
    const created = await papa.post("/api/admin/families", { name: "Freunde", adminNickname: "Tante" });
    const tante = new Client();
    await tante.acceptInvite(created.body.invite.token);
    expect((await tante.patch(`/api/devices/${id}`, { timeZone: "Atlantic/Canary" })).status).toBe(404);
    expect((await papa.get(`/api/devices/${id}`)).body.device.timeZone.name).toBe("Europe/Berlin");
  });

  it("every zone has a rule the firmware accepts", () => {
    expect(TIME_ZONES.length).toBeGreaterThan(400);
    for (const { name } of TIME_ZONES) {
      const rule = timeZoneRule(name)!;
      // Like is_time_zone in firmware/core/src/sb_config.c.
      expect(rule).toMatch(/^[A-Za-z]{3,}[-+]?\d[A-Za-z0-9,./:+-]*$/);
      expect(rule.length).toBeLessThan(48);
      expect(timeZoneRule(zoneForRule(rule))).toBe(rule);
    }
    expect(canonicalTimeZone("toString")).toBeNull();
  });
});
