#!/usr/bin/env python3
"""Creature voices made from scratch (numpy only): an audition set of ettin
speech syllables and the cries ettins lack, the grendel and ettin versions of
sounds every kind now shares, and nursing sounds for all three kinds (owner,
2026-12-19: "Make an ettin sound set so they are no longer silent ... from
scratch, inspired by what already exists"). The game's own sounds were only
measured to match their character (pitch, formants, length, envelope); no
game audio is read, copied or resynthesized here.

Approach
--------
Every sound is synthesized purely from DSP primitives:
  - A Rosenberg/LF-like glottal pulse source with a sharp closure step
    (giving rich harmonics from f0 up past 2.5 kHz with ~-6 dB/oct tilt
    above 500 Hz), time-varying f0, smoothed jitter, shimmer, very low
    cycle-modulated aspiration noise (so vowels stay >25 dB clean between
    harmonics), irregular low-rate vocal fry / period-doubling, and
    optional tremolo/vibrato.
  - Parallel formant synthesis: four time-varying 2-pole constant-peak-
    gain bandpass resonators (F1..F4) summed with alternating Klatt
    polarity (+F1 - F2 + F3 - F4) at configurable per-formant levels
    (per kind: ettin F1 0, F2 -3, F3 -10, F4 -18 dB; grendel 0, -3, -8, -14 dB), plus a nasal
    pole-zero mode for m/n hums and explicit F2 consonant transitions.
  - Consonant and mouth-sound generators: stop bursts (t, k, p/b, d, ch),
    high-Q tongue clicks (including louder palatal "!" clicks), fricatives
    (sh, rough-AM velar kh/x, vowel-shaped h, fluttered inhale), short
    20-40 ms lip smacks, and 30-60 ms swept wet-suck transients.
  - Post-processing: 4-pole Butterworth low-pass (ettin: corner 4.5 kHz,
    grendel: corner 5 kHz, norn: none), soft-knee limiting, 5 ms
    fade-in/out, and target peak normalization.

All randomness uses a fixed CRC32 seed derived from the sound name, so
every rebuild produces byte-identical WAV files. No external audio files
are ever read or referenced.

Usage
-----
  python3 art/creature_voice.py OUTDIR [NAME ...]
  python3 art/creature_voice.py --previews OUTDIR
  python3 art/creature_voice.py --list
"""

import argparse
import math
import os
import sys
import time
import wave
import zlib

import numpy as np

SR = 22050
TWO_PI = 2.0 * math.pi
EPS = 1e-12

# ---------------------------------------------------------------------------
# Vowel & nasal formant presets (Hz): (F1, F2, F3, F4) and bandwidths (B1..B4)
# ---------------------------------------------------------------------------

ETTIN_VOWELS = {
    "a":  ((650, 1150, 2400, 3400), (75,  85, 130, 210)),
    "o":  ((480,  850, 2350, 3300), (65,  75, 130, 210)),
    "u":  ((360,  750, 2250, 3200), (60,  72, 125, 200)),
    "uh": ((560, 1150, 2400, 3350), (70,  82, 130, 210)),
    "e":  ((480, 1700, 2450, 3450), (65,  90, 135, 210)),
    "i":  ((330, 1900, 2500, 3500), (55,  95, 135, 210)),
    "m":  ((260,  950, 2150, 3100), (55, 120, 160, 240)),
    "n":  ((280, 1350, 2250, 3200), (55, 120, 160, 240)),
    "r":  ((440, 1200, 1700, 3200), (75, 100, 130, 220)),
}

# Grendel growl vowels: rough energy across 0-3 kHz, a/e F2 high (1800-1950 Hz), r lowers F3 ~1600
GRENDEL_VOWELS = {
    "a":  ((700, 1800, 2550, 3550), (85, 110, 150, 230)),
    "o":  ((550,  950, 2400, 3350), (75,  90, 145, 220)),
    "u":  ((400,  800, 2350, 3300), (70,  85, 140, 220)),
    "uh": ((620, 1150, 2450, 3400), (80,  95, 145, 220)),
    "e":  ((560, 1950, 2650, 3600), (75, 115, 150, 230)),
    "m":  ((320, 1050, 2300, 3250), (70, 120, 170, 240)),
    "r":  ((560, 1100, 1600, 3200), (85, 105, 145, 230)),
}

NORN_VOWELS = {
    "m":  ((360, 1400, 2800, 4100), (65, 110, 160, 240)),
    "i":  ((420, 2400, 3300, 4500), (65, 110, 160, 240)),
}

# Default parallel formant levels (dB relative to F1)
ETTIN_F_DB = (0.0, -3.0, -10.0, -18.0)
GRENDEL_F_DB = (0.0, -3.0, -8.0, -14.0)
DEFAULT_F_DB = ETTIN_F_DB


# ---------------------------------------------------------------------------
# Synthesis Toolkit
# ---------------------------------------------------------------------------

def seed_for(name):
    """Return a fixed 32-bit random seed derived purely from a sound name."""
    return zlib.crc32(name.encode("utf-8")) & 0xFFFFFFFF


def make_rng(name, salt=0):
    return np.random.default_rng((seed_for(name) + salt * 1000003) & 0xFFFFFFFF)


def eval_curve(spec, n):
    """Evaluate a scalar or list of (t_norm, value) breakpoints over n samples."""
    if n <= 0:
        return np.zeros(0, dtype=np.float64)
    if isinstance(spec, (int, float)):
        return np.full(n, float(spec), dtype=np.float64)
    pts = sorted(spec, key=lambda p: p[0])
    xs = np.array([float(p[0]) for p in pts], dtype=np.float64)
    ys = np.array([float(p[1]) for p in pts], dtype=np.float64)
    t = np.linspace(0.0, 1.0, n, dtype=np.float64)
    return np.interp(t, xs, ys)


def f2_trans(main_hz, pre=None, post=None, pre_t=0.22, post_t=0.78):
    """Build an F2 breakpoint contour with smooth consonant transitions."""
    pts = []
    if pre is not None:
        pts.append((0.0, float(pre)))
        pts.append((pre_t, float(main_hz)))
    else:
        pts.append((0.0, float(main_hz)))
    if post is not None:
        pts.append((post_t, float(main_hz)))
        pts.append((1.0, float(post)))
    else:
        pts.append((1.0, float(main_hz)))
    return pts


def db_to_lin(db):
    return 10.0 ** (float(db) / 20.0)


def rms_norm(x, target=1.0):
    if x.size == 0:
        return x
    r = float(np.sqrt(np.mean(x * x)))
    if r < EPS:
        return x
    return x * (target / r)


def peak_norm(x, target=1.0):
    if x.size == 0:
        return x
    p = float(np.max(np.abs(x)))
    if p < EPS:
        return x
    return x * (target / p)


def apply_fades(x, fade_in_s=0.004, fade_out_s=0.004, sr=SR):
    """Apply smooth raised-cosine fade-in and fade-out."""
    y = np.array(x, dtype=np.float64, copy=True)
    n = y.size
    if n == 0:
        return y
    ni = min(n, max(0, int(round(fade_in_s * sr))))
    no = min(n, max(0, int(round(fade_out_s * sr))))
    if ni > 0:
        w = 0.5 * (1.0 - np.cos(np.linspace(0.0, math.pi, ni)))
        y[:ni] *= w
    if no > 0:
        w = 0.5 * (1.0 + np.cos(np.linspace(0.0, math.pi, no)))
        y[-no:] *= w
    return y


def one_pole_lp(x, cutoff_hz, sr=SR):
    """Simple 1-pole low-pass filter with scalar cutoff frequency."""
    if x.size == 0 or cutoff_hz >= sr * 0.49:
        return np.array(x, dtype=np.float64, copy=True)
    cutoff_hz = max(10.0, float(cutoff_hz))
    a = math.exp(-TWO_PI * cutoff_hz / sr)
    b = 1.0 - a
    y = np.empty_like(x, dtype=np.float64)
    prev = 0.0
    for i in range(x.size):
        prev = b * float(x[i]) + a * prev
        y[i] = prev
    return y


def biquad_filter(x, b0, b1, b2, a1, a2):
    y = np.empty(x.size, dtype=np.float64)
    x1 = x2 = y1 = y2 = 0.0
    for i in range(x.size):
        xi = float(x[i])
        yi = b0 * xi + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        y[i] = yi
        x2 = x1
        x1 = xi
        y2 = y1
        y1 = yi
    return y


def biquad_lp(x, cutoff_hz, q=0.7071, sr=SR):
    """RBJ 2-pole low-pass filter."""
    if x.size == 0 or cutoff_hz >= sr * 0.48:
        return np.array(x, dtype=np.float64, copy=True)
    w0 = TWO_PI * max(10.0, float(cutoff_hz)) / sr
    cos_w = math.cos(w0)
    alpha = math.sin(w0) / (2.0 * max(0.1, float(q)))
    a0 = 1.0 + alpha
    b0 = ((1.0 - cos_w) * 0.5) / a0
    b1 = (1.0 - cos_w) / a0
    b2 = b0
    a1 = (-2.0 * cos_w) / a0
    a2 = (1.0 - alpha) / a0
    return biquad_filter(x, b0, b1, b2, a1, a2)


def biquad_lp4(x, cutoff_hz, sr=SR):
    """4-pole Butterworth low-pass (two cascaded RBJ 2-pole biquads).

    Down 3 dB at cutoff_hz and 24 dB at 2 * cutoff_hz:
      - cutoff_hz = 3000 -> -24 dB at 6 kHz (ettin)
      - cutoff_hz = 3500 -> -24 dB at 7 kHz (grendel)
    """
    y = biquad_lp(x, cutoff_hz, q=0.541196, sr=sr)
    return biquad_lp(y, cutoff_hz, q=1.306563, sr=sr)


def biquad_hp(x, cutoff_hz, q=0.7071, sr=SR):
    """RBJ 2-pole high-pass filter."""
    if x.size == 0 or cutoff_hz <= 5.0:
        return np.array(x, dtype=np.float64, copy=True)
    w0 = TWO_PI * min(sr * 0.48, max(5.0, float(cutoff_hz))) / sr
    cos_w = math.cos(w0)
    alpha = math.sin(w0) / (2.0 * max(0.1, float(q)))
    a0 = 1.0 + alpha
    b0 = ((1.0 + cos_w) * 0.5) / a0
    b1 = -(1.0 + cos_w) / a0
    b2 = b0
    a1 = (-2.0 * cos_w) / a0
    a2 = (1.0 - alpha) / a0
    return biquad_filter(x, b0, b1, b2, a1, a2)


def bandpass_tv(x, freq_arr, q_arr, sr=SR):
    """Time-varying constant-0-dB-peak-gain 2-pole bandpass resonator."""
    n = x.size
    y = np.empty(n, dtype=np.float64)
    x1 = x2 = y1 = y2 = 0.0
    two_pi_sr = TWO_PI / sr
    nyq_lim = sr * 0.47
    for i in range(n):
        f = float(freq_arr[i])
        if f < 40.0:
            f = 40.0
        elif f > nyq_lim:
            f = nyq_lim
        q = float(q_arr[i])
        if q < 0.3:
            q = 0.3
        w0 = two_pi_sr * f
        alpha = math.sin(w0) / (2.0 * q)
        cos_w = math.cos(w0)
        inv_a0 = 1.0 / (1.0 + alpha)
        b0 = alpha * inv_a0
        a1 = (-2.0 * cos_w) * inv_a0
        a2 = (1.0 - alpha) * inv_a0
        xi = float(x[i])
        yi = b0 * (xi - x2) - a1 * y1 - a2 * y2
        y[i] = yi
        x2 = x1
        x1 = xi
        y2 = y1
        y1 = yi
    return y


def resonator_tv(x, freq_arr, bw_arr, sr=SR):
    """Time-varying 2-pole Klatt resonator with unity DC gain."""
    n = x.size
    y = np.empty(n, dtype=np.float64)
    y1 = 0.0
    y2 = 0.0
    neg_pi_sr = -math.pi / sr
    two_pi_sr = TWO_PI / sr
    nyq_lim = sr * 0.47
    for i in range(n):
        f = float(freq_arr[i])
        if f < 40.0:
            f = 40.0
        elif f > nyq_lim:
            f = nyq_lim
        bw = float(bw_arr[i])
        if bw < 15.0:
            bw = 15.0
        r = math.exp(neg_pi_sr * bw)
        a1 = -2.0 * r * math.cos(two_pi_sr * f)
        a2 = r * r
        b0 = 1.0 + a1 + a2
        yi = b0 * float(x[i]) - a1 * y1 - a2 * y2
        y[i] = yi
        y2 = y1
        y1 = yi
    return y


