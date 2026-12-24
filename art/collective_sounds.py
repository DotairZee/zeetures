"""The collective's two sounds (creatures/Collective.h), made from scratch:
our own, not the game's, the Borg Norns pack's, or any television show's.

zcbm.wav: one beams away and arrives (about 2 s): a cluster of soft glassy
tones gliding up and down again as the light on the body does, over a breath
of band-passed noise.
zcsh.wav: a shield takes a blow (about 0.6 s): a dull knock, then a low hum
with a slow beat, dying away.

    python3 collective_sounds.py OUTFOLDER

writes 22050 Hz, 16-bit mono WAVs.
"""
import sys
import wave
from pathlib import Path

import numpy as np

RATE = 22050


def save(path, x):
    x = np.clip(x, -1, 1)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((x * 32767).astype("<i2").tobytes())


def breath(n, low, high, rng):
    f = np.fft.rfft(rng.standard_normal(n))
    hz = np.fft.rfftfreq(n, 1 / RATE)
    f[(hz < low) | (hz > high)] = 0
    x = np.fft.irfft(f, n)
    return x / np.abs(x).max()


def beam(rng):
    t = np.arange(int(2.0 * RATE)) / RATE
    swell = np.sin(np.pi * t / t[-1]) ** 1.5
    glide = 1 + 0.35 * np.sin(np.pi * t / t[-1])
    x = np.zeros_like(t)
    for k, hz in enumerate((523.0, 659.0, 831.0, 1175.0, 1480.0)):
        phase = 2 * np.pi * np.cumsum(hz * glide) / RATE
        shimmer = 0.6 + 0.4 * np.sin(2 * np.pi * (5.3 + 1.7 * k) * t + k)
        x += np.sin(phase) * shimmer / (1 + 0.5 * k)
    x = x / np.abs(x).max() + 0.35 * breath(len(t), 1500, 5000, rng)
    return 0.32 * x * swell


def shield(rng):
    t = np.arange(int(0.6 * RATE)) / RATE
    knock = breath(len(t), 80, 500, rng) * np.exp(-t / 0.025)
    hum = (np.sin(2 * np.pi * 147 * t) + 0.6 * np.sin(2 * np.pi * 221 * t) + 0.3 * np.sin(2 * np.pi * 294 * t)) / 1.9
    hum *= (0.7 + 0.3 * np.sin(2 * np.pi * 11 * t)) * np.exp(-t / 0.16) * np.minimum(1, t / 0.01)
    fade = np.minimum(1, (t[-1] - t) / 0.05)
    return (0.45 * knock + 0.4 * hum) * fade


if __name__ == "__main__":
    out = Path(sys.argv[1])
    rng = np.random.default_rng(81)
    save(out / "zcbm.wav", beam(rng))
    save(out / "zcsh.wav", shield(rng))
