#!/usr/bin/env python3
"""Synthesize every sound effect and music loop for Salvage Bay 07 as 16-bit mono WAVs.

Everything here is original and generated from code: no samples, no third-party music.
The SFX follow the browser prototype's Web Audio recipes (tools/index.src.html, `const S`).
Usage: python3 tools/gen_audio.py assets/audio
"""
import numpy as np, wave, os, sys

SR = 22050
OUT = sys.argv[1] if len(sys.argv) > 1 else "assets/audio"
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(7)

def save(name, x, sr=SR):
    x = np.asarray(x, dtype=np.float64)
    peak = np.max(np.abs(x)) or 1.0
    x = x / peak * 0.89
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr)
        w.writeframes((x * 32767).astype("<i2").tobytes())

def t_(d): return np.arange(int(d * SR)) / SR

def osc(kind, f, d):
    """f: scalar or array of instantaneous frequency."""
    n = int(d * SR)
    f = np.broadcast_to(np.asarray(f, dtype=np.float64), (n,))
    ph = np.cumsum(f) / SR
    if kind == "sine": return np.sin(2 * np.pi * ph)
    if kind == "square": return np.where((ph % 1) < 0.5, 1.0, -1.0)
    if kind == "pulse25": return np.where((ph % 1) < 0.25, 1.0, -1.0)
    if kind == "saw": return 2 * (ph % 1) - 1
    if kind == "tri": return 2 * np.abs(2 * (ph % 1) - 1) - 1
    raise ValueError(kind)

def sweep(f0, f1, d):  # exponential ramp like Web Audio
    return f0 * (max(f1, 20) / f0) ** (t_(d) / d)

def expenv(d, a=0.003):
    t = t_(d); e = np.exp(-t / (d / 6.0)); k = int(a * SR)
    if k: e[:k] *= np.linspace(0, 1, k)
    return e

def lowpass(x, fc):
    a = np.exp(-2 * np.pi * fc / SR); y = np.zeros_like(x); s = 0.0
    for i in range(len(x)):
        s = (1 - a) * x[i] + a * s; y[i] = s
    return y

def noise(d, fc):
    return lowpass(rng.uniform(-1, 1, int(d * SR)), fc)

def tn(kind, f0, f1, d, vol=1.0):
    return osc(kind, sweep(f0, f1, d), d) * expenv(d) * vol

def mix(*parts):
    """parts: (delay_s, signal)"""
    n = max(int(dl * SR) + len(s) for dl, s in parts)
    y = np.zeros(n)
    for dl, s in parts:
        i = int(dl * SR); y[i:i + len(s)] += s
    return y

# ---------------- SFX ----------------
SFX = {
    "jump": tn("square", 260, 620, .14),
    "land": noise(.08, 500) * expenv(.08),
    "flail": noise(.2, 2200) * expenv(.2) + tn("saw", 300, 120, .2, .3),
    "clang": mix((0, tn("square", 900, 500, .12)), (0, noise(.12, 4000) * expenv(.12)), (0, tn("sine", 1800, 1700, .3, .4))),
    "zap": mix((0, tn("saw", 1400, 200, .18)), (0, tn("square", 2000, 300, .12, .3))),
    "stun": mix(*[(i * .06, tn("sine", f, f, .08)) for i, f in enumerate([1200, 1500, 1800])]),
    "gob": tn("square", 420, 180, .18),
    "gob2": tn("square", 520, 260, .14) * 0.9,
    "ko": tn("square", 300, 60, .35),
    "crate": mix(*[(i * .07, tn("square", f, f, .11)) for i, f in enumerate([523, 659, 784, 1046, 1318])]),
    "critter": mix((0, tn("sine", 900, 1700, .12)), (.12, tn("sine", 1200, 2200, .1, .7))),
    "cage": mix((0, noise(.35, 1200) * expenv(.35)), (0, tn("square", 200, 80, .25, .5))),
    "hurt": tn("saw", 220, 60, .35),
    "splash": noise(.6, 800) * expenv(.6),
    "siren": mix(*sum([[(i * .7, tn("saw", 500, 900, .35)), (i * .7 + .35, tn("saw", 900, 500, .35))] for i in range(4)], [])),
    "open": mix(*[(i * .12, tn("tri", f, f, .2)) for i, f in enumerate([392, 523, 659, 784])]),
    "roar": tn("saw", 90, 40, 1.2) + noise(1.2, 400) * expenv(1.2),
    "ui": tn("square", 700, 900, .05),
    "uiback": tn("square", 600, 400, .06),
    "tick": tn("square", 1300, 1300, .02),
    "powerdown": osc("saw", sweep(220, 30, 1.6), 1.6) * np.linspace(1, 0, int(1.6 * SR)) + noise(1.6, 300) * np.linspace(.6, 0, int(1.6 * SR)),
    "step": noise(.04, 900) * expenv(.04) * .5,
    "bossdown": mix((0, tn("saw", 160, 30, 1.4)), (0, noise(1.4, 600) * expenv(1.4)), (.3, tn("sine", 80, 40, 1.0))),
    "pause": mix((0, tn("square", 880, 880, .06)), (.07, tn("square", 660, 660, .08))),
}
for k, v in SFX.items():
    save("sfx_" + k, v)

