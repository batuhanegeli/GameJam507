"""
Synthesizes GDD sound effects (Python standard library only).
Usage: python gen_sfx.py <output_folder>
The generated WAVs are imported under /Game/GDD/Audio by Tools/Python/setup_gdd.py.
"""
import math, random, struct, sys, os, wave

SR = 44100
random.seed(7)
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "wav")
os.makedirs(OUT, exist_ok=True)

def n(sec):
    return int(sec * SR)

def lp(sig, fc_fn):
    """Single-pole low-pass filter; fc_fn(i) -> Hz"""
    y, out = 0.0, []
    for i, x in enumerate(sig):
        fc = fc_fn(i)
        a = 1.0 - math.exp(-2.0 * math.pi * max(fc, 10.0) / SR)
        y += a * (x - y)
        out.append(y)
    return out

def hp(sig, fc):
    a = math.exp(-2.0 * math.pi * fc / SR)
    out, px, py = [], 0.0, 0.0
    for x in sig:
        yv = a * (py + x - px)
        px, py = x, yv
        out.append(yv)
    return out

def noise(cnt):
    return [random.uniform(-1, 1) for _ in range(cnt)]

def env_ad(i, total, attack, decay_pow=2.0):
    t = i / total
    if t < attack:
        return t / attack
    return (1.0 - (t - attack) / (1.0 - attack)) ** decay_pow

def mix(*sigs):
    L = max(len(s) for s in sigs)
    out = [0.0] * L
    for s in sigs:
        for i, v in enumerate(s):
            out[i] += v
    return out

def gain(sig, g):
    return [v * g for v in sig]

def normalize(sig, peak=0.9):
    m = max(1e-9, max(abs(v) for v in sig))
    return [v / m * peak for v in sig]

def fade(sig, fin=0.005, fout=0.02):
    a, b = n(fin), n(fout)
    L = len(sig)
    for i in range(min(a, L)):
        sig[i] *= i / a
    for i in range(min(b, L)):
        sig[L - 1 - i] *= i / b
    return sig

def tone(freq_fn, cnt, shape="sine", phase=0.0):
    out, ph = [], phase
    for i in range(cnt):
        f = freq_fn(i)
        ph += 2 * math.pi * f / SR
        if shape == "sine":
            out.append(math.sin(ph))
        elif shape == "saw":
            out.append(((ph / (2 * math.pi)) % 1.0) * 2 - 1)
        elif shape == "tri":
            p = (ph / (2 * math.pi)) % 1.0
            out.append(4 * abs(p - 0.5) - 1)
    return out

def save(name, sig, peak=0.9, fades=True):
    sig = normalize(sig, peak)
    if fades:
        sig = fade(sig)
    path = os.path.join(OUT, name + ".wav")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, v)) * 32767)) for v in sig))
    print("wrote", path, round(len(sig) / SR, 2), "s")

# --- Sword swing (whoosh): noise, cutoff frequency sweeps up and down
def whoosh(dur, f_lo, f_hi, peak_at=0.45):
    c = n(dur)
    sig = noise(c)
    def fc(i):
        t = i / c
        k = math.exp(-((t - peak_at) ** 2) / 0.03)
        return f_lo + (f_hi - f_lo) * k
    sig = lp(lp(sig, fc), fc)
    sig = hp(sig, 150)
    return [v * math.exp(-((i / c - peak_at) ** 2) / 0.04) for i, v in enumerate(sig)]

save("SFX_Swing", whoosh(0.38, 400, 4200))
save("SFX_HeavySwing", whoosh(0.7, 180, 1800, 0.55))

# --- Hit: transient + body + metallic ring
def hit(dur=0.3, body=170):
    c = n(dur)
    nz = lp(noise(c), lambda i: 3000 * math.exp(-i / (0.02 * SR)) + 200)
    nz = [v * math.exp(-i / (0.03 * SR)) for i, v in enumerate(nz)]
    thump = [math.sin(2 * math.pi * body * i / SR * (1 - 0.3 * i / c)) * math.exp(-i / (0.05 * SR)) for i in range(c)]
    metal = mix(*[[math.sin(2 * math.pi * f * i / SR) * math.exp(-i / (d * SR)) * a for i in range(c)]
                  for f, d, a in ((930, 0.05, 0.3), (1470, 0.04, 0.2), (2210, 0.03, 0.15))])
    return mix(gain(nz, 1.0), gain(thump, 1.1), metal)

