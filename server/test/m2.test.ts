import { env } from "cloudflare:test";
import { describe, expect, it } from "vitest";
import { Client, inviteAndJoin, setupMaintainer } from "./client";
import { FakeDevice } from "./device";

const WEEKDAYS = 0b0011111;

/** A fresh device that shows its pairing code. */
async function newDevice() {
  const device = await new FakeDevice().connect();
  device.hello();
  const { code } = await device.next("pairing");
  return { device, code: code as string };
}

/** Pairs a fresh device to the client and waits for its first config. */
async function pairedDevice(client: Client, extra: Record<string, unknown> = {}) {
  const { device, code } = await newDevice();
  const res = await client.post("/api/devices/pair", { code, name: "Nachttisch", ...extra });
  expect(res.status).toBe(201);
  const { config } = await device.next("config");
  return { device, config, id: res.body.device.id as string };
}

describe("pairing", () => {
  it("a new device gets a six-digit code", async () => {
    const { code } = await newDevice();
    expect(code).toMatch(/^[1-9]\d{5}$/);
  });

  it("pairs with the code and receives its config", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const { config, id } = await pairedDevice(kid);
    expect(config).toMatchObject({ owner: "Blitz", locale: "de", alarms: [] });

    const list = await kid.get("/api/devices");
    expect(list.body.devices).toHaveLength(1);
    expect(list.body.devices[0]).toMatchObject({ id, name: "Nachttisch", online: true, firmware: "0.2.0" });
  });

  it("rejects wrong codes and stops guessing", async () => {
    const papa = await setupMaintainer();
    for (let i = 0; i < 10; i++) {
      expect((await papa.post("/api/devices/pair", { code: "123456" })).status).toBe(404);
    }
    const { code } = await newDevice();
    expect((await papa.post("/api/devices/pair", { code })).status).toBe(429);
  });

  it("a code works only once", async () => {
    const papa = await setupMaintainer();
    const { code } = await newDevice();
    expect((await papa.post("/api/devices/pair", { code })).status).toBe(201);
    expect((await papa.post("/api/devices/pair", { code })).status).toBe(404);
  });

  it("reconnects with the right secret, refuses a wrong one", async () => {
    const papa = await setupMaintainer();
    const { device } = await pairedDevice(papa);
    device.close();

    const again = await new FakeDevice().connect(device.id);
    again.hello(device.secret);
    expect((await again.next("config")).config.owner).toBe("Papa");

    const impostor = await new FakeDevice().connect(device.id);
    impostor.hello("0".repeat(64));
    expect((await impostor.next("error")).code).toBe("auth");
  });

  it("refuses malformed connections", async () => {
    const res = await new Client().get("/api/device/ws?id=not-a-uuid");
    expect(res.status).toBe(400);
  });
});

describe("M2 done-when: an alarm set in the app reaches the clock", () => {
  it("creates, changes and deletes alarms, pushing each change", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const { device, id } = await pairedDevice(kid);

    const created = await kid.post(`/api/devices/${id}/alarms`, {
      time: "06:45",
      days: WEEKDAYS,
      label: "Schule",
      sound: "birds",
    });
    expect(created.status).toBe(201);
    let { config } = await device.next("config");
    expect(config.alarms).toEqual([
      { id: created.body.alarm.id, time: "06:45", days: WEEKDAYS, enabled: true, snooze: 9, sound: "birds", label: "Schule" },
    ]);
    const firstVersion = config.version;

    await kid.patch(`/api/devices/${id}/alarms/${created.body.alarm.id}`, { time: "07:15", enabled: false });
    ({ config } = await device.next("config"));
    expect(config.alarms[0]).toMatchObject({ time: "07:15", enabled: false, label: "Schule" });
    expect(config.version).toBeGreaterThan(firstVersion);

    await kid.delete(`/api/devices/${id}/alarms/${created.body.alarm.id}`);
    ({ config } = await device.next("config"));
    expect(config.alarms).toEqual([]);
  });

  it("validates alarms", async () => {
    const papa = await setupMaintainer();
    const { id } = await pairedDevice(papa);
    const bad = [
      { time: "24:00" },
      { time: "6:45" },
      { time: "06:45", days: 128 },
      { time: "06:45", snooze: 0 },
      { time: "06:45", sound: "airhorn" },
      { time: "06:45", label: "x".repeat(48) },
    ];
    for (const body of bad) {
      expect((await papa.post(`/api/devices/${id}/alarms`, body)).status).toBe(400);
    }
  });

  it("allows at most 16 alarms per clock", async () => {
    const papa = await setupMaintainer();
    const { id } = await pairedDevice(papa);
    for (let i = 0; i < 16; i++) {
      const time = `0${Math.floor(i / 6)}:${String((i % 6) * 10).padStart(2, "0")}`;
      expect((await papa.post(`/api/devices/${id}/alarms`, { time })).status).toBe(201);
    }
    expect((await papa.post(`/api/devices/${id}/alarms`, { time: "09:00" })).body.error).toBe("too_many_alarms");
  });

  it("switches a one-time alarm off after it rang", async () => {
    const papa = await setupMaintainer();
    const { device, id } = await pairedDevice(papa);
    const { body } = await papa.post(`/api/devices/${id}/alarms`, { time: "07:00", days: 0 });
    await device.next("config");
    device.send({ type: "ring", alarmId: body.alarm.id, event: "dismissed" });
    const { config } = await device.next("config");
    expect(config.alarms[0].enabled).toBe(false);
  });
});