# ---------------- MUSIC ----------------
NOTE = {n: i for i, n in enumerate(["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"])}
def hz(name):
    n, o = name[:-1], int(name[-1]); return 440 * 2 ** ((NOTE[n] + (o + 1) * 12 - 69) / 12)

def note(kind, f, d, vol, a=0.005, r=0.08, vib=0.0, cut=None):
    n = int(d * SR); t = np.arange(n) / SR
    fr = f * (1 + vib * np.sin(2 * np.pi * 5.5 * t) * np.clip(t / 0.25, 0, 1))
    x = osc(kind, fr, d)
    env = np.ones(n); ka = max(1, int(a * SR)); env[:ka] = np.linspace(0, 1, ka)
    kr = min(n, int(r * SR)); env[n - kr:] *= np.linspace(1, 0, kr)
    x = x * env * vol
    return lowpass(x, cut) if cut else x

def drum(kind, vol):
    if kind == "k": d = .22; return (osc("sine", sweep(140, 40, d), d) * expenv(d) * 1.3) * vol
    if kind == "s": d = .16; return (noise(d, 5000) * expenv(d) + osc("tri", 190, d) * expenv(d) * .4) * vol
    if kind == "h": d = .05; x = rng.uniform(-1, 1, int(d * SR)); return (x - lowpass(x, 3000)) * expenv(d) * vol
    raise ValueError

def render(bpm, bars, tracks, drums=None, reverb=0.25):
    beat = 60 / bpm; total = bars * 4 * beat; n = int(total * SR) + SR
    y = np.zeros(n)
    for tr in tracks:
        pos = 0.0
        for item in tr["seq"]:
            nm, beats = item
            d = beats * beat
            if nm != "-":
                for nn in nm.split("+"):
                    s = note(tr["wave"], hz(nn), d * tr.get("gate", .9), tr["vol"], a=tr.get("a", .005), r=tr.get("r", .06), vib=tr.get("vib", 0), cut=tr.get("cut"))
                    i = int(pos * SR); y[i:i + len(s)] += s[: n - i]
            pos += d
    if drums:
        for b in range(bars):
            for step, ch in enumerate(drums[b % len(drums)]):
                if ch == ".": continue
                s = drum(ch, {"k": .7, "s": .45, "h": .22}[ch])
                i = int((b * 4 + step * 0.25) * beat * SR); y[i:i + len(s)] += s[: n - i]
    # cheap room: two feedback combs
    if reverb:
        for dl, g in ((int(.113 * SR), reverb), (int(.171 * SR), reverb * .8)):
            buf = y.copy()
            for i in range(dl, n): buf[i] += buf[i - dl] * g
            y = y * 0.6 + buf * 0.4
    loop = int(total * SR)
    tail = y[loop:]; y = y[:loop]; y[: len(tail)] += tail  # fold the tail into the loop start
    return y

def seq(s, dur=1):
    """'A2 A2 - C3' style string -> list of (note, beats)."""
    out = []
    for tok in s.split():
        if ":" in tok: nm, b = tok.split(":"); out.append((nm, float(b)))
        else: out.append((tok, dur))
    return out

# Title: jaunty mischief theme in D minor, 112 bpm, 8 bars
title = render(112, 8, [
    {"wave": "tri", "vol": .55, "gate": .8, "seq": seq("D2 D3 A2 D3 D2 D3 A2 D3 A#1 A#2 F2 A#2 C2 C3 G2 C3 D2 D3 A2 D3 D2 D3 A2 D3 A#1 A#2 C2 C3 D2:2 A1:2", .5)},
    {"wave": "pulse25", "vol": .22, "gate": .85, "vib": .006, "cut": 5000, "seq": seq(
        "D4:0.5 F4:0.5 A4:1 G4:0.5 F4:0.5 E4:1 F4:0.5 G4:0.5 A4:0.5 A#4:0.5 A4:1 - "
        "D5:0.5 C5:0.5 A4:1 G4:0.5 A4:0.5 F4:1 E4:0.5 F4:0.5 G4:0.5 E4:0.5 D4:2 "
        "D4:0.5 F4:0.5 A4:1 G4:0.5 F4:0.5 E4:1 F4:0.5 G4:0.5 A4:0.5 C5:0.5 D5:1 - "
        "A#4:0.5 A4:0.5 G4:1 E4:0.5 G4:0.5 A4:1 D4:3 -")},
    {"wave": "square", "vol": .07, "gate": .95, "cut": 1800, "seq": seq("D3+F3+A3:4 A#2+D3+F3:2 C3+E3+G3:2 D3+F3+A3:4 A#2+D3+F3:2 C3+E3+G3:2 D3+F3+A3:4 A#2+D3+F3:2 C3+E3+G3:2 A#2+D3+F3:2 A2+C#3+E3:2 D3+F3+A3:4")},
], drums=["k.h.s.h.k.k.s.hh", "k.h.s.h.k.h.s.h."])
save("mus_title", title)

