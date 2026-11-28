import { Hono } from "hono";
import type { AppEnv } from "./env";
import { admin } from "./routes/admin";
import { auth } from "./routes/auth";
import { family } from "./routes/family";
import { me } from "./routes/me";
import { sameOriginWrites } from "./session";

const app = new Hono<AppEnv>();

const api = new Hono<AppEnv>();
api.use("*", sameOriginWrites);
api.use("*", async (c, next) => {
  await next();
  c.header("Cache-Control", "no-store");
});
api.get("/health", (c) => c.json({ ok: true }));
api.route("/", auth);
api.route("/me", me);
api.route("/family", family);
api.route("/admin", admin);
api.notFound((c) => c.json({ error: "not_found" }, 404));
api.onError((error, c) => {
  console.error(error);
  return c.json({ error: "server_error" }, 500);
});

app.route("/api", api);

// Everything else is the app (static files, single-page fallback).
app.all("*", (c) => c.env.ASSETS.fetch(c.req.raw));

export default app;
