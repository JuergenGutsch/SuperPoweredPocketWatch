# Implementation plan: AI mode ("Nova")

Status: steps 1–2 done (2026-12-05), step 3 next. Update this file as steps finish or
decisions change.

## Goal

Say **"Hey Nova"** to the watch (when not in pocket mode) and talk to an AI by
voice. The watch answers with speech. After **20 seconds** without anyone
speaking, it returns to the clock.

## Decisions

| Topic | Decision | Why |
|---|---|---|
| Assistant name / wake word | **"Hey Nova"** — ESP-SR WakeNet10 model `wn10_heynova` | Ready-made model (no training); short; fits the sci-fi theme. Custom "Hey Ada" (microWakeWord) is a possible later upgrade. |
| AI provider | **Deepgram Voice Agent API, directly from the watch** (no server in between). Changed from Gemini Live on 2026-12-05: the user has a Deepgram key with free credits. | Deepgram is speech-first: one WebSocket, raw 16 kHz audio in, speech out, with a choice of LLM behind it. Details (endpoint, formats, LLM choice, credit use) to verify in step 4. Fewest moving parts. The AI client sits behind an interface so a server (e.g. C#) can be added later. |
| API key | Compiled in from a git-ignored header, like `wifi_secrets.h` | Personal device; never commit, print or log the key. |
| Audio format | **16 kHz, 16-bit, mono** everywhere on the device | Speaker and microphones share one I2S bus, so they must use the same rate; WakeNet needs 16 kHz. Answers are requested at (or resampled to) 16 kHz before playback. |
| Listening | Wake word runs only when **not in pocket mode** | Saves battery, avoids pocket triggers. Audio leaves the watch only after the wake word. |
| Timeout | Back to the clock after **20 s** without speech from user **or** Nova | A long answer must not be cut off. |

## Architecture

```
 microphones ─► ES7210 ─► I2S ─► AudioIn ──► WakeWord (ESP-SR AFE + WakeNet)
                                    │                 │ "Hey Nova"
                                    │                 ▼
                                    └──────────► AiSession (Deepgram Voice Agent, WebSocket/TLS)
                                                      │ audio 24 kHz
 speaker ◄─ ES8311 ◄─ I2S ◄─ AudioOut ◄─ resample ◄───┘
                                                      
 AiModeController (pure logic, host-tested): idle ⇄ listening ⇄ talking,
 20 s timeout, pocket mode blocks it. Drives the watch face ("listening" look).
```

- **Pure logic in `watch_core`** (host-tested): tone generator, audio level
  (RMS), 24→16 kHz resampler, AI-mode state machine, AI provider message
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

### 2. Wake word "Hey Nova" — *done*
- Add ESP-SR; check the ES7210 channel layout (2 mics + echo reference) and
  whether the AFE needs stereo/TDM instead of mono.
  - ESP-SR 2.6.2 added; it contains `wn10_heynova`. Model lives in a 2 MB `model`
    flash partition (`partitions.csv`), flashed by `idf.py flash`.
  - Measured (2026-12-05): in plain stereo mode, both channels are
    acoustic microphones (MIC1/MIC2, nearly identical levels for chime, clap and
    speech); no echo reference.
  - Schematic: ES8311 speaker output → ES7210 **MIC3** (net "AEC"); only
    SDOUT1 reaches the ESP32 (GPIO10). So the reference needs ES7210 **TDM**.
  - `main/audio.cpp` now sets up I2S itself (32-bit stereo slots, 16 kHz) and
    the ES7210 with MIC1–4 → driver enables TDM; one frame = 4 × int16.
    Measured order: ch0 = reference, ch1 = mic, ch2 = unused, ch3 = mic
    -> ESP-SR input format "RMNM".
- Model partition / flash layout for the WakeNet model.
- Audio task feeding the AFE; log + chime on detection; disabled in pocket mode.
- **Done when:** "Hey Nova" triggers reliably from ~1 m; few false triggers over
  normal talk/TV for some minutes. Measure CPU load and current draw.
- **Result:** 6/6 detections at arm's length, none while talking about
  other things; chime + screen-on on detection; off in pocket mode. Needed:
  own display setup (internal-RAM draw buffers), audio tasks split over both
  cores, feed priority above LVGL. Details in `docs/device.md` ("Memory and
  CPU budget"). **Still open:** current draw / battery impact (no measurement
  tool yet), longer false-trigger test (TV, music), verifying pocket mode
  really silences it.
- **CPU warning for step 4:** core 0 runs Wi-Fi, LVGL and the AFE feed (echo
  cancellation). During the boot Wi-Fi sync with the screen on, the feed fell
  behind briefly (278 instead of ~310 results / 10 s) and once the idle
  watchdog on core 0 fired. Streaming to the AI keeps Wi-Fi busy the whole
  conversation, so AI mode will need a cheaper face (fewer redraws, e.g. no
  gear animation) and/or a different task/core split. Measure again then.
- **Memory warning for step 4:** only ~60 KB internal RAM left; TLS needs
  ~40 KB. Plan: mbedTLS buffers in PSRAM (`CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC`),
  smaller I2S DMA buffers.

### 3. Wi-Fi on demand — *done, 2026-12-05*
- `watch_core::WifiDemand` (pure, tested): clients (TimeSync, Assistant)
  request/release Wi-Fi; radio on while anyone needs it + 30 s linger.
- `main/wifi_link.cpp` owns the radio (service task, 250 ms): start/stop,
  auto-reconnect, network scan diagnosis after 20 s without connection.
  `time_sync` only requests/releases; "Hey Nova" requests it for the whole
  conversation, so the link is up while the user speaks.
- Recording while connecting: the utterance is recorded locally anyway
  (16 s buffer), so nothing is lost during the ~2.4 s connect.
- **Verified on device:** connect 2.4 s; a "Hey Nova" within the linger
  reuses the connection; radio off exactly 30 s after the conversation ends;
  no "falling behind" of the mic feed while connected; ~39 KB internal RAM
  free while connected (Wi-Fi idle — TLS streaming in step 4 needs more).

### 4. Deepgram Voice Agent connection — *done, 2026-12-06*

**Decisions (user, 2026-12-05):** German; think = Anthropic `claude-haiku-4-5`
(Deepgram "Standard" tier, ~$0.075/min of open connection, $200 credit ≈
2,600 min); listen = `nova-3`, language `de`; speak = `aura-2-viktoria-de`;
steampunk persona in `main/nova_persona.hpp`.

**API facts (verified in docs + on device):** `wss://agent.deepgram.com/v1/agent/converse`,
header `Authorization: Token <key>` works. Welcome → send Settings →
SettingsApplied → binary PCM up/down. linear16 16 kHz in and out (Aura,
container "none") works. KeepAlive `{"type":"KeepAlive"}` every 8 s when not
sending audio; max session 2 h. Events used: ConversationText (role
user/assistant), UserStartedSpeaking (barge-in), AgentAudioDone. Other events
seen: History, LatencyReport (arrives ~4x/s, ignored).
Flux (`flux-general-multi`, Settings `version:"v2"` + `language_hints`) is
supported by `settings_json` but gave **no transcripts** in our one test —
we stay on `nova-3`.

**Done:**
- `watch_core/deepgram_protocol` (pure, tested): Settings JSON, small JSON reader.
- `main/deepgram_agent.cpp`: WebSocket (esp_websocket_client, TLS with cert
  bundle), key only in the header, never logged. `close()` waits for a send in
  progress (the upload task used a deleted client → crash).
- `Conversation` remote mode (server decides end of turn), barge-in,
  5-minute hard limit (cost guard), `keep_alive()`: Deepgram text/audio and a
  non-empty upload backlog restart the 20 s idle timer (before, the
  conversation ended while the answer was still on its way).
- `VoiceSession` AI mode: mic → upload buffer (10 s backlog while
  connecting, x8 gain) → Deepgram; Nova's voice → jitter buffer (starts after
  ~0.3 s buffered) → speaker + oscilloscope; parrot stays as fallback.