save("SFX_Hit", hit())

# --- Shield clang
c = n(0.9)
clang = mix(*[[math.sin(2 * math.pi * f * i / SR) * math.exp(-i / (d * SR)) * a for i in range(c)]
              for f, d, a in ((520, 0.35, 0.6), (1187, 0.25, 0.5), (1873, 0.18, 0.35), (2650, 0.1, 0.25), (3420, 0.06, 0.2))])
clang = mix(clang, gain([v * math.exp(-i / (0.01 * SR)) for i, v in enumerate(noise(c))], 0.6))
save("SFX_Clang", clang)

# --- Ground impact (boom)
def boom(dur, f0, f1, rumble=0.8):
    c = n(dur)
    sweep = tone(lambda i: f1 + (f0 - f1) * math.exp(-i / (0.08 * SR)), c)
    sweep = [v * math.exp(-i / (0.35 * SR)) for i, v in enumerate(sweep)]
    rum = lp(noise(c), lambda i: 900 * math.exp(-i / (0.15 * SR)) + 60)
    rum = [v * math.exp(-i / (0.4 * SR)) * rumble * 3 for i, v in enumerate(rum)]
    crack = [v * math.exp(-i / (0.015 * SR)) for i, v in enumerate(lp(noise(c), lambda i: 5000))]
    return mix(gain(sweep, 1.2), rum, gain(crack, 0.5))

save("SFX_Impact", boom(1.4, 110, 32))
save("SFX_Explosion", mix(boom(1.8, 90, 28, 1.6), gain(whoosh(1.0, 300, 2500, 0.1), 0.3)))

# --- Magic charge (rising, trembling)
c = n(1.1)
ch = mix(tone(lambda i: 180 + 700 * (i / c) ** 1.5, c, "saw"), tone(lambda i: 183 + 705 * (i / c) ** 1.5, c, "saw"))
ch = lp(ch, lambda i: 600 + 3000 * (i / c))
ch = [v * (i / c) * (0.6 + 0.4 * math.sin(2 * math.pi * 14 * i / SR)) for i, v in enumerate(ch)]
save("SFX_MagicCharge", ch, 0.7)

# --- Magic shot (descending zap)
c = n(0.55)
zap = tone(lambda i: 1400 * math.exp(-i / (0.12 * SR)) + 220, c, "saw")
zap = lp(zap, lambda i: 4000 * math.exp(-i / (0.2 * SR)) + 300)
zap = [v * math.exp(-i / (0.18 * SR)) for i, v in enumerate(zap)]
save("SFX_MagicShot", mix(zap, gain(whoosh(0.55, 500, 3500, 0.2), 0.6)))

# --- Teleport (reverse whoosh + sparkle)
c = n(0.7)
rev = list(reversed(whoosh(0.7, 300, 5000, 0.4)))
shimmer = mix(*[[math.sin(2 * math.pi * f * i / SR) * (i / c) ** 2 * 0.15 for i in range(c)] for f in (1760, 2217, 2637)])
save("SFX_Teleport", mix(rev, shimmer))

# --- Roar (low, vibrating saw + noise formant)
c = n(1.9)
gr = tone(lambda i: 72 + 9 * math.sin(2 * math.pi * 5.5 * i / SR) + 25 * math.sin(math.pi * i / c), c, "saw")
gr2 = tone(lambda i: 108 + 11 * math.sin(2 * math.pi * 6.1 * i / SR), c, "saw")
nz = lp(noise(c), lambda i: 700)
body = lp(mix(gr, gain(gr2, 0.6), gain(nz, 0.5)), lambda i: 900 + 500 * math.sin(math.pi * i / c))
body = [v * math.sin(math.pi * min(1.0, i / c * 1.15)) ** 0.6 for i, v in enumerate(body)]
save("SFX_Roar", body)

