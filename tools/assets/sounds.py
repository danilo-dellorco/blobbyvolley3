"""Synthesised sound effects of the special abilities (engine: sounds/*.wav).

Usage: python -I tools/assets/sounds.py
44.1 kHz, mono, 16 bit, like the other game sounds.
"""
from __future__ import annotations

import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "assets" / "sounds"
RATE = 44100
RNG = np.random.default_rng(3)


def t_axis(seconds: float) -> np.ndarray:
    return np.arange(int(RATE * seconds)) / RATE


def env(t: np.ndarray, attack: float, decay: float) -> np.ndarray:
    """quick attack, exponential decay"""
    a = np.clip(t / max(attack, 1e-4), 0, 1)
    return a * np.exp(-t / decay)


def sweep(t: np.ndarray, f0: float, f1: float) -> np.ndarray:
    """sine whose frequency glides from f0 to f1"""
    f = f0 + (f1 - f0) * t / t[-1]
    return np.sin(2 * np.pi * np.cumsum(f) / RATE)


def lowpass(x: np.ndarray, k: int) -> np.ndarray:
    return np.convolve(x, np.ones(k) / k, mode="same")


def save(name: str, x: np.ndarray, gain: float = 0.8):
    x = x / (np.max(np.abs(x)) + 1e-9) * gain
    data = (x * 32767).astype("<i2").tobytes()
    OUT.mkdir(parents=True, exist_ok=True)
    with wave.open(str(OUT / name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(data)


def ability():
    # activation: a bright rising two-note chime
    t = t_axis(0.35)
    x = sweep(t, 520, 1040) * env(t, 0.005, 0.12)
    t2 = t_axis(0.3)
    y = (np.sin(2 * np.pi * 1560 * t2) + 0.4 * np.sin(2 * np.pi * 3120 * t2)) * env(t2, 0.005, 0.1)
    out = np.zeros(len(t) + int(0.06 * RATE))
    out[:len(x)] += x
    out[int(0.06 * RATE):int(0.06 * RATE) + len(y)] += 0.7 * y
    save("ability.wav", out)


def power():
    # power / spin shot: a noisy whoosh with a low thump
    t = t_axis(0.4)
    noise = lowpass(RNG.standard_normal(len(t)), 6)
    whoosh = noise * np.sin(np.pi * np.clip(t / 0.4, 0, 1)) ** 2
    thump = sweep(t, 180, 60) * env(t, 0.002, 0.07)
    save("power.wav", 0.6 * whoosh + thump)


def shield_save():
    # shield save: a glassy "bling"
    t = t_axis(0.6)
    x = sum(a * np.sin(2 * np.pi * f * t) for f, a in ((1320, 1.0), (1980, 0.5), (2640, 0.3)))
    save("save.wav", x * env(t, 0.002, 0.18))


def block():
    # super wall: a dull block thud
    t = t_axis(0.3)
    body = sweep(t, 140, 70) * env(t, 0.002, 0.06)
    knock = lowpass(RNG.standard_normal(len(t)), 3) * env(t, 0.001, 0.015)
    save("block.wav", body + 0.5 * knock)


def metal():
    # heavy ball hit: a metallic clank (inharmonic partials)
    t = t_axis(0.45)
    x = sum(a * np.sin(2 * np.pi * f * t) * np.exp(-t / d)
            for f, a, d in ((410, 1.0, 0.12), (1130, 0.6, 0.08), (2290, 0.4, 0.05), (3710, 0.25, 0.03)))
    click = RNG.standard_normal(len(t)) * env(t, 0.0005, 0.004)
    save("metal.wav", x + 0.3 * click)


def coin_flip():
    # coin toss: the thumb flicks the coin, a bright ringing "ting"
    t = t_axis(0.7)
    x = sum(a * np.sin(2 * np.pi * f * t) * np.exp(-t / d)
            for f, a, d in ((2350, 1.0, 0.22), (3720, 0.55, 0.14), (5480, 0.3, 0.08), (1180, 0.25, 0.3)))
    flick = lowpass(RNG.standard_normal(len(t)), 2) * env(t, 0.0005, 0.006)
    save("coin_flip.wav", x + 0.6 * flick, gain=0.7)


def coin_land():
    # the coin lands: a short bounce click and a lower, settling ring
    t = t_axis(0.5)
    ring = sum(a * np.sin(2 * np.pi * f * t) * np.exp(-t / d)
               for f, a, d in ((1760, 1.0, 0.12), (2790, 0.5, 0.08), (4100, 0.25, 0.05)))
    out = np.zeros(len(t) + int(0.09 * RATE))
    out[:len(t)] += ring
    out[int(0.09 * RATE):] += 0.45 * ring
    click = lowpass(RNG.standard_normal(len(out)), 3) * env(np.arange(len(out)) / RATE, 0.0005, 0.01)
    save("coin_land.wav", out + 0.5 * click, gain=0.7)


if __name__ == "__main__":
    import sys
    makers = (ability, power, shield_save, block, metal, coin_flip, coin_land)
    only = sys.argv[1:]   # e.g. "coin_flip coin_land": just these
    for make in makers:
        if not only or make.__name__ in only:
            make()
    print("sounds ->", OUT)