# Bay: sneaky, sparse, E minor, 92 bpm, 16 bars. Plucked bass + glassy lead + low pad.
bay = render(92, 16, [
    {"wave": "tri", "vol": .6, "gate": .55, "seq": seq(
        ("E2 - E2 B1 - E2 G2 F#2 " * 2 + "C2 - C2 G1 - C2 E2 D2 " + "B1 - B1 F#1 - B1 D#2 F#2 ") * 2, .5)},
    {"wave": "square", "vol": .06, "gate": .97, "a": .3, "r": .4, "cut": 900, "seq": seq(
        ("E3+G3+B3:8 C3+E3+G3:4 B2+D#3+F#3:4 ") * 2)},
    {"wave": "sine", "vol": .28, "gate": .7, "vib": .01, "seq": seq(
        "-:4 B4:1 G4:1 E4:2 -:4 F#4:1 G4:1 A4:1 F#4:1 -:4 E5:1.5 D5:0.5 B4:2 -:2 A4:1 G4:0.5 F#4:0.5 D#4:4 "
        "-:4 B4:1 C5:1 B4:1 G4:1 -:4 A4:1 B4:0.5 A4:0.5 G4:2 -:2 G4:1 A4:1 B4:2 E5:2 F#5:1 D#5:1 B4:6")},
], drums=["....h.......h...", "....h.......h.h.", "....h...s...h...", "....h.......h..."], reverb=.35)
save("mus_bay", bay)

# Chase: power cut, the Leshy is down. A minor-ish, 148 bpm, 8 bars, driving.
chase = render(148, 8, [
    {"wave": "saw", "vol": .35, "gate": .7, "cut": 1400, "seq": seq(("A1 A2 " * 4 + "F1 F2 " * 2 + "G1 G2 " * 2) * 2 + ("A1 A2 " * 4 + "D2 D3 " * 2 + "E2 E3 " * 2) * 2, .25)},
    {"wave": "square", "vol": .16, "gate": .6, "cut": 4000, "seq": seq(
        "A4:0.5 A4:0.25 C5:0.25 E5:0.5 D#5:0.5 E5:0.5 C5:0.5 A4:1 F4:0.5 A4:0.5 C5:0.5 F5:0.5 E5:0.5 D5:0.5 B4:1 "
        "A4:0.5 A4:0.25 C5:0.25 E5:0.5 D#5:0.5 E5:0.5 G5:0.5 E5:1 F5:0.5 E5:0.5 D5:0.5 C5:0.5 B4:0.5 G#4:0.5 E4:1 "
        "A4:0.5 A4:0.25 C5:0.25 E5:0.5 D#5:0.5 E5:0.5 C5:0.5 A4:1 D5:0.5 F5:0.5 A5:0.5 F5:0.5 E5:0.5 D5:0.5 C5:1 "
        "B4:0.5 C5:0.5 D5:0.5 E5:0.5 F5:0.5 E5:0.5 D5:0.5 B4:0.5 A4:2 G#4:2")},
    {"wave": "pulse25", "vol": .08, "gate": .5, "seq": seq(("A3+C4+E4 " * 8 + "F3+A3+C4 " * 4 + "G3+B3+D4 " * 4) * 2 + ("A3+C4+E4 " * 8 + "D3+F3+A3 " * 4 + "E3+G#3+B3 " * 4) * 2, .5)},
], drums=["k.h.s.hkk.h.s.h.", "k.h.s.hkk.hks.ss"], reverb=.15)
save("mus_chase", chase)

# Jingles
win = render(120, 2, [
    {"wave": "pulse25", "vol": .3, "gate": .9, "seq": seq("G4:0.5 C5:0.5 E5:0.5 G5:0.5 E5:0.5 G5:1.5 A5:0.5 G5:0.5 F5:0.5 E5:0.5 C5:2", 1)},
    {"wave": "tri", "vol": .5, "gate": .9, "seq": seq("C3:2 C3:1 G2:1 F2:2 C3:2", 1)},
], drums=["k...s...k.k.s...", "k...s...k......."], reverb=.2)
save("mus_win", win)
fail = render(90, 2, [
    {"wave": "square", "vol": .2, "gate": .9, "cut": 2500, "seq": seq("E4:1 D#4:1 D4:1 C#4:5")},
    {"wave": "tri", "vol": .5, "gate": .9, "seq": seq("A2:2 G#2:2 G2:4")},
], reverb=.3)
save("mus_fail", fail)
print("audio written to", OUT)
