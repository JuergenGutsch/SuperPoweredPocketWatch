# Device: Waveshare ESP32-S3-Touch-AMOLED-1.75C

The hardware this firmware runs on. Values are marked **[measured]** (read from
our unit with esptool / boot log), **[BSP]** (from the Waveshare board support
package `waveshare/esp32_s3_touch_amoled_1_75c` in `managed_components/`), or
**[1.75 docs]** (from Waveshare's docs for the sibling board *1.75* without "C" —
probably the same on the 1.75C, but **not verified**).

The **1.75C** (aluminium case, 32 MB flash, side buttons) is NOT the same as the
**1.75** (16 MB flash, different pins). Never use 1.75 pin numbers or firmware.

## Identity

| | |
|---|---|
| Board | Waveshare ESP32-S3-Touch-AMOLED-1.75C, round 1.75" AMOLED in CNC aluminium case |
| USB | ESP32-S3 built-in USB-Serial/JTAG, VID `303A` PID `1001` [measured] |
| Serial port | `COM5` on the dev PC [measured] — can change after re-plugging; check Device Manager / `Get-CimInstance Win32_PnPEntity` |
| MAC | `b8:1f:3f:ca:e4:68` [measured] |

## SoC & memory

| | |
|---|---|
| Chip | ESP32-S3R8, QFN56, silicon rev v0.2 [measured] |
| CPU | dual-core Xtensa LX7, up to 240 MHz [configured: 240 MHz] |
| Radio | Wi-Fi 2.4 GHz 802.11 b/g/n, Bluetooth 5 LE [measured] — no 5 GHz Wi-Fi |
| PSRAM | 8 MB embedded, octal (AP_3v3) [measured + CircuitPython board page] |
| Flash | 32 MB external, GigaDevice [measured: "Detected size 32768k"] |
| Crystal | 40 MHz [measured] |

**Configured in `sdkconfig.defaults`:** `-O2`, QIO flash, code and constant
data run from PSRAM (see "Drawing performance"); PSRAM octal @ 80 MHz (boot log:
"Found 8MB PSRAM device … memory test OK"), CPU 240 MHz, flash size 16 MB with
a 6 MB app partition (`partitions.csv`). Flash > 16 MB would need 32-bit
addressing; the boot warning "Detected size(32768k) larger than … (16384k)"
is expected.

## Display

| | |
|---|---|
| Panel | 1.75" round AMOLED, 466 × 466, RGB565 [BSP] |
| Controller | CO5300 over QSPI (SPI2_HOST) [BSP] |
| Pins | CS GPIO12, PCLK GPIO38, D0–D3 GPIO4/5/6/7, RST GPIO1 [BSP] |
| Backlight | none (AMOLED). Brightness via controller command 0x51; we use `display::set_brightness(percent)` (`main/display.cpp`) |
| Quirks | Round: the square corners of the frame buffer are invisible. CO5300 needs a column offset (6 on the 1.75) — the BSP handles it. |
| Behaviour | The AMOLED keeps showing its last frame while powered. If the running firmware doesn't drive the display, the old image stays "frozen". |

## Touch

CST9217 capacitive, 2 points, I2C (shared bus) [BSP]. INT GPIO11, RST GPIO2 [BSP].
I2C address 0x5A [1.75 docs].

## Shared I2C bus

SCL GPIO14, SDA GPIO15 [BSP]. Devices that answer (7-bit) [measured: boot-time
I2C scan in `main.cpp`, log line `I2C devices: 0x18 0x34 0x40 0x5A 0x6B`]:

| Addr | Device |
|---|---|
| 0x18 | ES8311 speaker codec |
| 0x34 | AXP2101 power management (battery charger, rails) |
| 0x40 | ES7210 microphone ADC |
| 0x5A | CST9217 touch |
| 0x6B | QMI8658 6-axis IMU |

**No external RTC chip.** Unlike the 1.75 (PCF85063 at 0x51), nothing answers
at 0x51 on the 1.75C. Timekeeping uses the ESP32-S3's internal RTC timer: it
survives resets (and deep sleep), but not power loss. After power loss the
clock starts from the firmware build time until the first Wi-Fi sync.

## Audio

Speaker: ES8311 codec + power amplifier (enable GPIO46), speaker pads on board.
Microphones: dual mic array via ES7210 (echo-cancellation reference wired).
I2S [BSP]: MCLK GPIO16, SCLK GPIO9, LRCK GPIO45, DOUT GPIO8, DIN GPIO10.
BSP API: `bsp_audio_init()`, `bsp_audio_codec_speaker_init()`, `bsp_audio_codec_microphone_init()`.

