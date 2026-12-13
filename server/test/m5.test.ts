import { describe, expect, it } from "vitest";
import { Client, inviteAndJoin, setupMaintainer } from "./client";

describe("M5 done-when: the website shows public skins and apps", () => {
  it("lists only approved items, with nicknames only, without login", async () => {
    const papa = await setupMaintainer("Papa", "Geheimname");
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const skin = (await kid.post("/api/skins", { name: "Meeresblau", theme: {}, visibility: "public" })).body.skin;
    await kid.post("/api/skins", { name: "Privat", theme: {} });
    const app = (await kid.post("/api/apps", { name: "Würfel", description: "Tippen", code: "x = 1", visibility: "public" })).body.app;

    const anon = new Client();
    expect((await anon.get("/api/public/gallery")).body).toEqual({ skins: [], apps: [] });

    await papa.post(`/api/admin/skins/${skin.id}`, { decision: "approve" });
    await papa.post(`/api/apps/${app.id}/approve`);
    await papa.post(`/api/admin/apps/${app.id}`, { decision: "approve" });

    const res = await anon.request("GET", "/api/public/gallery");
    expect(res.body.skins.map((s: any) => s.name)).toEqual(["Meeresblau"]);
    expect(res.body.apps).toEqual([{ id: app.id, name: "Würfel", author: "Blitz", description: "Tippen", code: "x = 1" }]);
    const text = JSON.stringify(res.body);
    expect(text).not.toContain("Geheimname");
    expect(text).not.toContain("member");
    expect(text).not.toContain("family");
  });
});
