"""
Draws the HUD potion slot icon (T_HUD_Potion): a dark round slot with a gold ring (matching the Q/E skill icons)
and a red health potion flask. Pure Python (no PIL). Usage: python make_potion_icon.py <out.png>
"""
import math
import struct
import sys
import zlib

N = 128
SS = 4  # supersampling per axis


def clamp(x, a=0.0, b=1.0):
    return a if x < a else b if x > b else x


def sd_circle(x, y, cx, cy, r):
    return math.hypot(x - cx, y - cy) - r


def sd_box(x, y, cx, cy, hw, hh, rad=0.0):
    dx, dy = abs(x - cx) - hw + rad, abs(y - cy) - hh + rad
    return math.hypot(max(dx, 0.0), max(dy, 0.0)) + min(max(dx, dy), 0.0) - rad


def smin(a, b, k):
    h = clamp(0.5 + 0.5 * (b - a) / k)
    return b * (1 - h) + a * h - k * h * (1 - h)


def over(dst, src, a):
    """Alpha-composite src (rgb) with coverage a onto dst (rgba)."""
    r, g, b, da = dst
    oa = a + da * (1 - a)
    if oa <= 0:
        return (0.0, 0.0, 0.0, 0.0)
    return tuple((src[i] * a + dst[i] * da * (1 - a)) / oa for i in range(3)) + (oa,)


def shade(x, y):
    c = N / 2
    px = (0.0, 0.0, 0.0, 0.0)

    # --- slot: dark teal disc + gold ring
    d_disc = sd_circle(x, y, c, c, 58)
    if d_disc < 0:
        t = clamp(math.hypot(x - c, y - c * 0.8) / 70)
        px = over(px, (0.03 + 0.05 * (1 - t), 0.10 + 0.12 * (1 - t), 0.11 + 0.12 * (1 - t)), 0.92)
    ring = abs(sd_circle(x, y, c, c, 58)) - 3.2
    if ring < 0:
        light = 0.75 + 0.25 * (-(y - c) / 60)
        px = over(px, (0.95 * light, 0.74 * light, 0.32 * light), 1.0)
    ring2 = abs(sd_circle(x, y, c, c, 52.5)) - 0.9
    if ring2 < 0:
        px = over(px, (0.55, 0.42, 0.18), 0.8)

    # --- flask
    body_cy, body_r = 76, 24
    d_body = sd_circle(x, y, c, body_cy, body_r)
    d_neck = sd_box(x, y, c, 46, 8, 13, 2)
    d_flask = smin(d_body, d_neck, 6)
    d_glass_in = d_flask + 3.0
    # glass outline
    if d_flask < 0:
        px = over(px, (0.80, 0.86, 0.90), 0.9 if d_glass_in > 0 else 0.0)
        if d_glass_in < 0:
            px = over(px, (0.18, 0.22, 0.26), 0.55)  # empty glass
            liquid_top = 64 + 2.5 * math.sin((x - c) / 7.0)
            if y > liquid_top:
                depth = clamp((y - liquid_top) / 40)
                px = over(px, (0.95 - 0.45 * depth, 0.08 + 0.04 * (1 - depth), 0.10), 0.97)
                # inner glow
                g = clamp(1 - math.hypot(x - c - 6, y - 82) / 22)
                px = over(px, (1.0, 0.35, 0.3), 0.45 * g * g)
            # highlight
            h = sd_circle(x, y, c - 11, body_cy - 7, 6.5)
            if h < 0:
                px = over(px, (1.0, 1.0, 1.0), 0.55 * clamp(-h / 3))
            hs = sd_box(x, y, c - 4, 45, 1.8, 8, 1.5)
            if hs < 0:
                px = over(px, (1.0, 1.0, 1.0), 0.45)
    # cork + lip
    d_lip = sd_box(x, y, c, 34, 11, 3, 2)
    if d_lip < 0:
        px = over(px, (0.85, 0.7, 0.35), 1.0)
    d_cork = sd_box(x, y, c, 27, 7, 5, 2)
    if d_cork < 0:
        px = over(px, (0.55, 0.35, 0.18), 1.0)
    # little heart on the flask
    hx, hy = (x - c) / 9.0, (y - 80) / 9.0
    heart = (hx * hx + hy * hy - 1) ** 3 - hx * hx * (-hy) ** 3
    if heart < 0:
        px = over(px, (1.0, 0.85, 0.85), 0.85)
    return px


def render():
    rows = []
    for py in range(N):
        row = bytearray([0])
        for px_ in range(N):
            acc = [0.0, 0.0, 0.0, 0.0]
            for sy in range(SS):
                for sx in range(SS):
                    r, g, b, a = shade(px_ + (sx + 0.5) / SS, py + (sy + 0.5) / SS)
                    acc[0] += r * a
                    acc[1] += g * a
                    acc[2] += b * a
                    acc[3] += a
            n = SS * SS
            a = acc[3] / n
            col = [acc[i] / acc[3] if acc[3] > 0 else 0.0 for i in range(3)]
            row += bytes(int(clamp(v) * 255 + 0.5) for v in col) + bytes([int(clamp(a) * 255 + 0.5)])
        rows.append(bytes(row))
    return b"".join(rows)


def write_png(path, raw):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", N, N, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)


if __name__ == "__main__":
    write_png(sys.argv[1] if len(sys.argv) > 1 else "T_HUD_Potion.png", render())