# --- Whirlwind (wavering continuous whoosh)
c = n(2.6)
wh = lp(noise(c), lambda i: 900 + 1400 * (0.5 + 0.5 * math.sin(2 * math.pi * 3.2 * i / SR)))
wh = hp(wh, 120)
wh = [v * (0.4 + 0.6 * (0.5 + 0.5 * math.sin(2 * math.pi * 3.2 * i / SR))) * min(1, i / (0.2 * SR)) for i, v in enumerate(wh)]
save("SFX_Whirlwind", wh)

# --- Portal hum (loop: whole periods)
c = n(4.0)
hum = mix(tone(lambda i: 110, c), gain(tone(lambda i: 165, c), 0.6), gain(tone(lambda i: 220, c), 0.3),
          [0.12 * math.sin(2 * math.pi * 880 * i / SR) * (0.5 + 0.5 * math.sin(2 * math.pi * 0.5 * i / SR)) for i in range(c)])
hum = [v * (0.8 + 0.2 * math.sin(2 * math.pi * 0.25 * i / SR)) for i, v in enumerate(hum)]
save("SFX_PortalHum", hum, 0.6, fades=False)

# --- Chimes (arpeggio)
def chime(notes, step, dur, decay=0.6, saw_mix=0.0):
    c = n(dur)
    out = [0.0] * c
    for k, f in enumerate(notes):
        st = n(step * k)
        for i in range(st, c):
            t = (i - st) / SR
            v = math.sin(2 * math.pi * f * t) + 0.3 * math.sin(2 * math.pi * f * 2 * t) + 0.15 * math.sin(2 * math.pi * f * 3.01 * t)
            if saw_mix:
                v += saw_mix * ((((f * t) % 1.0) * 2) - 1)
            out[i] += v * math.exp(-t / decay) * min(1.0, t / 0.005)
    return out

save("SFX_PortalOpen", chime([523.25, 659.25, 783.99, 1046.5, 1318.5], 0.12, 2.4, 0.9))
save("SFX_Objective", chime([659.25, 987.77], 0.13, 1.0, 0.45))
victory = chime([392.0, 523.25, 659.25, 783.99, 1046.5], 0.16, 3.5, 1.4, 0.25)
victory = lp(victory, lambda i: 5000)
save("SFX_Victory", victory)

# --- Enemy death (dull thud + armor clatter)
c = n(0.9)
th = [math.sin(2 * math.pi * (80 - 30 * i / c) * i / SR) * math.exp(-i / (0.12 * SR)) for i in range(c)]
rattle = [v * (0.5 + 0.5 * math.sin(2 * math.pi * 23 * i / SR)) * math.exp(-i / (0.25 * SR)) for i, v in enumerate(hp(noise(c), 2000))]
save("SFX_EnemyDeath", mix(gain(th, 1.3), gain(rattle, 0.35)))

# --- Groan (short)
c = n(0.32)
gru = tone(lambda i: 150 - 50 * i / c, c, "saw")
gru = lp(gru, lambda i: 800)
gru = [v * math.sin(math.pi * i / c) for i, v in enumerate(gru)]
save("SFX_Hurt", gru, 0.6)

# --- Boss music (6 s loop: low drone + drums)
c = n(6.0)
drone = mix(tone(lambda i: 55, c, "saw"), gain(tone(lambda i: 82.5, c, "saw"), 0.5), gain(tone(lambda i: 110 * (1 + 0.003 * math.sin(2 * math.pi * 0.5 * i / SR)), c, "saw"), 0.3))
drone = lp(drone, lambda i: 300 + 150 * math.sin(2 * math.pi * (1 / 6.0) * i / SR))
drums = [0.0] * c
for beat in (0.0, 0.75, 1.5, 1.875, 3.0, 3.75, 4.5, 4.875, 5.25):
    st = n(beat)
    big = beat in (0.0, 3.0)
    for i in range(st, min(c, st + n(0.6))):
        t = (i - st) / SR
        drums[i] += math.sin(2 * math.pi * (65 if big else 85) * t * (1 - 0.4 * t)) * math.exp(-t / (0.18 if big else 0.1)) * (1.4 if big else 0.9)
save("SFX_BossTheme", mix(gain(drone, 0.5), drums), 0.75, fades=False)