def nasal_filter(x, pole_hz=250.0, pole_bw=75.0, zero_hz=1200.0, zero_bw=220.0, sr=SR):
    """Apply a nasal murmur pole (~250 Hz) and anti-formant zero (~1000-1500 Hz)."""
    n = x.size
    rz = math.exp(-math.pi * zero_bw / sr)
    az1 = -2.0 * rz * math.cos(TWO_PI * zero_hz / sr)
    az2 = rz * rz
    norm_z = 1.0 / max(EPS, 1.0 + az1 + az2)
    z = np.empty(n, dtype=np.float64)
    x1 = x2 = 0.0
    for i in range(n):
        xi = float(x[i])
        z[i] = (xi + az1 * x1 + az2 * x2) * norm_z
        x2 = x1
        x1 = xi
    return resonator_tv(z, np.full(n, float(pole_hz)), np.full(n, float(pole_bw)), sr)


def smooth_noise(rng, n, lp_hz=80.0, sr=SR):
    """Low-pass filtered Gaussian noise normalized to unit RMS."""
    raw = rng.standard_normal(n)
    if lp_hz >= sr * 0.48:
        return rms_norm(raw, 1.0)
    return rms_norm(one_pole_lp(raw, lp_hz, sr), 1.0)


def voiced_source(
    dur,
    f0,
    rng,
    jitter=1.2,
    shimmer=0.05,
    tilt_hz=2600.0,
    oq=0.58,
    breathiness=0.03,
    fry=0.0,
    tremolo=None,
    vibrato=None,
    sr=SR,
):
    """Generate a sharp LF/Rosenberg-like glottal pulse train with low noise floor.

    The excitation pulse has a smooth opening rise and a fast exponential
    glottal-closure return, producing clear harmonics well above 2.5 kHz.
    A single 1-pole tilt low-pass at `tilt_hz` (~500 Hz) yields -6 dB/oct
    spectral tilt above the corner frequency.
    """
    n = max(1, int(round(dur * sr)))
    f0_arr = eval_curve(f0, n)
    jit_arr = eval_curve(jitter, n) / 100.0
    shim_arr = eval_curve(shimmer, n)
    breath_arr = eval_curve(breathiness, n)
    fry_arr = np.clip(eval_curve(fry, n), 0.0, 1.0)
    tilt_arr = eval_curve(tilt_hz, n)

    # Low-level aspiration noise modulated by glottal cycle
    asp_raw = rng.standard_normal(n)
    asp_band = biquad_hp(biquad_lp(asp_raw, 3600.0, 0.707, sr), 400.0, 0.707, sr)
    asp_band = rms_norm(asp_band, 1.0)

    drift = smooth_noise(rng, n, lp_hz=12.0, sr=sr)

    t_sec = np.arange(n, dtype=np.float64) / sr
    if vibrato is not None:
        v_rate, v_depth_pct = vibrato
        vib_mod = 1.0 + (v_depth_pct / 100.0) * np.sin(TWO_PI * v_rate * t_sec)
    else:
        vib_mod = np.ones(n, dtype=np.float64)

    # LF-inspired pulse shape: smooth opening + crisp closing impulse + quick return
    oq = max(0.35, min(0.80, float(oq)))
    tp = 0.72 * oq
    tc = oq

    glottal = np.zeros(n, dtype=np.float64)
    asp_env = np.zeros(n, dtype=np.float64)

    phase = float(rng.uniform(0.0, 0.12))
    cyc_jit = 0.0
    cyc_amp = 1.0
    cyc_fscale = 1.0
    cyc_flip = 0

    for i in range(n):
        f_nom = max(25.0, float(f0_arr[i]) * float(vib_mod[i]))
        j = float(jit_arr[i])
        f_inst = max(24.0, f_nom * (1.0 + cyc_jit + 0.25 * j * float(drift[i])) * cyc_fscale)
        inc = f_inst / sr

        if phase < tp:
            u = phase / tp
            g = 0.42 * math.sin(math.pi * u)
            open_amt = 0.5 * (1.0 - math.cos(math.pi * u))
        elif phase < tc:
            u = (phase - tp) / max(1e-4, tc - tp)
            # Steep downward excursion peaking right at glottal closure
            g = -1.65 * (u ** 1.6)
            open_amt = 1.0 - u
        else:
            # Smooth fast exponential return phase (minimal aliasing, rich harmonics)
            u = (phase - tc) / max(1e-4, 1.0 - tc)
            g = -1.65 * math.exp(-10.5 * u)
            open_amt = 0.0

        glottal[i] = g * cyc_amp
        asp_env[i] = 0.20 + 0.80 * open_amt

        phase += inc
        if phase >= 1.0:
            phase -= 1.0
            cyc_jit = 0.35 * cyc_jit + 0.65 * j * float(rng.standard_normal())
            cyc_jit = max(-0.22, min(0.22, cyc_jit))
            s = float(shim_arr[i])
            cyc_amp = max(0.35, min(1.65, 1.0 + s * float(rng.standard_normal())))
            fr = float(fry_arr[i])
            cyc_fscale = 1.0
            if fr > 0.02:
                if rng.random() < fr * 0.55:
                    target_fry_hz = float(rng.uniform(32.0, 68.0))
                    if rng.random() < 0.60:
                        cyc_fscale = 0.5  # period doubling
                    else:
                        cyc_fscale = max(0.28, min(0.85, target_fry_hz / max(35.0, f_nom)))
                    cyc_amp *= float(rng.uniform(0.58, 1.12))
                elif cyc_flip == 1 and rng.random() < fr * 0.50:
                    cyc_amp *= float(rng.uniform(0.45, 0.82))
                cyc_flip = 1 - cyc_flip

    # Single 1-pole spectral tilt low-pass (~-6 dB/oct above tilt_hz)
    glottal = rms_norm(glottal, 1.0)
    tilted = np.empty_like(glottal)
    prev = 0.0
    neg_two_pi_sr = -TWO_PI / sr
    for i in range(n):
        fc = float(tilt_arr[i])
        if fc >= sr * 0.47:
            tilted[i] = glottal[i]
            prev = glottal[i]
        else:
            fc = max(80.0, fc)
            a = math.exp(neg_two_pi_sr * fc)
            prev = (1.0 - a) * glottal[i] + a * prev
            tilted[i] = prev
    tilted = rms_norm(tilted, 1.0)

    # Glottal-cycle-modulated aspiration noise (warm breath for ettin, rough growl fill for grendel)
    sig = tilted + breath_arr * asp_env * asp_band * 0.90

    if tremolo is not None:
        tr_rate, tr_depth = tremolo
        sig *= 1.0 - tr_depth * 0.5 * (1.0 - np.cos(TWO_PI * tr_rate * t_sec))

    return rms_norm(sig, 1.0)


def parallel_formant_filter(src, formants, bws, f_db=DEFAULT_F_DB, sr=SR):
    """Parallel Klatt-style formant bank (F1..F4) with alternating polarity.

    Each formant is a constant-0-dB-peak-gain 2-pole bandpass resonator whose
    center frequency and bandwidth may be time-varying breakpoint curves.
    """
    n = src.size
    out = np.zeros(n, dtype=np.float64)
    signs = (1.0, -1.0, 1.0, -1.0)
    for k, (f_spec, bw_spec, gain_db) in enumerate(zip(formants, bws, f_db)):
        f_arr = eval_curve(f_spec, n)
        bw_arr = eval_curve(bw_spec, n)
        q_arr = np.clip(f_arr / np.maximum(20.0, bw_arr), 1.5, 24.0)
        band = bandpass_tv(src, f_arr, q_arr, sr)
        out += signs[k % 4] * db_to_lin(gain_db) * band
    return out


def _resolve_vowel_formants(name, table):
    if name in table:
        return table[name]
    return ETTIN_VOWELS[name]


def seg_voiced(
    dur,
    f0,
    vowel="uh",
    rng=None,
    vtable=ETTIN_VOWELS,
    formants=None,
    bws=None,
    f_glide=None,
    f_db=DEFAULT_F_DB,
    jitter=1.2,
    shimmer=0.05,
    tilt_hz=2600.0,
    oq=0.58,
    breathiness=0.10,
    fry=0.0,
    tremolo=None,
    vibrato=None,
    trill=None,
    nasal=False,
    nasal_pole=250.0,
    nasal_zero=1200.0,
    preemph=0.84,
    gain=1.0,
    fade_in=0.008,
    fade_out=0.012,
    env_curve=None,
    sr=SR,
):
    """Synthesize a voiced vowel, glide, nasal hum, or trilled segment."""
    if rng is None:
        rng = np.random.default_rng(1)
    n = max(1, int(round(dur * sr)))
    src = voiced_source(
        dur=dur,
        f0=f0,
        rng=rng,
        jitter=jitter,
        shimmer=shimmer,
        tilt_hz=tilt_hz,
        oq=oq,
        breathiness=breathiness,
        fry=fry,
        tremolo=tremolo,
        vibrato=vibrato,
        sr=sr,
    )
    # Compensate glottal roll-off before parallel formant bank so F1-F4 dB gains
    # set the true spectral balance without double-attenuating F2-F4.
    if preemph > 0.0 and src.size > 1:
        pe = np.empty_like(src)
        pe[0] = src[0]
        pe[1:] = src[1:] - preemph * src[:-1]
        src = rms_norm(pe, 1.0)

    base_f, base_b = _resolve_vowel_formants(vowel, vtable)
    use_f = list(base_f if formants is None else formants)
    use_b = list(base_b if bws is None else bws)

    if f_glide:
        for idx, spec in f_glide.items():
            use_f[idx] = spec

    # Trill r lowers F3 toward ~1600-1700 Hz
    if trill is not None:
        r_f3 = 1600.0 if vtable is GRENDEL_VOWELS else 1700.0
        f3_start = use_f[2] if isinstance(use_f[2], (int, float)) else use_f[2][0][1]
        use_f[2] = [(0.0, f3_start), (0.25, r_f3), (1.0, r_f3 + 20.0)]

    if nasal:
        sig = nasal_filter(src, pole_hz=nasal_pole, zero_hz=nasal_zero, sr=sr)
        # Keep warm nasal upper resonance so closed-mouth hums stay rich without hiss
        n_res = parallel_formant_filter(src, use_f, use_b, f_db=(0.0, -5.0, -12.0, -20.0), sr=sr)
        sig = rms_norm(sig, 1.0) + 0.55 * rms_norm(n_res, 1.0)
    else:
        sig = parallel_formant_filter(src, use_f, use_b, f_db=f_db, sr=sr)

    if trill is not None:
        rate_hz, depth = trill
        t = np.arange(n, dtype=np.float64) / sr
        jit_phase = smooth_noise(rng, n, lp_hz=15.0, sr=sr) * 0.25
        tap = 0.5 * (1.0 + np.cos(TWO_PI * rate_hz * t + jit_phase))
        sig *= (1.0 - depth) + depth * (tap ** 0.7)

    sig = rms_norm(sig, gain)
    if env_curve is not None:
        sig *= eval_curve(env_curve, n)
    return apply_fades(sig, fade_in, fade_out, sr)


def seg_stop(
    kind="k",
    closure_dur=0.020,
    burst_dur=0.014,
    f_hz=None,
    q=3.2,
    gain=0.80,
    rng=None,
    sr=SR,
):
    """Synthesize a stop consonant: closure silence followed by resonant burst."""
    if rng is None:
        rng = np.random.default_rng(2)
    n_cl = max(0, int(round(closure_dur * sr)))
    n_b = max(4, int(round(burst_dur * sr)))

    defaults = {
        "t": (3800.0, 3.8),
        "k": (1950.0, 3.4),
        "p": (780.0, 2.2),
        "b": (720.0, 2.0),
        "d": (3500.0, 3.2),
        "ch": (2350.0, 2.2),
    }
    def_f, def_q = defaults.get(kind, (1950.0, 3.2))
    fc = float(def_f if f_hz is None else f_hz)
    use_q = float(def_q if q is None else q)

    raw = rng.standard_normal(n_b)
    t = np.linspace(0.0, 1.0, n_b)
    if kind == "ch":
        env = np.minimum(1.0, t / 0.12) * np.exp(-3.4 * t)
    else:
        env = np.minimum(1.0, t / 0.08) * np.exp(-5.0 * t)
    burst = bandpass_tv(raw * env, np.full(n_b, fc), np.full(n_b, use_q), sr)

    closure = np.zeros(n_cl, dtype=np.float64)
    if kind in ("d", "b") and n_cl > 8:
        tc = np.arange(n_cl, dtype=np.float64) / sr
        murmur = np.sin(TWO_PI * 185.0 * tc) + 0.35 * np.sin(TWO_PI * 370.0 * tc)
        murmur = one_pole_lp(murmur, 380.0, sr)
        closure = rms_norm(murmur, gain * 0.40)
        closure = apply_fades(closure, 0.004, 0.002, sr)
        tv = np.arange(n_b, dtype=np.float64) / sr
        burst += 0.25 * one_pole_lp(np.sin(TWO_PI * 190.0 * tv), 400.0, sr)

    burst = peak_norm(burst, gain)
    burst = apply_fades(burst, 0.001, 0.003, sr)
    return np.concatenate([closure, burst])


