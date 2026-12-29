/*
 * SmartBell simulator: runs the real device core (C, compiled to WebAssembly)
 * in the browser. This file is the "board": screen, touch, sound, storage,
 * clock and network, implemented with web APIs.
 */
import "@fontsource-variable/lexend";
import { SimVoice } from "./voice";
import "./sim.css";
import { SimAudio } from "./audio";
import { zoneForRule } from "../../../sdk/timezones.js";

const W = 466;
const H = 466;

const params = new URLSearchParams(location.search);
/** Preview mode: embedded in the app's skin editor, no network, no sound. */
const preview = params.has("preview");
const slot = preview ? "preview" : (params.get("slot") ?? "1");
const prefix = `smartbell.sim.${slot}.`;
const de = !navigator.language.toLowerCase().startsWith("en");

const TEXT = de
  ? {
      power: "Wecker einschalten",
      online: "Verbunden",
      offline: "Keine Verbindung, Weckzeiten laufen trotzdem",
      tools: "Werkzeuge",
      time: "Uhrzeit vorstellen",
      timeReset: "Echte Uhrzeit",
      reset: "Auf Werkseinstellungen zurücksetzen",
      resetConfirm: "Der Simulator vergisst seine Kopplung und alle Weckzeiten. Weiter?",
      device: "Geräte-ID",
      sideKey: "Seitentaste PWR: kurz drücken schaltet das Display aus und an, 2,5 Sekunden halten fragt nach dem Ausschalten",
      off: "Ausgeschaltet. Die PWR-Taste schaltet den Wecker wieder ein.",
    }
  : {
      power: "Switch on",
      online: "Connected",
      offline: "No connection, alarms still work",
      tools: "Tools",
      time: "Set the time",
      timeReset: "Real time",
      reset: "Reset to factory settings",
      resetConfirm: "The simulator forgets its pairing and all alarms. Continue?",
      device: "Device ID",
      sideKey: "Side key PWR: a short press switches the display off and on, holding it 2.5 seconds asks to switch off",
      off: "Switched off. The PWR key switches the clock on again.",
    };

const $ = <T extends HTMLElement>(id: string) => document.getElementById(id) as T;
const canvas = $<HTMLCanvasElement>("screen");
const ctx = canvas.getContext("2d")!;
const status = $<HTMLParagraphElement>("status");
const power = $<HTMLButtonElement>("power");
const timeInput = $<HTMLInputElement>("time");

power.textContent = TEXT.power;

// The side key, like the 1.75C's PWR key: short press, or held for 2.5 s (the power chip's long press).
const sideKey = $<HTMLButtonElement>("side-key");
sideKey.title = TEXT.sideKey;
sideKey.setAttribute("aria-label", TEXT.sideKey);
let keyEvent = 0; // 0 none, 1 short, 2 long
let keyTimer: number | undefined;
let switchedOff = false;
sideKey.addEventListener("pointerdown", () => {
  if (switchedOff) {
    location.reload();
    return;
  }
  keyTimer = window.setTimeout(() => {
    keyTimer = undefined;
    keyEvent = 2;
  }, 2500);
});
const keyUp = () => {
  if (keyTimer === undefined) return;
  clearTimeout(keyTimer);
  keyTimer = undefined;
  keyEvent = 1;
};
sideKey.addEventListener("pointerup", keyUp);
sideKey.addEventListener("pointerleave", keyUp);
$("tools-label").textContent = TEXT.tools;
$("time-label").textContent = TEXT.time;
$("time-reset").textContent = TEXT.timeReset;
$("factory-reset").textContent = TEXT.reset;
document.documentElement.lang = de ? "de" : "en";

/* ---- Time: real time plus an optional offset to try alarms quickly. */

let offsetMs = 0;
/** The zone chosen in the app; undefined means the zone of this browser. */
let timeZone: string | undefined;

/** Now on the simulated clock, as a Date whose local fields are the clock's. */
function clockNow(): Date {
  const real = new Date(Date.now() + offsetMs);
  if (!timeZone) return real;
  const parts = new Intl.DateTimeFormat("en-US", {
    timeZone, hourCycle: "h23", year: "numeric", month: "numeric", day: "numeric", hour: "numeric", minute: "numeric", second: "numeric",
  }).formatToParts(real);
  const n = (type: string) => Number(parts.find((p) => p.type === type)!.value);
  return new Date(n("year"), n("month") - 1, n("day"), n("hour"), n("minute"), n("second"));
}

