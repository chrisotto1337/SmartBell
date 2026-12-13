import { describe, expect, it } from "vitest";
import { Client, inviteAndJoin, setupMaintainer } from "./client";
import { FakeDevice } from "./device";

const OCEAN = {
  colors: { background: "#062a3d", time: "#e0f7ff", accent: "#5ee6d0" },
  pattern: "rings",
  variants: { rect: { pattern: "dots" } },
};

async function pairedDevice(client: Client, caps?: object) {
  const device = await new FakeDevice().connect();
  device.hello(undefined, caps);
  const { code } = await device.next("pairing");
  const res = await client.post("/api/devices/pair", { code });
  expect(res.status).toBe(201);
  await device.next("config");
  return { device, id: res.body.device.id as string };
}

async function createSkin(client: Client, body: Record<string, unknown> = {}) {
  const res = await client.post("/api/skins", { name: "Ozean", theme: OCEAN, ...body });
  expect(res.status).toBe(201);
  return res.body.skin as { id: string; theme: any };
}

/** A second family, with an admin who is logged in. */
async function otherFamily(maintainer: Client) {
  const created = await maintainer.post("/api/admin/families", { name: "Freunde", adminNickname: "Tante" });
  const tante = new Client();
  await tante.acceptInvite(created.body.invite.token);
  return tante;
}

describe("creating skins", () => {
  it("fills in defaults and explains mistakes", async () => {
    const papa = await setupMaintainer();
    const skin = await createSkin(papa);
    expect(skin.theme.colors.background).toBe("#062a3d");
    expect(skin.theme.colors.sun).toBe("#ffb547"); // default
    expect(skin.theme.show.seconds).toBe(true);

    const bad = await papa.post("/api/skins", { name: "Kaputt", theme: { colors: { time: "red" }, pattern: "zebra" } });
    expect(bad.status).toBe(400);
    expect(bad.body.error).toBe("invalid_skin");
    expect(bad.body.details).toEqual(expect.arrayContaining([expect.stringContaining("colors.time")]));
    expect((await papa.post("/api/skins", { name: "", theme: OCEAN })).status).toBe(400);
  });

  it("lists my skins", async () => {
    const papa = await setupMaintainer();
    await createSkin(papa);
    const list = await papa.get("/api/skins");
    expect(list.body.mine.map((s: any) => s.name)).toEqual(["Ozean"]);
    expect(list.body.mine[0]).toMatchObject({ mine: true, canEdit: true, visibility: "private", review: "none" });
  });
});

describe("M3 done-when, part 1: a member uses their skin on their clock", () => {
  it("the clock gets the skin, and every change to it", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const { device, id } = await pairedDevice(kid);
    const skin = await createSkin(kid);

    expect((await kid.patch(`/api/devices/${id}`, { skinId: skin.id })).status).toBe(200);
    let { config } = await device.next("config");
    expect(config.skin.colors.background).toBe("#062a3d");
    expect(config.skin.pattern).toBe("rings"); // round clock, the rect variant does not apply
    expect(config.skin.variants).toBeUndefined();

    await kid.patch(`/api/skins/${skin.id}`, { theme: { ...OCEAN, pattern: "stars" } });
    ({ config } = await device.next("config"));
    expect(config.skin.pattern).toBe("stars");
    expect((await kid.get(`/api/devices/${id}`)).body.device.skin).toEqual({ id: skin.id, name: "Ozean" });

    await kid.delete(`/api/skins/${skin.id}`);
    ({ config } = await device.next("config"));
    expect(config.skin).toBeUndefined();
  });

  it("a rectangular clock gets the rect variant", async () => {
    const papa = await setupMaintainer();
    const { device, id } = await pairedDevice(papa, { display: { shape: "rect" } });
    const skin = await createSkin(papa);
    await papa.patch(`/api/devices/${id}`, { skinId: skin.id });
    expect((await device.next("config")).config.skin.pattern).toBe("dots");
  });
});

