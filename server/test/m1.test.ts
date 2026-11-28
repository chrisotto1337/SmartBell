import { describe, expect, it } from "vitest";
import { Client, inviteAndJoin, ORIGIN, setupMaintainer } from "./client";

describe("first-time setup", () => {
  it("is needed only while there are no members", async () => {
    const anon = new Client();
    expect((await anon.get("/api/setup")).body).toEqual({ needed: true });
    await setupMaintainer();
    expect((await anon.get("/api/setup")).body).toEqual({ needed: false });
  });

  it("rejects a wrong token", async () => {
    const res = await new Client().post("/api/setup", {
      token: "wrong",
      familyName: "X",
      nickname: "Papa",
    });
    expect(res.status).toBe(403);
  });

  it("cannot run twice", async () => {
    await setupMaintainer();
    const res = await new Client().post("/api/setup", {
      token: "test-setup-token",
      familyName: "Other",
      nickname: "Mallory",
    });
    expect(res.status).toBe(409);
  });

  it("makes the first member family admin and maintainer", async () => {
    const papa = await setupMaintainer();
    const me = await papa.get("/api/me");
    expect(me.body.member).toMatchObject({ nickname: "Papa", role: "admin", isMaintainer: true });
    expect(me.body.family.name).toBe("Testfamilie");
  });
});

describe("M1 done-when: family admin invites three members", () => {
  it("each logs in with a passkey and sees only their own profile", async () => {
    const papa = await setupMaintainer();
    const kids = [];
    for (const nickname of ["Blitz", "Sternchen", "Drache"]) {
      kids.push(await inviteAndJoin(papa, nickname));
    }

    for (const { client, member } of kids) {
      // Logged in right after accepting the invitation.
      const me = await client.get("/api/me");
      expect(me.status).toBe(200);
      expect(me.body.member).toMatchObject({ id: member.id, role: "member", isMaintainer: false });

      // Fresh login with the passkey works too.
      client.forgetCookies();
      expect((await client.get("/api/me")).status).toBe(401);
      expect((await client.login()).status).toBe(200);
      expect((await client.get("/api/me")).body.member.nickname).toBe(member.nickname);

      // Kids cannot see the family or the platform admin area.
      expect((await client.get("/api/family")).status).toBe(403);
      expect((await client.get("/api/admin/families")).status).toBe(403);
    }

    const family = await papa.get("/api/family");
    expect(family.body.members.map((m: any) => m.nickname)).toEqual([
      "Papa",
      "Blitz",
      "Sternchen",
      "Drache",
    ]);
    expect(family.body.members.every((m: any) => m.passkeyCount === 1)).toBe(true);
  });
});

describe("invitations", () => {
  it("can be used only once", async () => {
    const papa = await setupMaintainer();
    const res = await papa.post("/api/family/members", { nickname: "Blitz" });
    const token = res.body.invite.token;
    expect((await new Client().acceptInvite(token)).status).toBe(200);
    expect((await new Client().acceptInvite(token)).status).toBe(410);
    expect((await new Client().get(`/api/invitations/${token}`)).body.error).toBe("invitation_used");
  });

  it("shows who is invited", async () => {
    const papa = await setupMaintainer();
    const res = await papa.post("/api/family/members", { nickname: "Blitz" });
    const info = await new Client().get(`/api/invitations/${res.body.invite.token}`);
    expect(info.body).toMatchObject({ nickname: "Blitz", familyName: "Testfamilie" });
  });

  it("a new link replaces the old one and adds a second device", async () => {
    const papa = await setupMaintainer();
    const { client: iphone, member } = await inviteAndJoin(papa, "Blitz");
    const first = await papa.post(`/api/family/members/${member.id}/invitations`);
    const second = await papa.post(`/api/family/members/${member.id}/invitations`);
    expect((await new Client().acceptInvite(first.body.invite.token)).status).toBe(410);
    const ipad = new Client();
    expect((await ipad.acceptInvite(second.body.invite.token)).status).toBe(200);
    expect((await ipad.get("/api/me")).body.member.id).toBe(member.id);
    expect((await iphone.get("/api/me/passkeys")).body.passkeys).toHaveLength(2);
  });

  it("rejects unknown tokens", async () => {
    expect((await new Client().get("/api/invitations/nope")).status).toBe(410);
  });

  it("rejects a passkey signed for another site", async () => {
    const papa = await setupMaintainer();
    const res = await papa.post("/api/family/members", { nickname: "Blitz" });
    const token = res.body.invite.token;
    const kid = new Client();
    const options = await kid.post(`/api/invitations/${token}/options`);
    const response = await kid.passkey.register({ ...options.body, rp: { id: "evil.test" } });
    expect((await kid.post(`/api/invitations/${token}/verify`, { response })).status).toBe(400);
  });

  it("rejects a replayed challenge", async () => {
    const papa = await setupMaintainer();
    papa.forgetCookies();
    const options = await papa.post("/api/auth/login/options");
    const response = await papa.passkey.authenticate(options.body);
    // The challenge cookie is gone after the first try.
    expect((await papa.post("/api/auth/login/verify", { response })).status).toBe(200);
    papa.forgetCookies();
    expect((await papa.post("/api/auth/login/verify", { response })).status).toBe(401);
  });
});