describe("who may manage a clock", () => {
  it("parents manage their kids' clocks, kids not their parents'", async () => {
    const papa = await setupMaintainer();
    const { client: kid, member } = await inviteAndJoin(papa, "Blitz");
    const kidClock = await pairedDevice(kid);
    const papaClock = await pairedDevice(papa);

    expect((await papa.get(`/api/devices?member=${member.id}`)).body.devices).toHaveLength(1);
    expect((await papa.post(`/api/devices/${kidClock.id}/alarms`, { time: "06:30" })).status).toBe(201);
    expect((await kid.get(`/api/devices/${papaClock.id}`)).status).toBe(404);
    expect((await kid.post(`/api/devices/${papaClock.id}/alarms`, { time: "03:00" })).status).toBe(404);
  });

  it("a parent can pair a clock for their kid", async () => {
    const papa = await setupMaintainer();
    const { client: kid, member } = await inviteAndJoin(papa, "Sternchen");
    const { device, code } = await newDevice();
    expect((await papa.post("/api/devices/pair", { code, memberId: member.id })).status).toBe(201);
    expect((await device.next("config")).config.owner).toBe("Sternchen");
    expect((await kid.get("/api/devices")).body.devices).toHaveLength(1);
  });

  it("other families cannot see or touch a clock", async () => {
    const papa = await setupMaintainer();
    const { id } = await pairedDevice(papa);
    const created = await papa.post("/api/admin/families", { name: "Freunde", adminNickname: "Tante" });
    const tante = new Client();
    await tante.acceptInvite(created.body.invite.token);
    expect((await tante.get(`/api/devices/${id}`)).status).toBe(404);
    expect((await tante.post(`/api/devices/${id}/alarms`, { time: "03:00" })).status).toBe(404);
    expect((await tante.delete(`/api/devices/${id}`)).status).toBe(404);
    const me = (await papa.get("/api/me")).body.member;
    expect((await tante.get(`/api/devices?member=${me.id}`)).status).toBe(404);
  });

  it("another admin cannot manage the maintainer's clock", async () => {
    const papa = await setupMaintainer();
    const { id } = await pairedDevice(papa);
    const { client: mama } = await inviteAndJoin(papa, "Mama", "admin");
    expect((await mama.get(`/api/devices/${id}`)).status).toBe(404);
  });
});

describe("unpairing", () => {
  it("the clock forgets everything and asks for a new code", async () => {
    const papa = await setupMaintainer();
    const { device, id } = await pairedDevice(papa);
    expect((await papa.delete(`/api/devices/${id}`)).status).toBe(200);
    await device.next("unpaired");
    expect((await device.next("pairing")).code).toMatch(/^\d{6}$/);
    expect((await papa.get("/api/devices")).body.devices).toHaveLength(0);
  });

  it("a clock that was offline while unpaired learns it on reconnect, and pairs with someone else", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const { device, id } = await pairedDevice(papa);
    device.close();
    expect((await papa.delete(`/api/devices/${id}`)).status).toBe(200);

    // The clock still thinks it is paired and would ignore a code, so "unpaired" has to come first.
    const again = await new FakeDevice().connect(device.id);
    again.hello(device.secret);
    expect((await again.nextAny()).type).toBe("unpaired");
    const { code } = await again.next("pairing");
    expect((await kid.post("/api/devices/pair", { code })).status).toBe(201);
    expect((await again.next("config")).config.owner).toBe("Blitz");
  });

  it("removing a family member unpairs their clocks", async () => {
    const papa = await setupMaintainer();
    const { client: kid, member } = await inviteAndJoin(papa, "Blitz");
    const { device } = await pairedDevice(kid);
    expect((await papa.delete(`/api/family/members/${member.id}`)).status).toBe(200);
    await device.next("unpaired");
    const rows = await env.DB.prepare("SELECT COUNT(*) AS n FROM devices").first<{ n: number }>();
    expect(rows?.n).toBe(0);
  });
});
