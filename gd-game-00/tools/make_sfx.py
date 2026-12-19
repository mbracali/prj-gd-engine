#!/usr/bin/env python3
"""The Jam! (gd-game-00) menu sound pack: 10 themed sets x (up, down, select, back).
Fully synthesized (Karplus-Strong guitar/bass strings, amp distortion + cabinet filter,
drum synthesis, FM metal pings, short room reverb). 44.1 kHz 16-bit stereo WAV.
Usage: make_sfx.py <out_dir> [demo.wav]"""
import os, sys, wave
import numpy as np
from scipy import signal

SR = 44100
RNG = np.random.default_rng(42)
A2 = 110.0

def t_(d): return np.arange(int(SR * d)) / SR
def note(semis, base=A2): return base * 2 ** (semis / 12)  # semitones above A2
def env_exp(d, tau): return np.exp(-t_(d) / tau)

def pad(x, d):
    n = int(SR * d)
    return np.pad(x, (0, max(0, n - len(x))))[:n]

def mix(*parts):
    n = max(len(p) for p in parts); out = np.zeros(n)
    for p in parts: out[:len(p)] += p
    return out

def at(x, delay):  # shift x by delay seconds
    return np.concatenate([np.zeros(int(SR * delay)), x])

def bp(x, lo, hi, order=2): return signal.sosfilt(signal.butter(order, [lo, hi], "band", fs=SR, output="sos"), x)
def lp(x, f, order=2): return signal.sosfilt(signal.butter(order, f, "low", fs=SR, output="sos"), x)
def hp(x, f, order=2): return signal.sosfilt(signal.butter(order, f, "high", fs=SR, output="sos"), x)

# ---------------------------------------------------------------- instruments
def pluck(freq, d, damp=0.996, bright=0.6, pick=0.0):
    """Karplus-Strong string, vectorised one delay-line block at a time"""
    N = max(2, int(round(SR / freq))); n = int(SR * d)
    y = np.zeros(n + N)
    burst = RNG.uniform(-1, 1, N)
    burst = lp(burst, 800 + 9000 * bright, 1) if bright < 1 else burst
    if pick: burst += pick * np.sin(np.linspace(0, np.pi, N))
    y[:N] = burst
    k = N
    while k < n + N:
        e = min(k + N, n + N)
        prev = y[k - N:e - N]; prev1 = y[k - N - 1:e - N - 1] if k - N - 1 >= 0 else np.concatenate([[0], y[k - N:e - N - 1]])
        y[k:e] = damp * 0.5 * (prev + prev1)
        k = e
    return y[N:]

def amp(x, drive=8.0, tone=4500, mute=False):
    """overdrive + 4x12-ish cabinet: pre-emphasis, tanh clip, band-limit"""
    x = hp(x, 90) + 0.6 * bp(x, 600, 1800)
    y = np.tanh(drive * x) / np.tanh(drive)
    y = lp(hp(y, 80), tone, 4)
    if mute: y = lp(y, tone * 0.45, 2)
    return y

def chord(root, intervals, d, strum=0.012, **kw):
    return mix(*[at(pluck(note(root + i), d, **kw), k * strum) for k, i in enumerate(intervals)])

def power(root, d, strum=0.008, drive=9, damp=0.997, mute=False, tone=4500):
    return amp(chord(root, (0, 7, 12), d, strum, damp=damp, bright=0.8), drive, tone, mute)

def bass(freq, d, slap=False):
    y = pluck(freq, d, damp=0.998, bright=0.35 if not slap else 0.9, pick=0.8)
    if slap: y += 0.5 * np.sin(2 * np.pi * freq * 2 * t_(d)) * env_exp(d, 0.04)
    return lp(np.tanh(2.5 * y), 2500 if not slap else 5000)

def kick(d=0.35, f0=150, f1=48):
    t = t_(d); f = f1 + (f0 - f1) * np.exp(-t / 0.03)
    ph = 2 * np.pi * np.cumsum(f) / SR
    return np.sin(ph) * env_exp(d, 0.12) + 0.3 * bp(RNG.uniform(-1, 1, len(t)), 2000, 6000) * env_exp(d, 0.004)

def snare(d=0.3, tone=185):
    t = t_(d)
    body = np.sin(2 * np.pi * tone * t) * env_exp(d, 0.06)
    wires = bp(RNG.uniform(-1, 1, len(t)), 1500, 9000) * env_exp(d, 0.09)
    return 0.6 * body + 0.9 * wires