describe("family admin", () => {
  it("validates nicknames and keeps them unique", async () => {
    const papa = await setupMaintainer();
    expect((await papa.post("/api/family/members", { nickname: "x" })).status).toBe(400);
    expect((await papa.post("/api/family/members", { nickname: "<script>" })).status).toBe(400);
    expect((await papa.post("/api/family/members", { nickname: "Blitz" })).status).toBe(201);
    expect((await papa.post("/api/family/members", { nickname: "blitz" })).body.error).toBe(
      "nickname_taken",
    );
  });

  it("revoking passkeys signs a member out everywhere", async () => {
    const papa = await setupMaintainer();
    const { client, member } = await inviteAndJoin(papa, "Blitz");
    expect((await papa.delete(`/api/family/members/${member.id}/passkeys`)).status).toBe(200);
    expect((await client.get("/api/me")).status).toBe(401);
    expect((await client.login()).status).toBe(401);
  });

  it("removing a member removes their access", async () => {
    const papa = await setupMaintainer();
    const { client, member } = await inviteAndJoin(papa, "Blitz");
    expect((await papa.delete(`/api/family/members/${member.id}`)).status).toBe(200);
    expect((await client.get("/api/me")).status).toBe(401);
  });

  it("cannot remove or demote themselves", async () => {
    const papa = await setupMaintainer();
    const me = (await papa.get("/api/me")).body.member;
    expect((await papa.delete(`/api/family/members/${me.id}`)).status).toBe(409);
    expect((await papa.patch(`/api/family/members/${me.id}`, { role: "member" })).status).toBe(409);
  });

  it("another admin cannot take over the maintainer", async () => {
    const papa = await setupMaintainer();
    const me = (await papa.get("/api/me")).body.member;
    const { client: mama } = await inviteAndJoin(papa, "Mama", "admin");
    expect((await mama.post(`/api/family/members/${me.id}/invitations`)).status).toBe(403);
    expect((await mama.delete(`/api/family/members/${me.id}`)).status).toBe(403);
    expect((await mama.delete(`/api/family/members/${me.id}/passkeys`)).status).toBe(403);
    // Kids are fine.
    const { member: kid } = await inviteAndJoin(papa, "Blitz");
    expect((await mama.post(`/api/family/members/${kid.id}/invitations`)).status).toBe(201);
  });

  it("cannot touch members of another family", async () => {
    const papa = await setupMaintainer();
    const created = await papa.post("/api/admin/families", { name: "Freunde", adminNickname: "Tante" });
    expect(created.status).toBe(201);
    const tante = new Client();
    expect((await tante.acceptInvite(created.body.invite.token)).status).toBe(200);
    const { member: kid } = await inviteAndJoin(papa, "Blitz");

    const theirs = await tante.get("/api/family");
    expect(theirs.body.members.map((m: any) => m.nickname)).toEqual(["Tante"]);
    expect((await tante.delete(`/api/family/members/${kid.id}`)).status).toBe(404);
    expect((await tante.post(`/api/family/members/${kid.id}/invitations`)).status).toBe(404);
    expect((await tante.get("/api/admin/families")).status).toBe(403);
  });
});

describe("profile", () => {
  it("stores the language", async () => {
    const papa = await setupMaintainer();
    expect((await papa.patch("/api/me", { locale: "en" })).status).toBe(200);
    expect((await papa.get("/api/me")).body.member.locale).toBe("en");
    expect((await papa.patch("/api/me", { locale: "fr" })).status).toBe(400);
  });

  it("keeps the last passkey", async () => {
    const papa = await setupMaintainer();
    const [passkey] = (await papa.get("/api/me/passkeys")).body.passkeys;
    expect((await papa.delete(`/api/me/passkeys/${passkey.id}`)).body.error).toBe("last_passkey");
  });

  it("logout ends the session", async () => {
    const papa = await setupMaintainer();
    expect((await papa.post("/api/auth/logout")).status).toBe(200);
    expect((await papa.get("/api/me")).status).toBe(401);
  });
});

describe("security basics", () => {
  it("blocks writes from other origins", async () => {
    const papa = await setupMaintainer();
    const res = await papa.request("POST", "/api/family/members", { nickname: "Evil" }, {
      origin: "https://evil.test",
    });
    expect(res.status).toBe(403);
  });

  it("sets strict, http-only session cookies", async () => {
    const res = await fetchRaw();
    expect(res).toMatch(/HttpOnly/i);
    expect(res).toMatch(/SameSite=Strict/i);
    expect(res).toMatch(/Secure/i);
  });
});

async function fetchRaw(): Promise<string> {
  const { SELF } = await import("cloudflare:test");
  const anon = new Client();
  const setup = await anon.post("/api/setup", {
    token: "test-setup-token",
    familyName: "F",
    nickname: "Papa",
  });
  const token = setup.body.inviteToken;
  const options = await anon.post(`/api/invitations/${token}/options`);
  const response = await anon.passkey.register(options.body);
  // Re-send with the challenge cookie set by the client to read raw headers.
  const challengeCookie = (anon as any).cookies.get("sb_challenge");
  const res = await SELF.fetch(`${ORIGIN}/api/invitations/${token}/verify`, {
    method: "POST",
    headers: { "content-type": "application/json", origin: ORIGIN, cookie: `sb_challenge=${challengeCookie}` },
    body: JSON.stringify({ response }),
  });
  return (res.headers as unknown as { getSetCookie(): string[] }).getSetCookie().find((c) => c.startsWith("sb_session=")) ?? "";
}
