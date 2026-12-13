import { describe, expect, it } from "vitest";
import { Client, inviteAndJoin, setupMaintainer } from "./client";
import { FakeDevice } from "./device";

const DICE = "function on_tap() screen.text(tostring(math.random(1, 6)), 233, 233, {size = 'big'}) end";

async function pairedDevice(client: Client) {
  const device = await new FakeDevice().connect();
  device.hello();
  const { code } = await device.next("pairing");
  const res = await client.post("/api/devices/pair", { code });
  await device.next("config");
  return { device, id: res.body.device.id as string };
}

async function createApp(client: Client, body: Record<string, unknown> = {}) {
  const res = await client.post("/api/apps", { name: "Würfel", description: "Tippen zum Würfeln", code: DICE, ...body });
  expect(res.status).toBe(201);
  return res.body.app as { id: string; familyStatus: string; installable: boolean };
}

async function otherFamily(maintainer: Client) {
  const created = await maintainer.post("/api/admin/families", { name: "Freunde", adminNickname: "Tante" });
  const tante = new Client();
  await tante.acceptInvite(created.body.invite.token);
  return tante;
}

describe("M4 done-when: a kid's app runs on their clock after a parent approved it", () => {
  it("waits for approval, then reaches the clock; edits wait again", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const { device, id } = await pairedDevice(kid);

    const app = await createApp(kid);
    expect(app).toMatchObject({ familyStatus: "pending", installable: false });
    expect((await kid.put(`/api/devices/${id}/apps`, { appIds: [app.id] })).body.error).toBe("app_not_approved");
    expect((await kid.post(`/api/apps/${app.id}/approve`)).status).toBe(403);

    // The parent sees it, with the code, and approves.
    const family = (await papa.get("/api/apps")).body.family;
    expect(family[0]).toMatchObject({ name: "Würfel", canApprove: true, code: DICE });
    expect((await papa.post(`/api/apps/${app.id}/approve`)).status).toBe(200);

    expect((await kid.put(`/api/devices/${id}/apps`, { appIds: [app.id] })).status).toBe(200);
    const { config } = await device.next("config");
    expect(config.apps).toEqual([{ id: app.id, name: "Würfel", version: expect.any(Number) }]);
    const sent = await device.next("app");
    expect(sent).toMatchObject({ id: app.id, code: DICE });

    // A new version: the clock keeps the approved code until the parent says yes.
    const changed = DICE.replace("6)", "20)");
    await kid.patch(`/api/apps/${app.id}`, { code: changed });
    await device.next("config");
    expect((await device.next("app")).code).toBe(DICE);
    await papa.post(`/api/apps/${app.id}/approve`);
    await device.next("config");
    expect((await device.next("app")).code).toBe(changed);

    expect((await kid.get(`/api/devices/${id}`)).body.device.apps).toEqual([{ id: app.id, name: "Würfel" }]);
  });

  it("a parent's own app needs no approval", async () => {
    const papa = await setupMaintainer();
    const app = await createApp(papa);
    expect(app).toMatchObject({ familyStatus: "approved", installable: true });
  });
});

describe("rules for apps", () => {
  it("validates input", async () => {
    const papa = await setupMaintainer();
    expect((await papa.post("/api/apps", { name: "", code: DICE })).status).toBe(400);
    expect((await papa.post("/api/apps", { name: "X", code: "" })).status).toBe(400);
    expect((await papa.post("/api/apps", { name: "X", code: "x".repeat(16 * 1024 + 1) })).status).toBe(400);
  });

  it("at most four apps on a clock", async () => {
    const papa = await setupMaintainer();
    const { id } = await pairedDevice(papa);
    const ids = [];
    for (let i = 0; i < 5; i++) ids.push((await createApp(papa, { name: `App ${i}` })).id);
    expect((await papa.put(`/api/devices/${id}/apps`, { appIds: ids })).body.error).toBe("too_many_apps_on_clock");
    expect((await papa.put(`/api/devices/${id}/apps`, { appIds: ids.slice(0, 4) })).status).toBe(200);
  });

  it("private apps stay private, except for the approving parent", async () => {
    const papa = await setupMaintainer();
    const { client: blitz } = await inviteAndJoin(papa, "Blitz");
    const { client: drache } = await inviteAndJoin(papa, "Drache");
    const secret = await createApp(blitz);
    expect((await drache.get("/api/apps")).body.family).toHaveLength(0);
    expect((await drache.get(`/api/apps/${secret.id}`)).status).toBe(404);
    expect((await papa.get(`/api/apps/${secret.id}`)).status).toBe(200);
    expect((await drache.patch(`/api/apps/${secret.id}`, { name: "Meins" })).status).toBe(404);
  });

  it("other families cannot see, edit or approve", async () => {
    const papa = await setupMaintainer();
    const tante = await otherFamily(papa);
    const app = await createApp(papa, { visibility: "family" });
    expect((await tante.get(`/api/apps/${app.id}`)).status).toBe(404);
    expect((await tante.patch(`/api/apps/${app.id}`, { code: "x = 1" })).status).toBe(404);
    expect((await tante.post(`/api/apps/${app.id}/approve`)).status).toBe(404);
    expect((await tante.get("/api/admin/apps")).status).toBe(403);
  });
});

describe("public apps", () => {
  it("the maintainer publishes the family-approved copy; unpublishing removes it elsewhere", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const tante = await otherFamily(papa);
    const app = await createApp(kid, { visibility: "public" });

    // Not family-approved yet: nothing to review.
    expect((await papa.get("/api/admin/apps")).body.apps).toHaveLength(0);
    await papa.post(`/api/apps/${app.id}/approve`);
    expect((await papa.get("/api/admin/apps")).body.apps.map((a: any) => a.name)).toEqual(["Würfel"]);
    expect((await tante.get("/api/apps")).body.gallery).toHaveLength(0);
    await papa.post(`/api/admin/apps/${app.id}`, { decision: "approve" });

    const gallery = (await tante.get("/api/apps")).body.gallery;
    expect(gallery[0]).toMatchObject({ name: "Würfel", author: "Blitz", code: DICE, canEdit: false, installable: true });
    expect(gallery[0].familyStatus).toBeUndefined();

    const { device, id } = await pairedDevice(tante);
    await tante.put(`/api/devices/${id}/apps`, { appIds: [app.id] });
    await device.next("config");
    expect((await device.next("app")).code).toBe(DICE);

    await kid.patch(`/api/apps/${app.id}`, { visibility: "family" });
    const { config } = await device.next("config");
    expect(config.apps).toEqual([]);
  });
});
