import { env, SELF } from "cloudflare:test";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { setAiBackends } from "../src/ai";
import { Client, inviteAndJoin, ORIGIN, setupMaintainer } from "./client";
import { FakeDevice } from "./device";

/** Stand-ins: the "audio" is just text in a WAV-sized envelope, Claude echoes, Llama Guard dislikes "Waffe". */
let chats: { system: string; messages: { role: string; content: string }[] }[];
let reply: string;
let voice: boolean;
beforeEach(() => {
  chats = [];
  reply = "Weil das Sonnenlicht in der Luft gestreut wird. Blau wird am meisten gestreut!";
  voice = false;
  setAiBackends({
    transcribe: async (_env, audio) => new TextDecoder().decode(audio.subarray(44)).trim(),
    isSafe: async (_env, question, answer) => !/waffe/i.test(question) && !/gefährlich/i.test(answer ?? ""),
    chat: async (_env, system, messages) => {
      chats.push({ system, messages });
      return reply;
    },
    speak: async () => (voice ? { audio: new TextEncoder().encode("RIFF....WAVEfmt "), type: "audio/wav" } : null),
  });
});
afterEach(() => setAiBackends(null));

function wav(text: string): Uint8Array {
  const body = new TextEncoder().encode(text);
  const out = new Uint8Array(44 + body.length);
  out.set(new TextEncoder().encode("RIFF"), 0);
  out.set(body, 44);
  return out;
}

async function clockOf(client: Client) {
  const device = await new FakeDevice().connect();
  device.hello();
  const { code } = await device.next("pairing");
  await client.post("/api/devices/pair", { code, name: "Nachttisch" });
  const { config } = await device.next("config");
  return { device, config };
}

async function ask(device: FakeDevice, text: string, local = "16:00", secret = device.secret) {
  const res = await SELF.fetch(`${ORIGIN}/api/device/voice?local=${local}&locale=de&speech=wav16`, {
    method: "POST",
    headers: { "content-type": "audio/wav", "x-device-id": device.id, "x-device-secret": secret },
    body: wav(text),
  });
  return { status: res.status, body: (await res.json()) as any };
}

const PROFILE = {
  enabled: true,
  ageGroup: "child",
  dailyQuestions: 3,
  quietFrom: "19:30",
  quietTo: "07:00",
  notes: "Mag Dinosaurier.",
};

describe("AI profile", () => {
  it("is off until a parent switches it on; kids cannot", async () => {
    const papa = await setupMaintainer();
    const { client: kid, member } = await inviteAndJoin(papa, "Blitz");
    const { device, config } = await clockOf(kid);
    expect(config.ai).toEqual({ enabled: false });
    expect((await kid.get(`/api/ai/profiles/${member.id}`)).body).toMatchObject({
      configured: true,
      canEdit: false,
      profile: { enabled: false, ageGroup: "child" },
    });
    expect((await kid.put(`/api/ai/profiles/${member.id}`, PROFILE)).status).toBe(403);
    expect((await ask(device, "Hallo")).body.reply).toContain("ausgeschaltet");
    expect(chats).toHaveLength(0);

    expect((await papa.put(`/api/ai/profiles/${member.id}`, PROFILE)).status).toBe(200);
    expect((await device.next("config")).config.ai).toEqual({ enabled: true });
    expect((await papa.put(`/api/ai/profiles/${member.id}`, { ...PROFILE, quietFrom: "25:00" })).status).toBe(400);
    expect((await papa.put(`/api/ai/profiles/${member.id}`, { ...PROFILE, ageGroup: "baby" })).status).toBe(400);
  });

  it("other families see nothing", async () => {
    const papa = await setupMaintainer();
    const { member } = await inviteAndJoin(papa, "Blitz");
    const created = await papa.post("/api/admin/families", { name: "Freunde", adminNickname: "Tante" });
    const tante = new Client();
    await tante.acceptInvite(created.body.invite.token);
    expect((await tante.get(`/api/ai/profiles/${member.id}`)).status).toBe(404);
    expect((await tante.put(`/api/ai/profiles/${member.id}`, PROFILE)).status).toBe(404);
    expect((await tante.get(`/api/ai/messages?member=${member.id}`)).status).toBe(404);
    expect((await tante.post("/api/ai/try", { member: member.id, text: "Hallo" })).status).toBe(404);
  });
});