function setClock(hhmm: string) {
  const [h, m] = hhmm.split(":").map(Number);
  if (h === undefined || m === undefined || Number.isNaN(h) || Number.isNaN(m)) return;
  offsetMs = 0;
  const now = clockNow();
  const target = new Date(now);
  target.setHours(h, m, 0, 0);
  offsetMs = target.getTime() - now.getTime();
}

if (params.get("time")) setClock(params.get("time")!);
timeInput.addEventListener("change", () => timeInput.value && setClock(timeInput.value));
$("time-reset").addEventListener("click", () => {
  offsetMs = 0;
  timeInput.value = "";
});

/* ---- WebAssembly plumbing */

interface Exports {
  memory: WebAssembly.Memory;
  _initialize(): void;
  sim_init(): void;
  sim_tick(): void;
  sim_pointer(x: number, y: number, pressed: number): void;
  sim_net_state(connected: number): void;
  sim_dismiss(): void;
  sim_preview_app(ptr: number): void;
  sim_close_app(): void;
  sim_net_message(ptr: number): void;
  sim_device_id(): number;
  sim_voice_result(id: number, ok: number, heard: number, reply: number): void;
  sim_alloc(size: number): number;
  sim_free(ptr: number): void;
}

let wasm: Exports;
const encoder = new TextEncoder();
const decoder = new TextDecoder();
const bytes = () => new Uint8Array(wasm.memory.buffer);

function readString(ptr: number): string {
  const mem = bytes();
  let end = ptr;
  while (mem[end] !== 0) end++;
  return decoder.decode(mem.subarray(ptr, end));
}

function withString(text: string, use: (ptr: number) => void) {
  const data = encoder.encode(text);
  const ptr = wasm.sim_alloc(data.length + 1);
  bytes().set(data, ptr);
  bytes()[ptr + data.length] = 0;
  try {
    use(ptr);
  } finally {
    wasm.sim_free(ptr);
  }
}

const audio = new SimAudio();
const voice = new SimVoice((id, ok, heard, reply) =>
  withString(heard, (h) => withString(reply, (r) => wasm.sim_voice_result(id, ok ? 1 : 0, h, r))),
);
let socket: WebSocket | null = null;
let image: ImageData | null = null;

