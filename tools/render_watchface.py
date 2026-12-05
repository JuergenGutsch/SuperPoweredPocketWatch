"""Renders the artwork for the 1880s steampunk pocket-watch face.

Everything is drawn procedurally (no fonts needed for the numerals) at 4x
resolution and downsampled for anti-aliasing. Outputs, all committed to git so
the firmware build does not need Python/Pillow:

  components/watch_face/assets/*.bin               raw LVGL pixel data
  components/watch_face/generated/watch_face_assets.hpp   sizes, pivots, positions
  docs/images/watch_face_preview.png               composite preview (10:09:36)

Run (from the repo root):
  tools/.venv/Scripts/python.exe tools/render_watchface.py
The venv is created once with:
  C:/Espressif/tools/python/python.exe -m venv tools/.venv
  tools/.venv/Scripts/python.exe -m pip install pillow numpy
"""
from __future__ import annotations

import math
import pathlib
from dataclasses import dataclass

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT_ASSETS = ROOT / "components" / "watch_face" / "assets"
OUT_GEN = ROOT / "components" / "watch_face" / "generated"
OUT_PREVIEW = ROOT / "docs" / "images"

SS = 4  # supersampling factor
SIZE = 466
C = SIZE / 2.0
RNG = np.random.default_rng(1880)  # fixed seed: reproducible output

# ---------------------------------------------------------------- palette
INK = (36, 27, 21)
ENAMEL_CENTER = np.array([245, 237, 216], np.float32)
ENAMEL_EDGE = np.array([224, 207, 170], np.float32)
BRASS_DARK = np.array([88, 58, 20], np.float32)
BRASS_MID = np.array([176, 134, 60], np.float32)
BRASS_LIGHT = np.array([240, 206, 128], np.float32)
STEEL_BLUE = np.array([30, 50, 135], np.float32)
STEEL_EDGE = np.array([9, 13, 40], np.float32)
STEEL_HI = np.array([120, 150, 225], np.float32)
PLATE = np.array([72, 66, 58], np.float32)
RUBY = (170, 18, 42)

# ---------------------------------------------------------------- layout (final px)
R_BEZEL_OUT = 233.0
R_BEZEL_IN = 214.0
R_TRACK_OUT = 205.0
R_TRACK_IN = 192.0
R_NUMERAL = 164.0
NUMERAL_H = 34.0
WIN_C = (C, C - 92.0)      # gear window ("skeleton" aperture) at 12 o'clock
WIN_R = 40.0
WIN_BEZEL = 6.0
OVERLAY_HALF = 62          # overlay square half-size; must cover all gear pixels
SUB_C = (C, C + 92.0)      # small-seconds sub-dial at 6 o'clock
SUB_R = 46.0
SHADOW_OFFSET = (3, 4)     # hand shadows, light from the top-left
SUB_SHADOW_OFFSET = (1, 2)

LIGHT = np.array([-0.45, -0.55, 0.70]); LIGHT /= np.linalg.norm(LIGHT)
HALFV = LIGHT + np.array([0.0, 0.0, 1.0]); HALFV /= np.linalg.norm(HALFV)


# ================================================================ helpers
def grid(n: int, cx: float, cy: float):
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    dx = x + 0.5 - cx
    dy = y + 0.5 - cy
    return dx, dy, np.hypot(dx, dy)


def torus(dx, dy, r, r_in, r_out):
    """Shaded brass for a rounded ring between r_in and r_out (same units as r)."""
    u = np.clip((r - (r_in + r_out) / 2) / ((r_out - r_in) / 2), -1, 1) * 0.9
    nz = np.sqrt(np.clip(1 - u * u, 0, 1))
    rr = np.maximum(r, 1e-6)
    nx, ny = u * dx / rr, u * dy / rr
    diffuse = np.clip(nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2], 0, 1)
    spec = np.clip(nx * HALFV[0] + ny * HALFV[1] + nz * HALFV[2], 0, 1) ** 40
    col = BRASS_DARK + (BRASS_LIGHT - BRASS_DARK) * diffuse[..., None] + 255 * 0.5 * spec[..., None]
    return col


def to_u8(a):
    return np.clip(a + 0.5, 0, 255).astype(np.uint8)


def downsample(img: Image.Image, size) -> Image.Image:
    return img.resize(size, Image.LANCZOS)


