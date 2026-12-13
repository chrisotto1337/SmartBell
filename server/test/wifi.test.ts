import { env } from "cloudflare:test";
import { describe, expect, it } from "vitest";
import { Client, inviteAndJoin, setupMaintainer } from "./client";
import { FakeDevice } from "./device";
import { decrypt } from "../src/crypto";

async function pairedDevice(client: Client) {
  const device = await new FakeDevice().connect();
  device.hello();
  const { code } = await device.next("pairing");
  const res = await client.post("/api/devices/pair", { code, name: "Nachttisch" });
  expect(res.status).toBe(201);
  await device.next("config");
  return { device, id: res.body.device.id as string };
}

async function settle(check: () => Promise<boolean>) {
  for (let i = 0; i < 40; i++) {
    if (await check()) return;
    await new Promise((r) => setTimeout(r, 25));
  }
  throw new Error("timeout");
}

async function wifiOf(client: Client, id: string) {
  return (await client.get(`/api/devices/${id}`)).body.device.wifi;
}

async function otherFamily(maintainer: Client) {
  const created = await maintainer.post("/api/admin/families", { name: "Freunde", adminNickname: "Tante" });
  const tante = new Client();
  await tante.acceptInvite(created.body.invite.token);
  return tante;
}

describe("Wi-Fi profiles", () => {
  it("a profile from the app reaches the clock before the config, encrypted at rest", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const { device, id } = await pairedDevice(kid);
    device.send({ type: "wifi", profiles: ["Zuhause"], active: "Zuhause" });
    await settle(async () => (await wifiOf(kid, id)).profiles.length === 1);

    expect((await papa.post(`/api/devices/${id}/wifi`, { ssid: "Oma", password: "kuchen2026" })).status).toBe(201);
    const add = await device.next("wifi_add");
    expect(add).toEqual({ type: "wifi_add", ssid: "Oma", password: "kuchen2026" });
    await device.next("config");

    const row = await env.DB.prepare("SELECT password FROM wifi_profiles WHERE device_id = ? AND ssid = 'Oma'")
      .bind(id)
      .first<{ password: string }>();
    expect(row!.password).not.toContain("kuchen");
    expect(await decrypt(env, row!.password)).toBe("kuchen2026");

    // Pending until the clock lists it, then just a profile on the clock.
    let wifi = await wifiOf(kid, id);
    expect(wifi.profiles).toEqual([
      { ssid: "Zuhause", active: true, onClock: true, pending: null },
      { ssid: "Oma", active: false, onClock: false, pending: "add" },
    ]);
    device.send({ type: "wifi", profiles: ["Zuhause", "Oma"], active: "Zuhause" });
    await settle(async () => (await wifiOf(kid, id)).profiles[1].onClock === true);
    wifi = await wifiOf(kid, id);
    expect(wifi.profiles[1]).toEqual({ ssid: "Oma", active: false, onClock: true, pending: null });
    expect(JSON.stringify(wifi)).not.toContain("kuchen");
  });

  it("waits for a clock that is offline", async () => {
    const papa = await setupMaintainer();
    const { device, id } = await pairedDevice(papa);
    device.close();
    await settle(async () => device.closed);
    expect((await papa.post(`/api/devices/${id}/wifi`, { ssid: "Ferienhaus", password: "meerblick1" })).status).toBe(201);

    await device.connect();
    device.hello();
    expect(await device.next("wifi_add")).toMatchObject({ ssid: "Ferienhaus", password: "meerblick1" });
    await device.next("config");
  });

  it("removes a profile on the clock, but never the one it is using", async () => {
    const papa = await setupMaintainer();
    const { device, id } = await pairedDevice(papa);
    device.send({ type: "wifi", profiles: ["Zuhause", "Schule"], active: "Zuhause" });
    await settle(async () => (await wifiOf(papa, id)).profiles.length === 2);

    expect((await papa.delete(`/api/devices/${id}/wifi?ssid=Zuhause`)).body.error).toBe("wifi_active");
    expect((await papa.delete(`/api/devices/${id}/wifi?ssid=Schule`)).status).toBe(200);
    expect(await device.next("wifi_remove")).toEqual({ type: "wifi_remove", ssid: "Schule" });
    expect((await wifiOf(papa, id)).profiles[1]).toMatchObject({ ssid: "Schule", pending: "remove" });
    device.send({ type: "wifi", profiles: ["Zuhause"], active: "Zuhause" });
    await settle(async () => (await wifiOf(papa, id)).profiles.length === 1);
  });

  it("forgets an app profile that was deleted on the clock", async () => {
    const papa = await setupMaintainer();
    const { device, id } = await pairedDevice(papa);
    await papa.post(`/api/devices/${id}/wifi`, { ssid: "Oma", password: "kuchen2026" });
    await device.next("wifi_add");
    device.send({ type: "wifi", profiles: ["Oma"], active: "Oma" });
    await settle(async () => (await wifiOf(papa, id)).profiles[0]?.onClock === true);

    await env.DB.prepare("UPDATE wifi_profiles SET sent_at = 0 WHERE device_id = ?").bind(id).run(); // long ago
    device.send({ type: "wifi", profiles: [], active: null });
    await settle(async () => (await wifiOf(papa, id)).profiles.length === 0);
    const left = await env.DB.prepare("SELECT COUNT(*) AS n FROM wifi_profiles WHERE device_id = ?").bind(id).first<{ n: number }>();
    expect(left!.n).toBe(0);
  });

  it("checks names, passwords and the limit of 10", async () => {
    const papa = await setupMaintainer();
    const { device, id } = await pairedDevice(papa);
    for (const body of [
      { ssid: "", password: "12345678" },
      { ssid: "x".repeat(33), password: "12345678" },
      { ssid: "Kurz", password: "1234567" },
      { ssid: "Lang", password: "p".repeat(65) },
      { ssid: "Zeile\n", password: "12345678" },
      { ssid: 7, password: "12345678" },
    ]) {
      expect((await papa.post(`/api/devices/${id}/wifi`, body)).status).toBe(400);
    }
    expect((await papa.post(`/api/devices/${id}/wifi`, { ssid: "Offen", password: "" })).status).toBe(201);

    const names = Array.from({ length: 10 }, (_, i) => `Netz ${i}`);
    device.send({ type: "wifi", profiles: names, active: "Netz 0" });
    await settle(async () => (await wifiOf(papa, id)).profiles.filter((p: any) => p.onClock).length === 10);
    expect((await papa.post(`/api/devices/${id}/wifi`, { ssid: "Elf", password: "12345678" })).body.error).toBe("wifi_full");
    // A new password for a profile that is there is fine.
    expect((await papa.post(`/api/devices/${id}/wifi`, { ssid: "Netz 3", password: "neu-12345" })).status).toBe(201);
  });

  it("ignores broken reports", async () => {
    const papa = await setupMaintainer();
    const { device, id } = await pairedDevice(papa);
    device.send({ type: "wifi", profiles: Array.from({ length: 11 }, (_, i) => `N${i}`), active: null });
    device.send({ type: "wifi", profiles: ["ok", 5], active: "ok" });
    device.send({ type: "wifi", profiles: "Zuhause" });
    device.send({ type: "wifi", profiles: ["Gut"], active: "Gut" });
    await settle(async () => (await wifiOf(papa, id)).profiles.length === 1);
    expect((await wifiOf(papa, id)).profiles[0].ssid).toBe("Gut");
  });

  it("another family cannot see or change the profiles", async () => {
    const papa = await setupMaintainer();
    const { id } = await pairedDevice(papa);
    const tante = await otherFamily(papa);
    expect((await tante.post(`/api/devices/${id}/wifi`, { ssid: "Fremd", password: "12345678" })).status).toBe(404);
    expect((await tante.delete(`/api/devices/${id}/wifi?ssid=Fremd`)).status).toBe(404);
    expect((await tante.get(`/api/devices/${id}`)).status).toBe(404);
    const rows = await env.DB.prepare("SELECT COUNT(*) AS n FROM wifi_profiles WHERE device_id = ?").bind(id).first<{ n: number }>();
    expect(rows!.n).toBe(0);
  });
});