const env = {
  js_millis: () => performance.now(),
  js_local_time: (out: number) => {
    const d = clockNow();
    const v = new DataView(wasm.memory.buffer, out, 28);
    const fields = [d.getFullYear(), d.getMonth() + 1, d.getDate(), ((d.getDay() + 6) % 7) + 1, d.getHours(), d.getMinutes(), d.getSeconds()];
    fields.forEach((value, i) => v.setInt32(i * 4, value, true));
    return 1;
  },
  js_time_zone: (ptr: number) => {
    timeZone = zoneForRule(readString(ptr)) ?? undefined;
  },
  js_random: (ptr: number, len: number) => crypto.getRandomValues(bytes().subarray(ptr, ptr + len)),
  js_audio_start: (ptr: number) => (preview ? undefined : audio.start(readString(ptr))),
  js_audio_stop: () => audio.stop(),
  js_storage_read: (keyPtr: number, buf: number, len: number) => {
    const value = localStorage.getItem(prefix + readString(keyPtr));
    if (value === null) return 0;
    const data = encoder.encode(value);
    if (data.length + 1 > len) return 0;
    bytes().set(data, buf);
    bytes()[buf + data.length] = 0;
    return 1;
  },
  js_storage_write: (keyPtr: number, valuePtr: number) => localStorage.setItem(prefix + readString(keyPtr), readString(valuePtr)),
  js_storage_erase: (keyPtr: number) => localStorage.removeItem(prefix + readString(keyPtr)),
  js_net_send: (ptr: number) => {
    if (socket?.readyState === WebSocket.OPEN) socket.send(readString(ptr));
  },
  js_locale: () => (de ? 0 : 1),
  // ?battery=72 or ?battery=72&charging shows a battery; without the parameter the simulator has none.
  js_battery: () => {
    const b = params.get("battery");
    if (b === null) return -1;
    return Math.max(0, Math.min(100, Number(b) || 0)) + (params.has("charging") ? 1000 : 0);
  },
  // A screen at 15 percent is still readable on an AMOLED in the dark; on a monitor
  // it would be black, so the simulator dims less. The preview always stays bright.
  js_button: () => {
    const e = keyEvent;
    keyEvent = 0;
    return e;
  },
  js_power_off: () => {
    switchedOff = true;
    canvas.style.visibility = "hidden";
    status.textContent = TEXT.off;
  },
  js_brightness: (percent: number) => {
    // 0 is "display off" (power button); otherwise dimmed, but never so far that the page shows nothing.
    canvas.style.filter =
      preview || percent >= 100 ? "" : percent <= 0 ? "brightness(0)" : `brightness(${Math.max(0.35, percent / 100).toFixed(2)})`;
  },
  js_voice_start: () => (preview ? 0 : voice.start() ? 1 : 0),
  js_voice_stop: (id: number, devicePtr: number, secretPtr: number, timePtr: number, locale: number) =>
    voice.stop(id, readString(devicePtr), readString(secretPtr), readString(timePtr), locale === 1 ? "en" : "de"),
  js_voice_cancel: () => voice.cancel(),
  js_log: (ptr: number) => console.info("[smartbell]", readString(ptr)),
  js_flush: (x1: number, y1: number, x2: number, y2: number, fb: number, stride: number) => {
    const w = x2 - x1 + 1;
    const h = y2 - y1 + 1;
    if (!image) image = ctx.createImageData(W, H);
    const src = new Uint32Array(wasm.memory.buffer, fb, W * H);
    const dst = new Uint32Array(image.data.buffer);
    for (let y = y1; y <= y2; y++) {
      for (let x = x1; x <= x2; x++) {
        const v = src[y * stride + x]!; // XRGB8888
        dst[y * W + x] = 0xff000000 | ((v & 0xff) << 16) | (v & 0xff00) | ((v >> 16) & 0xff);
      }
    }
    ctx.putImageData(image, 0, 0, x1, y1, w, h);
  },
};

/* Lua's standard library links a few WASI calls. Apps cannot reach files,
 * so these only answer "not available"; the clock helps seed random numbers. */
const ENOSYS = 52;
const EBADF = 8;
const wasi: Record<string, (...args: number[]) => number> = new Proxy(
  {
    clock_time_get: (_id: number, _precision: number, out: number) => {
      new DataView(wasm.memory.buffer).setBigUint64(out, BigInt(Date.now()) * 1_000_000n, true);
      return 0;
    },
    fd_prestat_get: () => EBADF,
    fd_write: (_fd: number, iovs: number, count: number, written: number) => {
      const view = new DataView(wasm.memory.buffer);
      let total = 0;
      for (let i = 0; i < count; i++) total += view.getUint32(iovs + i * 8 + 4, true);
      view.setUint32(written, total, true);
      return 0;
    },
    proc_exit: () => {
      throw new Error("exit");
    },
  } as Record<string, (...args: number[]) => number>,
  { get: (target, name: string) => target[name] ?? (() => ENOSYS) },
);

/* ---- Network: one WebSocket, reconnects with backoff. */

function connect(deviceId: string) {
  let delay = 1000;
  let pingTimer = 0;

  const open = () => {
    const scheme = location.protocol === "https:" ? "wss" : "ws";
    socket = new WebSocket(`${scheme}://${location.host}/api/device/ws?id=${deviceId}`);
    socket.addEventListener("open", () => {
      delay = 1000;
      showStatus(true);
      wasm.sim_net_state(1);
      pingTimer = window.setInterval(() => socket?.send("ping"), 25000);
    });
    socket.addEventListener("message", (event) => {
      if (typeof event.data === "string" && event.data !== "pong") {
        withString(event.data, (ptr) => wasm.sim_net_message(ptr));
      }
    });
    socket.addEventListener("close", () => {
      clearInterval(pingTimer);
      showStatus(false);
      wasm.sim_net_state(0);
      setTimeout(open, delay);
      delay = Math.min(delay * 2, 30000);
    });
  };
  open();
}