def polar(center, radius, clock_deg):
    """Point at `radius` from `center`, clock angle (0 = 12 o'clock, clockwise)."""
    a = math.radians(clock_deg)
    return center[0] + radius * math.sin(a), center[1] - radius * math.cos(a)


def find_font(size_px: int):
    for name in ("georgiab.ttf", "georgia.ttf", "timesbd.ttf", "times.ttf", "DejaVuSerif-Bold.ttf"):
        for base in (pathlib.Path("C:/Windows/Fonts"), pathlib.Path("/usr/share/fonts/truetype/dejavu")):
            p = base / name
            if p.exists():
                return ImageFont.truetype(str(p), size_px)
    return None


# ================================================================ roman numerals
T, TN, SW, SH = 0.17, 0.075, 0.10, 0.055   # thick stroke, thin stroke, serif overhang, serif height


def _rect(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def _serif(xc, stem, top: bool):
    y0, y1 = (1 - SH, 1) if top else (0, SH)
    polys = [_rect(xc - stem / 2 - SW, y0, xc + stem / 2 + SW, y1)]
    # small bracket fillets between serif and stem
    yi, yb = (y0, y0 - 0.05) if top else (y1, y1 + 0.05)
    polys.append([(xc - stem / 2 - SW * 0.8, yi), (xc - stem / 2, yi), (xc - stem / 2, yb)])
    polys.append([(xc + stem / 2 + SW * 0.8, yi), (xc + stem / 2, yi), (xc + stem / 2, yb)])
    return polys


def glyph(ch):
    """Polygons in em units (baseline y=0, cap height y=1, y up) and advance width."""
    if ch == "I":
        w = T + 2 * SW
        x = SW
        return [_rect(x, 0, x + T, 1)] + _serif(x + T / 2, T, True) + _serif(x + T / 2, T, False), w
    if ch == "V":
        w = 0.68
        a, b, ap = SW, w - SW - TN, w / 2
        thick = [(a, 1), (a + T, 1), (ap + 0.05, 0), (ap - 0.04, 0)]
        thin = [(b, 1), (b + TN, 1), (ap + 0.05, 0), (ap - 0.01, 0)]
        return [thick, thin] + _serif(a + T / 2, T, True) + _serif(b + TN / 2, TN, True), w
    if ch == "X":
        w = 0.68
        a = SW
        thick = [(a, 1), (a + T, 1), (w - a, 0), (w - a - T, 0)]
        thin = [(w - a - TN, 1), (w - a, 1), (a + TN, 0), (a, 0)]
        return ([thick, thin] + _serif(a + T / 2, T, True) + _serif(w - a - T / 2, T, False)
                + _serif(w - a - TN / 2, TN, True) + _serif(a + TN / 2, TN, False)), w
    raise ValueError(ch)


def draw_numeral(draw: ImageDraw.ImageDraw, text: str, clock_deg: float):
    gap = 0.07
    parts, x = [], 0.0
    for ch in text:
        polys, w = glyph(ch)
        parts += [[(px + x, py) for px, py in p] for p in polys]
        x += w + gap
    width = x - gap
    h = NUMERAL_H
    cx, cy = polar((C, C), R_NUMERAL, clock_deg)
    a = math.radians(clock_deg)
    up = (math.sin(a), -math.cos(a))       # outward = top of the numeral
    right = (math.cos(a), math.sin(a))
    for p in parts:
        pts = []
        for gx, gy in p:
            lx, ly = (gx - width / 2) * h, (gy - 0.5) * h
            sx = cx + lx * right[0] + ly * up[0]
            sy = cy + lx * right[1] + ly * up[1]
            pts.append((sx * SS, sy * SS))
        draw.polygon(pts, fill=INK)


# ================================================================ dial
def render_dial() -> np.ndarray:
    n = SIZE * SS
    dx, dy, r = grid(n, C * SS, C * SS)
    rf = r / SS

    # enamel with radial ageing and a soft shadow cast by the bezel (top-left)
    t = np.clip(rf / R_BEZEL_IN, 0, 1) ** 2
    img = ENAMEL_CENTER + (ENAMEL_EDGE - ENAMEL_CENTER) * t[..., None]
    rr = np.maximum(r, 1e-6)
    facing = np.clip((dx / rr) * LIGHT[0] + (dy / rr) * LIGHT[1], 0, 1) / math.hypot(LIGHT[0], LIGHT[1])
    s = np.clip(1 - (R_BEZEL_IN - rf) / 8.0, 0, 1) ** 2 * (0.3 + 0.7 * facing)
    img *= (1 - 0.30 * s)[..., None]

    # small-seconds sub-dial: slightly recessed
    sdx, sdy, sr = grid(n, SUB_C[0] * SS, SUB_C[1] * SS)
    srf = sr / SS
    inside = srf < SUB_R
    srr = np.maximum(sr, 1e-6)
    sface = np.clip((sdx / srr) * LIGHT[0] + (sdy / srr) * LIGHT[1], 0, 1) / math.hypot(LIGHT[0], LIGHT[1])
    ss_ = np.clip(1 - (SUB_R - srf) / 5.0, 0, 1) ** 2 * (0.2 + 0.8 * sface)
    img[inside] *= (0.975 * (1 - 0.25 * ss_[inside]))[..., None]

    # gear window: perlage-finished movement plate + brass bezel
    wdx, wdy, wr = grid(n, WIN_C[0] * SS, WIN_C[1] * SS)
    wrf = wr / SS
    gx = (wdx / SS) / 7.0
    gy = (wdy / SS) / 7.0
    gyr = np.round(gy)
    gxr = np.round(gx - 0.5 * (gyr % 2)) + 0.5 * (gyr % 2)
    d = np.hypot(gx - gxr, gy - gyr) * 7.0
    perlage = 0.82 + 0.18 * np.cos(d * 1.25)
    depth = 1 - 0.55 * np.clip(wrf / WIN_R, 0, 1) ** 2
    wrr = np.maximum(wr, 1e-6)
    wface = np.clip((wdx / wrr) * LIGHT[0] + (wdy / wrr) * LIGHT[1], 0, 1) / math.hypot(LIGHT[0], LIGHT[1])
    wshadow = np.clip(1 - (WIN_R - wrf) / 9.0, 0, 1) ** 1.5 * wface
    plate = PLATE * (perlage * depth * (1 - 0.6 * wshadow))[..., None]
    m = wrf < WIN_R
    img[m] = plate[m]
    ring = (wrf >= WIN_R) & (wrf < WIN_R + WIN_BEZEL)
    img[ring] = torus(wdx, wdy, wrf, WIN_R, WIN_R + WIN_BEZEL)[ring]

    # outer brass bezel, with fine turned rings
    bez = torus(dx, dy, rf, R_BEZEL_IN, R_BEZEL_OUT) * (1 + 0.04 * np.sin(rf * 3.1))[..., None]
    mb = rf >= R_BEZEL_IN
    img[mb] = bez[mb]
    img[rf > R_BEZEL_OUT] = 0

    pil = Image.fromarray(to_u8(img), "RGB")
    draw = ImageDraw.Draw(pil)

    def circle(center, radius, width, fill=None, outline=INK):
        x, y = center[0] * SS, center[1] * SS
        rad = radius * SS
        draw.ellipse([x - rad, y - rad, x + rad, y + rad], fill=fill, outline=outline, width=int(round(width * SS)))

    def tick(center, r0, r1, deg, width):
        p0 = polar(center, r0, deg)
        p1 = polar(center, r1, deg)
        draw.line([(p0[0] * SS, p0[1] * SS), (p1[0] * SS, p1[1] * SS)], fill=INK, width=int(round(width * SS)))

    # bezel inner edge
    circle((C, C), R_BEZEL_IN + 0.5, 1.2, outline=(60, 40, 16))

    # railway minute track
    circle((C, C), R_TRACK_OUT, 1.5)
    circle((C, C), R_TRACK_IN, 1.0)
    for i in range(60):
        tick((C, C), R_TRACK_IN, R_TRACK_OUT, i * 6, 1.6 if i % 5 == 0 else 1.0)
    for i in range(12):  # five-minute dots outside the track
        x, y = polar((C, C), R_TRACK_OUT + 4.2, i * 30)
        rad = 1.6 * SS
        draw.ellipse([x * SS - rad, y * SS - rad, x * SS + rad, y * SS + rad], fill=INK)

    # roman numerals, radial like 19th-century pocket watches ("IIII" for four)
    for hour, text in enumerate(["XII", "I", "II", "III", "IIII", "V", "VI", "VII", "VIII", "IX", "X", "XI"]):
        draw_numeral(draw, text, hour * 30)

    # small seconds sub-dial
    circle(SUB_C, SUB_R, 1.3)
    circle(SUB_C, 41.0, 0.9)
    for i in range(60):
        if i % 15 == 0:
            tick(SUB_C, 33.0, 41.0, i * 6, 1.7)
        elif i % 5 == 0:
            tick(SUB_C, 35.0, 41.0, i * 6, 1.2)
        else:
            tick(SUB_C, 38.0, 41.0, i * 6, 0.8)
    small = find_font(8 * SS)
    if small:
        for val, deg in ((60, 0), (15, 90), (30, 180), (45, 270)):
            x, y = polar(SUB_C, 26.5, deg)
            draw.text((x * SS, y * SS), str(val), font=small, fill=INK, anchor="mm")

    # maker's marks
    font = find_font(10 * SS)
    if font:
        def spaced(text, y, spacing):
            widths = [draw.textlength(ch, font=font) for ch in text]
            total = sum(widths) + spacing * SS * (len(text) - 1)
            x = C * SS - total / 2
            for ch, w in zip(text, widths):
                draw.text((x, y * SS), ch, font=font, fill=INK, anchor="lm")
                x += w + spacing * SS
        spaced("SUPERPOWERED", WIN_C[1] + WIN_R + WIN_BEZEL + 13, 1.6)
        small2 = find_font(7 * SS)
        font_backup = font
        font = small2 or font_backup
        spaced("LONDON  1880", SUB_C[1] - SUB_R - 12, 1.4)

    # a few faint hairline cracks in the old enamel
    crack = Image.new("L", pil.size, 0)
    cd = ImageDraw.Draw(crack)
    for _ in range(7):
        ang = RNG.uniform(0, 360)
        rad = RNG.uniform(120, 205)
        x, y = polar((C, C), rad, ang)
        pts = [(x * SS, y * SS)]
        heading = RNG.uniform(0, 2 * math.pi)
        for _ in range(int(RNG.integers(6, 14))):
            heading += RNG.normal(0, 0.5)
            x += math.cos(heading) * 4
            y += math.sin(heading) * 4
            if math.hypot(x - C, y - C) > R_BEZEL_IN - 3:
                break
            pts.append((x * SS, y * SS))
        if len(pts) > 1:
            cd.line(pts, fill=255, width=SS)
    small_img = np.asarray(downsample(pil, (SIZE, SIZE))).astype(np.float32)
    crack_a = np.asarray(downsample(crack, (SIZE, SIZE))).astype(np.float32) / 255.0

    # enamel grain (also dithers the RGB565 conversion)
    _, _, rfin = grid(SIZE, C, C)
    enamel_mask = (rfin < R_BEZEL_IN)[..., None]
    grain = RNG.normal(0, 1.8, small_img.shape).astype(np.float32)
    small_img = small_img * (1 - 0.13 * crack_a[..., None]) + grain * enamel_mask
    small_img[rfin > R_BEZEL_OUT + 0.5] = 0
    return to_u8(small_img)


# ================================================================ gears
@dataclass
class GearSpec:
    name: str
    teeth: int
    module: float          # px per tooth (pitch radius = module * teeth / 2)
    spokes: int
    center: tuple          # absolute screen position, filled in by layout
    phase_deg: float = 0.0
    driven_by: str | None = None

    @property
    def pitch_r(self):
        return self.module * self.teeth / 2

    @property
    def outer_r(self):
        return self.pitch_r + self.module

    @property
    def root_r(self):
        return self.pitch_r - 1.25 * self.module


def render_gear(g: GearSpec) -> Image.Image:
    size = 2 * int(math.ceil(g.outer_r)) + 4
    n = size * SS
    cx = cy = n / 2
    mask = Image.new("L", (n, n), 0)
    d = ImageDraw.Draw(mask)
    p = 2 * math.pi / g.teeth
    pts = []
    ro, rr = g.outer_r * SS, g.root_r * SS
    for i in range(g.teeth):
        th = i * p   # tooth 0 points along +x
        for rad, off in ((rr, -0.30), (ro, -0.15), (ro, 0.15), (rr, 0.30)):
            a = th + off * p
            pts.append((cx + rad * math.cos(a), cy + rad * math.sin(a)))
    d.polygon(pts, fill=255)
    if g.spokes:
        rim = (g.root_r - 3.2) * SS
        d.ellipse([cx - rim, cy - rim, cx + rim, cy + rim], fill=0)
        for k in range(g.spokes):
            a = k * 2 * math.pi / g.spokes + math.pi / 2
            w = 1.6 * SS
            ux, uy = math.cos(a), math.sin(a)
            vx, vy = -uy, ux
            d.polygon([(cx + vx * w, cy + vy * w), (cx - vx * w, cy - vy * w),
                       (cx - vx * w + ux * rim * 1.02, cy - vy * w + uy * rim * 1.02),
                       (cx + vx * w + ux * rim * 1.02, cy + vy * w + uy * rim * 1.02)], fill=255)
        hub = 5.0 * SS
        d.ellipse([cx - hub, cy - hub, cx + hub, cy + hub], fill=255)

    dx, dy, r = grid(n, cx, cy)
    rf = r / SS
    tone = 0.55 + 0.22 * np.cos(rf * 2.6) + 0.10 * np.cos(np.arctan2(dy, dx) * 40)
    col = BRASS_DARK + (BRASS_LIGHT - BRASS_DARK) * np.clip(tone, 0, 1)[..., None]
    edge = np.asarray(mask.filter(ImageFilter.MinFilter(2 * SS + 1))).astype(np.float32) / 255.0
    col = col * (0.55 + 0.45 * edge)[..., None]
    img = Image.fromarray(to_u8(col), "RGB").convert("RGBA")
    img.putalpha(mask)
    # ruby jewel in the arbor
    jd = ImageDraw.Draw(img)
    jr = 2.6 * SS
    jd.ellipse([cx - jr, cy - jr, cx + jr, cy + jr], fill=RUBY + (255,))
    hr = 0.9 * SS
    jd.ellipse([cx - jr * 0.45 - hr, cy - jr * 0.45 - hr, cx - jr * 0.45 + hr, cy - jr * 0.45 + hr], fill=(255, 200, 210, 255))
    return downsample(img, (size, size))


def layout_gears():
    big = GearSpec("gear_large", 30, 1.8, 5, (WIN_C[0] - 10, WIN_C[1] + 4))
    small = GearSpec("gear_small", 12, 1.8, 0, (0, 0), driven_by="gear_large")
    mid = GearSpec("gear_mid", 20, 1.8, 4, (0, 0), driven_by="gear_large")
    for g, phi_deg in ((small, -20.0), (mid, 240.0)):
        dist = big.pitch_r + g.pitch_r
        phi = math.radians(phi_deg)
        g.center = (big.center[0] + dist * math.cos(phi), big.center[1] + dist * math.sin(phi))
        # Mesh phase (screen angles, clockwise positive). When the driver has a
        # tooth on the line of centres, the driven gear needs a gap there:
        #   driven = -driver * Nd/Nn + phase
        pb = 360.0 / g.teeth
        g.phase_deg = (phi_deg + 180.0 - pb / 2 + phi_deg * big.teeth / g.teeth) % 360.0
    return [big, small, mid]


# ================================================================ hands
@dataclass
class HandSpec:
    name: str
    width: int
    height: int
    pivot_x: int
    pivot_y: int
    draw: callable


def _hand_canvas(spec: HandSpec):
    mask = Image.new("L", (spec.width * SS, spec.height * SS), 0)
    d = ImageDraw.Draw(mask)

    def P(x, y):  # hand coords (y towards the tip) -> supersampled image coords
        return ((spec.pivot_x + x) * SS, (spec.pivot_y - y) * SS)

    def poly(pts, fill=255):
        d.polygon([P(x, y) for x, y in pts], fill=fill)

    def disc(x, y, rad, fill=255):
        cx, cy = P(x, y)
        d.ellipse([cx - rad * SS, cy - rad * SS, cx + rad * SS, cy + rad * SS], fill=fill)

    spec.draw(poly, disc)
    return mask


def _hour_hand(poly, disc):
    L = 104
    poly([(-2.2, -20), (2.2, -20), (3.6, 0), (-3.6, 0)])
    disc(0, 0, 7.0)
    poly([(-3.6, 0), (-2.0, 64), (2.0, 64), (3.6, 0)])
    # pierced spade (Louis XV style)
    disc(-7.0, 73.5, 8.4)
    disc(7.0, 73.5, 8.4)
    poly([(-14.6, 76), (14.6, 76), (0, L)])
    disc(-6.2, 74.0, 4.0, fill=0)
    disc(6.2, 74.0, 4.0, fill=0)
    poly([(-8.2, 78.5), (8.2, 78.5), (0, L - 12)], fill=0)


def _minute_hand(poly, disc):
    L = 188
    disc(0, -20, 4.6)
    poly([(-1.5, -20), (1.5, -20), (2.8, 0), (-2.8, 0)])
    disc(0, 0, 5.5)
    poly([(-2.8, 0), (-1.5, 146), (1.5, 146), (2.8, 0)])
    disc(-3.6, 150, 4.2)
    disc(3.6, 150, 4.2)
    poly([(-7.4, 151.5), (7.4, 151.5), (0, 166)])
    disc(-3.4, 150.3, 1.8, fill=0)
    disc(3.4, 150.3, 1.8, fill=0)
    poly([(-1.1, 160), (1.1, 160), (0.3, L), (-0.3, L)])


def _second_hand(poly, disc):
    L = 38
    disc(0, -8, 3.0)
    poly([(-0.9, -9), (0.9, -9), (0.9, 0), (-0.9, 0)])
    disc(0, 0, 2.6)
    poly([(-0.9, 0), (-0.35, L), (0.35, L), (0.9, 0)])


HANDS = [
    HandSpec("hand_hour", 48, 140, 24, 112, _hour_hand),
    HandSpec("hand_minute", 32, 228, 16, 196, _minute_hand),
    HandSpec("hand_second", 18, 60, 9, 44, _second_hand),
]


def render_hand(spec: HandSpec):
    mask = _hand_canvas(spec)
    n_w, n_h = mask.size
    ys, xs = np.mgrid[0:n_h, 0:n_w].astype(np.float32)
    x_hand = (xs + 0.5) / SS - spec.pivot_x
    ridge = np.exp(-(x_hand / 1.1) ** 2)
    col = STEEL_BLUE + (STEEL_HI - STEEL_BLUE) * (0.75 * ridge)[..., None]
    inner = np.asarray(mask.filter(ImageFilter.MinFilter(int(1.2 * SS) | 1))).astype(np.float32) / 255.0
    col = STEEL_EDGE + (col - STEEL_EDGE) * inner[..., None]
    hand = Image.fromarray(to_u8(col), "RGB").convert("RGBA")
    hand.putalpha(mask)
    hand = downsample(hand, (spec.width, spec.height))

    shadow_mask = mask.filter(ImageFilter.GaussianBlur(1.6 * SS))
    sa = (np.asarray(shadow_mask).astype(np.float32) * 0.42).astype(np.uint8)
    shadow = Image.new("RGBA", mask.size, (0, 0, 0, 0))
    shadow.putalpha(Image.fromarray(sa, "L"))
    shadow = downsample(shadow, (spec.width, spec.height))
    return hand, shadow


def render_boss(radius: float, size: int) -> Image.Image:
    n = size * SS
    dx, dy, r = grid(n, n / 2, n / 2)
    rf = r / SS
    rr = np.maximum(rf / radius, 1e-6)
    nz = np.sqrt(np.clip(1 - rr ** 2, 0, 1))
    nx = (dx / SS) / radius
    ny = (dy / SS) / radius
    diffuse = np.clip(nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2], 0, 1)
    spec = np.clip(nx * HALFV[0] + ny * HALFV[1] + nz * HALFV[2], 0, 1) ** 30
    col = STEEL_EDGE + (STEEL_HI - STEEL_EDGE) * diffuse[..., None] + 255 * 0.6 * spec[..., None]
    ring = (rf > radius * 0.72) & (rf <= radius)
    col[ring] = torus(dx, dy, rf, radius * 0.72, radius)[ring]
    alpha = np.clip((radius - rf) * SS, 0, 255) * 255 / max(SS, 1)
    alpha = np.clip(alpha, 0, 255)
    img = Image.fromarray(to_u8(col), "RGB").convert("RGBA")
    img.putalpha(Image.fromarray(alpha.astype(np.uint8), "L"))
    return downsample(img, (size, size))


