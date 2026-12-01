import { env } from "cloudflare:test";
import { describe, expect, it } from "vitest";
import { signedMessage } from "../src/plugins";
import { Client, inviteAndJoin, setupMaintainer } from "./client";
import { FakeDevice } from "./device";

const CLOCK = { board: "waveshare-esp32-s3-touch-amoled-1.43c", arch: "xtensa", plugins: true };
const SIMULATOR = { board: "simulator", arch: "wasm32", plugins: false };

function hex(bytes: ArrayBuffer | Uint8Array): string {
  return [...new Uint8Array(bytes)].map((b) => b.toString(16).padStart(2, "0")).join("");
}

/** A manifest as CI writes it, signed with the test key (or a stranger's key). */
async function manifest(name: string, version = "1.0.0", key = env.TEST_PLUGIN_KEY) {
  const file = new TextEncoder().encode(`elf ${name} ${version}`);
  const sha256 = hex(await crypto.subtle.digest("SHA-256", file));
  const base = { name, version, arch: "xtensa", sha256 };
  const privateKey = await crypto.subtle.importKey("jwk", JSON.parse(key), { name: "ECDSA", namedCurve: "P-256" }, false, [
    "sign",
  ]);
  const signature = hex(
    await crypto.subtle.sign({ name: "ECDSA", hash: "SHA-256" }, privateKey, new TextEncoder().encode(signedMessage(base))),
  );
  return {
    ...base,
    apiVersion: 1,
    title: { de: "Nachtlicht", en: "Night light" },
    description: { de: "Ein warmes Licht für die Nacht.", en: "A warm light for the night." },
    url: `https://github.com/example/SmartBell/releases/download/plugin-${name}-v${version}/${name}.elf`,
    signature,
    size: file.length,
  };
}

async function strangerKey(): Promise<string> {
  const pair = (await crypto.subtle.generateKey({ name: "ECDSA", namedCurve: "P-256" }, true, ["sign", "verify"])) as CryptoKeyPair;
  return JSON.stringify(await crypto.subtle.exportKey("jwk", pair.privateKey));
}

async function pairedDevice(client: Client, caps: object = CLOCK) {
  const device = await new FakeDevice().connect();
  device.hello(device.secret, caps);
  const { code } = await device.next("pairing");
  const res = await client.post("/api/devices/pair", { code, name: "Nachttisch" });
  expect(res.status).toBe(201);
  const { config } = await device.next("config");
  return { device, config, id: res.body.device.id as string };
}

async function otherFamily(maintainer: Client) {
  const created = await maintainer.post("/api/admin/families", { name: "Freunde", adminNickname: "Tante" });
  const tante = new Client();
  await tante.acceptInvite(created.body.invite.token);
  return tante;
}

describe("plugin catalog", () => {
  it("takes only manifests signed with the maintainer key", async () => {
    const papa = await setupMaintainer();
    expect((await papa.post("/api/admin/plugins", await manifest("nachtlicht"))).status).toBe(201);
    expect((await papa.post("/api/admin/plugins", await manifest("nachtlicht"))).body.result).toBe("unchanged");
    expect((await papa.post("/api/admin/plugins", await manifest("fremd", "1.0.0", await strangerKey()))).status).toBe(422);

    // A valid signature for another name or version does not carry over.
    const good = await manifest("nachtlicht", "1.1.0");
    expect((await papa.post("/api/admin/plugins", { ...good, version: "9.9.9" })).status).toBe(422);
    expect((await papa.post("/api/admin/plugins", { ...good, name: "anders" })).status).toBe(422);
    expect((await papa.post("/api/admin/plugins", { ...good, url: "http://x/y.elf" })).status).toBe(400);
    expect((await papa.post("/api/admin/plugins", { ...good, apiVersion: 2 })).status).toBe(400);

    const list = await papa.get("/api/plugins");
    expect(list.body.plugins).toEqual([expect.objectContaining({ name: "nachtlicht", version: "1.0.0", title: "Nachtlicht" })]);
  });

  it("only the maintainer manages the catalog", async () => {
    const papa = await setupMaintainer();
    const { client: mama } = await inviteAndJoin(papa, "Mama", "admin");
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    for (const who of [mama, kid]) {
      expect((await who.post("/api/admin/plugins", await manifest("nachtlicht"))).status).toBe(403);
      expect((await who.get("/api/admin/plugins")).status).toBe(403);
    }
    expect((await kid.get("/api/plugins")).status).toBe(200);
  });
});