[verified on device, 2026-12-05, `main/audio.cpp`]:
- Speaker and mics share one I2S port in full duplex (the driver switches RX
  to slave), so **both use the same sample rate**. BSP default is 22.05 kHz;
  we pass our own config: 16 kHz, 16-bit, mono. Both codecs run as I2S slaves.
- ES7210 enables MIC1 + MIC2; the codec layer reports the record side as
  2 channels, mono slot mask 0x1 is what we read.
- Speaker volume 60 % is comfortable; the chime is clearly audible.
- Mic at 30 dB gain: quiet room ≈ −72 dBFS (RMS per 100 ms), speech nearby
  ≈ −35 … −60 dBFS, clap ≈ −20 … −34 dBFS, the speaker's own chime ≈ −13 dBFS
  (mics hear the speaker strongly → echo cancellation matters).

**Echo reference / TDM** [schematic + measured 2026-12-05]:
- The ES8311 speaker output is wired into ES7210 **MIC3** (net "AEC"). Only
  ES7210 SDOUT1 reaches the ESP32 (GPIO10), which in normal mode carries just
  MIC1/MIC2 — so the BSP's mic init (MIC1+MIC2) has **no echo reference**.
- `main/audio.cpp` sets up I2S itself: standard Philips, stereo, **32-bit
  slots**, 16 kHz, both directions. ES7210 with MIC1–4 selected → the
  esp_codec_dev driver enables TDM and, opened as 2 × 32 bit, packs the four
  16-bit inputs into each frame. Speaker samples go in the upper 16 bits.
- Measured channel order of a recorded frame: **ch0 = speaker reference**
  (loud for chimes, silent for claps), **ch1 = mic, ch2 = unused, ch3 = mic**.
  ESP-SR input format: `"RMNM"`.

## Memory and CPU budget (with wake word running) [measured]

- Internal RAM is the bottleneck (PSRAM has plenty). Typical: ~200 KB free
  before audio, audio (I2S DMA etc.) ≈ 95 KB, ESP-SR AFE + WakeNet ≈ 45 KB,
  ~60 KB left. With AI mode (voice session, oscilloscope screen) ~42 KB left;
  while connected to Deepgram (TLS, WebSocket) ~33 KB left [measured
  2026-12-05/06].
- The BSP's display setup (50-row LVGL buffers in PSRAM) makes the SPI driver
  allocate a ~47 KB **contiguous internal** bounce buffer per frame band →
  `Draw bitmap failed: ESP_ERR_NO_MEM` once ESP-SR runs. `psram_dma_direct`
  (send straight from PSRAM) gives `DMA TX underflow` at 40 MHz QSPI.
  Fix: `main/display.cpp` replaces `bsp_display_start()` with 12-row draw
  buffers in internal RAM (2 × 11 KB, no copies). We now own the panel handle;
  `bsp_display_brightness_set()` no longer works → use `display::set_brightness()`.
