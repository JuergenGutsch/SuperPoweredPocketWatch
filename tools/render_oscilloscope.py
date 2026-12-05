"""Renders the artwork for Nova's AI-mode screen: a steampunk oscilloscope.

Same pipeline and look as tools/render_watchface.py (whose helpers it reuses):
drawn procedurally at 4x and downsampled. Only the static parts are images;
the trace (an LVGL line) and the lamp brightness are animated at runtime.

Outputs (committed to git):
  components/watch_face/assets/scope_*.bin          raw LVGL pixel data
  components/watch_face/generated/ai_face_assets.hpp  positions and sizes
  docs/images/ai_face_preview.png                   preview: talking + lamp lit

Run (from the repo root):
  tools/.venv/Scripts/python.exe tools/render_oscilloscope.py
"""
from __future__ import annotations

import math

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

import render_watchface as rw

SS = rw.SS
SIZE = rw.SIZE
C = rw.C

# ---- layout (screen pixels)
SCOPE_C = (C, C - 12.0)     # centre of the round CRT screen
SCOPE_R = 146.0             # visible phosphor radius
SCOPE_RING = 13.0           # brass ring around the glass
GRID_DIV = 36.5             # graticule spacing
SCREW_R = 187.0             # radius (from screen centre) of the 4 panel screws
LAMP_C = (C, C + 180.0)     # red indicator lamp
LAMP_R = 10.5               # glass dome
LAMP_RING = 5.0
LAMP_GLOW = 40              # half-size of the lit-lamp overlay image
TRACE_HALF_WIDTH = 128      # trace spans SCOPE_C.x +- this
TRACE_AMPLITUDE = 92        # max deflection at the centre (tapered towards the sides)

# ---- colours
PANEL_DARK = np.array([30, 26, 22], np.float32)
PANEL_LIGHT = np.array([74, 62, 48], np.float32)
PHOSPHOR_CENTER = np.array([12, 34, 22], np.float32)
PHOSPHOR_EDGE = np.array([2, 9, 6], np.float32)
GRID = (46, 112, 72)
GRID_AXIS = (70, 150, 98)
TRACE = (150, 255, 170)
LAMP_OFF = np.array([62, 8, 10], np.float32)
LAMP_ON = np.array([255, 58, 40], np.float32)
LAMP_HOT = np.array([255, 205, 170], np.float32)


def shade_dome(dx, dy, rf, radius, base_dark, base_light, spec_power=30, spec_gain=0.55):
    """Lit hemisphere (screw heads, lamp glass)."""
    nx = dx / radius
    ny = dy / radius
    nz = np.sqrt(np.clip(1 - (rf / radius) ** 2, 0, 1))
    diffuse = np.clip(nx * rw.LIGHT[0] + ny * rw.LIGHT[1] + nz * rw.LIGHT[2], 0, 1)
    spec = np.clip(nx * rw.HALFV[0] + ny * rw.HALFV[1] + nz * rw.HALFV[2], 0, 1) ** spec_power
    return base_dark + (base_light - base_dark) * diffuse[..., None] + 255 * spec_gain * spec[..., None]