describe("M7 done-when: a signed plugin reaches a clock after a grown-up approved it", () => {
  it("approves, updates and withdraws", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const m = await manifest("nachtlicht"); // ECDSA signatures differ each time, so keep this one
    await papa.post("/api/admin/plugins", m);
    const { device, config, id } = await pairedDevice(kid);
    expect(config.plugins).toEqual([]);

    // The kid cannot switch it on, not even on their own clock.
    expect((await kid.put(`/api/devices/${id}/plugins`, { names: ["nachtlicht"] })).status).toBe(403);
    expect((await papa.put(`/api/devices/${id}/plugins`, { names: ["nachtlicht"] })).status).toBe(200);
    const pushed = (await device.next("config")).config;
    expect(pushed.plugins).toEqual([
      { name: "nachtlicht", version: "1.0.0", title: "Nachtlicht", url: m.url, sha256: m.sha256, signature: m.signature },
    ]);
    const seen = (await kid.get(`/api/devices/${id}`)).body.device.plugins;
    expect(seen).toMatchObject({ supported: true, installed: [{ name: "nachtlicht", title: "Nachtlicht" }] });

    // A new signed version goes straight to approved clocks.
    expect((await papa.post("/api/admin/plugins", await manifest("nachtlicht", "1.1.0"))).body.result).toBe("updated");
    expect((await device.next("config")).config.plugins[0].version).toBe("1.1.0");

    // Withdrawn: gone from the clock.
    expect((await papa.delete("/api/admin/plugins/nachtlicht")).status).toBe(200);
    expect((await device.next("config")).config.plugins).toEqual([]);
  });

  it("checks the clock, the plugin and the family", async () => {
    const papa = await setupMaintainer();
    await papa.post("/api/admin/plugins", await manifest("nachtlicht"));
    const { id: sim } = await pairedDevice(papa, SIMULATOR);
    expect((await papa.put(`/api/devices/${sim}/plugins`, { names: ["nachtlicht"] })).status).toBe(409);
    const { id } = await pairedDevice(papa);
    expect((await papa.put(`/api/devices/${id}/plugins`, { names: ["gibtsnicht"] })).status).toBe(404);
    expect((await papa.put(`/api/devices/${id}/plugins`, { names: ["nachtlicht", "nachtlicht"] })).status).toBe(400);
    for (const n of ["a1", "a2", "a3", "a4"]) await papa.post("/api/admin/plugins", await manifest(n));
    expect((await papa.put(`/api/devices/${id}/plugins`, { names: ["a1", "a2", "a3", "a4", "nachtlicht"] })).status).toBe(409);

    const tante = await otherFamily(papa);
    expect((await tante.put(`/api/devices/${id}/plugins`, { names: ["nachtlicht"] })).status).toBe(404);
  });

  it("shows what the clock reports, including safe mode", async () => {
    const papa = await setupMaintainer();
    const { device, id } = await pairedDevice(papa);
    device.send({
      type: "plugins",
      safeMode: true,
      plugins: [{ name: "nachtlicht", version: "1.0.0", state: "off", error: "" }, "garbage"],
    });
    for (let i = 0; i < 40; i++) {
      if ((await papa.get(`/api/devices/${id}`)).body.device.plugins.status) break;
      await new Promise((r) => setTimeout(r, 25));
    }
    const { status } = (await papa.get(`/api/devices/${id}`)).body.device.plugins;
    expect(status).toEqual({ safeMode: true, plugins: [{ name: "nachtlicht", version: "1.0.0", state: "off", error: "" }] });
  });
});