# ================================================================ export
def rgb565_bytes(rgb: np.ndarray) -> bytes:
    r = rgb[..., 0].astype(np.uint16) >> 3
    g = rgb[..., 1].astype(np.uint16) >> 2
    b = rgb[..., 2].astype(np.uint16) >> 3
    return ((r << 11) | (g << 5) | b).astype("<u2").tobytes()


def argb8888_bytes(img: Image.Image) -> bytes:
    a = np.asarray(img.convert("RGBA"))
    return a[..., [2, 1, 0, 3]].tobytes()  # LVGL ARGB8888 memory order: B, G, R, A


@dataclass
class Asset:
    name: str
    width: int
    height: int
    fmt: str
    pivot_x: int
    pivot_y: int


def paste_rotated(base: Image.Image, img: Image.Image, pivot, target, deg):
    """Rotate img clockwise by deg around pivot and paste so pivot lands on target."""
    w, h = img.size
    half = int(math.ceil(max(math.hypot(px, py) for px in (pivot[0], w - pivot[0]) for py in (pivot[1], h - pivot[1])))) + 2
    canvas = Image.new("RGBA", (2 * half, 2 * half), (0, 0, 0, 0))
    canvas.paste(img, (half - pivot[0], half - pivot[1]))
    rot = canvas.rotate(-deg, resample=Image.BICUBIC, center=(half, half))
    base.alpha_composite(rot, (int(round(target[0] - half)), int(round(target[1] - half))))


