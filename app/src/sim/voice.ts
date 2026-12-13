/**
 * The simulator's microphone and speaker for talking to Claude. Records 16 kHz
 * mono while the button is held, sends a WAV file to the server like a real
 * clock would, and speaks the answer: with the server's voice if it sent one,
 * otherwise with the browser's own voice.
 */
type Result = (id: number, ok: boolean, heard: string, reply: string) => void;

const RATE = 16000;

export class SimVoice {
  private stream: MediaStream | null = null;
  private context: AudioContext | null = null;
  private chunks: Float32Array[] = [];
  private recording = false;
  private current = 0;
  private player: HTMLAudioElement | null = null;

  constructor(private readonly onResult: Result) {}

  /** The browser asks for the microphone the first time. */
  start(): boolean {
    if (!navigator.mediaDevices?.getUserMedia) return false;
    this.cancel();
    this.chunks = [];
    this.recording = true;
    this.context = new AudioContext({ sampleRate: RATE });
    const context = this.context;
    navigator.mediaDevices
      .getUserMedia({ audio: { channelCount: 1, echoCancellation: true, noiseSuppression: true } })
      .then((stream) => {
        if (!this.recording || this.context !== context) return stream.getTracks().forEach((t) => t.stop());
        this.stream = stream;
        const source = context.createMediaStreamSource(stream);
        // ScriptProcessor is old but needs no extra file and is enough for a few seconds of speech.
        const node = context.createScriptProcessor(4096, 1, 1);
        node.onaudioprocess = (e) => {
          if (this.recording) this.chunks.push(new Float32Array(e.inputBuffer.getChannelData(0)));
        };
        source.connect(node);
        node.connect(context.destination);
      })
      .catch(() => {
        this.recording = false;
      });
    return true;
  }

  stop(id: number, deviceId: string, secret: string, localTime: string, locale: "de" | "en") {
    this.current = id;
    this.recording = false;
    this.stream?.getTracks().forEach((t) => t.stop());
    this.stream = null;
    void this.context?.close();
    this.context = null;
    const wav = toWav(this.chunks);
    this.chunks = [];
    const query = new URLSearchParams({ local: localTime, locale });
    fetch(`/api/device/voice?${query}`, {
      method: "POST",
      headers: { "content-type": "audio/wav", "x-device-id": deviceId, "x-device-secret": secret },
      body: wav,
    })
      .then(async (res) => {
        if (id !== this.current) return;
        if (!res.ok) return this.onResult(id, false, "", "");
        const body = (await res.json()) as { heard: string; reply: string; audio?: string; audioType?: string };
        this.onResult(id, true, body.heard, body.reply);
        this.speak(body.reply, locale, body.audio, body.audioType);
      })
      .catch(() => id === this.current && this.onResult(id, false, "", ""));
  }

  cancel() {
    this.current = -1;
    this.recording = false;
    this.stream?.getTracks().forEach((t) => t.stop());
    this.stream = null;
    void this.context?.close();
    this.context = null;
    this.player?.pause();
    this.player = null;
    speechSynthesis?.cancel();
  }

  private speak(text: string, locale: string, audio?: string, type?: string) {
    if (audio) {
      this.player = new Audio(`data:${type ?? "audio/mpeg"};base64,${audio}`);
      void this.player.play().catch(() => {});
      return;
    }
    if (!("speechSynthesis" in window) || !text) return;
    const utterance = new SpeechSynthesisUtterance(text);
    utterance.lang = locale === "en" ? "en-GB" : "de-DE";
    speechSynthesis.speak(utterance);
  }
}

/** 16-bit PCM WAV, mono. */
function toWav(chunks: Float32Array[]): Blob {
  const length = chunks.reduce((n, c) => n + c.length, 0);
  const view = new DataView(new ArrayBuffer(44 + length * 2));
  const text = (offset: number, s: string) => [...s].forEach((ch, i) => view.setUint8(offset + i, ch.charCodeAt(0)));
  text(0, "RIFF");
  view.setUint32(4, 36 + length * 2, true);
  text(8, "WAVE");
  text(12, "fmt ");
  view.setUint32(16, 16, true);
  view.setUint16(20, 1, true);
  view.setUint16(22, 1, true);
  view.setUint32(24, RATE, true);
  view.setUint32(28, RATE * 2, true);
  view.setUint16(32, 2, true);
  view.setUint16(34, 16, true);
  text(36, "data");
  view.setUint32(40, length * 2, true);
  let offset = 44;
  for (const chunk of chunks) {
    for (const sample of chunk) {
      view.setInt16(offset, Math.max(-1, Math.min(1, sample)) * 0x7fff, true);
      offset += 2;
    }
  }
  return new Blob([view], { type: "audio/wav" });
}