- ESP-SR AFE (AEC + BSS + VAD + WakeNet10, low-cost mode) needs both cores:
  feed task on core 0 at priority 8 (above LVGL's 6), detect + AFE task on
  core 1 at 7. With feed below LVGL it lost ~25 % of audio while the face was
  drawn; with everything on one core the idle watchdog fired.
- The AFE output (processed voice) is quiet: replaying speech needs up to
  ~32x gain (`main/voice_session.cpp`).
- Wake word "Hey Nova" (`wn10_heynova`): 6/6 detections at arm's length, no
  false triggers during normal talk (first test, 2026-12-05). Screen wakes
  ~50 ms after detection.

## Drawing performance [measured 2026-12-08]

- The layered clock face costs a lot to redraw (dial, gears, rotated hands).
  Full refresh while sliding: ~650 ms with default build settings; ~200 ms with
  `-O2`, QIO flash and code + constant data run from PSRAM
  (`sdkconfig.defaults`). The same settings cut idle load from ~100 % / 71 %
  (core 0 / 1) to ~76 % / 37 %.
- For smooth swipes we slide a **still picture** of the clock
  (`lv_snapshot_take_to_draw_buf`, RGB565 in PSRAM) and pause the wake word for
  0.7 s: frames 20-70 ms (with the wake word running: 75-350 ms).
- Snapshots must be taken on the LVGL task; `app_main`'s stack overflows.

## Buttons, power, other

- Buttons [schematic 1.75C p.1]: BOOT = Key1 on **GPIO0** (active low, 10k
  pull-up; also download mode at reset) — currently unused by the firmware.
  PWR = Key2 → AXP2101 PWRON (pin 30) **and**, through BSS138 T1, **GPIO3**
  (net SYS_OUT, 10k pull-up). GPIO3 reads **0 released, 1 pressed**
  [measured]. Don't enable internal pulls on GPIO3. GPIO3 is a strapping pin
  (JTAG select, ignored unless the eFuse is burned) and an RTC GPIO (can wake
  from sleep). `BSP_CAPS_BUTTONS 0` — button handling is our job.
- PWR behaviour [verified on device]: short press toggles the screen; 4 s hold
  toggles pocket mode (screen off, touch + short presses ignored, clock keeps
  running). Firmware ignores PWR until it is released once after boot.
- AXP2101 IRQ pin is **not** connected to the ESP32 [schematic]; PWR events
  come from GPIO3 instead.
- PWR hardware power-off: holding PWR for OFFLEVEL powers the board off in
  hardware. Our unit had 6 s (0x27=0x14); the firmware sets **10 s** at boot as
  an emergency escape (must stay > 4 s pocket-mode hold). Waveshare's factory
  firmware uses 4 s. These AXP registers reset only when battery **and** USB
  are removed, so values from earlier firmware persist.
- Rails: DCDC1 = 3.3 V system (ESP32, display, touch, codecs); ALDO1 = 3.3 V
  microphones [Waveshare power_manager.c]. Display/touch can't be unpowered
  separately.
- LCD_TE = GPIO13; AXP PWROK drives ESP32 CHIP_PU [schematic]. Not used by the BSP.
- Touch wakes the screen through LVGL's inactivity timer [verified on device].
- Wi-Fi signal [measured 2026-12-06]: the watch sees our router (a mesh, same
  SSID on several APs, channel 11) at only **−70 … −76 dBm** at the desk where a
  laptop is fine (small antenna in the aluminium case). Association sometimes
  fails for tens of seconds (auth timeouts, reason 2). Modem sleep
  (`WIFI_PS_MIN_MODEM`) delays TCP to the next beacon (~100 ms) → we switch
  power saving off during conversations. Connect uses an all-channel scan
  sorted by signal and TX power 20 dBm.
- Wi-Fi: 2.4 GHz only. Our network is on channel 11 [measured]. Connect from
  radio-off takes ~2.4 s [measured 2026-12-05].
- Battery: 3.7 V Li-ion via MX1.25 connector, charged by AXP2101.
- IMU QMI8658 present, but BSP reports `BSP_CAPS_IMU 0` (no driver in BSP).
- No microSD in the 1.75C BSP (`BSP_CAPS_SDCARD 0`).

## AXP2101 power key registers (I2C 0x34) [AXP2101 datasheet §6.13; XPowersLib]

| Reg | Bits | Meaning |
|---|---|---|
| 0x10 | b0 | write 1 = software power-off (b1 = restart, b2 = PWRON 16 s hard-off, default 0) |
| 0x20 | b0..b4 | power-on source: b0 PWR key, b1 IRQ pin, b2 USB plugged in, b3 battery charged, b4 battery inserted |
| 0x21 | b0..b7 | last power-off source: b0 PWR held > OFFLEVEL, b1 software, b3 VSYS low, … |
| 0x22 | b1 | PWR held > OFFLEVEL powers off (our unit: 1) ; b0: 0 = off, 1 = restart |
| 0x27 | [5:4] | long-press IRQ time 1/1.5/2/2.5 s |
| 0x27 | [3:2] | hard power-off hold 4/6/8/10 s (we set 10 s) |
| 0x27 | [1:0] | power-on hold 128 ms/512 ms/1 s/2 s |
| 0x41 / 0x49 | b3/b2/b1/b0 | IRQ enable / status: short, long, negative edge, positive edge (status: write 1 to clear) |

Bit-field helpers: `watch_core/axp2101_regs.hpp`; driver: `main/pmic_axp2101.cpp`.
Don't copy Waveshare's full AXP init (it changes rails and charging).

## AXP2101 status registers (read for the status view)

[AXP2101 datasheet §6.13; read on our unit 2026-12-08]: `0x00` b5 = USB (VBUS)
good, b3 = battery present; `0x01` [6:5] current direction (1 charge,
2 discharge), [2:0] charge phase (4 = done); `0xA4` battery percent (fuel
gauge); `0x34`[5:0]+`0x35` battery voltage in mV (needs `0x30` b0 = 1).
Our unit **has a battery connected** (84 %, 4120 mV, charging on USB).
Decoding: `watch_core/device_status`.

## Display / touch power saving (not used yet)

- CO5300: `esp_lcd_panel_disp_on_off()` (0x28/0x29) and `esp_lcd_panel_disp_sleep()`
  (sleep-in + deep standby; wake = reset + full re-init ≈ 1.2 s, brightness
  resets) work with esp_lcd_co5300 2.2.0 — but the BSP keeps the panel handle
  private — but `main/display.cpp` now creates the panel itself, so
  `display::panel()` gives us the handle.
- CST9217 touch driver has no sleep support; SensorLib writes {0xD1,0x05} to
  0x5A to sleep, wake via reset GPIO2 [library only, unverified]. A sleeping
  touch controller can't wake the screen.

## BSP API cheat sheet

Header: `#include "bsp/esp-bsp.h"`

- `bsp_display_start()` → initialises I2C, display, touch, LVGL; returns `lv_display_t*`. **Not used** — see "Memory and CPU budget"; we call `display::start()`
- `bsp_display_lock(timeout_ms)` / `bsp_display_unlock()` — hold while calling LVGL from our tasks
- `bsp_display_brightness_set(int percent)` — only works with `bsp_display_start()`; we use `display::set_brightness()`
- `bsp_i2c_init()` — shared I2C bus
- LVGL version: 9 (via `esp_lvgl_adapter`)

## Firmware history on this unit

- Factory firmware (Waveshare default UI) was **overwritten on 2026-12-05** by our
  first test flash. To restore it, use Waveshare's **1.75C** factory image
  (not the 1.75 image from `waveshareteam/ESP32-S3-Touch-AMOLED-1.75`):
  https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C/Firmware-Flashing
  (releases: https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/releases).
  Note: the factory firmware sets the AXP2101 hard power-off back to 4 s.

## Datasheets

Official downloads, listed on Waveshare's
[Resources and Documents](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C/Resources-And-Documents)
page. Local copies may exist in `docs/datasheets/` — that folder is
**git-ignored** (vendor copyright, ~23 MB), so it's only on machines where
someone downloaded them. Read the local copy if present, else use the link.

| Document | Local file | Official link |
|---|---|---|
| ESP32-S3 datasheet | `esp32-s3_datasheet_en.pdf` | https://documentation.espressif.com/esp32-s3_datasheet_en.pdf |
| ESP32-S3 technical reference manual | `esp32-s3_technical_reference_manual_en.pdf` | https://documentation.espressif.com/esp32-s3_technical_reference_manual_en.pdf |
| AXP2101 power management | `X-power-AXP2101_SWcharge_V1.0.pdf` | https://files.waveshare.com/wiki/common/X-power-AXP2101_SWcharge_V1.0.pdf |
| ES8311 audio codec datasheet | `ES8311.DS.pdf` | https://files.waveshare.com/wiki/common/ES8311.DS.pdf |
| ES8311 user guide | `ES8311.user.Guide.pdf` | https://files.waveshare.com/wiki/common/ES8311.user.Guide.pdf |
| QMI8658C IMU | `QMI8658C.pdf` | https://files.waveshare.com/wiki/common/QMI8658C.pdf |
| Board schematic (1.75C) | — | https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/raw/main/hardware/schematic/ESP32-S3-Touch-AMOLED-1.75C-schematic.pdf |
| Mechanical files (2D/3D) | — | https://files.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.75C/ESP32-S3-Touch-AMOLED-1.75C-2D3D.zip |

No datasheets are published for the CO5300 display controller or the CST9217
touch controller; their drivers in `managed_components/` are the reference.
ES7210 (microphone ADC) has no link on the Waveshare page either.

## Sources

- BSP: `managed_components/waveshare__esp32_s3_touch_amoled_1_75c/include/bsp/`
- https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C
- https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75 (sibling 1.75 board)
- https://circuitpython.org/board/waveshare_esp32_s3_amoled_175c/
- 1.75C schematic: https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/raw/main/hardware/schematic/ESP32-S3-Touch-AMOLED-1.75C-schematic.pdf
- 1.75C demos + factory firmware: https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C
- AXP2101 datasheet: https://files.waveshare.com/wiki/common/X-power-AXP2101_SWcharge_V1.0.pdf
- Waveshare board pack (1.75C power_manager.c): https://github.com/waveshareteam/waveshare_boards
