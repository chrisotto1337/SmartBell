import { env, SELF } from "cloudflare:test";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { decrypt, setSpotifyFetch } from "../src/spotify";
import { Client, inviteAndJoin, ORIGIN, setupMaintainer } from "./client";
import { FakeDevice } from "./device";

const PLAYLIST = "spotify:playlist:37i9dQZF1DX0SM0LYsmbMT";

/** Stands in for accounts.spotify.com and api.spotify.com. */
class FakeSpotify {
  calls: { method: string; url: URL; auth: string; body: string }[] = [];
  access = "acc-1";
  offline = new Set<string>();

  async handle(req: Request): Promise<Response> {
    const url = new URL(req.url);
    const body = await req.text();
    this.calls.push({ method: req.method, url, auth: req.headers.get("authorization") ?? "", body });
    if (url.host === "accounts.spotify.com" && url.pathname === "/api/token") {
      const form = new URLSearchParams(body);
      if (req.headers.get("authorization") !== `Basic ${btoa("test-client:test-secret")}`) return new Response("", { status: 401 });
      if (form.get("grant_type") === "authorization_code" && form.get("code") === "good-code") {
        return Response.json({ access_token: "acc-1", refresh_token: "ref-1", expires_in: 3600 });
      }
      if (form.get("grant_type") === "refresh_token" && form.get("refresh_token") === "ref-1") {
        this.access = "acc-2";
        return Response.json({ access_token: "acc-2", expires_in: 3600 });
      }
      return new Response("", { status: 400 });
    }
    if (req.headers.get("authorization") !== `Bearer ${this.access}`) return new Response("", { status: 401 });
    const device = url.searchParams.get("device_id");
    if (device && this.offline.has(device)) return new Response("", { status: 404 });
    switch (`${req.method} ${url.pathname}`) {
      case "GET /v1/me":
        return Response.json({ id: "blitz-on-spotify", display_name: "Blitz" });
      case "GET /v1/me/player/devices":
        return Response.json({
          devices: [
            { id: "speaker1", name: "Kinderzimmer", type: "Speaker", is_active: false },
            { id: null, name: "Restricted", type: "TV", is_active: false },
          ],
        });
      case "GET /v1/me/playlists":
        return Response.json({ items: [{ uri: PLAYLIST, name: "Guten Morgen" }, null] });
      case "PUT /v1/me/player/volume":
      case "PUT /v1/me/player/play":
      case "PUT /v1/me/player/pause":
        return new Response(null, { status: 204 });
    }
    return new Response("", { status: 404 });
  }

  player() {
    return this.calls.filter((c) => c.url.pathname.startsWith("/v1/me/player/") && c.method === "PUT");
  }
}

let spotify: FakeSpotify;
beforeEach(() => {
  spotify = new FakeSpotify();
  setSpotifyFetch((req) => spotify.handle(req));
});
afterEach(() => setSpotifyFetch(null));

/** The browser coming back from Spotify: no session cookie, a redirect into the app. */
async function callback(query: string) {
  const res = await SELF.fetch(`${ORIGIN}/api/spotify/callback?${query}`, { redirect: "manual" });
  return res.headers.get("location");
}

async function link(client: Client) {
  const { body } = await client.post("/api/spotify/link");
  const state = new URL(body.url).searchParams.get("state")!;
  expect(await callback(`state=${state}&code=good-code`)).toBe("/#/spotify?result=linked");
}

async function until(check: () => boolean | Promise<boolean>) {
  for (let i = 0; i < 60; i++) {
    if (await check()) return;
    await new Promise((r) => setTimeout(r, 25));
  }
  throw new Error("timeout");
}

async function pairedClockWithAlarm(client: Client) {
  const device = await new FakeDevice().connect();
  device.hello();
  const { code } = await device.next("pairing");
  const paired = await client.post("/api/devices/pair", { code, name: "Nachttisch" });
  await device.next("config");
  const id = paired.body.device.id as string;
  const alarm = await client.post(`/api/devices/${id}/alarms`, { time: "06:45", days: 31 });
  await device.next("config");
  return { device, id, alarmId: alarm.body.alarm.id as string };
}

