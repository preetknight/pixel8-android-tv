#!/usr/bin/env python3
"""
Generates a flagship 1920x1080 60 FPS OLED-black "Google Pixel TV" bootanimation.zip
inspired by Apple TV+ / VisionOS minimalist cinema motion design:
  - Pure #000000 infinite OLED void (zero loading dots, zero hazy background blob, zero bounce)
  - Continuous-curvature superellipse (squircle) satin-titanium glass TV emblem
  - Dual-arc studio light-sculpt reveal + camera rack-focus Play mark
  - Collision-free quintic architectural glide + optical depth-of-field "Google Pixel TV" reveal
  - Exact cap-height optical lockup alignment + angled liquid-glass specular sheen sweep
  - Ultra-calm seamless ambient loop (whisper-slow chamfer rim reflection, pure OLED black)

Usage:
    python3 make_bootanim.py <output_bootanimation.zip> <GoogleSansFlex.ttf> [preview_dir]
    python3 make_bootanim.py --wav-only <output_boot_chime.wav>
"""
import io
import math
import os
import random
import struct
import sys
import wave
import zipfile
from concurrent.futures import ProcessPoolExecutor
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

W, H = 1920, 1080
FPS = 60
N_PART0 = 150  # 2.50s cinema intro (plays once completely)
N_PART1 = 150  # 2.50s ultra-calm seamless ambient loop (zero dots)


def clamp(v: float, lo: float = 0.0, hi: float = 1.0) -> float:
    return lo if v < lo else (hi if v > hi else v)


def smoothstep(t: float) -> float:
    t = clamp(t)
    return t * t * (3.0 - 2.0 * t)


def ease_out_quart(t: float) -> float:
    t = clamp(t)
    return 1.0 - (1.0 - t) ** 4


def ease_out_quint(t: float) -> float:
    t = clamp(t)
    return 1.0 - (1.0 - t) ** 5


def ease_in_out_cubic(t: float) -> float:
    t = clamp(t)
    return 4.0 * (t ** 3) if t < 0.5 else 1.0 - ((-2.0 * t + 2.0) ** 3) / 2.0


def ease_in_out_quart(t: float) -> float:
    t = clamp(t)
    return 8.0 * (t ** 4) if t < 0.5 else 1.0 - ((-2.0 * t + 2.0) ** 4) / 2.0


def lerp(a: float, b: float, t: float) -> float:
    return a + (b - a) * t


def build_squircle_perimeter(hw: float, hh: float, n: float = 4.6, num_samples: int = 320):
    """Return uniformly arc-length parameterized points (x, y, nx, ny, s_norm)
    along a continuous-curvature superellipse |x/hw|^n + |y/hh|^n = 1.
    s_norm = 0 starts at top-center (0, -hh) and proceeds clockwise.
    """
    dense = num_samples * 4
    raw = []
    for i in range(dense):
        th = -math.pi * 0.5 + (i / float(dense)) * 2.0 * math.pi
        c = math.cos(th)
        s = math.sin(th)
        exp = 2.0 / n
        x = hw * (1.0 if c >= 0 else -1.0) * (abs(c) ** exp)
        y = hh * (1.0 if s >= 0 else -1.0) * (abs(s) ** exp)
        raw.append((x, y))

    cum = [0.0]
    for i in range(dense):
        x0, y0 = raw[i]
        x1, y1 = raw[(i + 1) % dense]
        cum.append(cum[-1] + math.hypot(x1 - x0, y1 - y0))
    total_len = cum[-1]

    pts = []
    j = 0
    for k in range(num_samples):
        target = (k / float(num_samples)) * total_len
        while j < dense - 1 and cum[j + 1] < target:
            j += 1
        seg = max(1e-9, cum[j + 1] - cum[j])
        f = (target - cum[j]) / seg
        x0, y0 = raw[j]
        x1, y1 = raw[(j + 1) % dense]
        x = x0 + (x1 - x0) * f
        y = y0 + (y1 - y0) * f
        ang = math.atan2(y / max(1e-6, hh), x / max(1e-6, hw))
        pts.append((x, y, math.cos(ang), math.sin(ang), k / float(num_samples)))
    return pts


