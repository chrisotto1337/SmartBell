/** Alarm sounds, synthesized so the simulator needs no audio files. */
export class SimAudio {
  private ctx: AudioContext | null = null;
  private timer = 0;
  playing: string | null = null;

  async unlock() {
    this.ctx ??= new AudioContext();
    await this.ctx.resume();
  }

  start(sound: string) {
    this.stop();
    this.playing = sound;
    document.body.dataset.ringing = "true";
    const pattern = PATTERNS[sound] ?? PATTERNS.chime!;
    const play = () => this.ctx && pattern.play(this.ctx);
    play();
    this.timer = window.setInterval(play, pattern.every);
  }

  stop() {
    clearInterval(this.timer);
    this.playing = null;
    delete document.body.dataset.ringing;
  }
}

function tone(ctx: AudioContext, freq: number, at: number, length: number, type: OscillatorType = "sine", endFreq?: number) {
  const osc = ctx.createOscillator();
  const gain = ctx.createGain();
  const t = ctx.currentTime + at;
  osc.type = type;
  osc.frequency.setValueAtTime(freq, t);
  if (endFreq) osc.frequency.exponentialRampToValueAtTime(endFreq, t + length);
  gain.gain.setValueAtTime(0.0001, t);
  gain.gain.exponentialRampToValueAtTime(0.25, t + 0.02);
  gain.gain.exponentialRampToValueAtTime(0.0001, t + length);
  osc.connect(gain).connect(ctx.destination);
  osc.start(t);
  osc.stop(t + length + 0.05);
}

const PATTERNS: Record<string, { every: number; play: (ctx: AudioContext) => void }> = {
  chime: {
    every: 1800,
    play: (ctx) => [523.25, 659.25, 783.99, 1046.5].forEach((f, i) => tone(ctx, f, i * 0.18, 0.7)),
  },
  birds: {
    every: 1400,
    play: (ctx) => [0, 0.16, 0.32, 0.7].forEach((at) => tone(ctx, 2200 + Math.random() * 800, at, 0.12, "sine", 3600)),
  },
  beep: {
    every: 1000,
    play: (ctx) => [0, 0.18, 0.36].forEach((at) => tone(ctx, 880, at, 0.1, "square")),
  },
};

/** Plays a sound once, for choosing it in the app. */
export function previewSound(sound: string) {
  const ctx = new AudioContext();
  (PATTERNS[sound] ?? PATTERNS.chime!).play(ctx);
  setTimeout(() => ctx.close(), 2000);
}