describe("linking Spotify", () => {
  it("links with the login, keeps tokens encrypted, and a state works once", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    expect((await kid.get("/api/spotify/status")).body).toMatchObject({ configured: true, linked: false });

    const { body } = await kid.post("/api/spotify/link");
    const url = new URL(body.url);
    expect(url.origin).toBe("https://accounts.spotify.com");
    expect(url.searchParams.get("client_id")).toBe("test-client");
    expect(url.searchParams.get("redirect_uri")).toBe(`${ORIGIN}/api/spotify/callback`);
    const state = url.searchParams.get("state")!;

    expect(await callback(`state=wrong&code=good-code`)).toBe("/#/spotify?result=failed");
    expect(await callback(`state=${state}&code=good-code`)).toBe("/#/spotify?result=linked");
    expect(await callback(`state=${state}&code=good-code`)).toBe("/#/spotify?result=failed");

    expect((await kid.get("/api/spotify/status")).body).toMatchObject({ linked: true, displayName: "Blitz" });
    const row = await env.DB.prepare("SELECT access_enc, refresh_enc FROM spotify_accounts").first<{ access_enc: string; refresh_enc: string }>();
    expect(row!.access_enc).not.toContain("acc-1");
    expect(await decrypt(env, row!.refresh_enc)).toBe("ref-1");
  });

  it("cancelling at Spotify links nothing", async () => {
    const papa = await setupMaintainer();
    const { body } = await papa.post("/api/spotify/link");
    const state = new URL(body.url).searchParams.get("state")!;
    expect(await callback(`state=${state}&error=access_denied`)).toBe("/#/spotify?result=cancelled");
    expect((await papa.get("/api/spotify/status")).body.linked).toBe(false);
  });

  it("parents see a kid's playlists and can unlink; other families cannot", async () => {
    const papa = await setupMaintainer();
    const { client: kid, member } = await inviteAndJoin(papa, "Blitz");
    await link(kid);
    expect((await papa.get(`/api/spotify/playlists?member=${member.id}`)).body.playlists).toEqual([
      { uri: PLAYLIST, name: "Guten Morgen" },
    ]);
    expect((await papa.get(`/api/spotify/devices?member=${member.id}`)).body.devices).toEqual([
      { id: "speaker1", name: "Kinderzimmer", type: "Speaker", active: false },
    ]);

    const created = await papa.post("/api/admin/families", { name: "Freunde", adminNickname: "Tante" });
    const tante = new Client();
    await tante.acceptInvite(created.body.invite.token);
    expect((await tante.get(`/api/spotify/playlists?member=${member.id}`)).status).toBe(404);
    expect((await tante.delete(`/api/spotify/link?member=${member.id}`)).status).toBe(404);

    expect((await papa.delete(`/api/spotify/link?member=${member.id}`)).status).toBe(200);
    expect((await kid.get("/api/spotify/status")).body.linked).toBe(false);
  });
});

describe("M8 done-when: the clock wakes a kid with their playlist", () => {
  it("plays on ring, pauses on snooze, and the clock still rings itself", async () => {
    const papa = await setupMaintainer();
    const { client: kid } = await inviteAndJoin(papa, "Blitz");
    const { device, id, alarmId } = await pairedClockWithAlarm(kid);
    const music = { uri: PLAYLIST, name: "Guten Morgen", deviceId: "speaker1", deviceName: "Kinderzimmer", volume: 30 };
    expect((await kid.put(`/api/devices/${id}/alarms/${alarmId}/music`, music)).status).toBe(409); // not linked yet
    await link(kid);
    expect((await kid.put(`/api/devices/${id}/alarms/${alarmId}/music`, { ...music, uri: "spotify:track:x" })).status).toBe(400);
    expect((await kid.put(`/api/devices/${id}/alarms/${alarmId}/music`, music)).status).toBe(200);
    const shown = (await kid.get(`/api/devices/${id}`)).body.alarms[0].music;
    expect(shown).toEqual(music);

    device.send({ type: "ring", alarmId, event: "started" });
    await until(() => spotify.player().length >= 2);
    const [volume, play] = spotify.player();
    expect(volume!.url.pathname).toBe("/v1/me/player/volume");
    expect(volume!.url.searchParams.get("volume_percent")).toBe("30");
    expect(play!.url.pathname).toBe("/v1/me/player/play");
    expect(play!.url.searchParams.get("device_id")).toBe("speaker1");
    expect(JSON.parse(play!.body)).toEqual({ context_uri: PLAYLIST });

    device.send({ type: "ring", alarmId, event: "snoozed" });
    await until(() => spotify.player().some((c) => c.url.pathname === "/v1/me/player/pause"));
    device.send({ type: "ring", alarmId, event: "dismissed" });
    await new Promise((r) => setTimeout(r, 100));
    expect(spotify.player().filter((c) => c.url.pathname === "/v1/me/player/play")).toHaveLength(1);

    // The music is extra: the config for the clock does not change, the clock rings with its own sound.
    expect((await kid.get(`/api/devices/${id}`)).body.alarms[0]).toMatchObject({ sound: "chime" });
  });

  it("notes problems for the app and refreshes old logins", async () => {
    const papa = await setupMaintainer();
    const { device, id, alarmId } = await pairedClockWithAlarm(papa);
    await link(papa);
    await papa.put(`/api/devices/${id}/alarms/${alarmId}/music`, {
      uri: PLAYLIST,
      name: "Guten Morgen",
      deviceId: "speaker1",
      deviceName: "Kinderzimmer",
      volume: 40,
    });
    spotify.offline.add("speaker1");
    await env.DB.prepare("UPDATE spotify_accounts SET expires_at = 0").run();
    device.send({ type: "ring", alarmId, event: "started" });
    await until(async () => (await papa.get("/api/spotify/status")).body.lastError !== null);
    expect((await papa.get("/api/spotify/status")).body.lastError).toBe("device_not_found");
    expect(spotify.calls.some((c) => c.url.pathname === "/api/token" && c.body.includes("refresh_token"))).toBe(true);
    expect(spotify.access).toBe("acc-2");

    // Unlinking takes the music off the alarms.
    await papa.delete("/api/spotify/link");
    expect((await papa.get(`/api/devices/${id}`)).body.alarms[0].music).toBeNull();
  });
});