def _set_weight(font: ImageFont.FreeTypeFont, weight: int, opsz: int = 72):
    try:
        axes = font.get_variation_axes()
        vals = []
        for ax in axes:
            nm = ax["name"].decode(errors="ignore").lower()
            if "weight" in nm:
                vals.append(max(ax["minimum"], min(ax["maximum"], weight)))
            elif "optical" in nm or nm == "size":
                vals.append(max(ax["minimum"], min(ax["maximum"], opsz)))
            else:
                vals.append(ax["default"])
        font.set_variation_by_axes(vals)
    except Exception:
        pass


_ASSETS = {}


def _make_vertical_gradient_mask(w: int, h: int, top_rgb, bot_rgb) -> Image.Image:
    col = Image.new("RGB", (1, h))
    px = col.load()
    denom = max(1, h - 1)
    for y in range(h):
        u = y / float(denom)
        u = u * u * (3.0 - 2.0 * u)
        px[0, y] = (
            int(top_rgb[0] + (bot_rgb[0] - top_rgb[0]) * u + 0.5),
            int(top_rgb[1] + (bot_rgb[1] - top_rgb[1]) * u + 0.5),
            int(top_rgb[2] + (bot_rgb[2] - top_rgb[2]) * u + 0.5),
        )
    return col.resize((w, h), Image.BILINEAR)