def hat(d=0.08, closed=True):
    x = hp(RNG.uniform(-1, 1, int(SR * d)), 7000, 4)
    return x * env_exp(d, 0.018 if closed else 0.12)

def tom(f0=140, d=0.4):
    t = t_(d); f = f0 * (0.75 + 0.25 * np.exp(-t / 0.08))
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * env_exp(d, 0.14) + 0.15 * bp(RNG.uniform(-1, 1, len(t)), 300, 3000) * env_exp(d, 0.01)

def rim(d=0.12):
    t = t_(d)
    return (np.sin(2 * np.pi * 1650 * t) + 0.6 * np.sin(2 * np.pi * 820 * t)) * env_exp(d, 0.012) + 0.4 * hp(RNG.uniform(-1, 1, len(t)), 3000) * env_exp(d, 0.006)

def crash(d=1.2, choke=None):
    x = hp(RNG.uniform(-1, 1, int(SR * d)), 4000, 2)
    x = x * env_exp(d, 0.45)
    if choke: x *= np.clip((choke - t_(d)) / 0.03, 0, 1)
    return x

def ping(freq, d=0.5, ratio=1.41, index=2.5, tau=0.18):
    """FM metallic ping (chrome)"""
    t = t_(d); e = env_exp(d, tau)
    return np.sin(2 * np.pi * freq * t + index * e * np.sin(2 * np.pi * freq * ratio * t)) * e

def slide(f0, f1, d, drive=7, tone=4200):
    """distorted string slide (pick slide / whammy dive)"""
    t = t_(d); f = f0 * (f1 / f0) ** (t / d)
    ph = 2 * np.pi * np.cumsum(f) / SR
    saw = 2 * ((ph / (2 * np.pi)) % 1) - 1
    return amp(0.5 * saw * env_exp(d, d * 0.6), drive, tone)

def scrape(d=0.35, up=True):
    """pick scrape: noisy band sweeping along the string"""
    t = t_(d); n = RNG.uniform(-1, 1, len(t))
    f = np.linspace(900, 3500, len(t)) if up else np.linspace(3500, 700, len(t))
    out = np.zeros(len(t)); seg = 512
    for i in range(0, len(t), seg):
        c = f[i]; out[i:i + seg] = bp(n[i:i + seg + 0][:seg], c * 0.7, min(c * 1.4, SR / 2 - 100), 1)[:len(out[i:i + seg])]
    return amp(out * np.sin(np.pi * t / d), 6, 6000)

def room(x, size=0.6, wet=0.25, pre=0.01):
    """short reverb: exponentially decaying stereo noise impulse"""
    n = int(SR * size)
    irs = [np.concatenate([np.zeros(int(SR * pre)), RNG.uniform(-1, 1, n) * np.exp(-np.arange(n) / (SR * size / 5))]) for _ in range(2)]
    irs = [lp(ir, 6000) for ir in irs]
    wetL, wetR = (signal.fftconvolve(x, ir)[:len(x) + n] for ir in irs)
    dry = np.pad(x, (0, n))
    g = wet / (np.abs(wetL).max() + 1e-9) * (np.abs(x).max() + 1e-9)
    return np.stack([dry + g * wetL, dry + g * wetR], 1)

def finish(x, d=None, peak=0.89, fade=None, reverb=(0.5, 0.18), rms=None):
    x = x - np.mean(x)
    st = room(x, *reverb) if reverb else np.stack([x, x], 1)
    if d: st = st[:int(SR * d)]
    fade = fade or max(0.02, 0.3 * len(st) / SR)  # long tail fade: no hard stop
    nf = int(SR * fade); st[-nf:] *= (np.linspace(1, 0, nf) ** 2)[:, None]
    st[:64] *= np.linspace(0, 1, 64)[:, None]  # no click at the start
    st = st / (np.abs(st).max() + 1e-9) * peak
    return st

def level(st, target):
    """loudness-match: scale to a target RMS (over the loud part), soft-limit peaks at -0.5 dBFS"""
    e = np.sqrt((st ** 2).mean(1)); loud = e[e > e.max() * 0.1]
    g = target / (np.sqrt((loud ** 2).mean()) + 1e-9)
    y = st * g
    return 0.944 * np.tanh(y / 0.944) if np.abs(y).max() > 0.944 else y

