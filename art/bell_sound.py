"""The temple bell's sound (zbel.wav), made from scratch: our own sound, not
the game's (owner, 2026-11-27: the bell on the temple top rings).

A struck bronze bell is a sum of decaying partials at the bell's classic
ratios to its hum note (hum 1, prime 2, tierce 2.4, quint 3, nominal 4, and
the upper partials 5.33, 6.67, 8), the upper ones dying away much faster
than the hum, each split into a pair a fraction of a hertz apart so it
beats slowly as real bells do, with a short clank of the clapper at the
start. The hum is 98 Hz (G2): a great bell.

    python3 bell_sound.py OUT.wav [ring|soft|echo|tone0 ... tone4]

writes a 22050 Hz, 16-bit mono WAV, 5.5 s long: the bell rung (zbel.wav);
"soft", rung gently by itself at dawn and dusk (zbes.wav: the clapper's
clank and the bright upper partials much quieter, the whole at under half
the level); "echo", its sound coming back off the fog (zbee.wav: the upper
partials muffled, a slow swell instead of a strike, faint); "tone0" to
"tone4", the great bell tapped at its lip, skirt, waist, shoulder and crown
(zbl0-zbl4.wav: the same bell, its strike note D4, F4, A4, B4 and D5, the
five notes its hidden tunes are played on; owner, 2026-11-27).
"""
import sys
import wave
import numpy as np

RATE = 22050
LENGTH = 5.5
HUM = 98.0
#        ratio, level, decay (s to 1/e), beat (Hz)
PARTIALS = [
    (1.00, 0.55, 3.2, 0.35),
    (2.00, 0.50, 2.2, 0.50),
    (2.40, 0.42, 1.8, 0.70),
    (3.00, 0.26, 1.4, 0.55),
    (4.00, 0.60, 1.5, 0.90),
    (5.33, 0.24, 0.8, 1.10),
    (6.67, 0.18, 0.55, 1.30),
    (8.00, 0.12, 0.40, 1.60),
]


# How loud each is, as the ear hears it (dBA of its loudest 0.3 s; the
# game's own sounds: half between -25 and -18, the loudest -11). The bell was
# "a little quiet" (owner, 2026-12-31): the ring was -21, the tones -23 to
# -18, the soft one -29, the echo -35.
LOUDNESS = {'ring': -15.0, 'soft': -23.0, 'echo': -29.0}
CEILING = 0.94  # (its peak, about -0.5 dB)
MOST = 4.5  # turned up at most this much past that, in dB: more, and the long fade goes flat


TONE_NOTES = [293.66, 349.23, 440.0, 493.88, 587.33]  # D4 F4 A4 B4 D5: the strike notes (the nominal, 4 x the hum)


def loudness(x):
    f = np.maximum(np.fft.rfftfreq(len(x), 1 / RATE), 1.0) ** 2
    a = 1.2589 * 12194**2 * f * f / ((f + 20.6**2) * np.sqrt((f + 107.7**2) * (f + 737.9**2)) * (f + 12194**2))
    c = np.cumsum(np.r_[0, np.fft.irfft(np.fft.rfft(x) * a, len(x)) ** 2])
    k = int(0.3 * RATE)
    return 10 * np.log10(np.max(c[k:] - c[:-k]) / k)


def held(x):
    """x with its peaks held under the ceiling by turning it down smoothly
    around them (over 25 ms), not by clipping them."""
    half = int(0.025 * RATE)
    need = np.minimum(1.0, CEILING / np.maximum(np.abs(x), 1e-9))
    low = np.min(np.lib.stride_tricks.sliding_window_view(np.pad(need, half, constant_values=1.0), 2 * half + 1), axis=1)
    smooth = np.hanning(2 * half + 3)[1:-1]
    return x * np.convolve(np.pad(low, half, mode='edge'), smooth / smooth.sum(), mode='valid')


def at_loudness(x, target):
    gain = 1.0
    for _ in range(12):
        y = held(x * gain)
        gain = min(gain * 10 ** ((target - loudness(y)) / 20), 10 ** (MOST / 20))
    return held(x * gain)


def make(kind='ring', hum=HUM):
    if kind.startswith('tone'):
        return make('ring', TONE_NOTES[int(kind[4:])] / 4.0)
    upper = {'ring': 1.0, 'soft': 0.45, 'echo': 0.2}[kind]
    clank_level = {'ring': 0.35, 'soft': 0.08, 'echo': 0.0}[kind]
    attack_s = {'ring': 0.004, 'soft': 0.01, 'echo': 0.12}[kind]
    t = np.arange(int(RATE * LENGTH)) / RATE
    rng = np.random.default_rng(1998)
    out = np.zeros_like(t)
    for ratio, level, decay, beat in PARTIALS:
        f = hum * ratio
        ph = rng.uniform(0, 2 * np.pi, 2)
        env = np.exp(-t / decay)
        lv = level * (upper if ratio > 3.0 else 1.0)
        out += lv * env * 0.5 * (np.sin(2 * np.pi * f * t + ph[0]) + np.sin(2 * np.pi * (f + beat) * t + ph[1]))
    # the clapper's clank: a few ms of bright noise, softened
    n = int(0.012 * RATE)
    clank = rng.standard_normal(n) * np.exp(-np.arange(n) / (0.003 * RATE))
    clank = np.convolve(clank, np.ones(3) / 3, mode='same')
    out[:n] += clank_level * clank
    # a 4 ms attack (no click) and a fade over the last half second
    a = int(attack_s * RATE)
    out[:a] *= np.linspace(0, 1, a)
    f = int(0.5 * RATE)
    out[-f:] *= np.linspace(1, 0, f) ** 2
    out = at_loudness(out / np.max(np.abs(out)), LOUDNESS[kind])
    return (out * 32767).astype('<i2')


def main():
    data = make(sys.argv[2] if len(sys.argv) > 2 else 'ring')
    with wave.open(sys.argv[1], 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(data.tobytes())
    print('wrote', sys.argv[1], len(data) / RATE, 's')


if __name__ == '__main__':
    main()
