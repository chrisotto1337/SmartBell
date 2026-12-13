import { signal } from "@preact/signals";

export type Route =
  | { name: "home" }
  | { name: "invite"; token: string }
  | { name: "setup" }
  | { name: "family" }
  | { name: "platform" }
  | { name: "pair"; memberId: string | null }
  | { name: "device"; id: string };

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
