# Implementation plan: AI mode ("Nova")

Status: step 1 done (2026-12-05), step 2 next. Update this file as steps finish or
decisions change.

## Goal

Say **"Hey Nova"** to the watch (when not in pocket mode) and talk to an AI by
voice. The watch answers with speech. After **20 seconds** without anyone
speaking, it returns to the clock.

## Decisions

| Topic | Decision | Why |
|---|---|---|
| Assistant name / wake word | **"Hey Nova"** — ESP-SR WakeNet10 model `wn10_heynova` | Ready-made model (no training); short; fits the sci-fi theme. Custom "Hey Ada" (microWakeWord) is a possible later upgrade. |
| AI provider | **Gemini Live API, directly from the watch** (no server in between) | Fewest moving parts; speech in, speech out over one WebSocket. The AI client sits behind an interface so a server (e.g. C#) can be added later. |
| API key | Compiled in from a git-ignored header, like `wifi_secrets.h` | Personal device; never commit, print or log the key. |
| Audio format | **16 kHz, 16-bit, mono** everywhere on the device | Speaker and microphones share one I2S bus, so they must use the same rate; WakeNet needs 16 kHz. Gemini's 24 kHz answers are resampled to 16 kHz before playback. |
| Listening | Wake word runs only when **not in pocket mode** | Saves battery, avoids pocket triggers. Audio leaves the watch only after the wake word. |
| Timeout | Back to the clock after **20 s** without speech from user **or** Nova | A long answer must not be cut off. |

## Architecture

```
 microphones ─► ES7210 ─► I2S ─► AudioIn ──► WakeWord (ESP-SR AFE + WakeNet)
                                    │                 │ "Hey Nova"
                                    │                 ▼
                                    └──────────► AiSession (Gemini Live, WebSocket/TLS)
                                                      │ audio 24 kHz
 speaker ◄─ ES8311 ◄─ I2S ◄─ AudioOut ◄─ resample ◄───┘
                                                      
 AiModeController (pure logic, host-tested): idle ⇄ listening ⇄ talking,
 20 s timeout, pocket mode blocks it. Drives the watch face ("listening" look).
```

- **Pure logic in `watch_core`** (host-tested): tone generator, audio level
  (RMS), 24→16 kHz resampler, AI-mode state machine, Gemini message
  building/parsing (JSON) where practical.
- **Hardware/network code in `main/`** (or new components): codec setup, audio
  tasks, ESP-SR, Wi-Fi on demand, WebSocket client.

## Steps

### 1. Speaker and microphones — *done*
- Initialise speaker (ES8311 + amplifier) and microphones (ES7210) via the BSP
  at 16 kHz mono.
- Pure logic: tone/chime generator, RMS level meter (tests).
- On the device: play a short chime at boot; log the microphone level once
  per second for a while.
- **Done when:** chime is audible at a sensible volume; mic level clearly rises
  when speaking/clapping. Record findings in `docs/device.md`.
- **Result:** works; chime audible at 60 % volume; mic floor −72 dBFS, speech
  −60, clap −34 (details in `docs/device.md` → Audio). Self-test kept in
  `main.cpp` behind `kRunAudioSelfTest`.

### 2. Wake word "Hey Nova"
- Add ESP-SR; check the ES7210 channel layout (2 mics + echo reference) and
  whether the AFE needs stereo/TDM instead of mono.
- Model partition / flash layout for the WakeNet model.
- Audio task feeding the AFE; log + chime on detection; disabled in pocket mode.
- **Done when:** "Hey Nova" triggers reliably from ~1 m; few false triggers over
  normal talk/TV for some minutes. Measure CPU load and current draw.

### 3. Wi-Fi on demand
- Refactor `time_sync` Wi-Fi handling into a shared "Wi-Fi when needed"
  service (time sync and AI both request it; off when nobody needs it).
- Record speech into a buffer while Wi-Fi connects (2–5 s).

### 4. Gemini Live connection
- Verify current API details first: endpoint, model name, audio formats,
  pricing/free tier, session limits.
- WebSocket client (TLS), setup message, stream mic audio up, play audio down
  (resampled), handle "turn complete" / interruptions.
- `main/ai_secrets.h` (git-ignored) + example template.
- **Done when:** a spoken question gets a spoken answer.

### 5. AI mode UI and timeout
- `AiModeController` (pure, tested): wake → listening → talking → 20 s idle →
  clock; pocket mode / PWR press cancels.
- Watch-face indication (e.g. glowing ring or "Nova" plate) while in AI mode.
- Wake the screen on "Hey Nova".
- Update README user manual.

### Later / ideas
- Custom wake word "Hey Ada" (microWakeWord).
- Server in the middle (C#) for tools, memory, provider switching.
- Battery: measure runtime with always-on listening; consider listening only
  on USB power or only with the screen on.

## Open questions / risks
- Battery drain from always-on listening (measure in step 2).
- WakeNet models are trained on synthetic voices; accuracy with real voices
  must be tested.
- Echo: Nova must not hear its own voice through the mics (AFE echo
  cancellation needs the reference channel).
- Gemini cost and limits (check in step 4).
