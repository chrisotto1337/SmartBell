import { describe, expect, it } from "vitest";
import { Client, inviteAndJoin, setupMaintainer } from "./client";
import { FakeDevice } from "./device";

async function pair(client: Client, device: FakeDevice, caps: object) {
  device.hello(undefined, caps);
  const { code } = await device.next("pairing");
  const res = await client.post("/api/devices/pair", { code, name: "Nachttisch" });
  expect(res.status).toBe(201);
  const { config } = await device.next("config");
  return { config, id: res.body.device.id as string };
}

const CAPS = { board: "test", appLimit: true };
const path = (id: string) => `/api/family/members/${id}/app-time`;
const memberId = async (client: Client) => (await client.get("/api/me")).body.member.id as string;

describe("app time", () => {
  it("a parent sets, changes and lifts the limit, and the clock hears about it", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const kidId = await memberId(kid);
    const device = await new FakeDevice().connect();
    const { config, id } = await pair(kid, device, CAPS);
    expect(config.appMinutes).toBeUndefined();
    expect((await kid.get(`/api/devices/${id}`)).body.device.appLimit).toEqual({ minutes: null, supported: true });

    expect((await papa.put(path(kidId), { minutes: 10 })).status).toBe(200);
    expect((await device.next("config")).config.appMinutes).toBe(10);
    expect((await kid.get(`/api/devices/${id}`)).body.device.appLimit).toEqual({ minutes: 10, supported: true });
    const listed = (await papa.get("/api/family")).body.members.find((m: { id: string }) => m.id === kidId);
    expect(listed.appMinutes).toBe(10);

    expect((await papa.put(path(kidId), { minutes: null })).status).toBe(200);
    expect((await device.next("config")).config.appMinutes).toBeUndefined();
  });

  it("pairing the clock again does not lift the limit", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    await papa.put(path(await memberId(kid)), { minutes: 10 });
    const { id } = await pair(kid, await new FakeDevice().connect(), CAPS);
    expect((await kid.delete(`/api/devices/${id}`)).status).toBe(200);
    const again = await pair(kid, await new FakeDevice().connect(), CAPS);
    expect(again.config.appMinutes).toBe(10);
  });

  it("kids cannot change it, not even their own", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    expect((await kid.put(path(await memberId(kid)), { minutes: null })).status).toBe(403);
  });

  it("another family cannot reach it", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const created = await papa.post("/api/admin/families", { name: "Freunde", adminNickname: "Tante" });
    const tante = new Client();
    await tante.acceptInvite(created.body.invite.token);
    expect((await tante.put(path(await memberId(kid)), { minutes: 5 })).status).toBe(404);
  });

  it("rejects anything but 1 to 240 whole minutes, and shows old firmware as unsupported", async () => {
    const papa = await setupMaintainer();
    const id = await memberId(papa);
    for (const minutes of [0, -1, 1.5, 241, "10", undefined]) {
      expect((await papa.put(path(id), { minutes })).status).toBe(400);
    }
    expect((await papa.put(path(id), { minutes: 1 })).status).toBe(200);
    const clock = await pair(papa, await new FakeDevice().connect(), { board: "test" });
    expect((await papa.get(`/api/devices/${clock.id}`)).body.device.appLimit).toEqual({ minutes: 1, supported: false });
  });
});
