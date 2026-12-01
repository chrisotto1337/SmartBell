import { signal } from "@preact/signals";

export type Route =
  | { name: "home" }
  | { name: "invite"; token: string }
  | { name: "setup" }
  | { name: "family" }
  | { name: "platform" }
  | { name: "pair"; memberId: string | null }
  | { name: "device"; id: string }
  | { name: "skins"; deviceId: string | null }
  | { name: "skin"; id: string | null; preset: string | null }
  | { name: "apps"; deviceId: string | null }
  | { name: "app"; id: string | null; example: string | null }
  | { name: "spotify"; result: string | null }
  | { name: "ai"; memberId: string };

function parse(hash: string): Route {
  const [path = "", query = ""] = hash.replace(/^#\/?/, "").split("?");
  const [first, second] = path.split("/");
  const params = new URLSearchParams(query);
  if (first === "invite" && second) return { name: "invite", token: second };
  if (first === "setup") return { name: "setup" };
  if (first === "family") return { name: "family" };
  if (first === "platform") return { name: "platform" };
  if (first === "pair") return { name: "pair", memberId: params.get("member") };
  if (first === "device" && second) return { name: "device", id: second };
  if (first === "ai" && second) return { name: "ai", memberId: second };
  if (first === "spotify") return { name: "spotify", result: params.get("result") };
  if (first === "skins") return { name: "skins", deviceId: params.get("device") };
  if (first === "apps") return { name: "apps", deviceId: params.get("device") };
  if (first === "app") return { name: "app", id: second && second !== "new" ? second : null, example: params.get("example") };
  if (first === "skin") return { name: "skin", id: second && second !== "new" ? second : null, preset: params.get("preset") };
  return { name: "home" };
}

export const route = signal<Route>(parse(location.hash));

addEventListener("hashchange", () => {
  route.value = parse(location.hash);
  scrollTo(0, 0);
});

export function go(path: string) {
  location.hash = path;
}