def render_background() -> np.ndarray:
    n = SIZE * SS
    dx, dy, r = rw.grid(n, C * SS, C * SS)
    rf = r / SS

    # dark bronze instrument panel, brushed in circles, lit from the top-left
    rr = np.maximum(r, 1e-6)
    facing = np.clip(-(dx / rr) * rw.LIGHT[0] - (dy / rr) * rw.LIGHT[1], -1, 1)
    t = 0.45 + 0.25 * facing * np.clip(rf / rw.R_BEZEL_IN, 0, 1)
    brushed = 1 + 0.05 * np.sin(rf * 2.3) + 0.03 * rw.RNG.standard_normal(rf.shape).astype(np.float32)
    img = (PANEL_DARK + (PANEL_LIGHT - PANEL_DARK) * t[..., None]) * brushed[..., None]
    s = np.clip(1 - (rw.R_BEZEL_IN - rf) / 10.0, 0, 1) ** 2  # shadow under the bezel
    img *= (1 - 0.45 * s)[..., None]

    # CRT: phosphor glass with vignette, brass ring, shadow on the panel
    sdx, sdy, sr = rw.grid(n, SCOPE_C[0] * SS, SCOPE_C[1] * SS)
    srf = sr / SS
    around = (srf >= SCOPE_R + SCOPE_RING) & (srf < SCOPE_R + SCOPE_RING + 9)
    img[around] *= (0.55 + 0.45 * np.clip((srf[around] - SCOPE_R - SCOPE_RING) / 9, 0, 1))[..., None]
    glass = srf < SCOPE_R
    v = np.clip(srf / SCOPE_R, 0, 1) ** 1.6
    img[glass] = (PHOSPHOR_CENTER + (PHOSPHOR_EDGE - PHOSPHOR_CENTER) * v[..., None])[glass]
    ring = (srf >= SCOPE_R) & (srf < SCOPE_R + SCOPE_RING)
    img[ring] = (rw.torus(sdx, sdy, srf, SCOPE_R, SCOPE_R + SCOPE_RING) * (1 + 0.05 * np.sin(srf * 4.0))[..., None])[ring]

    # screws on the panel (diagonals), slotted
    screws = [rw.polar((C, C), SCREW_R, deg) for deg in (45, 135, 225, 315)]
    for (x, y) in screws:
        cdx, cdy, cr = rw.grid(n, x * SS, y * SS)
        crf = cr / SS
        m = crf < 7.0
        img[m] = shade_dome(cdx / SS, cdy / SS, crf, 7.0, rw.BRASS_DARK, rw.BRASS_LIGHT)[m]

    # lamp: brass collar + unlit red glass
    ldx, ldy, lr = rw.grid(n, LAMP_C[0] * SS, LAMP_C[1] * SS)
    lrf = lr / SS
    collar = (lrf >= LAMP_R) & (lrf < LAMP_R + LAMP_RING)
    img[collar] = rw.torus(ldx, ldy, lrf, LAMP_R, LAMP_R + LAMP_RING)[collar]
    dome = lrf < LAMP_R
    img[dome] = shade_dome(ldx / SS, ldy / SS, lrf, LAMP_R, LAMP_OFF * 0.4, LAMP_OFF * 1.6, 40, 0.35)[dome]

    # outer brass bezel, identical to the watch face
    bez = rw.torus(dx, dy, rf, rw.R_BEZEL_IN, rw.R_BEZEL_OUT) * (1 + 0.04 * np.sin(rf * 3.1))[..., None]
    mb = rf >= rw.R_BEZEL_IN
    img[mb] = bez[mb]
    img[rf > rw.R_BEZEL_OUT] = 0

    pil = Image.fromarray(rw.to_u8(img), "RGB")
    draw = ImageDraw.Draw(pil)

    # graticule, clipped to the glass
    grid_layer = Image.new("L", pil.size, 0)
    gdraw = ImageDraw.Draw(grid_layer)
    cx, cy = SCOPE_C[0] * SS, SCOPE_C[1] * SS
    k = int(SCOPE_R // GRID_DIV) + 1
    for i in range(-k, k + 1):
        w = 2 if i == 0 else 1
        gdraw.line([(cx + i * GRID_DIV * SS, cy - SCOPE_R * SS), (cx + i * GRID_DIV * SS, cy + SCOPE_R * SS)], fill=255 if i == 0 else 150, width=w * SS)
        gdraw.line([(cx - SCOPE_R * SS, cy + i * GRID_DIV * SS), (cx + SCOPE_R * SS, cy + i * GRID_DIV * SS)], fill=255 if i == 0 else 150, width=w * SS)
    minor = GRID_DIV / 5
    for j in range(-int(SCOPE_R // minor), int(SCOPE_R // minor) + 1):  # minor ticks on the axes
        gdraw.line([(cx + j * minor * SS, cy - 4 * SS), (cx + j * minor * SS, cy + 4 * SS)], fill=255, width=SS)
        gdraw.line([(cx - 4 * SS, cy + j * minor * SS), (cx + 4 * SS, cy + j * minor * SS)], fill=255, width=SS)
    mask = Image.new("L", pil.size, 0)
    ImageDraw.Draw(mask).ellipse([cx - (SCOPE_R - 3) * SS, cy - (SCOPE_R - 3) * SS, cx + (SCOPE_R - 3) * SS, cy + (SCOPE_R - 3) * SS], fill=255)
    grid_alpha = np.asarray(grid_layer, np.float32) / 255 * (np.asarray(mask, np.float32) / 255) * 0.55
    arr = np.asarray(pil, np.float32)
    arr = arr * (1 - grid_alpha[..., None]) + np.array(GRID, np.float32) * grid_alpha[..., None]
    pil = Image.fromarray(rw.to_u8(arr), "RGB")
    draw = ImageDraw.Draw(pil)

    # screw slots
    for idx, (x, y) in enumerate(screws):
        a = math.radians(30 + 50 * idx)
        ox, oy = 5.5 * math.cos(a), 5.5 * math.sin(a)
        draw.line([((x - ox) * SS, (y - oy) * SS), ((x + ox) * SS, (y + oy) * SS)], fill=(40, 26, 10), width=int(1.6 * SS))

    # engraved name plate text "NOVA" above the screen
    font = rw.find_font(15 * SS)
    if font is not None:
        text = "N  O  V  A"
        w = draw.textlength(text, font=font)
        tx, ty = C * SS - w / 2, (SCOPE_C[1] - SCOPE_R - SCOPE_RING - 30) * SS
        draw.text((tx, ty + 1.2 * SS), text, font=font, fill=(120, 100, 70))   # light lower edge
        draw.text((tx, ty), text, font=font, fill=(16, 12, 9))                 # engraving

    img_small = rw.downsample(pil, (SIZE, SIZE))
    out = np.asarray(img_small, np.float32)

    # glass reflection (soft, top-left), added after downsampling
    gx, gy, gr = rw.grid(SIZE, SCOPE_C[0], SCOPE_C[1])
    refl_c = (-0.38 * SCOPE_R, -0.42 * SCOPE_R)
    e = ((gx - refl_c[0]) / (SCOPE_R * 0.55)) ** 2 + ((gy - refl_c[1]) / (SCOPE_R * 0.28)) ** 2
    refl = np.clip(1 - e, 0, 1) ** 2 * 0.10 * (gr < SCOPE_R)
    out = out + 255 * refl[..., None]
    return rw.to_u8(out)


def render_lamp_lit() -> Image.Image:
    """Glowing lamp + halo, drawn over the unlit lamp; opacity animated in firmware."""
    size = 2 * LAMP_GLOW
    n = size * SS
    dx, dy, r = rw.grid(n, n / 2, n / 2)
    rf = r / SS
    halo = np.exp(-(np.maximum(rf - LAMP_R, 0) / 11.0) ** 2) * 0.55 * (rf >= LAMP_R)
    col = np.zeros(rf.shape + (3,), np.float32) + LAMP_ON
    alpha = halo * 255
    dome = rf < LAMP_R
    t = np.clip(1 - rf / LAMP_R, 0, 1) ** 1.5
    lit = LAMP_ON + (LAMP_HOT - LAMP_ON) * t[..., None]
    spec = shade_dome(dx / SS, dy / SS, rf, LAMP_R, np.zeros(3, np.float32), np.zeros(3, np.float32), 40, 0.5)
    col[dome] = (lit + spec)[dome]
    alpha[dome] = 255
    collar = (rf >= LAMP_R) & (rf < LAMP_R + LAMP_RING)
    alpha[collar] = np.maximum(alpha[collar], 0) * 0.6  # let the brass collar show through mostly
    img = Image.fromarray(rw.to_u8(col), "RGB").convert("RGBA")
    img.putalpha(Image.fromarray(rw.to_u8(alpha), "L"))
    return rw.downsample(img, (size, size))


def preview_trace() -> list[tuple[float, float]]:
    """A speech-like burst for the preview image."""
    pts = []
    count = 64
    for i in range(count):
        u = i / (count - 1) * 2 - 1
        x = SCOPE_C[0] + u * TRACE_HALF_WIDTH
        taper = math.sqrt(max(0.0, 1 - u * u))
        y = math.sin(u * 19) * 0.7 + math.sin(u * 43 + 1) * 0.3
        pts.append((x, SCOPE_C[1] - y * TRACE_AMPLITUDE * taper * 0.8))
    return pts


def main():
    rw.OUT_ASSETS.mkdir(parents=True, exist_ok=True)
    bg = render_background()
    (rw.OUT_ASSETS / "scope_background.bin").write_bytes(rw.rgb565_bytes(bg))
    lamp = render_lamp_lit()
    (rw.OUT_ASSETS / "scope_lamp_lit.bin").write_bytes(rw.argb8888_bytes(lamp))
    write_header(lamp.size)

    # preview: talking (trace) and lamp lit
    prev = Image.fromarray(bg, "RGB").convert("RGBA")
    glow = Image.new("RGBA", prev.size, (0, 0, 0, 0))
    ImageDraw.Draw(glow).line(preview_trace(), fill=TRACE + (110,), width=7, joint="curve")
    prev.alpha_composite(glow.filter(ImageFilter.GaussianBlur(3)))
    ImageDraw.Draw(prev).line(preview_trace(), fill=TRACE + (255,), width=2, joint="curve")
    prev.alpha_composite(lamp, (int(LAMP_C[0]) - LAMP_GLOW, int(LAMP_C[1]) - LAMP_GLOW))
    prev.convert("RGB").save(rw.OUT_PREVIEW / "ai_face_preview.png")
    print("wrote scope_background.bin, scope_lamp_lit.bin, ai_face_assets.hpp, ai_face_preview.png")


def write_header(lamp_size):
    lines = [
        "// GENERATED by tools/render_oscilloscope.py - do not edit by hand.",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        'extern "C" const std::uint8_t scope_background_bin_start[] asm("_binary_scope_background_bin_start");',
        'extern "C" const std::uint8_t scope_lamp_lit_bin_start[] asm("_binary_scope_lamp_lit_bin_start");',
        "",
        "namespace ai_face_assets {",
        "",
        f"inline constexpr int kBackgroundSize = {SIZE};               // RGB565",
        f"inline constexpr int kLampLitSize = {lamp_size[0]};                  // ARGB8888, square",
        f"inline constexpr float kScopeCenterX = {SCOPE_C[0]:.1f}f;",
        f"inline constexpr float kScopeCenterY = {SCOPE_C[1]:.1f}f;",
        f"inline constexpr float kScopeRadius = {SCOPE_R:.1f}f;",
        f"inline constexpr int kTraceHalfWidth = {TRACE_HALF_WIDTH};",
        f"inline constexpr int kTraceAmplitude = {TRACE_AMPLITUDE};",
        f"inline constexpr float kLampCenterX = {LAMP_C[0]:.1f}f;",
        f"inline constexpr float kLampCenterY = {LAMP_C[1]:.1f}f;",
        f"inline constexpr std::uint32_t kTraceColor = 0x{TRACE[0]:02X}{TRACE[1]:02X}{TRACE[2]:02X};",
        "",
        "}  // namespace ai_face_assets",
        "",
    ]
    (rw.OUT_GEN / "ai_face_assets.hpp").write_text("\n".join(lines), encoding="utf-8")


if __name__ == "__main__":
    main()
