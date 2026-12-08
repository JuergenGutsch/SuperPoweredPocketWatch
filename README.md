# SuperPoweredPocketWatch

A "pocket watch on steroids": an 1880s-style steampunk pocket watch on a round
AMOLED touch display. By default it shows the time; later it will let you
talk to an AI over Wi-Fi.

![Watch face preview](docs/images/watch_face_preview.png)

Hardware: [Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C)
(round 1.75" display in an aluminium case).

---

## User manual

### The watch face

- **Hour and minute hands** — blued-steel hands, like on a 19th-century pocket watch.
- **Small seconds dial** (at 6 o'clock) — the seconds hand ticks five times per
  second, just like a mechanical watch from that era.
- **Gear window** (at 12 o'clock) — a peek into the "movement": the brass gears
  turn along with the seconds. They are decoration only.
- Roman numerals use **IIII** for four, as old watches traditionally did.

### The two buttons

The watch has two buttons on the side: **PWR** and **BOOT**. Only PWR is used
for now.

| What you do with **PWR** | What happens |
|---|---|
| **Short press** | Screen off — or on, if it was off |
| **Hold for 4 seconds** | **Pocket mode** on — or off again (see below) |
| **Hold for 10 seconds** | The watch **switches off completely** |
| **Short press while switched off** | The watch switches on again |

**BOOT** has no function yet. Don't hold it while plugging in the USB cable —
that puts the watch into "update mode" and the face won't start (unplug and
plug in again to fix it).

### Screen

- **Tap the screen** or say **"Hey Nova"** to turn it on.
- The screen **switches off by itself after 20 seconds** without a touch. This
  saves battery; the watch keeps running. While you talk to Nova, and for **1
  minute afterwards**, it stays on.
- **At night** (22:00 – 07:00) the screen is **dimmer**, so it doesn't dazzle
  you in the dark.

### Status view

**Swipe the clock to the left** to see the watch's status; **swipe right** to
return to the clock.

- **Battery:** charge level, whether it is charging, and its voltage.
- **USB:** whether a USB cable is supplying power.
- **Wi-Fi:** network name, signal strength and the watch's address. Wi-Fi is
  switched on while this view is open (connecting takes a few seconds).

When the screen switches off, the watch goes back to the clock.

### Nova, the voice assistant

The watch listens for its name: say **"Hey Nova"** in a normal voice from
about arm's length. It answers with a short two-note chime, the clock
slides away and Nova's **oscilloscope** appears.

- **Red lamp glows (gently pulsing):** Nova is listening. Just talk.
- **Red lamp flickers:** Nova is thinking about what you said.
- **Green trace moves:** Nova is talking (the trace is an animation that
  follows her loudness, not the real waveform).
- After **20 seconds** without anyone talking, the clock comes back (it stays
  visible for 1 more minute). A **short press on PWR** ends the conversation
  and switches the screen off right away.
- You can **interrupt** Nova by talking while she answers.

With a Deepgram key, Nova answers in German using an AI, usually about one
second after you finish your question. Without a key she is a **parrot** and
repeats what you said. Wi-Fi quality matters: the watch's antenna is weak, so
at a bad spot Nova may be slow or the conversation may end.

- Listening for "Hey Nova" happens **on the watch itself**. Only after "Hey
  Nova" is your voice sent to Deepgram, until the conversation ends.
- In **pocket mode** Nova doesn't listen.

### Pocket mode

Use pocket mode when you put the watch in your pocket, so it doesn't wake up
every time something brushes against the screen or button.

- **Turn on:** hold PWR for **4 seconds** until the screen goes dark.
- While in pocket mode, the screen stays dark: touching it, pressing PWR
  briefly or saying "Hey Nova" does **nothing**. The watch keeps the correct
  time.
- **Turn off:** hold PWR for **4 seconds** again — the screen comes back on.

Tip: if you keep holding PWR after the screen went dark, don't go past 10
seconds, or the watch switches off completely.

### Time and Wi-Fi

- The watch sets itself to the **exact time over Wi-Fi**: right after it
  starts, and then every 6 hours. Wi-Fi is only switched on when needed (for
  the time, or while you talk to Nova) and goes off again about 30 seconds
  later, to save battery.
- It uses **Central European Time** and switches between summer and winter
  time automatically.
- It only knows the Wi-Fi network it was set up with (2.4 GHz networks only).
- Without Wi-Fi it keeps running on its own — it just can't correct itself.

### Switching off completely — what to know

The watch has no backup battery for its clock. When you **switch it off
completely** (PWR held 10 seconds) or it **runs out of power**, it forgets the
time. When it starts again, it first shows an older time and corrects itself as
soon as it reaches its Wi-Fi network (usually within a few seconds).

So for carrying the watch around, **use pocket mode instead of switching it
off** — then it always shows the right time.

### Power and charging

- Plugging in the **USB-C cable** powers the watch and starts it.
- With a battery connected, the watch charges it over USB.

### If something seems wrong

| Problem | What to try |
|---|---|
| Screen stays dark | Short press PWR. Nothing? Hold PWR 4 s (you may be in pocket mode). Still nothing? Press PWR briefly (it may be switched off), or plug in USB. |
| Time is wrong | The watch hasn't reached Wi-Fi yet since it was switched off. Bring it into range of its network and wait a minute, or restart it (unplug/replug USB). |
| Watch doesn't react at all | Hold PWR for 10 seconds to switch it off, then press PWR briefly to start it again. |

---

## For developers

The firmware is written in C++ with ESP-IDF. Start here:

- [CLAUDE.md](CLAUDE.md) — project overview and ground rules
- [docs/dev-environment.md](docs/dev-environment.md) — tools, build, flash, tests
- [docs/device.md](docs/device.md) — hardware details

Quick start (Windows, PowerShell, ESP-IDF v6.1.1 installed):

```powershell
copy main\wifi_secrets.example.h main\wifi_secrets.h   # then enter your Wi-Fi name and password
./tools/test.ps1                  # unit tests (WSL)
./tools/idf.ps1 -p COM5 flash     # build and flash
```

`main/wifi_secrets.h` is ignored by git — never commit it.