def _init_worker(font_path: str):
    # 3x supersampled "Google Pixel TV" typography for razor-sharp 4K OLED rendering
    # Apple-grade weight & luminance contrast: crisp Medium "Google" + refined Book "Pixel TV"
    scale = 3
    font_google = ImageFont.truetype(font_path, 78 * scale)
    font_pixel = ImageFont.truetype(font_path, 78 * scale)
    _set_weight(font_google, 520, opsz=72)
    _set_weight(font_pixel, 380, opsz=72)

    tmp = ImageDraw.Draw(Image.new("L", (10, 10), 0))
    g_text = "Google"
    p_text = "Pixel TV"
    g_bb = tmp.textbbox((0, 0), g_text, font=font_google)
    p_bb = tmp.textbbox((0, 0), p_text, font=font_pixel)
    cap_bb = tmp.textbbox((0, 0), "TV", font=font_pixel)  # True cap-height bounds (ignores 'g' descender!)

    g_w = g_bb[2] - g_bb[0]
    p_w = p_bb[2] - p_bb[0]
    gap = 22 * scale
    total_tw = g_w + gap + p_w
    ascent_top = min(g_bb[1], p_bb[1])
    descent_bot = max(g_bb[3], p_bb[3])
    total_th = descent_bot - ascent_top

    pad = 36 * scale
    bw = total_tw + pad * 2
    bh = total_th + pad * 2

    # Compute exact optical vertical center of capital letters inside the rendered wordmark image
    cap_mid_hi = (pad - ascent_top) + (cap_bb[1] + cap_bb[3]) * 0.5

    g_mask = Image.new("L", (bw, bh), 0)
    ImageDraw.Draw(g_mask).text((pad - g_bb[0], pad - ascent_top), g_text, font=font_google, fill=255)
    p_mask = Image.new("L", (bw, bh), 0)
    ImageDraw.Draw(p_mask).text((pad + g_w + gap - p_bb[0], pad - ascent_top), p_text, font=font_pixel, fill=255)

    # Luminous studio-lit vertical platinum gradients (balanced & legible from couch distance)
    g_grad = _make_vertical_gradient_mask(bw, bh, (255, 255, 255), (236, 240, 246))
    p_grad = _make_vertical_gradient_mask(bw, bh, (226, 231, 238), (194, 201, 212))

    g_rgba = g_grad.convert("RGBA")
    g_rgba.putalpha(g_mask)
    p_rgba = p_grad.convert("RGBA")
    p_rgba.putalpha(p_mask)

    txt_hi = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
    txt_hi.alpha_composite(g_rgba)
    txt_hi.alpha_composite(p_rgba)
    txt_1x = txt_hi.resize((bw // scale, bh // scale), Image.LANCZOS)

    # Sculpted 3x Play mark (clean ~38px tall optical proportion inside 132x94 squircle)
    tri_sz = 270  # 90px at 1x
    tri_mask = Image.new("L", (tri_sz, tri_sz), 0)
    trd = ImageDraw.Draw(tri_mask)
    cx, cy = tri_sz * 0.525, tri_sz * 0.50
    R = 50.0
    pts = [
        (cx - R * 0.60, cy - R * 0.88),
        (cx - R * 0.60, cy + R * 0.88),
        (cx + R * 0.94, cy),
    ]
    cr = 6.8
    trd.polygon(pts, fill=255)
    for px_i, py_i in pts:
        trd.ellipse((px_i - cr, py_i - cr, px_i + cr, py_i + cr), fill=255)
    trd.line([pts[0], pts[1], pts[2], pts[0]], fill=255, width=max(2, int(cr * 2)))
    tri_grad = _make_vertical_gradient_mask(tri_sz, tri_sz, (255, 255, 255), (220, 226, 236)).convert("RGBA")
    tri_grad.putalpha(tri_mask)
    tri_1x = tri_grad.resize((tri_sz // scale, tri_sz // scale), Image.LANCZOS)

    # Continuous-curvature squircle perimeter at 2x (1x final size: 132x94 px)
    perim_2x = build_squircle_perimeter(132.0, 94.0, n=4.5, num_samples=320)

    # Subtle frosted dark glass interior fill at 2x
    box_w, box_h = 440, 360
    bx, by = box_w * 0.5, box_h * 0.5
    inner_poly = [(bx + x * 0.97, by + y * 0.97) for (x, y, _, _, _) in perim_2x]
    glass_mask = Image.new("L", (box_w, box_h), 0)
    ImageDraw.Draw(glass_mask).polygon(inner_poly, fill=255)
    glass_grad = Image.new("RGBA", (box_w, box_h), (0, 0, 0, 0))
    gp = glass_grad.load()
    y0_g, y1_g = int(by - 94), int(by + 94)
    for y in range(y0_g, y1_g + 1):
        u = (y - y0_g) / float(max(1, y1_g - y0_g))
        a = int(18 * ((1.0 - u) ** 2.2) + 3)
        for x in range(int(bx - 134), int(bx + 134)):
            gp[x, y] = (234, 240, 250, a)
    gr, gg, gb, ga = glass_grad.split()
    ga = ImageChops.multiply(ga, glass_mask)
    glass_2x = Image.merge("RGBA", (gr, gg, gb, ga))

    _ASSETS["txt_1x"] = txt_1x
    _ASSETS["tri_1x"] = tri_1x
    _ASSETS["txt_w"] = total_tw // scale
    _ASSETS["txt_h"] = total_th // scale
    _ASSETS["txt_pad"] = pad // scale
    _ASSETS["txt_cap_mid"] = cap_mid_hi / float(scale)
    _ASSETS["perim_2x"] = perim_2x
    _ASSETS["glass_2x"] = glass_2x


def _circular_dist(a: float, b: float) -> float:
    d = abs((a - b) % 1.0)
    return min(d, 1.0 - d)


def _specular_bevel_color(nx: float, ny: float, s: float, glint_s: float, glint_strength: float,
                          sweep_x_norm: float, px_norm: float, py_norm: float):
    """Brushed satin titanium studio shading + whisper-subtle optical prism refraction."""
    key = clamp(0.5 - 0.5 * (nx * 0.30 + ny * 0.95))
    base_l = 0.70 + 0.26 * (key ** 0.85)
    r = base_l * 246.0
    g = base_l * 249.0
    b = base_l * 255.0

    # Serene slow-gliding chamfer rim reflection
    if glint_strength > 0.001:
        d1 = _circular_dist(s, glint_s)
        g1 = math.exp(-((d1 / 0.085) ** 2))
        d2 = _circular_dist(s, (glint_s + 0.5) % 1.0)
        g2 = 0.26 * math.exp(-((d2 / 0.10) ** 2))
        g_tot = (g1 + g2) * glint_strength

        # Ultra-delicate sapphire/pearl optical prism shoulder on the chamfer glint
        signed = ((s - glint_s + 0.5) % 1.0) - 0.5
        shoulder = math.exp(-((abs(signed) - 0.065) / 0.048) ** 2) * glint_strength
        prism_r = 16.0 * shoulder if signed > 0 else -5.0 * shoulder
        prism_g = 6.0 * shoulder
        prism_b = 24.0 * shoulder if signed <= 0 else 8.0 * shoulder

        r = min(255.0, r + 66.0 * g_tot + prism_r)
        g = min(255.0, g + 68.0 * g_tot + prism_g)
        b = min(255.0, b + 74.0 * g_tot + prism_b)

    # Diagonal cinema light-sweep glint during lockup settle
    if -1.5 <= sweep_x_norm <= 2.5:
        diag_pos = px_norm + py_norm * 0.36
        dist = diag_pos - sweep_x_norm
        beam = math.exp(-((dist / 0.34) ** 2))
        fringe = math.exp(-(((dist - 0.22) / 0.24) ** 2)) - math.exp(-(((dist + 0.22) / 0.24) ** 2))
        r = min(255.0, r + 88.0 * beam + 14.0 * max(0.0, fringe))
        g = min(255.0, g + 92.0 * beam + 10.0 * abs(fringe))
        b = min(255.0, b + 100.0 * beam + 22.0 * max(0.0, -fringe))

    return (int(clamp(r, 0, 255)), int(clamp(g, 0, 255)), int(clamp(b, 0, 255)))


def draw_apple_tv_emblem(canvas: Image.Image, cx: float, cy: float, scale: float,
                         reveal: float, glass_alpha: float,
                         glint_s: float, glint_strength: float,
                         sweep_x_norm: float, bloom_boost: float,
                         play_alpha: float, play_scale: float, play_blur: float):
    """Draw supersampled squircle glass-titanium TV emblem + tight OLED rim bloom + rack-focus Play mark."""
    if reveal <= 0.005:
        return

    box_w, box_h = 440, 360
    bx, by = box_w * 0.5, box_h * 0.5
    perim = _ASSETS["perim_2x"]
    stroke_r = 6.4 * scale

    # 1. Frosted dark glass interior
    if glass_alpha > 0.01:
        g2 = _ASSETS["glass_2x"]
        if abs(scale - 1.0) > 0.002:
            nw = max(2, int(box_w * scale))
            nh = max(2, int(box_h * scale))
            g_sc = g2.resize((nw, nh), Image.LANCZOS)
            g_tmp = Image.new("RGBA", (box_w, box_h), (0, 0, 0, 0))
            g_tmp.paste(g_sc, ((box_w - nw) // 2, (box_h - nh) // 2))
            g2 = g_tmp
        if glass_alpha < 0.999:
            gr, gg, gb, ga = g2.split()
            ga = ga.point(lambda p: int(p * glass_alpha))
            g2 = Image.merge("RGBA", (gr, gg, gb, ga))
        g1 = g2.resize((box_w // 2, box_h // 2), Image.LANCZOS)
        canvas.alpha_composite(g1, (int(cx - box_w // 4), int(cy - box_h // 4)))

    # 2. Mirrored dual-arc specular light-sculpt from top-center & bottom-center
    layer = Image.new("RGBA", (box_w, box_h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    half_span = 0.25 * clamp(reveal)
    tip_fade = 0.045

    for (x, y, nx, ny, s) in perim:
        d_origin = min(_circular_dist(s, 0.0), _circular_dist(s, 0.5))
        if reveal < 0.999 and d_origin > half_span + tip_fade:
            continue

        if reveal >= 0.999:
            a_f = 1.0
            tip_boost = 0.0
        else:
            if d_origin <= half_span:
                a_f = 1.0
            else:
                a_f = 1.0 - smoothstep((d_origin - half_span) / tip_fade)
            tip_boost = math.exp(-(((d_origin - half_span) / 0.025) ** 2)) * (1.0 - smoothstep((reveal - 0.84) / 0.16))

        a_f *= clamp(reveal * 3.2)
        if a_f <= 0.01:
            continue

        px = x * scale
        py = y * scale
        col = _specular_bevel_color(nx, ny, s, glint_s, glint_strength,
                                    sweep_x_norm, x / 132.0, y / 94.0)
        if tip_boost > 0.01:
            col = (
                min(255, int(col[0] + 62 * tip_boost)),
                min(255, int(col[1] + 64 * tip_boost)),
                min(255, int(col[2] + 72 * tip_boost)),
            )

        r_cur = stroke_r * (0.85 + 0.15 * a_f)
        draw.ellipse((bx + px - r_cur, by + py - r_cur, bx + px + r_cur, by + py + r_cur),
                     fill=(col[0], col[1], col[2], int(255 * a_f)))

    # 3. Tight, pure-OLED optical rim bloom hugging the squircle only (keeps rest of screen 0.000-nit black!)
    bloom = layer.filter(ImageFilter.GaussianBlur(radius=18))
    br, bg, bb, ba = bloom.split()
    bloom_gain = (0.20 + 0.10 * bloom_boost) * clamp(reveal)
    ba = ba.point(lambda p: int(p * bloom_gain))
    bloom_1x = Image.merge("RGBA", (br, bg, bb, ba)).resize((box_w // 2, box_h // 2), Image.LANCZOS)
    canvas.alpha_composite(bloom_1x, (int(cx - box_w // 4), int(cy - box_h // 4)))

    badge_1x = layer.resize((box_w // 2, box_h // 2), Image.LANCZOS)
    canvas.alpha_composite(badge_1x, (int(cx - box_w // 4), int(cy - box_h // 4)))

    # 4. Crisp Play mark with optical rack-focus blur + scale settle
    if play_alpha > 0.005 and play_scale > 0.05:
        tri = _ASSETS["tri_1x"]
        nw = max(2, int(tri.width * play_scale * scale))
        nh = max(2, int(tri.height * play_scale * scale))
        tri_s = tri.resize((nw, nh), Image.LANCZOS)
        bpad = 24
        tbox = Image.new("RGBA", (nw + bpad * 2, nh + bpad * 2), (0, 0, 0, 0))
        tbox.paste(tri_s, (bpad, bpad))
        if play_blur > 0.15:
            tbox = tbox.filter(ImageFilter.GaussianBlur(radius=play_blur))
        if play_alpha < 0.999:
            tr, tg, tb, ta = tbox.split()
            ta = ta.point(lambda p: int(p * play_alpha))
            tbox = Image.merge("RGBA", (tr, tg, tb, ta))
        canvas.alpha_composite(tbox, (int(cx - tbox.width * 0.5), int(cy - tbox.height * 0.5)))


def draw_apple_wordmark(canvas: Image.Image, x_left: float, cy: float,
                        reveal: float, clip_left_screen_x: float = 0.0,
                        sweep_pos: float = -1.0):
    """Draw "Google Pixel TV" optically centered by cap-height, with collision-free
    soft aperture unmasking, depth-of-field rack-focus, and angled studio sheen sweep.
    """
    if reveal <= 0.005:
        return
    txt = _ASSETS["txt_1x"]
    tw, th = txt.width, txt.height
    pad = _ASSETS["txt_pad"]
    cap_mid = _ASSETS["txt_cap_mid"]

    p = ease_out_quint(reveal)
    sc = lerp(0.975, 1.0, p)
    drift_x = (1.0 - p) * 14.0
    blur_r = (1.0 - ease_out_quart(clamp(reveal * 1.18))) * 8.5
    alpha_tot = smoothstep(clamp(reveal * 1.35))

    img = txt
    if abs(sc - 1.0) > 0.0008:
        nw = max(2, int(tw * sc))
        nh = max(2, int(th * sc))
        sc_img = txt.resize((nw, nh), Image.LANCZOS)
        tmp = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
        tmp.paste(sc_img, (int((tw - nw) * 0.25), int(cap_mid - cap_mid * sc)))
        img = tmp

    if blur_r > 0.15:
        img = img.filter(ImageFilter.GaussianBlur(radius=blur_r))

    r_c, g_c, b_c, a_c = img.split()

    dest_x = int(x_left - pad + drift_x)
    dest_y = int(cy - cap_mid)  # Exact optical cap-height alignment with squircle center!

    # Combine silky directional light reveal + collision-free left guard (never overlaps gliding badge!)
    need_mask = (reveal < 0.995) or (clip_left_screen_x > dest_x)
    if need_mask:
        mask = Image.new("L", (tw, th), 0)
        md = ImageDraw.Draw(mask)
        prog = ease_out_quart(reveal)
        lead = pad + (tw - pad * 1.5) * prog * 1.25
        feather_r = 210.0
        guard_local = clip_left_screen_x - dest_x
        feather_l = 48.0
        for x in range(tw):
            fr = 1.0 if reveal >= 0.995 else smoothstep((lead - x) / feather_r)
            fl = 1.0 if clip_left_screen_x <= dest_x else smoothstep((x - guard_local) / feather_l)
            v = int(255 * fr * fl * alpha_tot)
            if v > 0:
                md.line([(x, 0), (x, th)], fill=v)
        a_c = ImageChops.multiply(a_c, mask)
    elif alpha_tot < 0.999:
        a_c = a_c.point(lambda v: int(v * alpha_tot))

    composed = Image.merge("RGBA", (r_c, g_c, b_c, a_c))

    # Optional angled (~22 deg) studio specular sheen across wordmark
    if -0.25 <= sweep_pos <= 1.25:
        sheen = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
        sp = sheen.load()
        cx_s = sweep_pos * tw
        band_w = 88.0
        slope = 0.36
        for y in range(th):
            center_x = cx_s + (y - th * 0.5) * slope
            x0 = max(0, int(center_x - band_w))
            x1 = min(tw - 1, int(center_x + band_w))
            for x in range(x0, x1 + 1):
                u = (x - center_x) / band_w
                inten = math.exp(-(u * u) * 3.8)
                a_s = int(90 * inten)
                if a_s > 0:
                    sp[x, y] = (244, 249, 255, a_s)
        sr, sg, sb, sa = sheen.split()
        sa = ImageChops.multiply(sa, a_c)
        composed.alpha_composite(Image.merge("RGBA", (sr, sg, sb, sa)))

    canvas.alpha_composite(composed, (dest_x, dest_y))


def render_frame(task):
    part, idx = task
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 255))

    # Optical dead-center lockup (no dots underneath, pure OLED negative space)
    txt_w = _ASSETS["txt_w"]
    badge_w = 132.0
    lock_gap = 44.0
    total_w = badge_w + lock_gap + txt_w
    lock_left = (W - total_w) * 0.5
    badge_final_cx = lock_left + badge_w * 0.5
    txt_final_x = lock_left + badge_w + lock_gap
    hero_cy = H * 0.50

    if part == 0:
        # Phase 1 (0.00s..0.80s, frames 0..48): Dual-arc light sculpt + rack-focus Play mark at center
        # Phase 2 (0.75s..1.45s, frames 45..87): Crisp architectural glide left (completes cleanly!)
        # Phase 3 (1.10s..1.85s, frames 66..111): Collision-free optical focus-in of "Google Pixel TV" (peaks at 1.30s sub-bass!)
        # Phase 4 (1.28s..2.12s, frames 77..127): Single angled studio specular sheen sweeps emblem -> wordmark
        # Phase 5 (2.00s..2.50s, frames 120..149): Seamless match into part1 frame 0

        glide_p = ease_in_out_cubic((idx - 45) / 42.0)
        badge_cx = lerp(W * 0.5, badge_final_cx, glide_p)
        badge_sc = lerp(1.12, 1.00, glide_p)
        badge_right_edge = badge_cx + (badge_w * 0.5) * badge_sc

        emblem_rev = ease_out_quart((idx - 5) / 43.0)
        glass_a = smoothstep((idx - 22) / 34.0)

        play_t = clamp((idx - 18) / 32.0)
        play_p = ease_out_quint(play_t)
        play_alpha = smoothstep(clamp(play_t * 1.4))
        play_scale = lerp(0.86, 1.00, play_p)
        play_blur = (1.0 - ease_out_quart(play_t)) * 12.0

        # Diagonal specular sheen sweeps emblem (frames 74..102) then wordmark (frames 86..132)
        emblem_sweep = -2.0
        if 74 <= idx <= 104:
            emblem_sweep = lerp(-1.4, 2.2, ease_in_out_quart((idx - 74) / 30.0))

        word_sweep = -1.0
        if 86 <= idx <= 132:
            word_sweep = lerp(-0.18, 1.18, ease_in_out_quart((idx - 86) / 46.0))

        # Subtle luminous bloom pulse right on the 1.30s (frame 78) cinema lockup beat
        bloom_boost = math.exp(-(((idx - 78) / 22.0) ** 2))

        glint_s = (0.88 + (idx - N_PART0) / float(N_PART1)) % 1.0
        glint_str = 0.72 * smoothstep((idx - 115) / 35.0)

        draw_apple_tv_emblem(
            canvas, badge_cx, hero_cy, badge_sc,
            reveal=emblem_rev, glass_alpha=glass_a,
            glint_s=glint_s, glint_strength=glint_str,
            sweep_x_norm=emblem_sweep, bloom_boost=bloom_boost,
            play_alpha=play_alpha, play_scale=play_scale, play_blur=play_blur,
        )

        # Wordmark starts cleanly at frame 66 with dynamic left aperture guard (badge_right_edge + 24px -> ZERO overlap!)
        if idx >= 66:
            wm_rev = clamp((idx - 66) / 46.0)
            clip_x = (badge_right_edge + 20.0) if glide_p < 0.999 else 0.0
            draw_apple_wordmark(canvas, txt_final_x, hero_cy, wm_rev,
                                clip_left_screen_x=clip_x, sweep_pos=word_sweep)

    else:
        # Seamless 150-frame (2.50s) serene ambient loop: pure #000000 OLED void + slow studio chamfer glint
        u = idx / float(N_PART1)
        glint_s = (0.88 + u) % 1.0
        bloom_breath = 0.15 * (0.5 + 0.5 * math.sin(u * 2.0 * math.pi))
        draw_apple_tv_emblem(
            canvas, badge_final_cx, hero_cy, 1.0,
            reveal=1.0, glass_alpha=1.0,
            glint_s=glint_s, glint_strength=0.72,
            sweep_x_norm=-2.0, bloom_boost=bloom_breath,
            play_alpha=1.0, play_scale=1.0, play_blur=0.0,
        )
        draw_apple_wordmark(canvas, txt_final_x, hero_cy, 1.0, clip_left_screen_x=0.0, sweep_pos=-1.0)

    rgb = canvas.convert("RGB")
    buf = io.BytesIO()
    rgb.save(buf, format="PNG", compress_level=6)
    return (part, idx, buf.getvalue())


def generate_chime_wav() -> bytes:
    """Synthesize a clean, modern Apple TV+ / cinema-grade startup sonic logo (48kHz 16-bit stereo):
    - 0.05s..1.28s: Silky stereo filtered air whoosh riser + 2 minimal crystalline spark notes
    - 1.30s: ONE tight, deep chest-hitting cinema sub-bass BOOM (118Hz->52Hz) + clean shimmering chord
    - 1.50s..3.55s: Wide velvety theater tail fading cleanly to digital zero.
    """
    sr = 48000
    dur = 3.55
    n = int(sr * dur)
    sub_l = [0.0] * n
    sub_r = [0.0] * n
    mid_l = [0.0] * n
    mid_r = [0.0] * n

    rng = random.Random(2026)
    b0_l = b1_l = b2_l = 0.0
    b0_r = b1_r = b2_r = 0.0
    lp_l = bp_l = 0.0
    lp_r = bp_r = 0.0
    i_w0 = int(0.05 * sr)
    i_w1 = int(1.42 * sr)
    for i in range(i_w0, i_w1):
        u = (i - i_w0) / float(i_w1 - i_w0)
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

        if u < 0.88:
            p = u / 0.88
            fc = 140.0 + 980.0 * (p * p)
            env = math.sin(p * math.pi * 0.5) ** 1.6
        else:
            p = (u - 0.88) / 0.12
            fc = 1120.0 - 650.0 * p
            env = math.cos(p * math.pi * 0.5) ** 1.5

        f_coeff = min(0.45, 2.0 * math.sin(math.pi * fc / sr))
        q = 0.58
        hp_l = pk_l - lp_l - q * bp_l
        bp_l += f_coeff * hp_l
        lp_l += f_coeff * bp_l
        hp_r = pk_r - lp_r - q * bp_r
        bp_r += f_coeff * hp_r
        lp_r += f_coeff * bp_r

        mid_l[i] += bp_l * env * 0.52
        mid_r[i] += bp_r * env * 0.52

    i_b0 = int(1.29 * sr)
    i_b1 = min(n, int(3.35 * sr))
    ph_sub = 0.0
    ph_pun = 0.0
    two_pi_sr = 2.0 * math.pi / sr
    for i in range(i_b0, i_b1):
        dt = (i - i_b0) / float(sr)
        att = 0.5 - 0.5 * math.cos(math.pi * dt / 0.009) if dt < 0.009 else 1.0
        f_sub = 52.0 + 66.0 * math.exp(-dt / 0.065)
        ph_sub += two_pi_sr * f_sub
        f_pun = 82.0 + 55.0 * math.exp(-dt / 0.028)
        ph_pun += two_pi_sr * f_pun

        env_sub = att * math.exp(-dt / 0.92)
        env_pun = att * math.exp(-dt / 0.13)
        s_val = (math.sin(ph_sub) * 0.82 + math.sin(2.0 * ph_sub) * 0.24) * env_sub
        s_val += math.sin(ph_pun) * 0.42 * env_pun
        sub_l[i] += s_val * 0.72
        sub_r[i] += s_val * 0.72

    def add_crystal(t0: float, freq: float, amp: float, decay: float, pan: float = 0.0,
                    fm_idx: float = 0.75, fm_decay: float = 0.08, detune: float = 0.5):
        i0 = int(t0 * sr)
        i_end = min(n, int((t0 + decay * 5.0) * sr))
        pan_l = math.cos((pan + 1.0) * math.pi / 4.0)
        pan_r = math.sin((pan + 1.0) * math.pi / 4.0)
        wl = two_pi_sr * (freq - detune * 0.5)
        wr = two_pi_sr * (freq + detune * 0.5)
        wm = two_pi_sr * (freq * 2.0)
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

    add_crystal(0.24, 392.00, 0.14, 0.48, pan=-0.30, fm_idx=0.55)
    add_crystal(0.68, 523.25, 0.16, 0.55, pan=+0.28, fm_idx=0.60)
    add_crystal(1.30, 261.63, 0.24, 1.35, pan=-0.15, fm_idx=0.45, fm_decay=0.06)
    add_crystal(1.30, 392.00, 0.22, 1.30, pan=+0.18, fm_idx=0.55, fm_decay=0.07)
    add_crystal(1.31, 587.33, 0.18, 1.25, pan=-0.32, fm_idx=0.70, fm_decay=0.08)
    add_crystal(1.33, 659.25, 0.16, 1.20, pan=+0.34, fm_idx=0.80, fm_decay=0.09)
    add_crystal(1.36, 1046.50, 0.08, 1.05, pan=0.00, fm_idx=0.50, fm_decay=0.05)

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

    rl_lp = rr_lp = 0.0
    out_l = [0.0] * n
    out_r = [0.0] * n
    peak = 1e-6
    for i in range(n):
        rl_lp += 0.22 * (rev_l[i] - rl_lp)
        rr_lp += 0.22 * (rev_r[i] - rr_lp)
        vl = sub_l[i] + mid_l[i] + rl_lp * 0.65
        vr = sub_r[i] + mid_r[i] + rr_lp * 0.65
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
        print(f"Usage: {sys.argv[0]} <out_bootanimation.zip> <GoogleSansFlex.ttf> [preview_dir]")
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
    print(f"Synthesized cinema startup chime: part0/audio.wav ({len(audio_wav)/1024:.1f} KB, 48kHz 16-bit stereo)")

    desc = (
        f"{W} {H} {FPS}\n"
        f"c 1 0 part0 #000000\n"
        f"p 0 0 part1 #000000\n"
    ).encode("ascii")

    if preview_dir:
        os.makedirs(preview_dir, exist_ok=True)
        key_set = {(0, 20), (0, 44), (0, 76), (0, 100), (0, 149)}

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