describe("sharing inside the family", () => {
  it("family skins are shared, private ones are not", async () => {
    const papa = await setupMaintainer();
    const { client: blitz } = await inviteAndJoin(papa, "Blitz");
    const { client: drache } = await inviteAndJoin(papa, "Drache");
    const secret = await createSkin(blitz, { name: "Geheim" });
    const shared = await createSkin(blitz, { name: "Für alle", visibility: "family" });

    const list = await drache.get("/api/skins");
    expect(list.body.family.map((s: any) => s.name)).toEqual(["Für alle"]);
    expect(list.body.family[0]).toMatchObject({ author: "Blitz", mine: false, canEdit: false });

    const { id } = await pairedDevice(drache);
    expect((await drache.patch(`/api/devices/${id}`, { skinId: shared.id })).status).toBe(200);
    expect((await drache.patch(`/api/devices/${id}`, { skinId: secret.id })).status).toBe(404);
    expect((await drache.patch(`/api/skins/${shared.id}`, { name: "Meins" })).status).toBe(404);
  });

  it("parents can edit their kids' skins, kids not their parents'", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const kidSkin = await createSkin(kid, { visibility: "family" });
    const papaSkin = await createSkin(papa, { visibility: "family" });
    expect((await papa.patch(`/api/skins/${kidSkin.id}`, { name: "Ozean 2" })).status).toBe(200);
    expect((await kid.patch(`/api/skins/${papaSkin.id}`, { name: "Hihi" })).status).toBe(404);
    expect((await kid.delete(`/api/skins/${papaSkin.id}`)).status).toBe(404);
  });
});

describe("M3 done-when, part 2: public after the maintainer approves", () => {
  it("other families see and install a skin only after approval", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const tante = await otherFamily(papa);
    const skin = await createSkin(kid, { visibility: "public" });

    // Pending: invisible outside the family, and the kid cannot approve it.
    expect((await tante.get("/api/skins")).body.gallery).toHaveLength(0);
    expect((await tante.get(`/api/skins/${skin.id}`)).status).toBe(404);
    expect((await kid.post(`/api/admin/skins/${skin.id}`, { decision: "approve" })).status).toBe(403);

    const pending = await papa.get("/api/admin/skins");
    expect(pending.body.skins.map((s: any) => s.name)).toEqual(["Ozean"]);
    expect((await papa.post(`/api/admin/skins/${skin.id}`, { decision: "approve" })).status).toBe(200);

    const gallery = (await tante.get("/api/skins")).body.gallery;
    expect(gallery).toHaveLength(1);
    expect(gallery[0]).toMatchObject({ name: "Ozean", author: "Blitz", canEdit: false });
    expect(gallery[0].visibility).toBeUndefined();

    const { device, id } = await pairedDevice(tante);
    expect((await tante.patch(`/api/devices/${id}`, { skinId: skin.id })).status).toBe(200);
    expect((await device.next("config")).config.skin.colors.background).toBe("#062a3d");

    // A later edit waits for approval; the other family keeps the approved look.
    await kid.patch(`/api/skins/${skin.id}`, { theme: { ...OCEAN, colors: { ...OCEAN.colors, background: "#000000" } } });
    expect((await kid.get(`/api/skins/${skin.id}`)).body.skin.review).toBe("pending");
    const { config } = await device.next("config");
    expect(config.skin.colors.background).toBe("#062a3d");

    // Taking it back from the public removes it from the other family's clock.
    await kid.patch(`/api/skins/${skin.id}`, { visibility: "family" });
    expect((await device.next("config")).config.skin).toBeUndefined();
    expect((await tante.get("/api/skins")).body.gallery).toHaveLength(0);
  });

  it("hard-to-read skins cannot go public", async () => {
    const papa = await setupMaintainer();
    const res = await papa.post("/api/skins", {
      name: "Unsichtbar",
      theme: { colors: { background: "#222222", time: "#333333" } },
      visibility: "public",
    });
    expect(res.body.error).toBe("not_readable");
  });

  it("a rejected skin stays in the family", async () => {
    const papa = await setupMaintainer();
    const tante = await otherFamily(papa);
    const skin = await createSkin(papa, { visibility: "public" });
    await papa.post(`/api/admin/skins/${skin.id}`, { decision: "reject" });
    expect((await papa.get(`/api/skins/${skin.id}`)).body.skin.review).toBe("rejected");
    expect((await tante.get("/api/skins")).body.gallery).toHaveLength(0);
  });

  it("only the maintainer reviews", async () => {
    const papa = await setupMaintainer();
    const tante = await otherFamily(papa);
    expect((await tante.get("/api/admin/skins")).status).toBe(403);
  });
});
