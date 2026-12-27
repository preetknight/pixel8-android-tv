#!/usr/bin/env python3
"""
Generates a flagship 1920x1080 60 FPS OLED-black "Google Pixel TV" bootanimation.zip
using authentic Google Sans typography and supersampled anti-aliased rendering.

Usage:
    python3 make_bootanim.py <output_bootanimation.zip> <GoogleSansFlex.ttf> [preview_dir]
"""
import io
import math
import os
import struct
import sys
import wave
import zipfile
from concurrent.futures import ProcessPoolExecutor
from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H = 1920, 1080
FPS = 60
N_PART0 = 135  # 2.25s intro (plays once completely)
N_PART1 = 90   # 1.50s seamless loop (rotating 4-color border glow + breathing Google dots)

# Official Google brand palette
G_COLORS = [
    (66, 133, 244),  # Blue   #4285F4
    (234, 67, 53),   # Red    #EA4335
    (251, 188, 4),   # Yellow #FBBC04
    (52, 168, 83),   # Green  #34A853
]


def clamp(v: float, lo: float = 0.0, hi: float = 1.0) -> float:
    return lo if v < lo else (hi if v > hi else v)


def ease_out_cubic(t: float) -> float:
    t = clamp(t)
    return 1.0 - (1.0 - t) ** 3


def ease_in_out_cubic(t: float) -> float:
    t = clamp(t)
    return 4.0 * t * t * t if t < 0.5 else 1.0 - ((-2.0 * t + 2.0) ** 3) / 2.0


def ease_out_back(t: float, s: float = 1.45) -> float:
    t = clamp(t)
    t1 = t - 1.0
    return 1.0 + (s + 1.0) * (t1 ** 3) + s * (t1 ** 2)


def sample_google_gradient(angle_rad: float):
    """Smooth cyclic 4-color Google gradient around [0, 2*pi)."""
    u = (angle_rad / (2.0 * math.pi)) % 1.0
    pos = u * 4.0
    i0 = int(pos) % 4
    i1 = (i0 + 1) % 4
    f = pos - math.floor(pos)
    # Smoothstep between stops for rich saturated transitions
    f = f * f * (3.0 - 2.0 * f)
    c0, c1 = G_COLORS[i0], G_COLORS[i1]
    return (
        int(c0[0] + (c1[0] - c0[0]) * f + 0.5),
        int(c0[1] + (c1[1] - c0[1]) * f + 0.5),
        int(c0[2] + (c1[2] - c0[2]) * f + 0.5),
    )


def rounded_rect_perimeter_point(t: float, hw: float, hh: float, r: float):
    """Return (x, y) along a rounded rectangle centered at (0,0) for t in [0, 1)."""
    # Straight edges & quarter-circle corner lengths
    sw = max(0.0, 2.0 * (hw - r))
    sh = max(0.0, 2.0 * (hh - r))
    ca = 0.5 * math.pi * r
    segs = [sw, ca, sh, ca, sw, ca, sh, ca]
    total = sum(segs)
    d = (t % 1.0) * total

    # Top edge (left -> right)
    if d < segs[0]:
        return (-hw + r + d, -hh)
    d -= segs[0]
    # Top-right corner
    if d < segs[1]:
        a = -math.pi / 2.0 + (d / ca) * (math.pi / 2.0)
        return (hw - r + r * math.cos(a), -hh + r + r * math.sin(a))
    d -= segs[1]
    # Right edge (top -> bottom)
    if d < segs[2]:
        return (hw, -hh + r + d)
    d -= segs[2]
    # Bottom-right corner
    if d < segs[3]:
        a = (d / ca) * (math.pi / 2.0)
        return (hw - r + r * math.cos(a), hh - r + r * math.sin(a))
    d -= segs[3]
    # Bottom edge (right -> left)
    if d < segs[4]:
        return (hw - r - d, hh)
    d -= segs[4]
    # Bottom-left corner
    if d < segs[5]:
        a = math.pi / 2.0 + (d / ca) * (math.pi / 2.0)
        return (-hw + r + r * math.cos(a), hh - r + r * math.sin(a))
    d -= segs[5]
    # Left edge (bottom -> top)
    if d < segs[6]:
        return (-hw, hh - r - d)
    d -= segs[6]
    # Top-left corner
    a = math.pi + (d / ca) * (math.pi / 2.0)
    return (-hw + r + r * math.cos(a), -hh + r + r * math.sin(a))


