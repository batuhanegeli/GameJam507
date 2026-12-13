"""
Builds the R (ultimate) skill icon from the E icon so it matches the Q/E style:
keeps the gold frame, gems and runes, turns the green magic into the ultimate's spirit blue, adds the three
orbiting spirits and changes the "[E]" plate to "[R]".
Usage: python make_ult_icon.py <T_HUD_Skill_E.png> <T_HUD_Skill_R.png>
(Export T_HUD_Skill_E from the editor or with Tools/Python/export_hud_textures.py.)
"""
import colorsys
import math
import sys

import png_rgba

CX, CY, DISC_R = 256.0, 250.0, 176.0
# "[E]" letter box (between the brackets) on the bottom plate
LX0, LX1, LY0, LY1 = 241, 271, 434, 474


def clamp(v, a=0.0, b=1.0):
    return a if v < a else b if v > b else v


def get(px, w, x, y):
    o = (y * w + x) * 4
    return [px[o] / 255.0, px[o + 1] / 255.0, px[o + 2] / 255.0, px[o + 3] / 255.0]


def put(px, w, x, y, c):
    o = (y * w + x) * 4
    for i in range(4):
        px[o + i] = int(clamp(c[i]) * 255 + 0.5)


def blend(dst, src, a):
    return [dst[i] * (1 - a) + src[i] * a for i in range(3)] + [max(dst[3], a)]


def recolor_disc(px, w, h):
    """Green magic -> spirit blue, only inside the inner disc (frame gems stay green)."""
    for y in range(h):
        for x in range(w):
            d = math.hypot(x - CX, y - CY)
            if d > DISC_R:
                continue
            r, g, b, a = get(px, w, x, y)
            hh, ss, vv = colorsys.rgb_to_hsv(r, g, b)
            deg = hh * 360
            if 70 < deg < 190 and ss > 0.12:
                k = clamp((ss - 0.12) / 0.25) * clamp((DISC_R - d) / 6)
                nh = ((deg + 52) % 360) / 360.0  # green/teal -> azure
                nr, ng, nb = colorsys.hsv_to_rgb(nh, ss * 0.95, min(1.0, vv * 1.08))
                put(px, w, x, y, [r + (nr - r) * k, g + (ng - g) * k, b + (nb - b) * k, a])


def add_spirits(px, w, h):
    """Three glowing spirit orbs with comet tails around the sword."""
    orbit = 112.0
    for i in range(3):
        ang = math.radians(-60 + i * 120)
        ox, oy = CX + orbit * math.cos(ang), CY + orbit * 0.62 * math.sin(ang)
        # tail: points behind the orb along the orbit
        pts = []
        for s in range(1, 26):
            ta = ang - math.radians(s * 2.4)
            pts.append((CX + orbit * math.cos(ta), CY + orbit * 0.62 * math.sin(ta), 1 - s / 26.0))
        x0, x1 = int(max(0, ox - 90)), int(min(w - 1, ox + 90))
        y0, y1 = int(max(0, oy - 70)), int(min(h - 1, oy + 70))
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                if math.hypot(x - CX, y - CY) > DISC_R - 2:
                    continue
                c = get(px, w, x, y)
                d = math.hypot(x - ox, y - oy)
                halo = math.exp(-(d / 22.0) ** 2) * 0.75
                core = clamp(1.0 - d / 7.5)
                tail = 0.0
                for tx, ty, f in pts:
                    td = math.hypot(x - tx, y - ty)
                    tail = max(tail, math.exp(-(td / (3.5 + 5 * f)) ** 2) * f * 0.55)
                c = blend(c, [0.45, 0.8, 1.0], clamp(halo + tail))
                c = blend(c, [1.0, 1.0, 1.0], core)
                put(px, w, x, y, c)


def sd_box(x, y, x0, y0, x1, y1):
    dx = max(x0 - x, 0, x - x1)
    dy = max(y0 - y, 0, y - y1)
    inside = min(max(x0 - x, x - x1), max(y0 - y, y - y1))
    return math.hypot(dx, dy) if (dx > 0 or dy > 0) else inside


def sd_segment(x, y, ax, ay, bx, by, r):
    px_, py_ = x - ax, y - ay
    vx, vy = bx - ax, by - ay
    t = clamp((px_ * vx + py_ * vy) / (vx * vx + vy * vy))
    return math.hypot(px_ - vx * t, py_ - vy * t) - r


def sd_R(x, y):
    """Serif capital R filling the old E box."""
    stem = sd_box(x, y, 246, 438.5, 251.5, 470)
    top = sd_box(x, y, 242.5, 437.5, 258, 441.5)
    mid = sd_box(x, y, 246, 451.5, 258, 455)
    # bowl: right half of a ring
    bx, by, rr = 257.5, 446.5, 7.5
    ring = abs(math.hypot(x - bx, y - by) - rr) - 2.6
    bowl = ring if x >= bx - 0.5 else 1e9
    leg = sd_segment(x, y, 254.5, 455, 264.5, 469, 2.6)
    foot_l = sd_box(x, y, 242.5, 468, 255, 471)
    foot_r = sd_box(x, y, 261, 468, 269.5, 471)
    return min(stem, top, mid, bowl, leg, foot_l, foot_r)


def replace_letter(px, w):
    # sample the gold gradient of the E stem (per row) before erasing it
    gold = {}
    for y in range(LY0, LY1 + 1):
        best = max((get(px, w, x, y) for x in range(244, 252)), key=lambda c: c[0] + c[1])
        gold[y] = best
    # erase the E: interpolate the plate between the columns left/right of it
    for y in range(LY0, LY1 + 1):
        lc, rc = get(px, w, LX0 - 1, y), get(px, w, LX1 + 1, y)
        for x in range(LX0, LX1 + 1):
            t = (x - LX0 + 1) / (LX1 - LX0 + 2)
            put(px, w, x, y, [lc[i] * (1 - t) + rc[i] * t for i in range(4)])
    # draw the R: dark bevel shadow, then gold with a light top edge
    for y in range(LY0 - 2, LY1 + 3):
        for x in range(LX0 - 2, LX1 + 3):
            d = sd_R(x + 0.5, y + 0.5)
            c = get(px, w, x, y)
            sh = sd_R(x - 0.7, y - 1.0)  # shadow offset down/right
            c = blend(c, [0.08, 0.06, 0.04], clamp(0.6 - sh) * 0.7)
            g = gold.get(min(max(y, LY0), LY1))
            c = blend(c, g[:3], clamp(0.5 - d))
            hi = clamp(0.5 - d) * clamp(1.0 - (sd_R(x + 0.5, y - 0.8) + 1.2))
            c = blend(c, [min(1, g[0] * 1.25), min(1, g[1] * 1.2), min(1, g[2] * 1.1)], hi * 0.5)
            put(px, w, x, y, c)


def main(src, dst):
    w, h, px = png_rgba.read(src)
    assert (w, h) == (512, 512), "expected the 512x512 E icon"
    recolor_disc(px, w, h)
    add_spirits(px, w, h)
    replace_letter(px, w)
    png_rgba.write(dst, w, h, px)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