# ---------------------------------------------------------------- the 10 sets
# Each set: up / down (short, ~60-180 ms of body), select (confirm, ~0.4-0.9 s), back (~0.25-0.5 s).
def set_power_chord():      # 01: palm-muted chugs, power-chord stab, dive back
    return {"up": finish(power(10, 0.16, mute=True, drive=10)[:int(SR * 0.16)] * env_exp(0.16, 0.05), 0.22),
            "down": finish(power(5, 0.16, mute=True, drive=10)[:int(SR * 0.16)] * env_exp(0.16, 0.05), 0.22),
            "select": finish(power(7, 0.9, drive=11), 1.0, reverb=(0.8, 0.22)),
            "back": finish(slide(note(19), note(5), 0.35), 0.45)}

def set_clean_harmonics():  # 02: clean bell-like harmonics
    h = lambda s, d: pluck(note(s + 24), d, damp=0.998, bright=0.9) * 0.9 + 0.3 * np.sin(2 * np.pi * note(s + 36) * t_(d)) * env_exp(d, 0.15)
    return {"up": finish(h(7, 0.3), 0.3), "down": finish(h(2, 0.3), 0.3),
            "select": finish(mix(h(0, 0.9), at(h(7, 0.8), 0.06), at(h(12, 0.7), 0.12)), 1.0, reverb=(1.0, 0.3)),
            "back": finish(mix(h(7, 0.4), at(h(0, 0.4), 0.07)), 0.5)}

def set_drum_kit():         # 03: hats to move, snare+kick+crash to confirm, floor tom back
    return {"up": finish(mix(hat(0.07), 0.3 * rim(0.05)), 0.12, reverb=(0.3, 0.12)),
            "down": finish(mix(hat(0.07), 0.4 * kick(0.08, 120, 70)), 0.14, reverb=(0.3, 0.12)),
            "select": finish(mix(kick(0.5), snare(0.4), 0.5 * crash(1.0)), 1.0, reverb=(0.7, 0.2)),
            "back": finish(mix(tom(150, 0.25), at(tom(105, 0.35), 0.09)), 0.5)}

def set_bass():             # 04: punchy bass notes, slap confirm
    return {"up": finish(bass(note(12, 55), 0.25) * env_exp(0.25, 0.07), 0.25),
            "down": finish(bass(note(7, 55), 0.25) * env_exp(0.25, 0.07), 0.25),
            "select": finish(mix(bass(note(12, 55), 0.7, True), at(bass(note(24, 55), 0.6, True), 0.09)), 0.8),
            "back": finish(mix(bass(note(12, 55), 0.3), at(bass(note(5, 55), 0.4), 0.08)), 0.5)}

def set_pick_scrape():      # 05: pick scrapes and slides
    return {"up": finish(scrape(0.14, True), 0.18), "down": finish(scrape(0.14, False), 0.18),
            "select": finish(mix(scrape(0.22, True), at(power(12, 0.8, drive=12), 0.18)), 1.0, reverb=(0.8, 0.2)),
            "back": finish(scrape(0.35, False) * 1.0, 0.4)}

def set_chrome():           # 06: FM metal pings (matches the chrome/brushed-steel UI)
    return {"up": finish(ping(1568, 0.25, 1.41, 2.0, 0.07), 0.25), "down": finish(ping(1175, 0.25, 1.41, 2.0, 0.07), 0.25),
            "select": finish(mix(ping(1047, 0.9, 1.41, 3, 0.25), at(ping(1568, 0.8, 1.41, 2.5, 0.22), 0.07), 0.4 * at(power(15, 0.7, drive=6), 0.0)), 1.0, reverb=(0.9, 0.3)),
            "back": finish(mix(ping(1319, 0.3, 2.0, 2.5, 0.08), at(ping(880, 0.4, 2.0, 2.5, 0.1), 0.07)), 0.5)}

def set_amp():              # 07: amp switch clicks + hum, feedback swell confirm
    def click(f):
        d = 0.12; t = t_(d)
        return 0.8 * hp(RNG.uniform(-1, 1, len(t)), 2500) * env_exp(d, 0.004) + 0.5 * np.sin(2 * np.pi * f * t) * env_exp(d, 0.05)
    def feedback(d=0.9):
        t = t_(d); f = note(31)
        return amp(0.3 * np.sin(2 * np.pi * f * t) * np.clip(t / 0.35, 0, 1) * env_exp(d, 0.6), 10, 5000)
    return {"up": finish(click(120), 0.14, reverb=None), "down": finish(click(60), 0.14, reverb=None),
            "select": finish(mix(power(7, 0.9, drive=12), 0.8 * feedback()), 1.0, reverb=(0.8, 0.2)),
            "back": finish(mix(click(60), at(0.7 * np.sin(2 * np.pi * 60 * t_(0.3)) * env_exp(0.3, 0.1), 0.02)), 0.35, reverb=None)}

