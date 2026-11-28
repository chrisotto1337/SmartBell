import { signal } from "@preact/signals";

export type Route =
  | { name: "home" }
  | { name: "invite"; token: string }
  | { name: "setup" }
  | { name: "family" }
  | { name: "platform" };

function parse(hash: string): Route {
  const path = hash.replace(/^#\/?/, "");
  const [first, second] = path.split("/");
  if (first === "invite" && second) return { name: "invite", token: second };
  if (first === "setup") return { name: "setup" };
  if (first === "family") return { name: "family" };
  if (first === "platform") return { name: "platform" };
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
