import { SELF } from "cloudflare:test";
import { ORIGIN } from "./client";

type Message = { type: string; [key: string]: any };

/** Plays the part of a SmartBell on the WebSocket, like the firmware core does. */
export class FakeDevice {
  readonly id = crypto.randomUUID();
  readonly secret = [...crypto.getRandomValues(new Uint8Array(32))].map((b) => b.toString(16).padStart(2, "0")).join("");
  private ws: WebSocket | null = null;
  private inbox: Message[] = [];
  private waiters: (() => void)[] = [];
  closed = false;

  private connectedAs = "";
  private lastHello: object | null = null;

  async connect(id = this.id) {
    this.connectedAs = id;
    const res = await SELF.fetch(`${ORIGIN}/api/device/ws?id=${id}`, { headers: { upgrade: "websocket" } });
    if (!res.webSocket) throw new Error(`no websocket: ${res.status}`);
    this.ws = res.webSocket;
    this.closed = false;
    this.ws.accept();
    this.ws.addEventListener("message", (e) => {
      const msg = JSON.parse(e.data as string) as Message;
      this.inbox.push(msg);
      // Like the firmware: forget the config and ask for a new code.
      if (msg.type === "unpaired" && this.lastHello) this.send(this.lastHello);
      this.waiters.splice(0).forEach((w) => w());
    });
    this.ws.addEventListener("close", () => {
      this.closed = true;
      this.waiters.splice(0).forEach((w) => w());
    });
    return this;
  }

  send(msg: object) {
    this.ws!.send(JSON.stringify(msg));
  }

  hello(secret = this.secret, caps: object = { board: "test" }) {
    this.lastHello = { type: "hello", deviceId: this.connectedAs, secret, fw: "0.2.0", caps };
    this.send(this.lastHello);
  }

  /** Waits for the next message of a type, skipping others. */
  async next(type: string, timeoutMs = 3000): Promise<Message> {
    const deadline = Date.now() + timeoutMs;
    for (;;) {
      const i = this.inbox.findIndex((m) => m.type === type);
      if (i >= 0) return this.inbox.splice(i, 1)[0]!;
      if (this.closed) throw new Error(`closed while waiting for ${type}`);
      if (Date.now() > deadline) throw new Error(`timeout waiting for ${type}`);
      await new Promise<void>((resolve) => {
        this.waiters.push(resolve);
        setTimeout(resolve, 50);
      });
    }
  }

  /** The next message, whatever it is. */
  async nextAny(): Promise<Message> {
    while (!this.inbox.length) {
      if (this.closed) throw new Error("closed while waiting");
      await new Promise<void>((resolve) => this.waiters.push(resolve));
    }
    return this.inbox.shift()!;
  }

  close() {
    this.ws?.close(1000);
  }
}