def set_arena():            # 08: big open chords in a large room
    return {"up": finish(amp(pluck(note(19), 0.4, bright=0.8), 5) * env_exp(0.4, 0.1), 0.4, reverb=(1.4, 0.35)),
            "down": finish(amp(pluck(note(14), 0.4, bright=0.8), 5) * env_exp(0.4, 0.1), 0.4, reverb=(1.4, 0.35)),
            "select": finish(mix(amp(chord(0, (0, 7, 12, 16, 19, 24), 1.2, 0.014, damp=0.998, bright=0.85), 6), 0.6 * crash(1.2)), 1.3, reverb=(1.8, 0.4)),
            "back": finish(amp(chord(5, (0, 7, 12), 0.6, 0.02, damp=0.996), 6)[::-1][int(SR * 0.25):] * 0.9, 0.45, reverb=(1.0, 0.25))}

def set_cymbal():           # 09: ride bell / cymbal accents (the pro-drum cymbals)
    def bell(f, d=0.35): return ping(f, d, 2.76, 1.5, 0.12) + 0.3 * hat(d, False)
    return {"up": finish(bell(1760, 0.25), 0.25), "down": finish(bell(1480, 0.25), 0.25),
            "select": finish(mix(crash(1.2), 0.8 * kick(0.4), 0.5 * bell(2093, 0.6)), 1.2, reverb=(0.8, 0.2)),
            "back": finish(crash(0.6, choke=0.18), 0.3)}

def set_ember():            # 10: warm overdrive, octave lick to confirm, bend down back
    def warm(s, d): return amp(pluck(note(s), d, damp=0.997, bright=0.6), 5, 3200)
    def bend(s0, s1, d):
        t = t_(d); f = note(s0) * (note(s1) / note(s0)) ** np.clip(t / (d * 0.6), 0, 1)
        return amp(0.6 * signal.sawtooth(2 * np.pi * np.cumsum(f) / SR) * env_exp(d, d * 0.7), 6, 3000)
    return {"up": finish(warm(14, 0.3) * env_exp(0.3, 0.09), 0.3), "down": finish(warm(9, 0.3) * env_exp(0.3, 0.09), 0.3),
            "select": finish(mix(warm(12, 0.3), at(warm(19, 0.3), 0.08), at(warm(24, 0.8), 0.16)), 1.0, reverb=(0.9, 0.25)),
            "back": finish(bend(14, 12, 0.45), 0.45)}

SETS = {"power_chord": set_power_chord, "clean_harmonics": set_clean_harmonics, "drum_kit": set_drum_kit,
        "bass": set_bass, "pick_scrape": set_pick_scrape, "chrome": set_chrome, "amp": set_amp,
        "arena": set_arena, "cymbal": set_cymbal, "ember": set_ember}
ACTIONS = ("up", "down", "select", "back")
TARGET = {"up": 0.16, "down": 0.16, "select": 0.22, "back": 0.18}  # RMS of the loud part: moves quieter than confirms

def write_wav(path, st):
    d = (np.clip(st, -1, 1) * 32767).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes(d.tobytes())

def main(out, demo=None):
    os.makedirs(out, exist_ok=True)
    seq = []
    for i, (name, fn) in enumerate(SETS.items(), 1):
        sounds = fn()
        sounds = {a: level(v, TARGET[a]) for a, v in sounds.items()}
        for a in ACTIONS:
            write_wav(os.path.join(out, f"gd00_sfx_menu_{i:02d}_{name}_{a}.wav"), sounds[a])
        # demo: up, up, down, select, back for each set, with a gap between sets
        for a, gap in (("up", 0.22), ("up", 0.22), ("down", 0.3), ("select", 0.25), ("back", 0.9)):
            seq.append(sounds[a]); seq.append(np.zeros((int(SR * gap), 2)))
    if demo: write_wav(demo, np.concatenate(seq) * 0.95)

if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)
