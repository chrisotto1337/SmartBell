import { Hono } from "hono";
import { UUID } from "./devices";
import type { AppEnv } from "./env";
import { firmwareFile } from "./firmware";
import { admin } from "./routes/admin";
import { auth } from "./routes/auth";
import { devices } from "./routes/devices";
import { family } from "./routes/family";
import { me } from "./routes/me";
import { publicApi } from "./routes/public";
import { appReview, apps } from "./routes/apps";
import { skinReview, skins } from "./routes/skins";
import { pluginAdmin, plugins } from "./routes/plugins";
import { spotify } from "./routes/spotify";
import { ai, deviceVoice } from "./routes/ai";
import { sameOriginWrites } from "./session";

export { DeviceConnection } from "./device-object";

const app = new Hono<AppEnv>();

const api = new Hono<AppEnv>();

/**
 * Devices connect here with a WebSocket. The id is not secret; the device
 * proves itself with its secret in the first message.
 */
api.get("/device/ws", async (c) => {
  const id = c.req.query("id") ?? "";
  if (!UUID.test(id)) return c.json({ error: "invalid_input" }, 400);
  if (c.req.header("upgrade") !== "websocket") return c.json({ error: "expected_websocket" }, 426);
  const stub = c.env.DEVICE.get(c.env.DEVICE.idFromName(id));
  const headers = new Headers(c.req.raw.headers);
  headers.set("x-device-id", id);
  return stub.fetch(new Request(c.req.url, { headers }));
});

/** A clock asks Claude by voice; it proves itself with its secret, not a session. */
api.post("/device/voice", deviceVoice);

/** Firmware for clocks. Public like the GitHub release it comes from. */
api.get("/device/firmware/:version/:file", async (c) => {
  const file = await firmwareFile(c.env.FIRMWARE_REPO, c.req.param("version"), c.req.param("file"));
  return file ?? c.json({ error: "not_found" }, 404);
});

api.use("*", sameOriginWrites);
api.use("*", async (c, next) => {
  await next();
  if (c.res.status !== 101 && !c.res.headers.has("Cache-Control")) c.header("Cache-Control", "no-store");
});
api.get("/health", (c) => c.json({ ok: true }));
api.route("/", auth);
api.route("/me", me);
api.route("/family", family);
api.route("/admin", admin);
api.route("/devices", devices);
api.route("/skins", skins);
api.route("/admin/skins", skinReview);
api.route("/apps", apps);
api.route("/public", publicApi);
api.route("/admin/apps", appReview);
api.route("/plugins", plugins);
api.route("/admin/plugins", pluginAdmin);
api.route("/spotify", spotify);
api.route("/ai", ai);
api.notFound((c) => c.json({ error: "not_found" }, 404));
api.onError((error, c) => {
  console.error(error);
  return c.json({ error: "server_error" }, 500);
});

app.route("/api", api);

// Everything else is the app (static files, single-page fallback).
app.all("*", (c) => c.env.ASSETS.fetch(c.req.raw));

export default app;
