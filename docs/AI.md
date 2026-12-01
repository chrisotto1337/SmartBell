# Talking to Claude

> German version: [AI.de.md](AI.de.md)

A kid taps **Ask Claude** on the clock, holds the button, asks a question and lets go. The answer appears on the clock and is read aloud if a voice is set up. Parents decide per member whether, when and how much, and read every conversation in the app.

## How a question travels

1. **Clock:** records 16 kHz mono while the button is held (at most 10 seconds) and sends a WAV file to `POST /api/device/voice`, proving itself with its device secret.
2. **Rules:** switched on for this member? Quiet time? Questions left today? If not, a friendly fixed answer, nothing else runs.
3. **Speech to text:** Whisper (`@cf/openai/whisper-large-v3-turbo` on Workers AI). The recording is not stored.
4. **Safety check:** Llama Guard (`@cf/meta/llama-guard-3-8b`) checks the question. If it says no, Claude is not asked. If the check cannot run, nothing is answered.
5. **Claude:** Anthropic API with the maintainer's key, model `AI_MODEL` (default `claude-haiku-5-5`). The system prompt carries the age group, the language, the parent's note and the rules below. The last 15 minutes of the conversation come along.
6. **Safety check again** on the answer, then cleaned up for the clock (short, no markdown, only characters the clock can show).
7. **Voice (optional):** if `TTS_MODEL` names a Workers AI text-to-speech model, the answer comes back as speech too. The board plays 16 kHz WAV; the simulator plays any format and otherwise uses the browser's voice. Without it the clock shows text.

Ringing always wins: an alarm stops recording, upload and speech before it rings, and nothing waits on the network in the clock's main loop.

## Safeguards for minors

Anthropic allows products for minors built on its API only with extra safeguards. SmartBell has these, and the maintainer should check Anthropic's current usage policy before switching it on for kids:

- **AI notice.** The clock always shows "Claude is an AI, not a person", and the first answer each day starts with it.
- **Content checks** on every question and every answer, independent of Claude.
- **Age-appropriate prompt:** short and kind, nothing scary, no romance, never asks for personal details, no secrets from parents, sends kids to a trusted adult (or 112) when something is wrong, no medical advice.
- **Parents decide:** off by default, switched on per member by a family admin, with questions per day and quiet hours. Kids cannot change their own settings.
- **Conversations visible** to the family admin in the app (and to the kid), with stopped messages marked. Deleted after 30 days, or earlier by the admin.

## Setting it up (maintainer)

1. Anthropic API key from the [Claude Console](https://console.anthropic.com/), stored as the GitHub secret `ANTHROPIC_API_KEY`. Usage is billed to that account.
2. The Cloudflare API token for deploys needs **Workers AI** permission (the `AI` binding is in `server/wrangler.json`).
3. Optional voice: set `TTS_MODEL` (and `TTS_VOICE_DE`, `TTS_VOICE_EN`) as variables in `server/wrangler.json`, using a Workers AI text-to-speech model that speaks German. Check the model list first; models and their languages change.
4. Deploy, then in the app: **Family → member → Talk to Claude**, switch it on and try it by typing.

`npm run dev` runs without Workers AI (`wrangler dev --local`): questions get the "did not understand" answer. To try the real pipeline locally, log in with `npx wrangler login` and run `npx wrangler dev` in `server/`.

## Providers

| Step | Provider | Why |
|---|---|---|
| Speech to text | Whisper on Workers AI | German and English, no extra account |
| Safety | Llama Guard on Workers AI | independent of the model that answers |
| Answer | Claude (Anthropic API) | quality and safety for kids |
| Voice | any Workers AI TTS model, optional | German voices differ; chosen by config, not code |

Gemini was considered and left out: one model provider keeps the safety story simple.