- Fake oscilloscope: synthetic double sine wave, height follows Nova's
  loudness (`scope_level`, `make_synthetic_trace`), one 40-point line. The old
  real-waveform version (2 thick lines, 64 points) took a whole core.
- Screen in AI mode: stays on during a conversation and for 1 minute
  afterwards; a short PWR press ends the conversation and switches the screen
  off (`ScreenController::note_conversation`).
- Memory: `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=1024` + mbedTLS in PSRAM →
  ~33 KB internal RAM free while connected.
- Volume: speaker 80 % (= −10 dB), chime amplitude lowered to keep it the same.
- `CONFIG_ESP_WS_CLIENT_SEPARATE_TX_LOCK=y`: upload was blocked while
  receiving ("Could not lock ws-client").

**Lessons from the performance work (2026-12-06):**
- **Wi-Fi modem sleep** delays every TCP packet to the next beacon (~100 ms):
  mic upload ran at 44 % of real time. Fix: `esp_wifi_set_ps(WIFI_PS_NONE)`
  while a conversation is active (`wifi_link.cpp`), power saving back on after.
- The watch sees the router at only **−70 … −76 dBm** (small antenna in the
  aluminium case; the same router is fine for laptops). Mitigations: all-channel
  scan connecting to the strongest AP (the network is a mesh), TX power 20 dBm,
  send timeout 8 s (a 1 s stall used to kill the connection), 32 KB TCP
  window/send buffer.