# Global worker assets initialized per process
_ASSETS = {}


def _set_weight(font: ImageFont.FreeTypeFont, weight: int):
    try:
        axes = font.get_variation_axes()
        vals = []
        for ax in axes:
            nm = ax["name"].decode(errors="ignore").lower()
            if "weight" in nm:
                vals.append(max(ax["minimum"], min(ax["maximum"], weight)))
            elif "optical" in nm or nm == "size":
                vals.append(min(ax["maximum"], max(ax["minimum"], 72)))
            else:
                vals.append(ax["default"])
        font.set_variation_by_axes(vals)
    except Exception:
        pass


def _init_worker(font_path: str):
    # Pre-render crisp 2x supersampled "Google Pixel TV" text image (white on transparent)
    font_google = ImageFont.truetype(font_path, 168)
    font_pixel = ImageFont.truetype(font_path, 168)
    _set_weight(font_google, 540)  # Authentic Google Sans Medium for "Google"
    _set_weight(font_pixel, 400)   # Crisp Google Sans Regular for "Pixel TV"

    # Measure text lockup at 2x
    tmp = ImageDraw.Draw(Image.new("RGBA", (10, 10)))
    g_text = "Google"
    p_text = "Pixel TV"
    g_bb = tmp.textbbox((0, 0), g_text, font=font_google)
    p_bb = tmp.textbbox((0, 0), p_text, font=font_pixel)
    g_w = g_bb[2] - g_bb[0]
    p_w = p_bb[2] - p_bb[0]
    gap = 46  # 23px at 1x
    total_tw = g_w + gap + p_w
    ascent_top = min(g_bb[1], p_bb[1])
    descent_bot = max(g_bb[3], p_bb[3])
    total_th = descent_bot - ascent_top

    # Render clean RGBA wordmark at 2x
    pad = 40
    txt_img = Image.new("RGBA", (total_tw + pad * 2, total_th + pad * 2), (0, 0, 0, 0))
    td = ImageDraw.Draw(txt_img)
    td.text((pad - g_bb[0], pad - ascent_top), g_text, font=font_google, fill=(255, 255, 255, 255))
    td.text((pad + g_w + gap - p_bb[0], pad - ascent_top), p_text, font=font_pixel, fill=(224, 227, 231, 255))

    # Downsample wordmark 2x -> 1x with LANCZOS for razor-sharp typography
    txt_1x = txt_img.resize((txt_img.width // 2, txt_img.height // 2), Image.LANCZOS)

    # Pre-render 2x rounded play triangle glyph
    tri_sz = 180
    tri_2x = Image.new("RGBA", (tri_sz, tri_sz), (0, 0, 0, 0))
    trd = ImageDraw.Draw(tri_2x)
    # Equilateral play triangle optically shifted slightly right
    cx, cy = tri_sz * 0.52, tri_sz * 0.50
    R = 46.0
    pts = [
        (cx - R * 0.62, cy - R * 0.90),
        (cx - R * 0.62, cy + R * 0.90),
        (cx + R * 0.95, cy),
    ]
    trd.polygon(pts, fill=(255, 255, 255, 255))
    # Soft corner rounding via slight stroke + circles at vertices
    cr = 7.0
    for px, py in pts:
        trd.ellipse((px - cr, py - cr, px + cr, py + cr), fill=(255, 255, 255, 255))
    # Smooth straight edges connecting rounded vertices
    trd.line([pts[0], pts[1], pts[2], pts[0]], fill=(255, 255, 255, 255), width=int(cr * 2))
    tri_1x = tri_2x.resize((tri_sz // 2, tri_sz // 2), Image.LANCZOS)

    _ASSETS["txt_1x"] = txt_1x
    _ASSETS["tri_1x"] = tri_1x
    _ASSETS["txt_w"] = total_tw // 2
    _ASSETS["txt_h"] = total_th // 2
    _ASSETS["txt_pad"] = pad // 2


def draw_tv_badge(canvas: Image.Image, cx: float, cy: float, scale: float,
                  arc_progress: float, grad_phase: float, glow_alpha: float,
                  play_scale: float, play_alpha: float):
    """Draw supersampled 4-color Google TV rounded-rectangle emblem + glow + play glyph."""
    # Render badge at 2x in a local box (480x380 -> 240x190 at 1x)
    bw, bh = 480, 380
    bx, by = bw / 2.0, bh / 2.0
    hw = 152.0 * scale  # 76px half-width (152px wide at 1x)
    hh = 112.0 * scale  # 56px half-height (112px tall at 1x)
    rad = 38.0 * scale  # 19px corner radius at 1x
    stroke_r = 12.0 * scale  # ~12px stroke thickness at 1x

    layer = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)

    # Sample perimeter in 4 interleaved strokes (each of the 4 colors sweeps smoothly from 0..arc_progress)
    steps = 180
    n_draw = max(1, int(steps * clamp(arc_progress)))
    for i in range(n_draw):
        t = i / float(steps)
        px, py = rounded_rect_perimeter_point(t, hw, hh, rad)
        ang = math.atan2(py, px) + grad_phase
        col = sample_google_gradient(ang)
        # Soft fade at the growing tip during intro
        a = 255
        if arc_progress < 0.999 and i > n_draw - 8:
            a = int(255 * clamp((n_draw - i) / 8.0))
        x0, y0 = bx + px - stroke_r, by + py - stroke_r
        x1, y1 = bx + px + stroke_r, by + py + stroke_r
        draw.ellipse((x0, y0, x1, y1), fill=(col[0], col[1], col[2], a))

    # Subtle ambient OLED glow behind the border
    if glow_alpha > 0.01:
        glow = layer.filter(ImageFilter.GaussianBlur(radius=22))
        r_ch, g_ch, b_ch, a_ch = glow.split()
        a_ch = a_ch.point(lambda p: int(p * 0.34 * glow_alpha))
        glow = Image.merge("RGBA", (r_ch, g_ch, b_ch, a_ch))
        glow_1x = glow.resize((bw // 2, bh // 2), Image.LANCZOS)
        canvas.alpha_composite(glow_1x, (int(cx - bw // 4), int(cy - bh // 4)))

    badge_1x = layer.resize((bw // 2, bh // 2), Image.LANCZOS)
    canvas.alpha_composite(badge_1x, (int(cx - bw // 4), int(cy - bh // 4)))

    # Crisp white rounded Play glyph centered inside emblem
    if play_alpha > 0.01 and play_scale > 0.05:
        tri = _ASSETS["tri_1x"]
        nw = max(2, int(tri.width * play_scale))
        nh = max(2, int(tri.height * play_scale))
        tri_s = tri.resize((nw, nh), Image.LANCZOS)
        if play_alpha < 0.999:
            r_c, g_c, b_c, a_c = tri_s.split()
            a_c = a_c.point(lambda p: int(p * play_alpha))
            tri_s = Image.merge("RGBA", (r_c, g_c, b_c, a_c))
        canvas.alpha_composite(tri_s, (int(cx - nw / 2.0), int(cy - nh / 2.0)))


def draw_soft_dot(canvas: Image.Image, cx: float, cy: float, radius: float, color, alpha: float, glow: float = 0.35):
    if alpha <= 0.01 or radius <= 0.5:
        return
    pad = int(radius * 3.0) + 12
    sz = pad * 2
    img = Image.new("RGBA", (sz, sz), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    a_core = int(255 * clamp(alpha))
    if glow > 0.01:
        g_img = Image.new("RGBA", (sz, sz), (0, 0, 0, 0))
        gd = ImageDraw.Draw(g_img)
        gr = radius * 1.45
        gd.ellipse((pad - gr, pad - gr, pad + gr, pad + gr), fill=(color[0], color[1], color[2], int(255 * glow * alpha)))
        g_img = g_img.filter(ImageFilter.GaussianBlur(radius=max(3.0, radius * 0.65)))
        img.alpha_composite(g_img)
    d.ellipse((pad - radius, pad - radius, pad + radius, pad + radius), fill=(color[0], color[1], color[2], a_core))
    canvas.alpha_composite(img, (int(cx - pad), int(cy - pad)))


def draw_wordmark(canvas: Image.Image, x_left: float, cy: float, reveal: float, sheen_pos: float = -1.0):
    if reveal <= 0.01:
        return
    txt = _ASSETS["txt_1x"]
    tw, th = txt.width, txt.height
    pad = _ASSETS["txt_pad"]

    # Create feathered reveal alpha mask + smooth slide
    slide_x = int((1.0 - ease_out_cubic(reveal)) * 34.0)
    alpha_scale = ease_out_cubic(clamp(reveal * 1.15))

    # Build a crisp copy with horizontal feathered reveal
    r_c, g_c, b_c, a_c = txt.split()
    if reveal < 0.999:
        # Left-to-right smooth reveal mask
        mask = Image.new("L", (tw, th), 0)
        md = ImageDraw.Draw(mask)
        edge = int(pad + (tw - pad) * ease_in_out_cubic(reveal))
        feather = 90
        for x in range(max(0, edge - feather), min(tw, edge + 20)):
            f = clamp((edge - x) / float(feather))
            val = int(255 * f * alpha_scale)
            md.line([(x, 0), (x, th)], fill=val)
        if edge - feather > 0:
            md.rectangle((0, 0, edge - feather, th), fill=int(255 * alpha_scale))
        # Combine with glyph alpha
        a_bytes = bytes((a * m) // 255 for a, m in zip(a_c.tobytes(), mask.tobytes()))
        a_c = Image.frombytes("L", (tw, th), a_bytes)

    # Optional subtle light sheen sweep across the wordmark
    if 0.0 <= sheen_pos <= 1.0:
        sheen_x = int(sheen_pos * tw)
        sw = 95
        sh_img = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
        sd = ImageDraw.Draw(sh_img)
        for dx in range(-sw, sw + 1):
            xx = sheen_x + dx
            if 0 <= xx < tw:
                inten = math.cos((dx / float(sw)) * (math.pi / 2.0)) ** 2
                sd.line([(xx, 0), (xx, th)], fill=(255, 255, 255, int(68 * inten)))
        # Clip sheen to text alpha
        sr, sg, sb, sa = sh_img.split()
        sa_bytes = bytes((a * s) // 255 for a, s in zip(a_c.tobytes(), sa.tobytes()))
        sh_img = Image.merge("RGBA", (sr, sg, sb, Image.frombytes("L", (tw, th), sa_bytes)))
        composed = Image.merge("RGBA", (r_c, g_c, b_c, a_c))
        composed.alpha_composite(sh_img)
    else:
        composed = Image.merge("RGBA", (r_c, g_c, b_c, a_c))

    y_top = int(cy - th / 2.0)
    canvas.alpha_composite(composed, (int(x_left - pad + slide_x), y_top))


def render_frame(task):
    part, idx = task
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 255))

    # Optical layout for final lockup: [TV Badge 152px] + [gap 44px] + [Google Pixel TV ~620px]
    txt_w = _ASSETS["txt_w"]
    badge_w = 152
    lock_gap = 46
    total_w = badge_w + lock_gap + txt_w
    lock_left = (W - total_w) / 2.0
    badge_final_cx = lock_left + badge_w / 2.0
    txt_final_x = lock_left + badge_w + lock_gap
    hero_cy = H * 0.485  # Slight optical lift above mathematical center

    if part == 0:
        t = idx / float(FPS)  # 0.00 .. 2.23s

        # Phase 1 (0.00s .. 0.85s): 4 Google orbs emerge, bounce in wave, and orbit to converge into TV emblem
        if idx < 56:
            p_in = ease_out_cubic(idx / 24.0)
            p_conv = ease_in_out_cubic((idx - 28) / 28.0)
            for k in range(4):
                # Wave horizontal positions around center
                base_dx = (k - 1.5) * 72.0 * p_in
                wave_dy = -math.sin(clamp((idx - k * 3.5) / 22.0) * math.pi) * 34.0 * (1.0 - p_conv)
                # Orbit convergence target onto the 4 corners of the TV emblem!
                target_t = (k * 0.25 + 0.125 + p_conv * 0.25) % 1.0
                tx, ty = rounded_rect_perimeter_point(target_t, 76.0, 56.0, 19.0)
                dx = base_dx * (1.0 - p_conv) + tx * p_conv
                dy = wave_dy * (1.0 - p_conv) + ty * p_conv
                r = (13.0 * ease_out_back(clamp((idx - k * 2.0) / 16.0))) * (1.0 - 0.55 * p_conv)
                alpha = clamp((idx - k * 1.5) / 10.0) * (1.0 - ease_in_out_cubic((idx - 46) / 10.0))
                draw_soft_dot(canvas, W / 2.0 + dx, hero_cy + dy, r, G_COLORS[k], alpha, glow=0.45)

        # Phase 2 (0.65s .. 2.25s): TV emblem traces in at center, pops Play icon, slides left & reveals "Google Pixel TV"
        if idx >= 38:
            arc_p = ease_in_out_cubic((idx - 38) / 34.0)
            slide_p = ease_in_out_cubic((idx - 76) / 34.0)
            cx = (W / 2.0) * (1.0 - slide_p) + badge_final_cx * slide_p
            # Scale starts slightly larger (1.14x) at center hero, settles cleanly to 1.0x in lockup
            sc = 1.14 * (1.0 - slide_p) + 1.00 * slide_p
            play_p = clamp((idx - 56) / 22.0)
            play_sc = ease_out_back(play_p, s=1.35) if play_p > 0 else 0.0
            play_a = ease_out_cubic(play_p)
            # Smoothly land grad_phase at EXACTLY 0.0 at idx == N_PART0 so part0 -> part1 is 100% seamless!
            grad_phase = -((N_PART0 - idx) / float(N_PART1)) * 2.0 * math.pi
            glow_a = ease_out_cubic((idx - 44) / 26.0)
            draw_tv_badge(canvas, cx, hero_cy, sc, arc_p, grad_phase, glow_a, play_sc, play_a)

        # Phase 3 (1.35s .. 2.25s): Reveal "Google Pixel TV" wordmark + single refined light sheen
        if idx >= 82:
            rev = clamp((idx - 82) / 30.0)
            sheen = -1.0
            if 104 <= idx <= 130:
                sheen = (idx - 104) / 26.0
            draw_wordmark(canvas, txt_final_x, hero_cy, rev, sheen_pos=sheen)

        # Phase 4 (1.90s .. 2.25s): Fade in subtle 4-dot minimalist loading wave underneath (matches part1 frame 0!)
        if idx >= 114:
            dot_fade = ease_out_cubic((idx - 114) / 21.0)
            for k in range(4):
                phase = ((idx - N_PART0) / float(N_PART1)) * 2.0 * math.pi - k * 0.65
                dy = math.sin(phase) * 4.5
                a = (0.55 + 0.45 * (0.5 + 0.5 * math.sin(phase))) * dot_fade
                draw_soft_dot(canvas, W / 2.0 + (k - 1.5) * 28.0, hero_cy + 126.0 + dy, 4.5, G_COLORS[k], a, glow=0.25)

    else:
        # Seamless 90-frame (1.50s) ambient loop: full 360-deg border gradient sweep + gentle 4-dot wave
        u = idx / float(N_PART1)  # 0 .. 89/90
        grad_phase = u * 2.0 * math.pi
        draw_tv_badge(canvas, badge_final_cx, hero_cy, 1.0, 1.0, grad_phase, 1.0, 1.0, 1.0)
        draw_wordmark(canvas, txt_final_x, hero_cy, 1.0, sheen_pos=-1.0)
        for k in range(4):
            phase = u * 2.0 * math.pi - k * 0.65
            dy = math.sin(phase) * 4.5
            a = 0.55 + 0.45 * (0.5 + 0.5 * math.sin(phase))
            draw_soft_dot(canvas, W / 2.0 + (k - 1.5) * 28.0, hero_cy + 126.0 + dy, 4.5, G_COLORS[k], a, glow=0.25)

    # Convert to RGB on pure #000000 OLED black & encode compact PNG
    rgb = canvas.convert("RGB")
    buf = io.BytesIO()
    rgb.save(buf, format="PNG", compress_level=6)
    return (part, idx, buf.getvalue())


def generate_chime_wav() -> bytes:
    """Synthesize a clean, modern Amazon Prime / cinema-grade startup sonic logo (48kHz 16-bit stereo):
    - 0.05s..1.28s: Silky stereo filtered air whoosh riser + 2 minimal crystalline spark notes
    - 1.30s: ONE tight, deep chest-hitting cinema sub-bass BOOM (115Hz->48Hz) + clean scooped-mid shimmering chord
    - 1.50s..3.50s: Wide velvety theater tail fading cleanly to digital zero.
    """
    import random
    sr = 48000
    dur = 3.55
    n = int(sr * dur)
    sub_l = [0.0] * n
    sub_r = [0.0] * n
    mid_l = [0.0] * n
    mid_r = [0.0] * n

    # 1. Silky stereo cinema whoosh riser (0.05s -> 1.32s) using deterministic pink-ish noise + sweeping 2-pole SVF bandpass
    rng = random.Random(2026)
    b0_l = b1_l = b2_l = 0.0
    b0_r = b1_r = b2_r = 0.0
    lp_l = bp_l = 0.0
    lp_r = bp_r = 0.0
    i_w0 = int(0.05 * sr)
    i_w1 = int(1.42 * sr)
    for i in range(i_w0, i_w1):
        u = (i - i_w0) / float(i_w1 - i_w0)  # 0..1
        # Smooth white -> pink approx
        wl = rng.uniform(-1.0, 1.0)
        wr = rng.uniform(-1.0, 1.0)
        b0_l = 0.997 * b0_l + wl * 0.029
        b1_l = 0.985 * b1_l + wl * 0.032
        b2_l = 0.950 * b2_l + wl * 0.048
        pk_l = b0_l + b1_l + b2_l + wl * 0.015
        b0_r = 0.997 * b0_r + wr * 0.029
        b1_r = 0.985 * b1_r + wr * 0.032
        b2_r = 0.950 * b2_r + wr * 0.048
        pk_r = b0_r + b1_r + b2_r + wr * 0.015

        # Sweep center frequency smoothly up into 1.28s impact, then soft air release
        if u < 0.88:
            p = u / 0.88
            fc = 140.0 + 980.0 * (p * p)
            env = math.sin(p * math.pi * 0.5) ** 1.6
        else:
            p = (u - 0.88) / 0.12
            fc = 1120.0 - 650.0 * p
            env = math.cos(p * math.pi * 0.5) ** 1.5

        f_coeff = min(0.45, 2.0 * math.sin(math.pi * fc / sr))
        q = 0.58  # Smooth musical Q (airy swoosh, zero whistle)
        hp_l = pk_l - lp_l - q * bp_l
        bp_l += f_coeff * hp_l
        lp_l += f_coeff * bp_l
        hp_r = pk_r - lp_r - q * bp_r
        bp_r += f_coeff * hp_r
        lp_r += f_coeff * bp_r

        mid_l[i] += bp_l * env * 0.52
        mid_r[i] += bp_r * env * 0.52

    # 2. Tight, iconic cinema SUB-BASS BOOM right on "Google Pixel TV" lock (1.29s)
    #    Cleanly separated in 48-115 Hz band (zero muddy 150-260 Hz drone!)
    i_b0 = int(1.29 * sr)
    i_b1 = min(n, int(3.35 * sr))
    ph_sub = 0.0
    ph_pun = 0.0
    two_pi_sr = 2.0 * math.pi / sr
    for i in range(i_b0, i_b1):
        dt = (i - i_b0) / float(sr)
        # Punchy 9ms cinema impact attack + deep resonant sub decay
        att = 0.5 - 0.5 * math.cos(math.pi * dt / 0.009) if dt < 0.009 else 1.0
        # Sub pitch drops from 118 Hz -> 52 Hz smoothly (creates real chest thump!)
        f_sub = 52.0 + 66.0 * math.exp(-dt / 0.065)
        ph_sub += two_pi_sr * f_sub
        # Tight transient click/thump body at 95 Hz (decays fast in 110ms for crisp OLED speaker punch)
        f_pun = 82.0 + 55.0 * math.exp(-dt / 0.028)
        ph_pun += two_pi_sr * f_pun

        env_sub = att * math.exp(-dt / 0.92)
        env_pun = att * math.exp(-dt / 0.13)
        # Pure sub + warm 2nd harmonic (104 Hz) so slim OLED speakers feel the weight too!
        s_val = (math.sin(ph_sub) * 0.82 + math.sin(2.0 * ph_sub) * 0.24) * env_sub
        s_val += math.sin(ph_pun) * 0.42 * env_pun
        sub_l[i] += s_val * 0.72
        sub_r[i] += s_val * 0.72

    # 3. Clean, sparkling FM-glass/harp chime notes (scooped mids -> ultra-clean, zero organ mud!)
    def add_crystal(t0: float, freq: float, amp: float, decay: float, pan: float = 0.0,
                    fm_idx: float = 0.75, fm_decay: float = 0.08, detune: float = 0.5):
        i0 = int(t0 * sr)
        i_end = min(n, int((t0 + decay * 5.0) * sr))
        pan_l = math.cos((pan + 1.0) * math.pi / 4.0)
        pan_r = math.sin((pan + 1.0) * math.pi / 4.0)
        wl = two_pi_sr * (freq - detune * 0.5)
        wr = two_pi_sr * (freq + detune * 0.5)
        wm = two_pi_sr * (freq * 2.0)  # Clean octave FM bell sparkle on attack only
        inv_d = 1.0 / max(1e-4, decay)
        inv_fm = 1.0 / max(1e-4, fm_decay)
        for i in range(max(0, i0), i_end):
            dt = (i - i0) / float(sr)
            att = (dt / 0.006) if dt < 0.006 else 1.0
            env = att * math.exp(-dt * inv_d)
            mod = fm_idx * math.exp(-dt * inv_fm)
            k = i - i0
            sl = math.sin(wl * k + mod * math.sin(wm * k)) * env
            sr_v = math.sin(wr * k + mod * math.sin(wm * k)) * env
            mid_l[i] += sl * amp * pan_l
            mid_r[i] += sr_v * amp * pan_r

    # Subtle rising 2-note anticipation during dot orbit (airy, modern, minimal)
    add_crystal(0.24, 392.00, 0.14, 0.48, pan=-0.30, fm_idx=0.55)  # G4
    add_crystal(0.68, 523.25, 0.16, 0.55, pan=+0.28, fm_idx=0.60)  # C5

    # Sparkling wide stereo resolve chord right on the 1.30s sub-bass BOOM (C-major-9 sparkle!)
    add_crystal(1.30, 261.63, 0.24, 1.35, pan=-0.15, fm_idx=0.45, fm_decay=0.06)  # C4 clean body
    add_crystal(1.30, 392.00, 0.22, 1.30, pan=+0.18, fm_idx=0.55, fm_decay=0.07)  # G4 fifth
    add_crystal(1.31, 587.33, 0.18, 1.25, pan=-0.32, fm_idx=0.70, fm_decay=0.08)  # D5 (9th glow)
    add_crystal(1.33, 659.25, 0.16, 1.20, pan=+0.34, fm_idx=0.80, fm_decay=0.09)  # E5 (bright resolve)
    add_crystal(1.36, 1046.50, 0.08, 1.05, pan=0.00, fm_idx=0.50, fm_decay=0.05)  # C6 delicate halo

    # 4. Wide stereo theater reverb on the mid/chime bus ONLY (keeps sub-bass 100% tight & punchy!)
    rev_l = [0.0] * n
    rev_r = [0.0] * n
    taps = [
        (0.029, 0.20, 0.08), (0.047, 0.08, 0.19),
        (0.073, 0.15, 0.10), (0.113, 0.10, 0.15),
        (0.167, 0.11, 0.08), (0.229, 0.08, 0.11),
        (0.307, 0.06, 0.06), (0.397, 0.04, 0.05),
    ]
    for delay_s, gl, gr in taps:
        d = int(delay_s * sr)
        for i in range(d, n):
            rev_l[i] += mid_l[i - d] * gl + mid_r[i - d] * (gl * 0.40)
            rev_r[i] += mid_r[i - d] * gr + mid_l[i - d] * (gr * 0.40)

    # Combine tight dry sub-bass + shimmering stereo mids + damped hall reverb
    rl_lp = rr_lp = 0.0
    out_l = [0.0] * n
    out_r = [0.0] * n
    peak = 1e-6
    for i in range(n):
        rl_lp += 0.22 * (rev_l[i] - rl_lp)
        rr_lp += 0.22 * (rev_r[i] - rr_lp)
        vl = sub_l[i] + mid_l[i] + rl_lp * 0.65
        vr = sub_r[i] + mid_r[i] + rr_lp * 0.65
        # Soft mastering limiter for punchy cinema glue
        vl = math.tanh(vl * 1.15)
        vr = math.tanh(vr * 1.15)
        if i > n - int(0.35 * sr):
            f = (n - i) / float(int(0.35 * sr))
            f = f * f * (3.0 - 2.0 * f)
            vl *= f
            vr *= f
        out_l[i] = vl
        out_r[i] = vr
        peak = max(peak, abs(vl), abs(vr))

    # Normalize cleanly to -2.5 dBFS (~0.75 full-scale)
    scale = 0.75 / peak
    pcm = bytearray(n * 4)
    for i in range(n):
        sl = max(-32767, min(32767, int(out_l[i] * scale * 32767.0)))
        sr_v = max(-32767, min(32767, int(out_r[i] * scale * 32767.0)))
        struct.pack_into("<hh", pcm, i * 4, sl, sr_v)

    wbuf = io.BytesIO()
    with wave.open(wbuf, "wb") as wf:
        wf.setnchannels(2)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(pcm)
    return wbuf.getvalue()


def main() -> None:
    if len(sys.argv) >= 3 and sys.argv[1] == "--wav-only":
        out_wav = sys.argv[2]
        audio_wav = generate_chime_wav()
        with open(out_wav, "wb") as wf:
            wf.write(audio_wav)
        print(f"Created {out_wav} ({len(audio_wav)/1024:.1f} KB, 48kHz 16-bit stereo)")
        return

    if len(sys.argv) < 3:
        print(f"Usage: {sys.argv[0]} <out_bootanimation.zip> <GoogleSans.ttf> [preview_dir]")
        print(f"       {sys.argv[0]} --wav-only <out_boot_chime.wav>")
        sys.exit(1)

    out_zip = sys.argv[1]
    font_path = sys.argv[2]
    preview_dir = sys.argv[3] if len(sys.argv) > 3 else None

    tasks = [(0, i) for i in range(N_PART0)] + [(1, i) for i in range(N_PART1)]
    print(f"Rendering {len(tasks)} frames at {W}x{H} {FPS}fps using {os.path.basename(font_path)}...")

    with ProcessPoolExecutor(initializer=_init_worker, initargs=(font_path,)) as ex:
        results = list(ex.map(render_frame, tasks))

    audio_wav = generate_chime_wav()
    print(f"Synthesized subtle stereo startup chime: part0/audio.wav ({len(audio_wav)/1024:.1f} KB, 48kHz 16-bit stereo)")

    desc = (
        f"{W} {H} {FPS}\n"
        f"c 1 0 part0 #000000\n"
        f"p 0 0 part1 #000000\n"
    ).encode("ascii")

    if preview_dir:
        os.makedirs(preview_dir, exist_ok=True)
        key_set = {(0, 20), (0, 62), (0, 108), (0, 134), (1, 45)}

    with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_STORED) as zf:
        zf.writestr("desc.txt", desc)
        zf.writestr("part0/audio.wav", audio_wav)
        for part, idx, png_bytes in results:
            name = f"part{part}/{idx:05d}.png"
            zf.writestr(name, png_bytes)
            if preview_dir and (part, idx) in key_set:
                with open(os.path.join(preview_dir, f"preview_p{part}_{idx:03d}.png"), "wb") as pf:
                    pf.write(png_bytes)

    sz_mb = os.path.getsize(out_zip) / (1024 * 1024)
    print(f"Created {out_zip} ({sz_mb:.2f} MB, {len(results)} frames + audio.wav, ZIP_STORED)")


if __name__ == "__main__":
    main()