def seg_click(
    dur=0.014,
    f_hz=1500.0,
    q=9.0,
    palatal=False,
    burst_ms=3.5,
    gain=0.95,
    rng=None,
    sr=SR,
):
    """Synthesize a crisp tongue click (impulse + tiny burst into high-Q resonator)."""
    if rng is None:
        rng = np.random.default_rng(3)
    n = max(12, int(round(dur * sr)))
    exc = np.zeros(n, dtype=np.float64)
    exc[0] = 1.0
    exc[1] = -0.35
    nb = min(n, max(4, int(round((burst_ms / 1000.0) * sr))))
    exc[:nb] += 0.38 * rng.standard_normal(nb) * np.exp(-np.linspace(0.0, 5.0, nb))

    fc = float(f_hz)
    use_q = float(q)
    if palatal:
        use_q = max(use_q, 10.0)
        gain *= 1.15
    sig = bandpass_tv(exc, np.full(n, fc), np.full(n, use_q), sr)
    sig += 0.28 * bandpass_tv(exc, np.full(n, fc * 1.65), np.full(n, use_q * 0.65), sr)
    sig = peak_norm(sig, gain)
    return apply_fades(sig, 0.0005, 0.0025, sr)


def seg_fricative(
    kind="kh",
    dur=0.08,
    f_hz=None,
    q=2.0,
    vowel="uh",
    vtable=ETTIN_VOWELS,
    rough_hz=32.0,
    rough_depth=0.65,
    gain=0.50,
    env_curve=None,
    fade_in=0.006,
    fade_out=0.008,
    rng=None,
    sr=SR,
):
    """Synthesize a fricative segment: sh, kh/x, h (vowel-shaped), or inhale."""
    if rng is None:
        rng = np.random.default_rng(4)
    n = max(8, int(round(dur * sr)))
    raw = rng.standard_normal(n)

    if kind == "h":
        base_f, base_b = _resolve_vowel_formants(vowel, vtable)
        sig = parallel_formant_filter(raw, base_f, base_b, f_db=(0.0, -6.0, -14.0, -24.0), sr=sr)
        sig = biquad_hp(sig, 260.0, 0.707, sr)
    elif kind == "sh":
        fc = 2600.0 if f_hz is None else f_hz
        sig = bandpass_tv(raw, eval_curve(fc, n), np.full(n, q), sr)
        sig += 0.30 * bandpass_tv(raw, np.full(n, 2000.0), np.full(n, 2.2), sr)
    elif kind in ("kh", "x"):
        fc = 1600.0 if f_hz is None else f_hz
        sig = bandpass_tv(raw, eval_curve(fc, n), np.full(n, q), sr)
        t = np.arange(n, dtype=np.float64) / sr
        mod = (1.0 - rough_depth) + rough_depth * 0.5 * (
            1.0 + np.cos(TWO_PI * rough_hz * t + smooth_noise(rng, n, 12.0, sr) * 0.4)
        )
        sig *= mod
    elif kind == "inhale":
        fc = [(0.0, 1200.0), (0.6, 2000.0), (1.0, 1600.0)] if f_hz is None else f_hz
        sig = bandpass_tv(raw, eval_curve(fc, n), np.full(n, q), sr)
        if rough_depth > 0.0:
            t = np.arange(n, dtype=np.float64) / sr
            mod = (1.0 - rough_depth) + rough_depth * 0.5 * (
                1.0 + np.cos(TWO_PI * rough_hz * t + smooth_noise(rng, n, 14.0, sr) * 0.5)
            )
            sig *= mod
    else:
        fc = 1800.0 if f_hz is None else f_hz
        sig = bandpass_tv(raw, eval_curve(fc, n), np.full(n, q), sr)

    sig = rms_norm(sig, gain)
    if env_curve is not None:
        sig *= eval_curve(env_curve, n)
    return apply_fades(sig, fade_in, fade_out, sr)


def seg_lip_smack(
    dur=0.032,
    hp_hz=1100.0,
    pop_hz=2300.0,
    pre_click=True,
    gain=1.0,
    rng=None,
    sr=SR,
):
    """Short 20-40 ms wet lip-smack transient with optional tiny pre-click."""
    if rng is None:
        rng = np.random.default_rng(5)
    n = max(16, int(round(dur * sr)))
    sig = np.zeros(n, dtype=np.float64)

    main_idx = int(round(min(0.008, dur * 0.25) * sr)) if pre_click else 0
    if pre_click and main_idx > 4:
        pc = seg_click(dur=0.006, f_hz=pop_hz * 0.85, q=6.5, gain=0.45, rng=rng, sr=sr)
        end_pc = min(n, pc.size)
        sig[:end_pc] += pc[:end_pc]

    rem = n - main_idx
    if rem > 4:
        t = np.linspace(0.0, 1.0, rem)
        env = np.minimum(1.0, t / 0.08) * np.exp(-7.5 * t)
        pop = rng.standard_normal(rem) * env
        pop[0] += 1.8
        pop = biquad_hp(pop, hp_hz, 0.707, sr)
        pop = 0.55 * pop + 0.45 * bandpass_tv(pop, np.full(rem, pop_hz), np.full(rem, 2.4), sr)
        sig[main_idx:] += pop

    sig = peak_norm(sig, gain)
    return apply_fades(sig, 0.0008, 0.003, sr)