- **A task must not sleep while holding the shared mutex** (`vTaskDelay` inside
  a `Lock` in the playback loop starved the UI and the mic loop).
- Never take that mutex in the WebSocket callback path; use atomics
  (`server_alive_ms_`).
- Measured (run 14, 7 turns): answer 0.9–1.8 s after the question, 3 voice gaps
  ≤ 325 ms, no disconnects.

**Open:**
1. Idle load with the wake word listening: since the speed settings of
   2026-12-08 core 0 ≈ 76 %, core 1 ≈ 37 % (before: 100 / 70 %). Clock face
   ≈ 28 %, AFE feed ≈ 48 % of core 0 — could still be lower for battery life.
   A conversation has not been measured with these settings yet.
2. Wi-Fi sometimes needs up to ~50 s to join (router ignores auth requests at
   weak signal). A "Hey Nova" in that window ends with the "sorry" tone.
3. A Wi-Fi drop mid-conversation ends the conversation (no reconnect).
4. Model Improvement Program opt-out (`mip_opt_out`) — decide with the user.
5. Remove temporary instrumentation: `main/cpu_monitor.*` (`kRunCpuMonitor`),
   `main/ai_smoke_test.*`, the per-event debug log in `VoiceSession`.
- **Done when:** a spoken question gets a spoken answer, smoothly. ✔ (verified
  2026-12-06)

### 5. AI mode UI and timeout — *done (with parrot mode), 2026-12-05*
- Implemented: `watch_core::Conversation` (states Off/Listening/Thinking/
  Talking, 20 s idle, 0.9 s end-of-speech, 15 s max utterance; tested),
  `watch_core/ai_visuals` (trace, lamp pulse/flicker, playback gain),
  `watch_face::AiFace` (artwork from `tools/render_oscilloscope.py`,
  preview `docs/images/ai_face_preview.png`), `main/voice_session.cpp`
  (recording with 0.4 s pre-roll, playback task, oscilloscope feed).
  The clock slides up and away (`lv_screen_load_anim`, 450 ms) and returns
  from the top. Short PWR press in AI mode ends the conversation.
- **Verified on device:** screen switch, lamp pulse vs. flicker, complete
  playback, trace follows the sound. AFE output is quiet: playback needed up
  to 32x gain (8x was too low). Internal RAM after start: ~42 KB free.

Original design notes:
- `AiModeController` (pure, tested): wake → listening → talking → 20 s idle →
  clock; pocket mode / PWR press cancels.
- **AI-mode screen (user's design, 2026-12-05):** the clock moves away
  (dial fades/shrinks out; back the same way after the 20 s timeout) and a
  **steampunk oscilloscope** takes its place:
  - **Nova talking:** the oscilloscope trace moves with Nova's actual output
    audio (green phosphor line on a glass screen with grid, brass bezel).
  - **Thinking** (waiting for the answer): trace flat, the lamp **flickers**.
  - **Listening:** trace flat/still; a **small red indicator lamp** glows
    (gentle pulse).
  - Artwork pre-rendered by a script like `tools/render_watchface.py`; only
    the trace (LVGL line from audio samples) and the lamp opacity are live.
  - Bonus: no clock animation in AI mode → less CPU on core 0 while Wi-Fi
    streams (see CPU warning in step 2).
- Optional intermediate step before the real AI: **"parrot mode"** — record until
  the user stops speaking (VAD), play it back with the oscilloscope. Tests the
  whole UI, VAD and the timeout without network.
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
- Deepgram cost and limits (check in step 4).