def main():
    OUT_ASSETS.mkdir(parents=True, exist_ok=True)
    OUT_GEN.mkdir(parents=True, exist_ok=True)
    OUT_PREVIEW.mkdir(parents=True, exist_ok=True)
    assets: list[Asset] = []

    def save(name, data: bytes, w, h, fmt, px=0, py=0):
        (OUT_ASSETS / f"{name}.bin").write_bytes(data)
        assets.append(Asset(name, w, h, fmt, px, py))

    dial = render_dial()
    save("dial", rgb565_bytes(dial), SIZE, SIZE, "Rgb565")

    # overlay = the dial around the gear window, transparent inside it
    x0, y0 = int(WIN_C[0]) - OVERLAY_HALF, int(WIN_C[1]) - OVERLAY_HALF
    ov_size = 2 * OVERLAY_HALF
    crop = dial[y0:y0 + ov_size, x0:x0 + ov_size]
    ys, xs = np.mgrid[0:ov_size, 0:ov_size].astype(np.float32)
    rwin = np.hypot(xs + x0 + 0.5 - WIN_C[0], ys + y0 + 0.5 - WIN_C[1])
    alpha = to_u8(np.clip(rwin - (WIN_R - 0.5), 0, 1) * 255)
    overlay = Image.fromarray(np.dstack([crop, alpha]), "RGBA")
    save("gear_overlay", argb8888_bytes(overlay), ov_size, ov_size, "Argb8888")

    gears = layout_gears()
    gear_imgs = {}
    for g in gears:
        img = render_gear(g)
        gear_imgs[g.name] = img
        save(g.name, argb8888_bytes(img), img.width, img.height, "Argb8888", img.width // 2, img.height // 2)
        gx0, gy0 = g.center[0] - img.width / 2, g.center[1] - img.height / 2
        assert x0 <= gx0 and gx0 + img.width <= x0 + ov_size and y0 <= gy0 and gy0 + img.height <= y0 + ov_size, \
            f"{g.name} sticks out of the overlay; increase OVERLAY_HALF"

    hand_imgs = {}
    for spec in HANDS:
        hand, shadow = render_hand(spec)
        hand_imgs[spec.name] = (hand, shadow, spec)
        save(spec.name, argb8888_bytes(hand), spec.width, spec.height, "Argb8888", spec.pivot_x, spec.pivot_y)
        save(spec.name + "_shadow", argb8888_bytes(shadow), spec.width, spec.height, "Argb8888", spec.pivot_x, spec.pivot_y)

    boss = render_boss(9.0, 22)
    save("boss_center", argb8888_bytes(boss), 22, 22, "Argb8888", 11, 11)
    boss_sub = render_boss(3.6, 10)
    save("boss_sub", argb8888_bytes(boss_sub), 10, 10, "Argb8888", 5, 5)

    write_header(assets, gears)

    # ---- preview at 10:09:36 (gears at t = 0)
    prev = Image.fromarray(dial, "RGB").convert("RGBA")
    for g in gears:
        img = gear_imgs[g.name]
        angle = 0.0 if g.driven_by is None else g.phase_deg
        paste_rotated(prev, img, (img.width // 2, img.height // 2), g.center, angle)
    prev.alpha_composite(overlay, (x0, y0))
    h, m, s = 10, 9, 36
    ang_s = s * 6
    ang_m = (m + s / 60) * 6
    ang_h = ((h % 12) + (m + s / 60) / 60) * 30
    for name, ang, center, off in (("hand_second", ang_s, SUB_C, SUB_SHADOW_OFFSET),):
        hand, shadow, spec = hand_imgs[name]
        paste_rotated(prev, shadow, (spec.pivot_x, spec.pivot_y), (center[0] + off[0], center[1] + off[1]), ang)
        paste_rotated(prev, hand, (spec.pivot_x, spec.pivot_y), center, ang)
    prev.alpha_composite(boss_sub, (int(SUB_C[0]) - 5, int(SUB_C[1]) - 5))
    for name, ang in (("hand_hour", ang_h), ("hand_minute", ang_m)):
        hand, shadow, spec = hand_imgs[name]
        paste_rotated(prev, shadow, (spec.pivot_x, spec.pivot_y), (C + SHADOW_OFFSET[0], C + SHADOW_OFFSET[1]), ang)
        paste_rotated(prev, hand, (spec.pivot_x, spec.pivot_y), (C, C), ang)
    prev.alpha_composite(boss, (int(C) - 11, int(C) - 11))
    prev.convert("RGB").save(OUT_PREVIEW / "watch_face_preview.png")
    total = sum((OUT_ASSETS / f"{a.name}.bin").stat().st_size for a in assets)
    print(f"wrote {len(assets)} assets ({total / 1024:.0f} KiB), header and preview")


def write_header(assets: list[Asset], gears: list[GearSpec]):
    lines = [
        "// GENERATED by tools/render_watchface.py - do not edit by hand.",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        "namespace watch_face_assets {",
        "",
        "enum class Format { Rgb565, Argb8888 };",
        "",
        "struct Asset {",
        "    const std::uint8_t* data;",
        "    int width;",
        "    int height;",
        "    Format format;",
        "    int pivot_x;  // rotation centre inside the image",
        "    int pivot_y;",
        "};",
        "",
        "struct Point {",
        "    float x;",
        "    float y;",
        "};",
        "",
        "struct Gear {",
        "    const Asset* asset;",
        "    Point center;      // screen position of the arbor",
        "    int teeth;",
        "    float phase_deg;   // driven = -driver * driver_teeth / teeth + phase",
        "    bool is_driver;",
        "};",
        "",
        "}  // namespace watch_face_assets",
        "",
    ]
    for a in assets:
        lines.append(f'extern "C" const std::uint8_t {a.name}_bin_start[] asm("_binary_{a.name}_bin_start");')
    lines += ["", "namespace watch_face_assets {", ""]
    lines.append(f"inline constexpr int kScreenSize = {SIZE};")
    lines.append(f"inline constexpr Point kCenter{{{C:.1f}f, {C:.1f}f}};")
    lines.append(f"inline constexpr Point kSubDialCenter{{{SUB_C[0]:.1f}f, {SUB_C[1]:.1f}f}};")
    lines.append(f"inline constexpr Point kGearOverlayOrigin{{{WIN_C[0] - OVERLAY_HALF:.1f}f, {WIN_C[1] - OVERLAY_HALF:.1f}f}};")
    lines.append(f"inline constexpr Point kShadowOffset{{{SHADOW_OFFSET[0]}.0f, {SHADOW_OFFSET[1]}.0f}};")
    lines.append(f"inline constexpr Point kSubShadowOffset{{{SUB_SHADOW_OFFSET[0]}.0f, {SUB_SHADOW_OFFSET[1]}.0f}};")
    lines.append("")
    for a in assets:
        ident = "k" + "".join(part.capitalize() for part in a.name.split("_"))
        lines.append(f"inline const Asset {ident}{{{a.name}_bin_start, {a.width}, {a.height}, Format::{a.fmt}, {a.pivot_x}, {a.pivot_y}}};")
    lines.append("")
    lines.append(f"inline constexpr int kDriverGearTeeth = {gears[0].teeth};")
    lines.append("inline const Gear kGears[] = {")
    for g in gears:
        ident = "k" + "".join(part.capitalize() for part in g.name.split("_"))
        lines.append(f"    {{&{ident}, {{{g.center[0]:.2f}f, {g.center[1]:.2f}f}}, {g.teeth}, {g.phase_deg:.3f}f, {'true' if g.driven_by is None else 'false'}}},")
    lines.append("};")
    lines += ["", "}  // namespace watch_face_assets", ""]
    (OUT_GEN / "watch_face_assets.hpp").write_text("\n".join(lines), encoding="utf-8")


if __name__ == "__main__":
    main()