def seg_suck_transient(
    dur=0.070,
    f_start=600.0,
    f_end=2500.0,
    q=2.0,
    thump_hz=150.0,
    thump_gain=0.18,
    slurpy=False,
    gain=1.0,
    rng=None,
    sr=SR,
):
    """Two-part 60-80 ms wet lip-suck transient: small pop then short upward sweep."""
    if rng is None:
        rng = np.random.default_rng(6)
    n = max(24, int(round(dur * sr)))
    sig = np.zeros(n, dtype=np.float64)

    # Part 1: small crisp lip pop (first ~16 ms)
    n_pop = min(n // 3, max(10, int(round(0.016 * sr))))
    pop_raw = np.zeros(n_pop, dtype=np.float64)
    pop_raw[0] = 1.6
    pop_raw += 0.45 * rng.standard_normal(n_pop) * np.exp(-np.linspace(0.0, 5.5, n_pop))
    f_pop = 0.55 * (f_start + f_end)
    pop = bandpass_tv(pop_raw, np.full(n_pop, f_pop), np.full(n_pop, 2.2), sr)
    sig[:n_pop] += peak_norm(pop, 0.85)

    # Part 2: short upward wet sweep (with optional chaotic slurp modulation)
    s0 = max(4, n_pop // 2)
    n_sw = n - s0
    raw = rng.standard_normal(n_sw)
    f_arr = eval_curve([(0.0, f_start), (0.82, f_end), (1.0, f_end * 0.90)], n_sw)
    if slurpy:
        chaos = smooth_noise(rng, n_sw, lp_hz=55.0, sr=sr)
        f_arr = np.clip(f_arr + 0.30 * (f_end - f_start) * chaos, f_start, f_end)
    sw = bandpass_tv(raw, f_arr, np.full(n_sw, q), sr)
    t = np.linspace(0.0, 1.0, n_sw)
    env = np.minimum(1.0, t / 0.16) * np.exp(-2.8 * t)
    if slurpy:
        env *= np.clip(0.65 + 0.45 * smooth_noise(rng, n_sw, lp_hz=60.0, sr=sr), 0.15, 1.25)
    sig[s0:] += peak_norm(sw * env, 1.0)

    sig = peak_norm(sig, gain)
    if thump_gain > 0.0:
        ts = np.arange(n, dtype=np.float64) / sr
        th = np.sin(TWO_PI * thump_hz * ts) * np.exp(-ts * 45.0)
        sig += peak_norm(th, gain * thump_gain)
    return apply_fades(sig, 0.001, 0.005, sr)


def seg_suck_draw(
    dur=0.095,
    f_start=500.0,
    f_end=1350.0,
    q=2.8,
    lp_mult=1.55,
    hp_hz=180.0,
    slurp_depth=0.0,
    slurp_lp_hz=65.0,
    f_wobble=0.0,
    gain=1.0,
    rng=None,
    sr=SR,
):
    """Damp, breathy negative-pressure suction draw with rising bandpass center.

    Uses a soft attack that swells toward the end of the pull and tapers
    cleanly right into the seal-break click. Optional fast chaotic AM flutter
    (and slight frequency wobble) gives a wetter, slurpier pull.
    """
    if rng is None:
        rng = np.random.default_rng(7)
    n = max(24, int(round(dur * sr)))
    raw = rng.standard_normal(n)

    # Upward center-frequency sweep with optional chaotic wobble.
    f_arr = eval_curve([(0.0, f_start), (0.85, f_end), (1.0, f_end * 0.98)], n)
    if f_wobble > 0.0:
        wob = smooth_noise(rng, n, lp_hz=slurp_lp_hz * 0.75, sr=sr)
        f_arr = np.clip(f_arr + f_wobble * (f_end - f_start) * wob, f_start * 0.85, f_end * 1.12)

    main = bandpass_tv(raw, f_arr, np.full(n, float(q)), sr)
    # Subtle lower cavity resonance for close, damp hollowness.
    sub = bandpass_tv(raw, f_arr * 0.58, np.full(n, max(1.8, float(q) * 0.75)), sr)
    sig = main + 0.24 * sub

    # Dampen upper hiss so the draw stays wet and low-mid rather than sandy.
    sig = biquad_lp(sig, min(sr * 0.45, f_end * lp_mult), q=0.7071, sr=sr)
    sig = biquad_hp(sig, hp_hz, q=0.7071, sr=sr)

    # Soft attack swelling to a peak around ~80% of the draw, then closing.
    t = np.linspace(0.0, 1.0, n, dtype=np.float64)
    u_rise = np.clip(t / 0.82, 0.0, 1.0)
    u_fall = np.clip((t - 0.82) / 0.18, 0.0, 1.0)
    env = np.where(
        t < 0.82,
        0.10 + 0.90 * (np.maximum(0.0, np.sin(0.5 * math.pi * u_rise)) ** 1.15),
        np.maximum(0.0, np.cos(0.5 * math.pi * u_fall)) ** 1.4,
    )
    if slurp_depth > 0.0:
        # Fast irregular amplitude flutter ("slurp") from filtered noise + rough AM.
        n_mod = smooth_noise(rng, n, lp_hz=slurp_lp_hz, sr=sr)
        ts = np.arange(n, dtype=np.float64) / sr
        bub_hz = float(rng.uniform(34.0, 48.0))
        bub = 0.5 * (1.0 + np.cos(TWO_PI * bub_hz * ts + 0.9 * smooth_noise(rng, n, lp_hz=22.0, sr=sr)))
        flutter = 0.55 * np.clip(0.55 + 0.42 * n_mod, 0.10, 1.15) + 0.45 * (0.20 + 0.80 * bub)
        env *= (1.0 - slurp_depth) + slurp_depth * flutter

    sig = peak_norm(sig * env, gain)
    return apply_fades(sig, 0.002, 0.004, sr)


def seg_suck_click(
    dur=0.0072,
    f_hz=3200.0,
    q=10.0,
    burst_ms=2.2,
    gain=1.0,
    rng=None,
    sr=SR,
):
    """Short 3-8 ms wet seal-break click built on seg_click."""
    if rng is None:
        rng = np.random.default_rng(8)
    sig = seg_click(dur=dur, f_hz=f_hz, q=q, palatal=False, burst_ms=burst_ms, gain=1.0, rng=rng, sr=sr)
    # Keep ringing centered on f_hz by taming the upper 1.65*f_hz harmonic skirt.
    sig = biquad_lp(sig, min(sr * 0.45, f_hz * 1.38), q=0.7071, sr=sr)
    sig = biquad_hp(sig, max(400.0, f_hz * 0.40), q=0.7071, sr=sr)
    sig = peak_norm(sig, gain)
    return apply_fades(sig, 0.0004, min(0.0018, dur * 0.25), sr)


def seg_suck_gulp(
    dur=0.110,
    f0_start=380.0,
    f0_end=310.0,
    click_hz=1800.0,
    click_q=7.0,
    click_gain=0.45,
    vtable=NORN_VOWELS,
    vowel="u",
    f1_hz=None,
    lp_hz=1050.0,
    tilt_hz=520.0,
    fry=0.05,
    jitter=1.6,
    shimmer=0.06,
    breathiness=0.08,
    gain=1.0,
    rng=None,
    sr=SR,
):
    """Short voiced swallow/gulp ("glk") with falling pitch and small start click."""
    if rng is None:
        rng = np.random.default_rng(9)
    n = max(16, int(round(dur * sr)))
    out = np.zeros(n, dtype=np.float64)

    # Small glottal/wet click right at the start of the swallow.
    c_dur = min(0.006, dur * 0.08)
    clk = seg_suck_click(dur=c_dur, f_hz=click_hz, q=click_q, burst_ms=1.6, gain=click_gain, rng=rng, sr=sr)
    out[: min(n, clk.size)] += clk[: min(n, clk.size)]

    # Quick voiced blip with falling pitch, dampened so it sounds internal.
    v_start = min(n - 8, max(2, int(round(0.003 * sr))))
    v_dur = (n - v_start) / float(sr)
    f_glide = {0: float(f1_hz)} if f1_hz is not None else None
    v_seg = seg_voiced(
        dur=v_dur,
        f0=[(0.0, f0_start), (0.35, f0_start * 0.94), (1.0, f0_end)],
        vowel=vowel,
        rng=rng,
        vtable=vtable,
        f_glide=f_glide,
        f_db=(0.0, -9.0, -20.0, -30.0),
        jitter=jitter,
        shimmer=shimmer,
        tilt_hz=tilt_hz,
        oq=0.62,
        breathiness=breathiness,
        fry=fry,
        preemph=0.0,
        gain=1.0,
        fade_in=0.004,
        fade_out=0.012,
        env_curve=[(0.0, 0.0), (0.18, 1.0), (0.55, 0.72), (1.0, 0.0)],
        sr=sr,
    )
    v_seg = biquad_lp4(v_seg, lp_hz, sr=sr)
    v_seg = peak_norm(v_seg, 1.0)
    end_v = min(n, v_start + v_seg.size)
    out[v_start:end_v] += v_seg[: end_v - v_start]

    return apply_fades(peak_norm(out, gain), 0.001, 0.006, sr)


def build_suckle_cycle(pulls, gulp=None, total_dur=0.80, rng=None, sr=SR):
    """Assemble pull-then-click pairs and an optional gulp into a 0.8 s loop cycle.

    Each pull dict holds start_s, draw_dur, f_start, f_end, q, draw_gain,
    optional draw kwargs (lp_mult, hp_hz, slurp_depth, slurp_lp_hz, f_wobble),
    and clicks: list of (offset_s, dur_s, f_hz, q, db_above_draw).
    """
    if rng is None:
        rng = np.random.default_rng(10)
    items = []
    for p in pulls:
        d_gain = float(p.get("draw_gain", 1.0))
        draw = seg_suck_draw(
            dur=p["draw_dur"],
            f_start=p["f_start"],
            f_end=p["f_end"],
            q=p.get("q", 2.8),
            lp_mult=p.get("lp_mult", 1.55),
            hp_hz=p.get("hp_hz", 180.0),
            slurp_depth=p.get("slurp_depth", 0.0),
            slurp_lp_hz=p.get("slurp_lp_hz", 65.0),
            f_wobble=p.get("f_wobble", 0.0),
            gain=d_gain,
            rng=rng,
            sr=sr,
        )
        t0 = float(p["start_s"])
        items.append((t0, draw))
        # Cap click peak explicitly to at most +6 dB above the draw's peak.
        for off_s, c_dur, c_f, c_q, c_db in p["clicks"]:
            capped_db = min(5.8, float(c_db))
            clk = seg_suck_click(
                dur=c_dur,
                f_hz=c_f,
                q=c_q,
                burst_ms=p.get("burst_ms", 1.8),
                gain=d_gain * db_to_lin(capped_db),
                rng=rng,
                sr=sr,
            )
            items.append((t0 + float(off_s), clk))
    if gulp is not None:
        g_kw = dict(gulp)
        g_start = g_kw.pop("start_s")
        g_seg = seg_suck_gulp(rng=rng, sr=sr, **g_kw)
        items.append((float(g_start), g_seg))
    return mix_segments(total_dur, items, sr=sr)


def seg_silence(dur, sr=SR):
    return np.zeros(max(0, int(round(dur * sr))), dtype=np.float64)


def mix_segments(total_dur, items, sr=SR):
    """Place (start_s, audio) segments into a buffer of length total_dur."""
    n = max(1, int(round(total_dur * sr)))
    out = np.zeros(n, dtype=np.float64)
    for start_s, seg in items:
        idx = max(0, int(round(start_s * sr)))
        if idx >= n or seg.size == 0:
            continue
        end = min(n, idx + seg.size)
        out[idx:end] += seg[: end - idx]
    return out


def soft_limit(x, knee=0.80):
    """Gentle soft-knee tanh limiter applied only above knee."""
    y = np.array(x, dtype=np.float64, copy=True)
    mag = np.abs(y)
    over = mag > knee
    if np.any(over):
        span = 1.0 - knee
        y[over] = np.sign(y[over]) * (knee + span * np.tanh((mag[over] - knee) / max(EPS, span)))
    return y


def post_process(sig, kind, peak_db, lp4_hz=None, sr=SR):
    """Apply 4-pole Butterworth low-pass per kind, soft limiter, 5 ms fades, peak norm."""
    if lp4_hz is None:
        if kind == "ettin":
            lp4_hz = 4500.0
        elif kind == "grendel":
            lp4_hz = 5000.0
        else:
            lp4_hz = None

    y = np.array(sig, dtype=np.float64, copy=True)
    if lp4_hz is not None:
        y = biquad_lp4(y, lp4_hz, sr=sr)

    y = apply_fades(y, 0.005, 0.005, sr)
    p = float(np.max(np.abs(y)))
    if p > EPS:
        y = soft_limit(y / p * 0.92, knee=0.78)
        y = peak_norm(y, db_to_lin(peak_db))
    return np.clip(y, -1.0, 1.0)


def write_wav_16(path, sig, sr=SR):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    pcm = np.clip(np.round(sig * 32767.0), -32768, 32767).astype("<i2")
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(pcm.tobytes())


# ---------------------------------------------------------------------------
# RECIPES
#
# Each entry maps NAME -> dict(kind, role, dur, peak_db, fn, ...).
# Ettin syllables/pain cries carry `vowel_f2` metadata for verification.
# ---------------------------------------------------------------------------

def _ettin_syl(dur, parts_fn, vowel_f2=None):
    return dict(kind="ettin", role="syllable", dur=dur, peak_db=-8.0, vowel_f2=vowel_f2, fn=parts_fn)


def _ettin_emo(dur, parts_fn, peak_db=-4.0, vowel_f2=None):
    return dict(kind="ettin", role="emotion", dur=dur, peak_db=peak_db, vowel_f2=vowel_f2, fn=parts_fn)


def _grendel_emo(dur, parts_fn, peak_db=-6.0):
    return dict(kind="grendel", role="emotion", dur=dur, peak_db=peak_db, fn=parts_fn)


def _norn_emo(dur, parts_fn, peak_db=-10.0):
    return dict(kind="norn", role="emotion", dur=dur, peak_db=peak_db, fn=parts_fn)


SYL_ENV = [(0.0, 0.0), (0.18, 1.0), (0.64, 0.88), (1.0, 0.0)]
SYL_ENV_QUICK = [(0.0, 0.0), (0.14, 1.0), (0.60, 0.82), (1.0, 0.0)]

RECIPES = {
    # --- A. Ettin speech syllables (parallel F1-F4 0/-3/-10/-18 dB, breath 0.08-0.12, -8 dBFS) ---
    "tokk": _ettin_syl(0.24, lambda r: mix_segments(0.24, [
        (0.000, seg_stop("t", 0.005, 0.012, f_hz=3500, q=3.8, gain=0.46, rng=r)),
        (0.012, seg_voiced(0.186, [(0.0, 232), (0.5, 218), (1.0, 198)], "o", r,
                           f_glide={1: f2_trans(850, pre=1750, post=1750, pre_t=0.20, post_t=0.80)},
                           f_db=ETTIN_F_DB,
                           jitter=1.4, shimmer=0.06, tilt_hz=520, breathiness=0.10,
                           fry=[(0.0, 0.0), (0.72, 0.16), (1.0, 0.30)], gain=1.0, env_curve=SYL_ENV)),
        (0.194, seg_stop("k", 0.010, 0.015, f_hz=1700, q=3.5, gain=0.62, rng=r)),
        (0.214, seg_click(0.016, f_hz=1650, q=9.0, gain=0.52, rng=r)),
    ]), vowel_f2=850),

    "klok": _ettin_syl(0.26, lambda r: mix_segments(0.26, [
        (0.004, seg_click(0.022, f_hz=1450, q=10.0, palatal=True, burst_ms=4.0, gain=0.90, rng=r)),
        (0.022, seg_voiced(0.200, [(0.0, 212), (0.5, 202), (1.0, 188)], "o", r,
                           f_glide={1: f2_trans(850, pre=1750, post=1750, pre_t=0.20, post_t=0.80)},
                           f_db=ETTIN_F_DB,
                           jitter=1.4, shimmer=0.06, tilt_hz=2600, breathiness=0.10,
                           fry=[(0.0, 0.0), (0.72, 0.15), (1.0, 0.28)], gain=1.0, env_curve=SYL_ENV)),
        (0.220, seg_stop("k", 0.010, 0.016, f_hz=1650, q=3.5, gain=0.58, rng=r)),
    ]), vowel_f2=850),

    "krru": _ettin_syl(0.32, lambda r: mix_segments(0.32, [
        (0.000, seg_stop("k", 0.006, 0.014, f_hz=1750, q=3.4, gain=0.52, rng=r)),
        (0.018, seg_voiced(0.115, [(0.0, 202), (1.0, 190)], "u", r,
                           f_glide={1: f2_trans(750, pre=1750, post=750, pre_t=0.30)},
                           f_db=ETTIN_F_DB,
                           jitter=1.5, shimmer=0.06, tilt_hz=2600, breathiness=0.11,
                           trill=(26.0, 0.58), gain=0.92, fade_out=0.020,
                           env_curve=[(0.0, 0.3), (0.25, 1.0), (1.0, 0.9)])),
        (0.115, seg_voiced(0.202, [(0.0, 192), (0.5, 182), (1.0, 168)], "u", r,
                           f_db=ETTIN_F_DB,
                           jitter=1.3, shimmer=0.05, tilt_hz=2600, breathiness=0.10,
                           fry=[(0.0, 0.0), (0.68, 0.16), (1.0, 0.30)], gain=1.0,
                           fade_in=0.020, env_curve=[(0.0, 0.85), (0.3, 1.0), (1.0, 0.0)])),
    ]), vowel_f2=750),

    "khuh": _ettin_syl(0.28, lambda r: mix_segments(0.28, [
        (0.000, seg_fricative("kh", 0.075, f_hz=1500, q=2.6, rough_hz=32.0, rough_depth=0.68,
                              gain=0.44, env_curve=[(0.0, 0.2), (0.3, 1.0), (0.8, 0.85), (1.0, 0.0)], rng=r)),
        (0.064, seg_voiced(0.214, [(0.0, 240), (0.5, 222), (1.0, 198)], "uh", r,
                           f_glide={1: f2_trans(1150, pre=1750, pre_t=0.18)},
                           f_db=ETTIN_F_DB,
                           jitter=1.4, shimmer=0.06, tilt_hz=2600, breathiness=0.12,
                           fry=[(0.0, 0.0), (0.70, 0.15), (1.0, 0.28)], gain=1.0,
                           fade_in=0.015, env_curve=SYL_ENV)),
    ]), vowel_f2=1150),

    "mmok": _ettin_syl(0.32, lambda r: mix_segments(0.32, [
        (0.000, seg_voiced(0.112, [(0.0, 180), (1.0, 210)], "m", r,
                           nasal=True, nasal_pole=240, nasal_zero=1150,
                           jitter=1.0, shimmer=0.04, tilt_hz=2600, breathiness=0.08,
                           gain=0.88, fade_out=0.022,
                           env_curve=[(0.0, 0.0), (0.32, 1.0), (1.0, 0.9)])),
        (0.092, seg_voiced(0.198, [(0.0, 210), (0.3, 222), (1.0, 188)], "o", r,
                           f_glide={1: f2_trans(850, post=1750, post_t=0.78)},
                           f_db=ETTIN_F_DB,
                           jitter=1.3, shimmer=0.05, tilt_hz=2600, breathiness=0.10,
                           fry=[(0.0, 0.0), (0.72, 0.15), (1.0, 0.26)], gain=1.0,
                           fade_in=0.022, env_curve=[(0.0, 0.8), (0.28, 1.0), (0.76, 0.85), (1.0, 0.0)])),
        (0.288, seg_stop("k", 0.010, 0.015, f_hz=1700, q=3.5, gain=0.56, rng=r)),
    ]), vowel_f2=850),

    "shuk": _ettin_syl(0.26, lambda r: mix_segments(0.26, [
        (0.000, seg_fricative("sh", 0.068, f_hz=2350, q=2.8, gain=0.28,
                              env_curve=[(0.0, 0.1), (0.3, 1.0), (0.8, 0.85), (1.0, 0.0)], rng=r)),
        (0.056, seg_voiced(0.172, [(0.0, 230), (0.5, 216), (1.0, 198)], "u", r,
                           f_glide={1: f2_trans(750, pre=1650, post=1750, pre_t=0.18, post_t=0.82)},
                           f_db=ETTIN_F_DB,
                           jitter=1.3, shimmer=0.05, tilt_hz=2600, breathiness=0.10,
                           fry=[(0.0, 0.0), (0.72, 0.14), (1.0, 0.26)], gain=1.0,
                           fade_in=0.014, env_curve=SYL_ENV)),
        (0.226, seg_stop("k", 0.010, 0.015, f_hz=1700, q=3.5, gain=0.55, rng=r)),
    ]), vowel_f2=750),

    "tikk": _ettin_syl(0.20, lambda r: mix_segments(0.20, [
        (0.000, seg_stop("t", 0.005, 0.011, f_hz=3500, q=3.8, gain=0.46, rng=r)),
        (0.012, seg_voiced(0.136, [(0.0, 302), (0.6, 290), (1.0, 278)], "i", r,
                           f_glide={1: f2_trans(1900, pre=1800, post=1800)},
                           f_db=ETTIN_F_DB,
                           jitter=1.2, shimmer=0.05, tilt_hz=2600, breathiness=0.09,
                           fry=[(0.0, 0.0), (0.75, 0.14), (1.0, 0.25)], gain=1.0, env_curve=SYL_ENV_QUICK)),
        (0.150, seg_click(0.014, f_hz=1850, q=9.0, gain=0.58, rng=r)),
        (0.176, seg_click(0.015, f_hz=2050, q=9.5, gain=0.50, rng=r)),
    ]), vowel_f2=1900),

    "oktk": _ettin_syl(0.30, lambda r: mix_segments(0.30, [
        (0.000, seg_voiced(0.158, [(0.0, 222), (0.5, 208), (1.0, 188)], "o", r,
                           f_glide={1: f2_trans(850, post=1750, post_t=0.76)},
                           f_db=ETTIN_F_DB,
                           jitter=1.4, shimmer=0.05, tilt_hz=2600, breathiness=0.10,
                           fry=[(0.0, 0.0), (0.72, 0.15), (1.0, 0.28)], gain=1.0, env_curve=SYL_ENV)),
        (0.155, seg_stop("k", 0.008, 0.014, f_hz=1700, q=3.5, gain=0.54, rng=r)),
        (0.195, seg_click(0.018, f_hz=1650, q=9.5, gain=0.58, rng=r)),
        (0.255, seg_click(0.018, f_hz=1950, q=9.5, gain=0.52, rng=r)),
    ]), vowel_f2=850),

    "hurr": _ettin_syl(0.36, lambda r: mix_segments(0.36, [
        (0.000, seg_fricative("h", 0.055, vowel="u", gain=0.28,
                              env_curve=[(0.0, 0.1), (0.35, 1.0), (1.0, 0.35)], rng=r)),
        (0.040, seg_voiced(0.185, [(0.0, 202), (0.6, 188), (1.0, 172)], "u", r,
                           f_glide={1: f2_trans(750, pre=620, post=950, pre_t=0.18, post_t=0.80)},
                           f_db=ETTIN_F_DB,
                           jitter=1.4, shimmer=0.06, tilt_hz=2600, breathiness=0.11,
                           fry=[(0.0, 0.0), (0.65, 0.15), (1.0, 0.28)], gain=1.0,
                           fade_in=0.016, fade_out=0.024,
                           env_curve=[(0.0, 0.35), (0.25, 1.0), (1.0, 0.85)])),
        (0.205, seg_voiced(0.152, [(0.0, 172), (1.0, 148)], "r", r,
                           f_db=ETTIN_F_DB,
                           jitter=2.2, shimmer=0.08, tilt_hz=2600, breathiness=0.12,
                           trill=(23.0, 0.56), fry=[(0.0, 0.28), (1.0, 0.60)], gain=0.85,
                           fade_in=0.020, env_curve=[(0.0, 0.9), (0.5, 0.68), (1.0, 0.0)])),
    ]), vowel_f2=750),

    "hahk": _ettin_syl(0.26, lambda r: mix_segments(0.26, [
        (0.000, seg_fricative("h", 0.044, vowel="a", gain=0.30,
                              env_curve=[(0.0, 0.15), (0.4, 1.0), (1.0, 0.35)], rng=r)),
        (0.034, seg_voiced(0.168, [(0.0, 252), (0.5, 232), (1.0, 210)], "a", r,
                           f_glide={1: f2_trans(1150, post=1750, post_t=0.78)},
                           f_db=ETTIN_F_DB,
                           jitter=1.4, shimmer=0.06, tilt_hz=2600, breathiness=0.12,
                           fry=[(0.0, 0.0), (0.72, 0.15), (1.0, 0.28)], gain=1.0,
                           fade_in=0.014, env_curve=SYL_ENV)),
        (0.218, seg_stop("k", 0.012, 0.016, f_hz=1750, q=3.5, gain=0.58, rng=r)),
    ]), vowel_f2=1150),

    "ruhm": _ettin_syl(0.34, lambda r: mix_segments(0.34, [
        (0.000, seg_voiced(0.105, [(0.0, 198), (1.0, 215)], "r", r,
                           f_db=ETTIN_F_DB,
                           jitter=1.5, shimmer=0.06, tilt_hz=2600, breathiness=0.10,
                           trill=(25.0, 0.56), gain=0.90, fade_out=0.020,
                           env_curve=[(0.0, 0.1), (0.3, 1.0), (1.0, 0.9)])),
        (0.088, seg_voiced(0.152, [(0.0, 215), (0.4, 232), (1.0, 204)], "uh", r,
                           f_db=ETTIN_F_DB,
                           jitter=1.3, shimmer=0.05, tilt_hz=2600, breathiness=0.10,
                           gain=1.0, fade_in=0.020, fade_out=0.024,
                           env_curve=[(0.0, 0.85), (0.35, 1.0), (1.0, 0.85)])),
        (0.220, seg_voiced(0.118, [(0.0, 204), (1.0, 178)], "m", r,
                           nasal=True, nasal_pole=245, nasal_zero=1150,
                           jitter=1.1, shimmer=0.04, tilt_hz=2600, breathiness=0.08,
                           fry=[(0.0, 0.0), (0.65, 0.16), (1.0, 0.28)], gain=0.86,
                           fade_in=0.022, env_curve=[(0.0, 0.85), (0.3, 0.75), (1.0, 0.0)])),
    ]), vowel_f2=1150),

    "dukh": _ettin_syl(0.30, lambda r: mix_segments(0.30, [
        (0.000, seg_stop("d", 0.026, 0.013, f_hz=2600, q=3.2, gain=0.55, rng=r)),
        (0.034, seg_voiced(0.196, [(0.0, 212), (0.5, 198), (1.0, 180)], "u", r,
                           f_glide={1: f2_trans(750, pre=1750, post=1550, pre_t=0.20, post_t=0.82)},
                           f_db=ETTIN_F_DB,
                           jitter=1.4, shimmer=0.05, tilt_hz=2600, breathiness=0.10,
                           fry=[(0.0, 0.0), (0.72, 0.14), (1.0, 0.28)], gain=1.0,
                           fade_in=0.010, fade_out=0.018, env_curve=SYL_ENV)),
        (0.218, seg_fricative("kh", 0.078, f_hz=1450, q=2.5, rough_hz=30.0, rough_depth=0.68,
                              gain=0.40, env_curve=[(0.0, 0.25), (0.25, 1.0), (1.0, 0.0)], rng=r)),
    ]), vowel_f2=750),

    "hmmn": _ettin_syl(0.38, lambda r: mix_segments(0.38, [
        (0.000, seg_fricative("h", 0.048, vowel="m", gain=0.26,
                              env_curve=[(0.0, 0.1), (0.4, 1.0), (1.0, 0.3)], rng=r)),
        (0.036, seg_voiced(0.340, [(0.0, 232), (0.35, 214), (0.75, 182), (1.0, 158)], "m", r,
                           nasal=True, nasal_pole=245, nasal_zero=1180,
                           jitter=1.2, shimmer=0.05, tilt_hz=2600, breathiness=0.09,
                           fry=[(0.0, 0.0), (0.62, 0.16), (1.0, 0.30)], gain=1.0,
                           fade_in=0.020, env_curve=[(0.0, 0.2), (0.18, 1.0), (0.65, 0.85), (1.0, 0.0)])),
    ]), vowel_f2=950),

    "aakh": _ettin_syl(0.34, lambda r: mix_segments(0.34, [
        (0.000, seg_voiced(0.262, [(0.0, 240), (0.45, 226), (1.0, 190)], "a", r,
                           f_glide={1: f2_trans(1150, post=1700, post_t=0.82)},
                           f_db=ETTIN_F_DB,
                           jitter=1.4, shimmer=0.05, tilt_hz=2600, breathiness=0.10,
                           fry=[(0.0, 0.0), (0.72, 0.15), (1.0, 0.28)], gain=1.0,
                           fade_out=0.020, env_curve=SYL_ENV)),
        (0.244, seg_fricative("kh", 0.092, f_hz=1500, q=2.5, rough_hz=34.0, rough_depth=0.68,
                              gain=0.42, env_curve=[(0.0, 0.25), (0.28, 1.0), (1.0, 0.0)], rng=r)),
    ]), vowel_f2=1150),

    "ekek": _ettin_syl(0.28, lambda r: mix_segments(0.28, [
        (0.000, seg_voiced(0.116, [(0.0, 265), (1.0, 248)], "e", r,
                           f_glide={1: f2_trans(1700, post=1820, post_t=0.72)},
                           f_db=ETTIN_F_DB,
                           jitter=1.3, shimmer=0.05, tilt_hz=2600, breathiness=0.10,
                           gain=1.0, env_curve=[(0.0, 0.0), (0.2, 1.0), (0.78, 0.82), (1.0, 0.0)])),
        (0.114, seg_stop("k", 0.008, 0.014, f_hz=1800, q=3.5, gain=0.52, rng=r)),
        (0.136, seg_voiced(0.114, [(0.0, 255), (1.0, 232)], "e", r,
                           f_glide={1: f2_trans(1700, pre=1820, post=1820)},
                           f_db=ETTIN_F_DB,
                           jitter=1.4, shimmer=0.05, tilt_hz=2600, breathiness=0.10,
                           fry=[(0.0, 0.0), (0.68, 0.14), (1.0, 0.26)], gain=0.95,
                           env_curve=[(0.0, 0.0), (0.18, 1.0), (0.75, 0.8), (1.0, 0.0)])),
        (0.248, seg_stop("k", 0.008, 0.015, f_hz=1780, q=3.5, gain=0.55, rng=r)),
    ]), vowel_f2=1700),

    "tktk": _ettin_syl(0.18, lambda r: mix_segments(0.18, [
        (0.004, seg_click(0.018, f_hz=1750, q=9.0, gain=0.82, rng=r)),
        (0.056, seg_click(0.018, f_hz=1450, q=9.5, gain=0.75, rng=r)),
        (0.100, seg_voiced(0.076, [(0.0, 200), (1.0, 175)], "uh", r,
                           f_db=ETTIN_F_DB,
                           jitter=1.5, shimmer=0.06, tilt_hz=2600, breathiness=0.11,
                           fry=[(0.0, 0.14), (1.0, 0.30)], gain=0.95,
                           env_curve=[(0.0, 0.0), (0.22, 1.0), (1.0, 0.0)])),
    ]), vowel_f2=1150),

    "kutt": _ettin_syl(0.22, lambda r: mix_segments(0.22, [
        (0.000, seg_stop("k", 0.006, 0.014, f_hz=1750, q=3.5, gain=0.54, rng=r)),
        (0.016, seg_voiced(0.170, [(0.0, 222), (0.5, 212), (1.0, 196)], "u", r,
                           f_glide={1: f2_trans(750, pre=1750, post=1750, pre_t=0.20, post_t=0.80)},
                           f_db=ETTIN_F_DB,
                           jitter=1.3, shimmer=0.05, tilt_hz=2600, breathiness=0.10,
                           fry=[(0.0, 0.0), (0.72, 0.14), (1.0, 0.25)], gain=1.0, env_curve=SYL_ENV_QUICK)),
        (0.186, seg_stop("t", 0.008, 0.014, f_hz=3400, q=3.8, gain=0.46, rng=r)),
    ]), vowel_f2=750),

    "chik": _ettin_syl(0.22, lambda r: mix_segments(0.22, [
        (0.000, seg_stop("ch", 0.005, 0.032, f_hz=2100, q=2.8, gain=0.40, rng=r)),
        (0.028, seg_voiced(0.160, [(0.0, 292), (0.5, 282), (1.0, 268)], "i", r,
                           f_glide={1: f2_trans(1900, pre=1750, post=1800)},
                           f_db=ETTIN_F_DB,
                           jitter=1.2, shimmer=0.05, tilt_hz=2600, breathiness=0.09,
                           fry=[(0.0, 0.0), (0.72, 0.12), (1.0, 0.24)], gain=1.0, env_curve=SYL_ENV_QUICK)),
        (0.188, seg_stop("k", 0.008, 0.015, f_hz=1800, q=3.5, gain=0.52, rng=r)),
    ]), vowel_f2=1900),

    "nnuh": _ettin_syl(0.30, lambda r: mix_segments(0.30, [
        (0.000, seg_voiced(0.112, [(0.0, 198), (1.0, 206)], "n", r,
                           nasal=True, nasal_pole=250, nasal_zero=1300,
                           jitter=1.0, shimmer=0.04, tilt_hz=2600, breathiness=0.08,
                           gain=0.90, fade_out=0.022,
                           env_curve=[(0.0, 0.0), (0.3, 1.0), (1.0, 0.9)])),
        (0.092, seg_voiced(0.205, [(0.0, 205), (0.5, 214), (1.0, 198)], "uh", r,
                           f_glide={1: f2_trans(1150, pre=1380, pre_t=0.20)},
                           f_db=ETTIN_F_DB,
                           jitter=1.3, shimmer=0.05, tilt_hz=2600, breathiness=0.10,
                           fry=[(0.0, 0.0), (0.72, 0.14), (1.0, 0.26)], gain=1.0,
                           fade_in=0.022, env_curve=[(0.0, 0.85), (0.28, 1.0), (0.72, 0.85), (1.0, 0.0)])),
    ]), vowel_f2=1150),

    "wukk": _ettin_syl(0.26, lambda r: mix_segments(0.26, [
        (0.000, seg_voiced(0.226, [(0.0, 212), (0.5, 204), (1.0, 188)], "u", r,
                           f_glide={1: [(0.0, 600), (0.28, 760), (0.78, 760), (1.0, 1750)]},
                           f_db=ETTIN_F_DB,
                           jitter=1.3, shimmer=0.05, tilt_hz=2600, breathiness=0.10,
                           fry=[(0.0, 0.0), (0.72, 0.14), (1.0, 0.26)], gain=1.0, env_curve=SYL_ENV)),
        (0.224, seg_stop("k", 0.010, 0.015, f_hz=1700, q=3.5, gain=0.56, rng=r)),
    ]), vowel_f2=750),

    "yikk": _ettin_syl(0.22, lambda r: mix_segments(0.22, [
        (0.000, seg_voiced(0.182, [(0.0, 322), (0.5, 308), (1.0, 288)], "i", r,
                           f_glide={1: f2_trans(1900, pre=2100, post=1800, pre_t=0.22, post_t=0.80)},
                           f_db=ETTIN_F_DB,
                           jitter=1.2, shimmer=0.05, tilt_hz=2600, breathiness=0.09,
                           fry=[(0.0, 0.0), (0.72, 0.12), (1.0, 0.24)], gain=1.0, env_curve=SYL_ENV_QUICK)),
        (0.180, seg_stop("k", 0.008, 0.014, f_hz=1800, q=3.6, gain=0.50, rng=r)),
        (0.194, seg_click(0.016, f_hz=1900, q=9.0, gain=0.52, rng=r)),
    ]), vowel_f2=1900),

    # --- B. Ettin emotional sounds (centroid 1200-2000 Hz, harm 0.80-0.95, -4 dBFS) ---
    "eow1": _ettin_emo(0.18, lambda r: mix_segments(0.18, [
        (0.000, seg_voiced(0.152, [(0.0, 345), (0.4, 305), (1.0, 238)], "uh", r,
                           f_glide={1: f2_trans(1150, post=1550, post_t=0.78)},
                           f_db=(0.0, -2.5, -8.5, -15.0),
                           jitter=1.9, shimmer=0.08, tilt_hz=5200, oq=0.50, breathiness=0.14,
                           fry=[(0.0, 0.05), (0.65, 0.26), (1.0, 0.48)], gain=1.0,
                           env_curve=[(0.0, 0.0), (0.12, 1.0), (0.75, 0.85), (1.0, 0.0)])),
        (0.130, seg_fricative("kh", 0.046, f_hz=1850, q=2.1, rough_hz=36.0, rough_depth=0.70,
                              gain=0.58, env_curve=[(0.0, 0.2), (0.3, 1.0), (1.0, 0.0)], rng=r)),
    ]), vowel_f2=1150),

    "eow2": _ettin_emo(0.30, lambda r: mix_segments(0.30, [
        (0.000, seg_voiced(0.246, [(0.0, 280), (0.32, 362), (0.65, 310), (1.0, 228)], "a", r,
                           f_glide={0: [(0.0, 650), (0.45, 580), (1.0, 480)],
                                    1: [(0.0, 1150), (0.55, 1100), (0.82, 950), (1.0, 1700)]},
                           f_db=(0.0, -2.5, -8.5, -15.0),
                           jitter=2.0, shimmer=0.09, tilt_hz=4200, oq=0.50, breathiness=0.14,
                           fry=[(0.0, 0.0), (0.58, 0.22), (1.0, 0.54)], gain=1.0,
                           env_curve=[(0.0, 0.0), (0.12, 1.0), (0.62, 0.9), (1.0, 0.0)])),
        (0.222, seg_stop("k", 0.012, 0.020, f_hz=1850, q=3.0, gain=0.68, rng=r)),
        (0.252, seg_fricative("kh", 0.044, f_hz=1950, q=2.2, rough_hz=34.0, rough_depth=0.68,
                              gain=0.52, rng=r)),
    ]), vowel_f2=1150),

    "eow3": _ettin_emo(0.27, lambda r: mix_segments(0.27, [
        (0.002, seg_click(0.018, f_hz=1800, q=9.5, palatal=True, gain=0.76, rng=r)),
        (0.016, seg_voiced(0.202, [(0.0, 382), (0.5, 345), (1.0, 298)], "i", r,
                           f_glide={1: f2_trans(1900, pre=1800, post=1750)},
                           f_db=(0.0, -2.0, -8.0, -14.0),
                           jitter=1.6, shimmer=0.08, tilt_hz=5200, oq=0.48, breathiness=0.12,
                           fry=[(0.0, 0.0), (0.70, 0.18), (1.0, 0.42)], gain=1.0,
                           env_curve=[(0.0, 0.0), (0.10, 1.0), (0.72, 0.85), (1.0, 0.0)])),
        (0.202, seg_fricative("kh", 0.062, f_hz=2050, q=2.1, rough_hz=36.0, rough_depth=0.68,
                              gain=0.58, env_curve=[(0.0, 0.3), (0.3, 1.0), (1.0, 0.0)], rng=r)),
    ]), vowel_f2=1900),

    "eflc": _ettin_emo(0.14, lambda r: mix_segments(0.14, [
        (0.000, seg_fricative("inhale", 0.064, f_hz=[(0.0, 1450), (1.0, 2350)], q=1.9,
                              rough_hz=32.0, rough_depth=0.35, gain=0.68,
                              env_curve=[(0.0, 0.1), (0.3, 1.0), (1.0, 0.25)], rng=r)),
        (0.056, seg_voiced(0.056, [(0.0, 315), (1.0, 285)], "uh", r,
                           f_db=(0.0, -2.5, -8.5, -15.0),
                           jitter=1.8, shimmer=0.08, tilt_hz=4200, breathiness=0.18,
                           gain=0.88, env_curve=[(0.0, 0.0), (0.25, 1.0), (1.0, 0.0)])),
        (0.108, seg_stop("k", 0.006, 0.016, f_hz=1950, q=3.2, gain=0.62, rng=r)),
    ])),

    "esne": _ettin_emo(0.40, lambda r: mix_segments(0.40, [
        (0.000, seg_fricative("h", 0.055, vowel="i", gain=0.38,
                              env_curve=[(0.0, 0.1), (0.5, 1.0), (1.0, 0.45)], rng=r)),
        (0.036, seg_voiced(0.116, [(0.0, 280), (1.0, 385)], "i", r,
                           f_db=(0.0, -2.5, -8.0, -14.0),
                           jitter=1.3, shimmer=0.05, tilt_hz=4200, breathiness=0.18,
                           gain=0.78, env_curve=[(0.0, 0.0), (0.35, 1.0), (1.0, 0.3)])),
        # Darker "tchk" burst (<= 150 ms total), centroid 2000-2600 Hz
        (0.170, seg_stop("ch", 0.006, 0.032, f_hz=2350, q=2.0, gain=0.92, rng=r)),
        (0.188, seg_fricative("kh", 0.128, f_hz=[(0.0, 2550), (0.5, 2200), (1.0, 1800)], q=1.5,
                              rough_hz=30.0, rough_depth=0.40, gain=0.98,
                              env_curve=[(0.0, 0.25), (0.10, 1.0), (0.55, 0.65), (1.0, 0.0)], rng=r)),
        (0.328, seg_click(0.020, f_hz=1900, q=8.5, gain=0.60, rng=r)),
    ])),

    "egl1": _ettin_emo(0.50, lambda r: mix_segments(0.50, [
        (0.000, seg_voiced(0.115, [(0.0, 305), (1.0, 272)], "e", r,
                           f_db=(0.0, -2.5, -8.5, -15.0),
                           jitter=1.8, shimmer=0.08, tilt_hz=4200, breathiness=0.20,
                           fry=0.20, gain=1.0, env_curve=[(0.0, 0.0), (0.2, 1.0), (0.75, 0.75), (1.0, 0.0)])),
        (0.118, seg_fricative("kh", 0.044, f_hz=1550, q=2.3, rough_hz=34.0, rough_depth=0.72, gain=0.35, rng=r)),
        (0.165, seg_voiced(0.115, [(0.0, 282), (1.0, 250)], "e", r,
                           f_db=(0.0, -2.5, -8.5, -15.0),
                           jitter=2.0, shimmer=0.08, tilt_hz=4200, breathiness=0.22,
                           fry=0.24, gain=0.92, env_curve=[(0.0, 0.0), (0.2, 1.0), (0.75, 0.7), (1.0, 0.0)])),
        (0.282, seg_fricative("kh", 0.044, f_hz=1500, q=2.3, rough_hz=34.0, rough_depth=0.72, gain=0.32, rng=r)),
        (0.330, seg_voiced(0.130, [(0.0, 258), (1.0, 222)], "e", r,
                           f_db=(0.0, -2.5, -8.5, -15.0),
                           jitter=2.2, shimmer=0.09, tilt_hz=4200, breathiness=0.24,
                           fry=[(0.0, 0.24), (1.0, 0.44)], gain=0.84,
                           env_curve=[(0.0, 0.0), (0.2, 1.0), (0.7, 0.65), (1.0, 0.0)])),
    ])),

    "egl2": _ettin_emo(1.00, lambda r: mix_segments(1.00, [
        (0.000, seg_voiced(0.095, [(0.0, 290), (1.0, 258)], "uh", r, f_db=(0.0, -2.5, -8.5, -15.0), jitter=2.0, shimmer=0.08, tilt_hz=4200, breathiness=0.22, fry=0.26, gain=0.95, env_curve=[(0.0, 0.0), (0.2, 1.0), (1.0, 0.0)])),
        (0.105, seg_click(0.015, f_hz=1750, q=9.0, gain=0.38, rng=r)),
        (0.125, seg_voiced(0.095, [(0.0, 282), (1.0, 248)], "uh", r, f_db=(0.0, -2.5, -8.5, -15.0), jitter=2.1, shimmer=0.08, tilt_hz=4200, breathiness=0.22, fry=0.28, gain=0.92, env_curve=[(0.0, 0.0), (0.2, 1.0), (1.0, 0.0)])),
        (0.240, seg_click(0.015, f_hz=1650, q=9.0, gain=0.36, rng=r)),
        (0.265, seg_voiced(0.105, [(0.0, 270), (1.0, 236)], "uh", r, f_db=(0.0, -2.5, -8.5, -15.0), jitter=2.2, shimmer=0.09, tilt_hz=4200, breathiness=0.24, fry=0.30, gain=0.88, env_curve=[(0.0, 0.0), (0.2, 1.0), (1.0, 0.0)])),
        (0.395, seg_click(0.015, f_hz=1550, q=9.0, gain=0.34, rng=r)),
        (0.425, seg_voiced(0.115, [(0.0, 256), (1.0, 224)], "uh", r, f_db=(0.0, -2.5, -8.5, -15.0), jitter=2.3, shimmer=0.09, tilt_hz=4200, breathiness=0.24, fry=0.32, gain=0.82, env_curve=[(0.0, 0.0), (0.2, 1.0), (1.0, 0.0)])),
        (0.575, seg_click(0.016, f_hz=1500, q=9.0, gain=0.32, rng=r)),
        (0.610, seg_voiced(0.125, [(0.0, 242), (1.0, 210)], "uh", r, f_db=(0.0, -2.5, -8.5, -15.0), jitter=2.4, shimmer=0.10, tilt_hz=4200, breathiness=0.25, fry=0.36, gain=0.76, env_curve=[(0.0, 0.0), (0.2, 1.0), (1.0, 0.0)])),
        (0.775, seg_click(0.016, f_hz=1450, q=9.0, gain=0.30, rng=r)),
        (0.815, seg_voiced(0.155, [(0.0, 228), (1.0, 188)], "uh", r, f_db=(0.0, -2.5, -8.5, -15.0), jitter=2.5, shimmer=0.10, tilt_hz=4200, breathiness=0.26, fry=0.40, gain=0.68, env_curve=[(0.0, 0.0), (0.2, 1.0), (1.0, 0.0)])),
    ])),

    "egl3": _ettin_emo(0.80, lambda r: mix_segments(0.80, [
        (0.000, seg_fricative("h", 0.038, vowel="i", gain=0.32, rng=r)),
        (0.028, seg_voiced(0.215, [(0.0, 385), (0.5, 372), (1.0, 345)], "i", r,
                           f_db=(0.0, -2.0, -8.0, -14.0),
                           jitter=1.6, shimmer=0.07, tilt_hz=4200, breathiness=0.20,
                           gain=1.0, env_curve=[(0.0, 0.0), (0.18, 1.0), (0.8, 0.78), (1.0, 0.0)])),
        (0.275, seg_fricative("h", 0.036, vowel="i", gain=0.30, rng=r)),
        (0.300, seg_voiced(0.185, [(0.0, 360), (1.0, 332)], "i", r,
                           f_db=(0.0, -2.0, -8.0, -14.0),
                           jitter=1.8, shimmer=0.07, tilt_hz=4200, breathiness=0.22,
                           fry=0.18, gain=0.92, env_curve=[(0.0, 0.0), (0.18, 1.0), (0.78, 0.72), (1.0, 0.0)])),
        (0.525, seg_fricative("h", 0.034, vowel="i", gain=0.28, rng=r)),
        (0.550, seg_voiced(0.155, [(0.0, 342), (1.0, 316)], "i", r,
                           f_db=(0.0, -2.0, -8.0, -14.0),
                           jitter=1.9, shimmer=0.08, tilt_hz=4200, breathiness=0.22,
                           fry=0.22, gain=0.88, env_curve=[(0.0, 0.0), (0.2, 1.0), (0.75, 0.7), (1.0, 0.0)])),
        (0.712, seg_stop("k", 0.010, 0.015, f_hz=1900, q=3.2, gain=0.60, rng=r)),
        (0.745, seg_click(0.020, f_hz=1850, q=9.5, gain=0.68, rng=r)),
    ])),

    # Kisses: 30-40 ms smacks, 3-6 dB louder relative to the hum
    "eks1": _ettin_emo(0.30, lambda r: mix_segments(0.30, [
        (0.000, seg_voiced(0.085, [(0.0, 224), (1.0, 236)], "m", r,
                           nasal=True, nasal_pole=240, nasal_zero=1150,
                           jitter=1.0, shimmer=0.04, tilt_hz=2000, breathiness=0.08,
                           gain=0.08, env_curve=[(0.0, 0.0), (0.25, 1.0), (0.82, 0.72), (1.0, 0.0)])),
        (0.095, seg_lip_smack(0.040, hp_hz=1200, pop_hz=2300, pre_click=True, gain=1.0, rng=r)),
        (0.130, seg_suck_transient(0.045, f_start=1200, f_end=2800, q=1.8, thump_gain=0.0, gain=0.72, rng=r)),
    ])),

    "eks2": _ettin_emo(1.30, lambda r: mix_segments(1.30, [
        (0.000, seg_voiced(0.700, [(0.0, 198), (0.5, 228), (1.0, 262)], "m", r,
                           nasal=True, nasal_pole=250, nasal_zero=1180,
                           jitter=1.0, shimmer=0.04, tilt_hz=2000, breathiness=0.08,
                           vibrato=(5.2, 1.5), gain=0.09,
                           env_curve=[(0.0, 0.0), (0.16, 1.0), (0.84, 0.9), (1.0, 0.0)])),
        (0.780, seg_lip_smack(0.038, hp_hz=1150, pop_hz=2250, pre_click=True, gain=1.0, rng=r)),
        (0.980, seg_lip_smack(0.038, hp_hz=1150, pop_hz=2300, pre_click=True, gain=0.96, rng=r)),
    ])),

    # Suckle: ettin dry lapping-tongue cycles (0.8 s loop, peak -11 dBFS)
    "esuk": _ettin_emo(0.80, lambda r: build_suckle_cycle(
        pulls=[
            dict(start_s=0.003, draw_dur=0.064, f_start=330, f_end=1020, q=3.2, lp_mult=1.35, hp_hz=200,
                 draw_gain=1.00, burst_ms=2.0,
                 clicks=[(0.064, 0.0064, 1720, 8.0, 4.6), (0.099, 0.0060, 2060, 8.5, 2.6)]),
            dict(start_s=0.305, draw_dur=0.068, f_start=350, f_end=1080, q=3.2, lp_mult=1.35, hp_hz=200,
                 draw_gain=1.04, burst_ms=2.0,
                 clicks=[(0.068, 0.0066, 1780, 8.0, 4.8), (0.104, 0.0060, 2120, 8.5, 2.8)]),
        ],
        gulp=dict(start_s=0.585, dur=0.108, f0_start=272, f0_end=215, click_hz=1550, click_q=7.0,
                  click_gain=0.45, vtable=ETTIN_VOWELS, vowel="u", f1_hz=270, lp_hz=850, tilt_hz=450,
                  fry=0.10, jitter=1.6, shimmer=0.05, breathiness=0.08, gain=0.92),
        total_dur=0.80, rng=r,
    ), peak_db=-11.0),

    "esnr": _ettin_emo(1.60, lambda r: mix_segments(1.60, [
        (0.000, seg_fricative("inhale", 0.80, f_hz=[(0.0, 750), (0.5, 1150), (1.0, 820)], q=1.6,
                              rough_hz=30.0, rough_depth=0.75, gain=0.48,
                              env_curve=[(0.0, 0.0), (0.18, 1.0), (0.75, 0.9), (1.0, 0.0)], rng=r)),
        (0.020, seg_voiced(0.76, [(0.0, 102), (0.5, 116), (1.0, 98)], "o", r,
                           f_db=ETTIN_F_DB,
                           jitter=2.8, shimmer=0.12, tilt_hz=2600, breathiness=0.14,
                           fry=0.42, tremolo=(30.0, 0.42), gain=0.95,
                           env_curve=[(0.0, 0.0), (0.22, 1.0), (0.78, 0.85), (1.0, 0.0)])),
        (0.950, seg_fricative("h", 0.56, vowel="u", gain=0.48,
                              env_curve=[(0.0, 0.0), (0.16, 1.0), (0.70, 0.72), (1.0, 0.0)], rng=r)),
        (1.500, seg_lip_smack(0.036, hp_hz=900, pop_hz=1750, pre_click=False, gain=0.80, rng=r)),
    ]), peak_db=-8.0),

    # --- C. Grendel sounds (LP 5 kHz, F1-F4 0/-3/-8/-14 dB, strong fry, breath 0.25-0.35, -6 dBFS) ---
    "gyl1": _grendel_emo(0.30, lambda r: mix_segments(0.30, [
        (0.000, seg_voiced(0.246, [(0.0, 182), (0.18, 128), (0.55, 102), (1.0, 88)], "a", r,
                           vtable=GRENDEL_VOWELS,
                           f_glide={1: f2_trans(1800, pre=1550, post=1950, pre_t=0.20, post_t=0.80)},
                           f_db=GRENDEL_F_DB,
                           jitter=3.8, shimmer=0.14, tilt_hz=5200, oq=0.48,
                           breathiness=0.25, fry=[(0.0, 0.30), (0.4, 0.44), (1.0, 0.56)],
                           trill=(24.0, 0.28), gain=1.0,
                           env_curve=[(0.0, 0.0), (0.09, 1.0), (0.72, 0.85), (1.0, 0.0)])),
        (0.218, seg_fricative("kh", 0.052, f_hz=1750, q=1.9, rough_hz=32.0, rough_depth=0.75,
                              gain=0.52, env_curve=[(0.0, 0.3), (0.25, 1.0), (1.0, 0.0)], rng=r)),
        (0.262, seg_stop("k", 0.006, 0.018, f_hz=1850, q=2.8, gain=0.62, rng=r)),
    ])),

    "gyl2": _grendel_emo(0.25, lambda r: mix_segments(0.25, [
        (0.000, seg_stop("b", 0.008, 0.014, f_hz=850, q=2.2, gain=0.55, rng=r)),
        (0.014, seg_voiced(0.188, [(0.0, 142), (0.4, 114), (1.0, 94)], "a", r,
                           vtable=GRENDEL_VOWELS,
                           f_glide={1: f2_trans(1800, pre=1500, post=1950, pre_t=0.20, post_t=0.80)},
                           f_db=GRENDEL_F_DB,
                           jitter=3.6, shimmer=0.13, tilt_hz=5200, oq=0.48,
                           breathiness=0.25, fry=0.46, gain=1.0,
                           env_curve=[(0.0, 0.0), (0.10, 1.0), (0.72, 0.82), (1.0, 0.0)])),
        (0.190, seg_fricative("kh", 0.038, f_hz=1700, q=2.0, rough_hz=30.0, rough_depth=0.72, gain=0.48, rng=r)),
        (0.220, seg_stop("k", 0.006, 0.016, f_hz=1800, q=2.8, gain=0.58, rng=r)),
    ])),

    "gyl3": _grendel_emo(0.45, lambda r: mix_segments(0.45, [
        (0.000, seg_voiced(0.165, [(0.0, 122), (1.0, 102)], "o", r,
                           vtable=GRENDEL_VOWELS,
                           f_glide={1: f2_trans(950, post=1100, post_t=0.78)},
                           f_db=GRENDEL_F_DB,
                           jitter=3.6, shimmer=0.13, tilt_hz=5200, oq=0.50,
                           breathiness=0.25, fry=0.42, gain=1.0, fade_out=0.025,
                           env_curve=[(0.0, 0.0), (0.2, 1.0), (1.0, 0.92)])),
        (0.140, seg_voiced(0.185, [(0.0, 104), (1.0, 88)], "r", r,
                           vtable=GRENDEL_VOWELS,
                           f_db=GRENDEL_F_DB,
                           jitter=4.0, shimmer=0.14, tilt_hz=5200, oq=0.48,
                           breathiness=0.26, fry=0.48, trill=(24.0, 0.48),
                           gain=0.95, fade_in=0.024, fade_out=0.024,
                           env_curve=[(0.0, 0.9), (0.5, 1.0), (1.0, 0.85)])),
        (0.300, seg_voiced(0.145, [(0.0, 90), (1.0, 76)], "u", r,
                           vtable=GRENDEL_VOWELS,
                           f_glide={1: f2_trans(800, pre=1080, pre_t=0.25)},
                           f_db=GRENDEL_F_DB,
                           jitter=4.2, shimmer=0.15, tilt_hz=5200, oq=0.50,
                           breathiness=0.26, fry=0.52,
                           gain=0.82, fade_in=0.022,
                           env_curve=[(0.0, 0.85), (0.5, 0.6), (1.0, 0.0)])),
    ])),

    "gsne": _grendel_emo(0.45, lambda r: mix_segments(0.45, [
        (0.000, seg_fricative("inhale", 0.175, f_hz=[(0.0, 1050), (1.0, 1850)], q=1.7,
                              rough_hz=28.0, rough_depth=0.68, gain=0.48,
                              env_curve=[(0.0, 0.1), (0.35, 1.0), (1.0, 0.35)], rng=r)),
        (0.018, seg_voiced(0.155, [(0.0, 94), (1.0, 118)], "r", r,
                           vtable=GRENDEL_VOWELS,
                           f_db=GRENDEL_F_DB,
                           jitter=3.8, shimmer=0.13, tilt_hz=5200,
                           breathiness=0.26, fry=0.44, trill=(25.0, 0.32), gain=0.88,
                           env_curve=[(0.0, 0.0), (0.3, 1.0), (1.0, 0.25)])),
        (0.185, seg_stop("ch", 0.005, 0.028, f_hz=1700, q=1.6, gain=0.82, rng=r)),
        (0.200, seg_fricative("kh", 0.098, f_hz=[(0.0, 2050), (0.5, 1550), (1.0, 1100)], q=1.5,
                              rough_hz=30.0, rough_depth=0.52, gain=0.72,
                              env_curve=[(0.0, 0.2), (0.12, 1.0), (0.60, 0.65), (1.0, 0.0)], rng=r)),
        (0.255, seg_voiced(0.190, [(0.0, 118), (0.5, 98), (1.0, 82)], "uh", r,
                           vtable=GRENDEL_VOWELS,
                           f_db=GRENDEL_F_DB,
                           jitter=3.6, shimmer=0.13, tilt_hz=5200,
                           breathiness=0.25, fry=0.42, gain=1.05,
                           env_curve=[(0.0, 0.0), (0.15, 1.0), (0.72, 0.65), (1.0, 0.0)])),
    ])),

    "gcof": _grendel_emo(0.40, lambda r: mix_segments(0.40, [
        (0.000, seg_stop("k", 0.004, 0.026, f_hz=1700, q=2.0, gain=0.64, rng=r)),
        (0.024, seg_voiced(0.088, [(0.0, 120), (1.0, 98)], "uh", r,
                           vtable=GRENDEL_VOWELS,
                           f_glide={1: f2_trans(1150, pre=1650, pre_t=0.22)},
                           f_db=GRENDEL_F_DB,
                           jitter=3.6, shimmer=0.13, tilt_hz=5200,
                           breathiness=0.25, fry=0.40, gain=1.0,
                           env_curve=[(0.0, 0.0), (0.16, 1.0), (0.70, 0.72), (1.0, 0.0)])),
        (0.175, seg_stop("k", 0.004, 0.026, f_hz=1650, q=2.0, gain=0.60, rng=r)),
        (0.199, seg_voiced(0.092, [(0.0, 114), (1.0, 92)], "uh", r,
                           vtable=GRENDEL_VOWELS,
                           f_glide={1: f2_trans(1150, pre=1600, pre_t=0.22)},
                           f_db=GRENDEL_F_DB,
                           jitter=3.8, shimmer=0.13, tilt_hz=5200,
                           breathiness=0.25, fry=0.42, gain=0.96,
                           env_curve=[(0.0, 0.0), (0.16, 1.0), (0.70, 0.70), (1.0, 0.0)])),
    ])),

    # Kisses: 30-40 ms smacks, 3-6 dB louder relative to the grunt
    "gks1": _grendel_emo(0.32, lambda r: mix_segments(0.32, [
        (0.000, seg_voiced(0.095, [(0.0, 108), (1.0, 92)], "m", r,
                           vtable=GRENDEL_VOWELS, nasal=True, nasal_pole=220, nasal_zero=1100,
                           jitter=3.8, shimmer=0.14, tilt_hz=2600, breathiness=0.22,
                           fry=0.48, gain=0.08,
                           env_curve=[(0.0, 0.0), (0.22, 1.0), (0.82, 0.72), (1.0, 0.0)])),
        (0.105, seg_lip_smack(0.040, hp_hz=820, pop_hz=1700, pre_click=True, gain=1.0, rng=r)),
        (0.140, seg_suck_transient(0.045, f_start=800, f_end=2000, q=1.8, thump_gain=0.0, gain=0.65, rng=r)),
    ])),

    "gks2": _grendel_emo(1.40, lambda r: mix_segments(1.40, [
        (0.000, seg_voiced(0.950, [(0.0, 78), (0.55, 92), (1.0, 112)], "o", r,
                           vtable=GRENDEL_VOWELS,
                           f_glide={1: [(0.0, 920), (0.5, 980), (1.0, 1120)]},
                           f_db=GRENDEL_F_DB,
                           jitter=3.6, shimmer=0.13, tilt_hz=4500,
                           breathiness=0.28, fry=0.48, tremolo=(25.0, 0.42), gain=0.12,
                           env_curve=[(0.0, 0.0), (0.14, 1.0), (0.85, 0.9), (1.0, 0.0)])),
        (1.010, seg_lip_smack(0.038, hp_hz=850, pop_hz=1900, pre_click=True, gain=1.0, rng=r)),
        (1.210, seg_lip_smack(0.036, hp_hz=850, pop_hz=1950, pre_click=True, gain=0.92, rng=r)),
    ])),

    # Suckle: grendel deep slurpy cycles with growled gulp (0.8 s loop, peak -10 dBFS)
    "gsuk": _grendel_emo(0.80, lambda r: build_suckle_cycle(
        pulls=[
            dict(start_s=0.003, draw_dur=0.112, f_start=260, f_end=880, q=2.5, lp_mult=1.40, hp_hz=140,
                 slurp_depth=0.55, slurp_lp_hz=60.0, f_wobble=0.08,
                 draw_gain=1.00, burst_ms=2.3,
                 clicks=[(0.110, 0.0074, 2150, 8.5, 4.0)]),
            dict(start_s=0.295, draw_dur=0.118, f_start=280, f_end=960, q=2.5, lp_mult=1.40, hp_hz=140,
                 slurp_depth=0.65, slurp_lp_hz=65.0, f_wobble=0.09,
                 draw_gain=1.08, burst_ms=2.3,
                 clicks=[(0.116, 0.0076, 2320, 8.5, 4.2)]),
        ],
        gulp=dict(start_s=0.565, dur=0.138, f0_start=202, f0_end=150, click_hz=1250, click_q=6.5,
                  click_gain=0.45, vtable=GRENDEL_VOWELS, vowel="u", f1_hz=200, lp_hz=620, tilt_hz=320,
                  fry=0.24, jitter=2.6, shimmer=0.09, breathiness=0.14, gain=1.05),
        total_dur=0.80, rng=r,
    ), peak_db=-10.0),

    # --- D. Norn suckle: light, small pulls with higher clicks (0.8 s loop, peak -12 dBFS) ---
    "nsuk": _norn_emo(0.80, lambda r: build_suckle_cycle(
        pulls=[
            dict(start_s=0.003, draw_dur=0.105, f_start=520, f_end=1280, q=2.9, lp_mult=1.28, hp_hz=260,
                 slurp_depth=0.18, slurp_lp_hz=45.0,
                 draw_gain=1.00, burst_ms=2.3,
                 clicks=[(0.103, 0.0072, 3220, 11.5, 4.0)]),
            dict(start_s=0.300, draw_dur=0.110, f_start=560, f_end=1360, q=2.9, lp_mult=1.28, hp_hz=260,
                 slurp_depth=0.20, slurp_lp_hz=45.0,
                 draw_gain=1.05, burst_ms=2.3,
                 clicks=[(0.108, 0.0072, 3380, 11.5, 4.4)]),
        ],
        gulp=dict(start_s=0.595, dur=0.105, f0_start=382, f0_end=312, click_hz=1850, click_q=7.5,
                  click_gain=0.40, vtable=NORN_VOWELS, vowel="m", f1_hz=360, lp_hz=1000, tilt_hz=600,
                  fry=0.04, jitter=1.2, shimmer=0.04, breathiness=0.07, gain=0.90),
        total_dur=0.80, rng=r,
    ), peak_db=-12.0),

}

# The suckles (owner's picks of 2026-12-19, round 2 variant A each) are
# seeded with their audition names, so the shipped files are the very ones
# heard in "suckling round 2.wav"
SEED_AS = {"nsuk": "nsuk_a", "gsuk": "gsuk_a", "esuk": "esuk_a"}

SUCK_DESCRIPTIONS = {
    "nsuk": "norn: 2 light rising pulls (520-1420 Hz) with 3.3 kHz clicks + soft ~350 Hz gulp",
    "gsuk": "grendel: 2 deep slurpy pulls (260-960 Hz) with 2.2 kHz clicks + growled ~175 Hz gulp",
    "esuk": "ettin: 2 short dry lapping pulls (50-66 ms) with double clicks (1.7/2.1 kHz) + ~250 Hz gulp",
}


# ---------------------------------------------------------------------------
# Rendering & Previews
# ---------------------------------------------------------------------------

PHRASES = [
    [["tokk", "hurr"]],
    [["klok", "ekek", "oktk"]],
    [["mmok", "aakh"], ["shuk", "dukh"]],
    [["tikk", "tktk", "hahk"]],
    [["krru", "hmmn"], ["khuh", "kutt", "ruhm"]],
    [["chik", "yikk", "wukk", "hurr"]],
]


def render_sound(name):
    rec = RECIPES[name]
    rng = make_rng(SEED_AS.get(name, name))
    raw = rec["fn"](rng)
    return post_process(raw, rec["kind"], rec["peak_db"], lp4_hz=rec.get("lp4_hz"))


def build_phrase_audio(words, rendered):
    """Assemble one ettin phrase following the game engine's tick cadence."""
    events = []
    t_s = 0.0
    max_end = 0.0
    for wi, word in enumerate(words):
        if wi > 0:
            t_s += 0.200
        for name in word:
            sig = rendered[name]
            dur = sig.size / float(SR)
            events.append((t_s, sig))
            max_end = max(max_end, t_s + dur)
            delay_ticks = 2 if dur <= 0.26 + 1e-6 else 3
            t_s += delay_ticks * 0.100
    return mix_segments(max_end, events)


def bubble_text(words):
    return " ".join("-".join(w) for w in words) + "!"


def write_previews(outdir, rendered):
    os.makedirs(outdir, exist_ok=True)

    gap_phrase = seg_silence(1.2)
    speech_chunks = []
    start_lines = []
    cursor = 0.0
    for idx, words in enumerate(PHRASES, start=1):
        p_sig = build_phrase_audio(words, rendered)
        p_txt = bubble_text(words)
        with open(os.path.join(outdir, f"phrase {idx}.txt"), "w", encoding="utf-8") as fh:
            fh.write(p_txt + "\n")
        start_lines.append(f"phrase {idx}: {cursor:.3f} s  {p_txt}")
        speech_chunks.append(p_sig)
        cursor += p_sig.size / float(SR)
        if idx < len(PHRASES):
            speech_chunks.append(gap_phrase)
            cursor += 1.2
    write_wav_16(os.path.join(outdir, "speech samples.wav"), np.concatenate(speech_chunks))
    with open(os.path.join(outdir, "speech samples.txt"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(start_lines) + "\n")

    emo_order = ["eow1", "eow2", "eow3", "eflc", "esne", "egl1", "egl2", "egl3", "eks1", "eks2", "esnr"]
    gap_emo = seg_silence(0.7)
    emo_chunks = []
    for name in emo_order:
        emo_chunks.append(rendered[name])
        emo_chunks.append(gap_emo)
    write_wav_16(os.path.join(outdir, "emotions.wav"), np.concatenate(emo_chunks))

    suck_groups = ["nsuk", "gsuk", "esuk"]
    suck_events = []
    suck_lines = []
    cur = 0.0
    for gi, name in enumerate(suck_groups):
        sig = rendered[name]
        suck_lines.append(f"{name}: {cur:.3f} s  {SUCK_DESCRIPTIONS[name]}")
        for k in range(5):
            suck_events.append((cur + k * 1.0, sig))
        cur += 5.0
        if gi < len(suck_groups) - 1:
            cur += 1.5
    write_wav_16(os.path.join(outdir, "suckling.wav"), mix_segments(cur, suck_events))
    with open(os.path.join(outdir, "suckling.txt"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(suck_lines) + "\n")

    ng_order = ["gyl1", "gyl2", "gyl3", "gsne", "gcof", "gks1", "gks2", "gsuk", "nsuk"]
    ng_chunks = []
    for name in ng_order:
        ng_chunks.append(rendered[name])
        ng_chunks.append(gap_emo)
    write_wav_16(os.path.join(outdir, "norn and grendel gaps.wav"), np.concatenate(ng_chunks))


def print_list():
    print(f"{'name':<8} {'kind':<8} {'role':<10} {'dur (s)':>7}")
    print(f"{'-'*8} {'-'*8} {'-'*10} {'-'*7}")
    for name, rec in RECIPES.items():
        print(f"{name:<8} {rec['kind']:<8} {rec['role']:<10} {rec['dur']:>7.2f}")


def main(argv=None):
    parser = argparse.ArgumentParser(description="From-scratch creature-voice synthesizer.")
    parser.add_argument("--list", action="store_true", help="Print table of sounds and exit.")
    parser.add_argument("--previews", metavar="OUTDIR", help="Render sounds and listening previews into OUTDIR.")
    parser.add_argument("outdir", nargs="?", help="Output directory for WAV files.")
    parser.add_argument("names", nargs="*", help="Optional subset of sound names to render.")
    args = parser.parse_args(argv)

    if args.list:
        print_list()
        return 0

    t0 = time.perf_counter()

    if args.previews:
        outdir = args.previews
        os.makedirs(outdir, exist_ok=True)
        rendered = {}
        for name in RECIPES:
            sig = render_sound(name)
            rendered[name] = sig
            write_wav_16(os.path.join(outdir, f"{name}.wav"), sig)
        write_previews(outdir, rendered)
        dt = time.perf_counter() - t0
        print(f"Rendered {len(rendered)} sounds + previews -> {outdir}/ ({dt:.2f} s)")
        return 0

    if not args.outdir:
        parser.print_help(sys.stderr)
        return 2

    names = args.names if args.names else list(RECIPES.keys())
    missing = [n for n in names if n not in RECIPES]
    if missing:
        print(f"Unknown sound(s): {', '.join(missing)}", file=sys.stderr)
        return 2

    os.makedirs(args.outdir, exist_ok=True)
    for name in names:
        sig = render_sound(name)
        write_wav_16(os.path.join(args.outdir, f"{name}.wav"), sig)
    dt = time.perf_counter() - t0
    print(f"Rendered {len(names)} sound(s) -> {args.outdir}/ ({dt:.2f} s)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
