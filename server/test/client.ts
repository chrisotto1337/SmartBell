import { SELF } from "cloudflare:test";
import { SoftAuthenticator } from "./authenticator";

export const ORIGIN = "https://smartbell.test";

/** A browser stand-in: keeps cookies and sends JSON. */
export class Client {
  private cookies = new Map<string, string>();
  readonly passkey = new SoftAuthenticator(ORIGIN);

  async request(method: string, path: string, body?: unknown, headers: Record<string, string> = {}) {
    const cookie = [...this.cookies].map(([k, v]) => `${k}=${v}`).join("; ");
    const res = await SELF.fetch(ORIGIN + path, {
      method,
      headers: {
        ...(body !== undefined ? { "content-type": "application/json" } : {}),
        ...(cookie ? { cookie } : {}),
        origin: ORIGIN,
        ...headers,
      },
      body: body !== undefined ? JSON.stringify(body) : undefined,
    });
    for (const line of (res.headers as unknown as { getSetCookie(): string[] }).getSetCookie()) {
      const [pair, ...attrs] = line.split(";");
      const [name, ...rest] = pair!.split("=");
      const value = rest.join("=");
      const expired = attrs.some((a) => /max-age=0/i.test(a.trim()));
      if (expired || value === "") this.cookies.delete(name!.trim());
      else this.cookies.set(name!.trim(), value);
    }
    const text = await res.text();
    return { status: res.status, body: (text ? JSON.parse(text) : null) as any };
  }

  get(path: string) {
    return this.request("GET", path);
  }
  post(path: string, body: unknown = {}) {
    return this.request("POST", path, body);
  }
  put(path: string, body: unknown) {
    return this.request("PUT", path, body);
  }
  patch(path: string, body: unknown) {
    return this.request("PATCH", path, body);
  }
  delete(path: string) {
    return this.request("DELETE", path);
  }

  /** Opens an invitation and creates a passkey, like tapping the link on an iPhone. */
  async acceptInvite(token: string) {
    const options = await this.post(`/api/invitations/${token}/options`);
    if (options.status !== 200) return options;
    const response = await this.passkey.register(options.body);
    return this.post(`/api/invitations/${token}/verify`, { response, label: "Test iPhone" });
  }

  async login() {
    const options = await this.post("/api/auth/login/options");
    const response = await this.passkey.authenticate(options.body);
    return this.post("/api/auth/login/verify", { response });
  }

  forgetCookies() {
    this.cookies.clear();
  }
}

/** Runs first-time setup and returns the logged-in maintainer. */
export async function setupMaintainer(nickname = "Papa", familyName = "Testfamilie") {
  const client = new Client();
  const res = await client.post("/api/setup", { token: "test-setup-token", familyName, nickname });
  if (res.status !== 201) throw new Error(`setup failed: ${res.status}`);
  const accepted = await client.acceptInvite(res.body.inviteToken);
  if (accepted.status !== 200) throw new Error(`accept failed: ${JSON.stringify(accepted.body)}`);
  return client;
}

/** Admin invites a member, who then joins on their own device. */
export async function inviteAndJoin(admin: Client, nickname: string, role = "member") {
  const res = await admin.post("/api/family/members", { nickname, role });
  if (res.status !== 201) throw new Error(`invite failed: ${JSON.stringify(res.body)}`);
  const client = new Client();
  const accepted = await client.acceptInvite(res.body.invite.token);
  if (accepted.status !== 200) throw new Error(`join failed: ${JSON.stringify(accepted.body)}`);
  return { client, member: res.body.member };
}