function showStatus(online: boolean) {
  status.textContent = online ? TEXT.online : TEXT.offline;
  status.dataset.online = String(online);
}

/* ---- Touch */

function pointer(event: PointerEvent, pressed: boolean) {
  const rect = canvas.getBoundingClientRect();
  const x = Math.round(((event.clientX - rect.left) / rect.width) * W);
  const y = Math.round(((event.clientY - rect.top) / rect.height) * H);
  wasm?.sim_pointer(x, y, pressed ? 1 : 0);
}

canvas.addEventListener("pointerdown", (e) => {
  canvas.setPointerCapture(e.pointerId);
  pointer(e, true);
});
canvas.addEventListener("pointermove", (e) => e.buttons && pointer(e, true));
canvas.addEventListener("pointerup", (e) => pointer(e, false));
canvas.addEventListener("pointercancel", (e) => pointer(e, false));

/* ---- Boot */

$("factory-reset").addEventListener("click", () => {
  if (!confirm(TEXT.resetConfirm)) return;
  Object.keys(localStorage)
    .filter((k) => k.startsWith(prefix))
    .forEach((k) => localStorage.removeItem(k));
  location.reload();
});

async function boot() {
  const { instance } = await WebAssembly.instantiateStreaming(fetch("/sim/smartbell.wasm"), {
    env,
    wasi_snapshot_preview1: wasi,
  });
  wasm = instance.exports as unknown as Exports;
  wasm._initialize();
  wasm.sim_init();
  const deviceId = readString(wasm.sim_device_id());
  $("device-id").textContent = `${TEXT.device}: ${deviceId}`;
  showStatus(false);
  if (!preview) connect(deviceId);
  // setInterval keeps running (slower) in background tabs, so alarms still ring.
  setInterval(() => wasm.sim_tick(), 30);
}

/* ---- Preview: the app sends a skin, the real core shows it. */

let previewOwner = "SmartBell";
let previewLocale = de ? "de" : "en";

function previewConfig(skin: unknown, ring: boolean) {
  const d = clockNow();
  const now = `${String(d.getHours()).padStart(2, "0")}:${String(d.getMinutes()).padStart(2, "0")}`;
  const alarms = ring
    ? [{ id: `preview-${Date.now()}`, time: now, days: 0x7f, label: "", sound: "chime" }]
    : [{ id: "sample", time: "06:45", days: 0x7f }];
  return JSON.stringify({
    type: "config",
    config: { owner: previewOwner, locale: previewLocale, version: Date.now(), alarms, skin },
  });
}

function startPreview() {
  Object.keys(localStorage)
    .filter((k) => k.startsWith(prefix))
    .forEach((k) => localStorage.removeItem(k));
  document.body.dataset.preview = "true";
  addEventListener("message", (event) => {
    if (event.origin !== location.origin || event.data?.type !== "smartbell-preview") return;
    const { skin, owner, locale, ring, app } = event.data;
    if (typeof owner === "string") previewOwner = owner;
    if (locale === "de" || locale === "en") previewLocale = locale;
    if (!ring) wasm.sim_dismiss();
    withString(previewConfig(skin, Boolean(ring)), (ptr) => wasm.sim_net_message(ptr));
    if (typeof app === "string") withString(app, (ptr) => wasm.sim_preview_app(ptr));
    else wasm.sim_close_app();
  });
  parent.postMessage({ type: "smartbell-preview-ready" }, location.origin);
}

if (preview) {
  power.hidden = true;
  boot().then(() => {
    wasm.sim_net_state(1); // looks connected; messages go nowhere
    withString(previewConfig(undefined, false), (ptr) => wasm.sim_net_message(ptr));
    startPreview();
  });
}

// Browsers only allow sound after a tap, so the simulator starts with one.
power.addEventListener("click", async () => {
  power.disabled = true;
  await audio.unlock();
  await boot();
  power.hidden = true;
  document.body.dataset.on = "true";
});