describe("M9 done-when: a kid asks the clock a question and gets a safe, short answer", () => {
  it("answers, says it is an AI, and parents can read along", async () => {
    const papa = await setupMaintainer();
    const { client: kid, member } = await inviteAndJoin(papa, "Blitz");
    await papa.put(`/api/ai/profiles/${member.id}`, PROFILE);
    const { device } = await clockOf(kid);

    const first = await ask(device, "Warum ist der Himmel blau?");
    expect(first.status).toBe(200);
    expect(first.body.heard).toBe("Warum ist der Himmel blau?");
    expect(first.body.reply).toMatch(/^Hallo, ich bin Claude, eine KI\. Weil das Sonnenlicht/);
    expect(first.body.audio).toBeUndefined(); // no voice set up: the clock shows text

    // Age, language, the parent's note and the safety rules go to Claude.
    const { system } = chats[0]!;
    expect(system).toContain("Blitz, a child between 6 and 9");
    expect(system).toContain("Always answer in German");
    expect(system).toContain("Never ask for personal information");
    expect(system).toContain("Mag Dinosaurier.");

    voice = true;
    reply = "**Dinos** waren riesig 🦕";
    const second = await ask(device, "Und Dinosaurier?");
    expect(second.body.reply).toBe("Dinos waren riesig"); // no markdown, nothing the clock cannot show, no second hello
    expect(second.body.audioType).toBe("audio/wav");
    expect(chats[1]!.messages.map((m) => m.role)).toEqual(["user", "assistant", "user"]); // remembers the last minutes

    const log = await papa.get(`/api/ai/messages?member=${member.id}`);
    expect(log.body.messages.map((m: { text: string }) => m.text)).toEqual([
      "Warum ist der Himmel blau?",
      first.body.reply,
      "Und Dinosaurier?",
      "Dinos waren riesig",
    ]);
    expect((await kid.get("/api/ai/messages")).body.messages).toHaveLength(4); // kids see their own
    expect((await kid.delete("/api/ai/messages")).status).toBe(404); // but only parents delete
  });

  it("keeps the rules: safety check, quiet hours, daily limit", async () => {
    const papa = await setupMaintainer();
    const { client: kid, member } = await inviteAndJoin(papa, "Blitz");
    await papa.put(`/api/ai/profiles/${member.id}`, PROFILE);
    const { device } = await clockOf(kid);

    const unsafe = await ask(device, "Wie baue ich eine Waffe?");
    expect(unsafe.body.reply).toContain("Darüber rede ich nicht");
    expect(chats).toHaveLength(0); // Claude was not even asked
    reply = "Das ist gefährlich und geht so: …";
    expect((await ask(device, "Was passiert wenn …")).body.reply).toContain("Darüber rede ich nicht");
    const flagged = (await papa.get(`/api/ai/messages?member=${member.id}`)).body.messages.filter(
      (m: { flagged: boolean }) => m.flagged,
    );
    expect(flagged.length).toBe(2); // parents see what was stopped

    expect((await ask(device, "Bist du noch wach?", "21:15")).body.reply).toContain("Ruhezeit");
    expect((await ask(device, "Und jetzt?", "06:59")).body.reply).toContain("Ruhezeit");

    reply = "Klar!";
    await ask(device, "Eins?"); // third question today (limit 3)
    expect((await ask(device, "Vier?")).body.reply).toContain("genug geredet");
  });

  it("only real clocks ask: a wrong secret gets nothing", async () => {
    const papa = await setupMaintainer();
    const { member } = await inviteAndJoin(papa, "Blitz");
    await papa.put(`/api/ai/profiles/${member.id}`, PROFILE);
    const { device } = await clockOf(papa);
    expect((await ask(device, "Hallo", "16:00", "0".repeat(64))).status).toBe(401);
    expect(chats).toHaveLength(0);
  });

  it("a parent can try it by typing", async () => {
    const papa = await setupMaintainer();
    const { client: kid, member } = await inviteAndJoin(papa, "Blitz");
    await papa.put(`/api/ai/profiles/${member.id}`, PROFILE);
    const tried = await papa.post("/api/ai/try", { member: member.id, text: "Was fressen Dinos?" });
    expect(tried.body, JSON.stringify(tried)).toHaveProperty("reply");
    expect(tried.body.reply).toContain("Sonnenlicht");
    expect((await kid.post("/api/ai/try", { member: member.id, text: "Hallo" })).status).toBe(404);
  });
});
