#!/usr/bin/env python3
"""Procedural audio for Battle Zone Rampage.

Every sound effect and both music loops are synthesised from scratch here
(oscillators, filtered noise, envelopes), so the output is original work,
released as CC0 along with this script.

Usage:  python tools/gen_audio.py [output_root]   (default: project root)
Writes  assets/audio/sfx/*.wav  (mono, 44.1 kHz, 16-bit)
        assets/audio/music/*.wav (mono, 32 kHz, 16-bit; convert to .ogg with
        the bzr_wav2ogg tool, see README)
Requires numpy. Deterministic: the same script always produces the same files.
"""

import os
import sys
import wave

import numpy as np

SR = 44100
rng = np.random.default_rng(20240607)


# ---------------------------------------------------------------- primitives

def t_axis(dur, sr=SR):
    return np.arange(int(dur * sr)) / sr


def noise(dur, sr=SR):
    return rng.uniform(-1.0, 1.0, int(dur * sr))


def sweep_phase(f0, f1, dur, sr=SR, curve="exp"):
    n = int(dur * sr)
    if curve == "exp" and f0 > 0 and f1 > 0:
        f = f0 * (f1 / f0) ** (np.arange(n) / max(1, n - 1))
    else:
        f = np.linspace(f0, f1, n)
    return 2 * np.pi * np.cumsum(f) / sr


def sine(f0, dur, f1=None, sr=SR):
    return np.sin(sweep_phase(f0, f1 if f1 is not None else f0, dur, sr))


def saw(f0, dur, f1=None, sr=SR):
    ph = sweep_phase(f0, f1 if f1 is not None else f0, dur, sr) / (2 * np.pi)
    return 2.0 * (ph - np.floor(ph + 0.5))


def square(f0, dur, f1=None, duty=0.5, sr=SR):
    ph = sweep_phase(f0, f1 if f1 is not None else f0, dur, sr) / (2 * np.pi)
    return np.where((ph % 1.0) < duty, 1.0, -1.0)


def tri(f0, dur, f1=None, sr=SR):
    ph = sweep_phase(f0, f1 if f1 is not None else f0, dur, sr) / (2 * np.pi)
    return 4.0 * np.abs((ph % 1.0) - 0.5) - 1.0


def env_exp(n_or_sig, decay, attack=0.002, sr=SR):
    n = n_or_sig if isinstance(n_or_sig, int) else len(n_or_sig)
    t = np.arange(n) / sr
    e = np.exp(-t / max(decay, 1e-4))
    a = int(attack * sr)
    if a > 0:
        e[:a] *= np.linspace(0, 1, a)
    return e


def env_adsr(n, a, d, s, r, sr=SR):
    a, d, r = int(a * sr), int(d * sr), int(r * sr)
    sus = max(0, n - a - d - r)
    e = np.concatenate([np.linspace(0, 1, a, endpoint=False), np.linspace(1, s, d, endpoint=False),
                        np.full(sus, s), np.linspace(s, 0, r)])
    if len(e) < n:
        e = np.pad(e, (0, n - len(e)))
    return e[:n]


def lowpass(x, cutoff, sr=SR):
    """One-pole low-pass; cutoff may be a scalar or a per-sample array."""
    c = np.broadcast_to(np.asarray(cutoff, dtype=float), x.shape)
    a = 1.0 - np.exp(-2 * np.pi * c / sr)
    y = np.empty_like(x)
    acc = 0.0
    for i in range(len(x)):
        acc += a[i] * (x[i] - acc)
        y[i] = acc
    return y


def lowpass_fast(x, cutoff, sr=SR):
    """Fixed-cutoff two-pole low-pass via scipy-free IIR (vectorised in blocks)."""
    a = 1.0 - np.exp(-2 * np.pi * cutoff / sr)
    y = np.empty_like(x)
    acc = 0.0
    # Python loop is fine for short effects; music uses band-limited oscillators instead.
    for i in range(len(x)):
        acc += a * (x[i] - acc)
        y[i] = acc
    y2 = np.empty_like(y)
    acc = 0.0
    for i in range(len(y)):
        acc += a * (y[i] - acc)
        y2[i] = acc
    return y2


def highpass(x, cutoff, sr=SR):
    return x - lowpass(x, cutoff, sr)


def bandpass(x, lo, hi, sr=SR):
    return highpass(lowpass(x, hi, sr), lo, sr)


def drive(x, amount):
    return np.tanh(x * amount) / np.tanh(amount)


def pad_to(x, n):
    return np.pad(x, (0, max(0, n - len(x))))[:n]


def mix(*parts):
    n = max(len(p) for p in parts)
    out = np.zeros(n)
    for p in parts:
        out[:len(p)] += p
    return out


def delay(x, seconds, feedback=0.35, taps=4, sr=SR):
    d = int(seconds * sr)
    out = np.pad(x, (0, d * taps))
    for k in range(1, taps + 1):
        out[d * k:d * k + len(x)] += x * (feedback ** k)
    return out


def fade_tail(x, seconds=0.01, sr=SR):
    n = min(len(x), int(seconds * sr))
    if n > 0:
        x = x.copy()
        x[-n:] *= np.linspace(1, 0, n)
    return x


def normalize(x, peak=0.89):
    m = np.max(np.abs(x))
    return x * (peak / m) if m > 0 else x


def write_wav(path, x, sr=SR):
    x = np.clip(x, -1.0, 1.0)
    data = (x * 32767).astype("<i2").tobytes()
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(data)


def note_hz(name):
    names = {"C": -9, "C#": -8, "D": -7, "D#": -6, "E": -5, "F": -4, "F#": -3, "G": -2, "G#": -1, "A": 0, "A#": 1, "B": 2}
    pitch, octave = name[:-1], int(name[-1])
    return 440.0 * 2 ** ((names[pitch] + 12 * (octave - 4)) / 12)


# ---------------------------------------------------------------- effects

def blip(f0, f1, dur, wave_fn=sine, decay=None, vol=1.0):
    x = wave_fn(f0, dur, f1)
    return x * env_exp(len(x), decay or dur / 3) * vol


def fx_ui_hover():
    return blip(1500, 1700, 0.045, sine, 0.012, 0.5)


def fx_ui_click():
    return mix(blip(900, 1300, 0.06, tri, 0.02), noise(0.01) * 0.25 * env_exp(int(0.01 * SR), 0.003))


def fx_ui_back():
    return blip(1100, 600, 0.09, tri, 0.03)


def fx_ui_error():
    a = square(180, 0.09) * env_exp(int(0.09 * SR), 0.05) * 0.5
    return mix(a, np.pad(a, (int(0.11 * SR), 0)))


def fx_shot_rifle():
    n = 0.16
    body = square(1300, n, 280, duty=0.3) * env_exp(int(n * SR), 0.035)
    crack = highpass(noise(0.05), 2500) * env_exp(int(0.05 * SR), 0.01)
    thump = sine(160, 0.09, 70) * env_exp(int(0.09 * SR), 0.03)
    return normalize(mix(lowpass(body, 5000) * 0.55, crack * 0.8, thump * 0.6))


def fx_shot_scatter():
    n = 0.45
    blast = lowpass(noise(n), np.linspace(6000, 400, int(n * SR))) * env_exp(int(n * SR), 0.09)
    boom = sine(120, 0.3, 45) * env_exp(int(0.3 * SR), 0.1)
    clack = highpass(noise(0.03), 3000) * env_exp(int(0.03 * SR), 0.006)
    return normalize(drive(mix(blast * 1.2, boom * 1.1, clack * 0.5), 2.0))


def fx_shot_rail():
    n = 0.7
    zap = saw(2600, n, 160) * env_exp(int(n * SR), 0.18)
    ring = sine(3200, n, 2400) * env_exp(int(n * SR), 0.25) * 0.4
    crack = highpass(noise(0.08), 1800) * env_exp(int(0.08 * SR), 0.02)
    sub = sine(90, 0.35, 40) * env_exp(int(0.35 * SR), 0.12)
    return normalize(mix(lowpass(zap, 7000) * 0.6, ring, crack, sub * 0.8))


def fx_shot_rocket():
    n = 0.6
    whoosh = lowpass(noise(n), np.linspace(900, 3500, int(n * SR))) * env_adsr(int(n * SR), 0.02, 0.1, 0.6, 0.4)
    thump = sine(140, 0.25, 50) * env_exp(int(0.25 * SR), 0.08)
    pop = highpass(noise(0.04), 1500) * env_exp(int(0.04 * SR), 0.01)
    return normalize(mix(whoosh * 0.9, thump, pop * 0.6))


def fx_shot_bouncer():
    n = 0.25
    bloop = sine(520, n, 180) * env_exp(int(n * SR), 0.08)
    wob = sine(260, n, 120) * env_exp(int(n * SR), 0.05) * 0.5
    puff = lowpass(noise(0.08), 1500) * env_exp(int(0.08 * SR), 0.02) * 0.5
    return normalize(mix(bloop, wob, puff))


def fx_explosion():
    n = 1.6
    body = lowpass(noise(n), np.geomspace(5000, 180, int(n * SR))) * env_exp(int(n * SR), 0.35, 0.004)
    sub = sine(85, 0.9, 28) * env_exp(int(0.9 * SR), 0.3)
    crackle = highpass(noise(n), 2000) * (rng.random(int(n * SR)) > 0.985) * env_exp(int(n * SR), 0.4) * 2.0
    return normalize(drive(mix(body * 1.6, sub * 1.4, crackle * 0.5), 2.5))


def fx_impact():
    return normalize(mix(highpass(noise(0.05), 2200) * env_exp(int(0.05 * SR), 0.008),
                         sine(1800, 0.04, 900) * env_exp(int(0.04 * SR), 0.01) * 0.4)) * 0.8


def fx_hit_flesh():
    n = 0.12
    thud = lowpass(noise(n), 900) * env_exp(int(n * SR), 0.03)
    tone = sine(220, n, 110) * env_exp(int(n * SR), 0.04)
    return normalize(mix(thud * 1.5, tone * 0.8))


def fx_hitmarker():
    return normalize(mix(sine(2400, 0.05) * env_exp(int(0.05 * SR), 0.012), sine(3600, 0.04) * env_exp(int(0.04 * SR), 0.008) * 0.4)) * 0.8


def fx_kill_confirm():
    a = sine(note_hz("E6"), 0.12) * env_exp(int(0.12 * SR), 0.05)
    b = sine(note_hz("B6"), 0.3) * env_exp(int(0.3 * SR), 0.1)
    return normalize(mix(a, np.pad(b, (int(0.07 * SR), 0)) * 0.9, np.pad(tri(note_hz("E7"), 0.25) * env_exp(int(0.25 * SR), 0.06) * 0.25, (int(0.07 * SR), 0))))


def fx_death():
    n = 0.9
    fall = saw(600, n, 70) * env_exp(int(n * SR), 0.3)
    burst = lowpass(noise(0.4), 2000) * env_exp(int(0.4 * SR), 0.08)
    return normalize(mix(lowpass(fall, 2500) * 0.7, burst))


def fx_jump():
    return normalize(mix(blip(260, 620, 0.12, sine, 0.05), lowpass(noise(0.08), 1200) * env_exp(int(0.08 * SR), 0.02) * 0.3)) * 0.7


def fx_land():
    return normalize(mix(lowpass(noise(0.15), 500) * env_exp(int(0.15 * SR), 0.04), sine(90, 0.12, 50) * env_exp(int(0.12 * SR), 0.04) * 0.8)) * 0.8


def fx_jetpack():
    n = 1.2
    base = lowpass(noise(n), 1100)
    flutter = 1.0 + 0.25 * np.sin(2 * np.pi * 23 * t_axis(n)) + 0.1 * np.sin(2 * np.pi * 7 * t_axis(n))
    hiss = highpass(noise(n), 3000) * 0.15
    x = (base * flutter + hiss)
    # Seamless loop: crossfade the last 0.2 s into the start.
    k = int(0.2 * SR)
    fade = np.linspace(0, 1, k)
    x[:k] = x[:k] * fade + x[-k:] * (1 - fade)
    return normalize(x[:-k]) * 0.7


def fx_dash():
    n = 0.28
    return normalize(lowpass(noise(n), np.geomspace(500, 6000, int(n * SR))) * env_adsr(int(n * SR), 0.01, 0.05, 0.6, 0.2))


def click(freq=2500, dur=0.025, vol=1.0):
    return (bandpass(noise(dur), freq * 0.5, freq * 1.5) + sine(freq * 0.6, dur) * 0.3) * env_exp(int(dur * SR), dur / 4) * vol


def fx_reload():
    out = np.zeros(int(0.75 * SR))
    for at, f, v in ((0.0, 1800, 0.8), (0.18, 900, 0.6), (0.5, 2600, 1.0), (0.56, 1400, 0.7)):
        c = click(f, 0.05, v)
        i = int(at * SR)
        out[i:i + len(c)] += c
    slide = bandpass(noise(0.25), 800, 2500) * env_adsr(int(0.25 * SR), 0.03, 0.05, 0.5, 0.1) * 0.3
    out[int(0.22 * SR):int(0.22 * SR) + len(slide)] += slide
    return normalize(out)


def fx_dryfire():
    return normalize(click(3000, 0.03)) * 0.8


def fx_switch():
    a = click(2000, 0.03, 0.7)
    b = click(1200, 0.04, 1.0)
    return normalize(mix(a, np.pad(b, (int(0.07 * SR), 0)))) * 0.8


def arpeggio(notes, step, dur_each, wave_fn=sine, decay=0.12, vol=1.0):
    total = int((step * (len(notes) - 1) + dur_each) * SR)
    out = np.zeros(total)
    for i, nm in enumerate(notes):
        tone = wave_fn(note_hz(nm), dur_each) * env_exp(int(dur_each * SR), decay)
        s = int(i * step * SR)
        out[s:s + len(tone)] += tone
    return out * vol


def fx_pickup_health():
    return normalize(arpeggio(["C6", "E6", "G6", "C7"], 0.05, 0.22, sine, 0.08))


def fx_pickup_armor():
    n = 0.5
    t = t_axis(n)
    fm = np.sin(2 * np.pi * 880 * t + 3 * np.sin(2 * np.pi * 1320 * t) * env_exp(len(t), 0.1))
    return normalize(mix(fm * env_exp(len(t), 0.15), arpeggio(["A5", "E6"], 0.06, 0.25, tri, 0.08) * 0.4))


def fx_pickup_weapon():
    c = click(1600, 0.05, 1.0)
    ring = sine(1200, 0.4, 1100) * env_exp(int(0.4 * SR), 0.12) * 0.35
    clack = np.pad(click(900, 0.05, 1.0), (int(0.09 * SR), 0))
    return normalize(mix(c, ring, clack))


def fx_pickup_power():
    n = 0.8
    t = t_axis(n)
    rise = saw(300, n, 1800) * (0.6 + 0.4 * np.sin(2 * np.pi * 18 * t)) * env_adsr(len(t), 0.02, 0.2, 0.7, 0.3)
    return normalize(mix(lowpass(rise, 4000), arpeggio(["G5", "D6", "G6"], 0.12, 0.3, sine, 0.1) * 0.6))


def fx_pickup_spawn():
    n = 0.6
    shimmer = sum(sine(f, n) * env_exp(int(n * SR), 0.2) for f in (1760, 2217, 2637)) / 3
    return normalize(shimmer * env_adsr(int(n * SR), 0.1, 0.1, 0.8, 0.3)) * 0.6


def fx_aegis():
    n = 0.8
    hum = (saw(110, n, 220) * 0.5 + sine(220, n, 440)) * env_adsr(int(n * SR), 0.05, 0.2, 0.6, 0.4)
    return normalize(mix(lowpass(hum, 1800), arpeggio(["E6", "B6"], 0.1, 0.4, sine, 0.15) * 0.5))


def fx_cloak():
    n = 0.7
    t = t_axis(n)
    sw = lowpass(noise(n), np.geomspace(6000, 300, len(t))) * env_adsr(len(t), 0.02, 0.2, 0.5, 0.3)
    phase = sine(900, n, 200) * env_exp(len(t), 0.2) * 0.4
    return normalize(sw + phase)


def fx_gravity_well():
    n = 1.1
    t = t_axis(n)
    wob = sine(160, n, 40) * (0.6 + 0.4 * np.sin(2 * np.pi * np.linspace(4, 14, len(t)) * t))
    rumble = lowpass(noise(n), 300) * 0.8
    return normalize(drive((wob + rumble) * env_adsr(len(t), 0.05, 0.3, 0.7, 0.5), 1.5))


def fx_scan():
    ping = sine(1500, 0.25) * env_exp(int(0.25 * SR), 0.06)
    return normalize(delay(ping, 0.16, 0.45, 4))


def fx_adrenaline():
    beat = mix(sine(60, 0.12) * env_exp(int(0.12 * SR), 0.04), np.pad(sine(55, 0.12) * env_exp(int(0.12 * SR), 0.04) * 0.7, (int(0.16 * SR), 0)))
    rise = lowpass(saw(200, 0.6, 900), 2500) * env_adsr(int(0.6 * SR), 0.05, 0.2, 0.6, 0.3) * 0.4
    return normalize(mix(beat * 1.4, rise))


def fx_shield_break():
    n = 0.6
    glass = highpass(noise(n), 4000) * env_exp(int(n * SR), 0.09)
    tinkles = sum(sine(f, n, f * 0.8) * env_exp(int(n * SR), 0.08 + 0.03 * i) for i, f in enumerate((3100, 4200, 5300)))
    return normalize(glass + tinkles * 0.3)


def fx_grenade_throw():
    n = 0.22
    return normalize(bandpass(noise(n), 400, 2500) * env_adsr(int(n * SR), 0.03, 0.05, 0.5, 0.1)) * 0.7


def fx_bounce():
    return normalize(mix(sine(1400, 0.08, 900) * env_exp(int(0.08 * SR), 0.02), click(3000, 0.02, 0.5))) * 0.7


def fx_jumppad():
    n = 0.45
    t = t_axis(n)
    boing = sine(180, n, 700) * (1 + 0.3 * np.sin(2 * np.pi * 30 * t)) * env_exp(len(t), 0.18)
    return normalize(boing + lowpass(noise(n), 2000) * env_exp(len(t), 0.05) * 0.4)


def fx_countdown():
    return normalize(square(880, 0.14, duty=0.5) * env_adsr(int(0.14 * SR), 0.003, 0.02, 0.6, 0.05) * 0.5)


def chord(notes, dur, wave_fn=saw, cutoff=2500, attack=0.01, release=0.3):
    n = int(dur * SR)
    x = sum(wave_fn(note_hz(nm), dur) for nm in notes) / len(notes)
    return lowpass_fast(x, cutoff) * env_adsr(n, attack, 0.1, 0.8, release)


def fx_fight():
    c = chord(["D4", "A4", "D5", "F#5"], 0.7, saw, 2800)
    hit = lowpass(noise(0.3), 1500) * env_exp(int(0.3 * SR), 0.06)
    return normalize(drive(mix(c, hit * 0.8, sine(73, 0.5) * env_exp(int(0.5 * SR), 0.2)), 1.6))


def fx_announce():
    a = chord(["C5", "G5"], 0.16, square, 3000, 0.005, 0.05)
    b = chord(["E5", "B5"], 0.3, square, 3000, 0.005, 0.2)
    return normalize(mix(a, np.pad(b, (int(0.14 * SR), 0)))) * 0.7


def fx_victory():
    seq = arpeggio(["C5", "E5", "G5", "C6"], 0.13, 0.35, saw, 0.2)
    final = chord(["C5", "E5", "G5", "C6"], 1.0, saw, 3500, 0.01, 0.6)
    out = mix(lowpass_fast(seq, 3500), np.pad(final, (int(0.52 * SR), 0)))
    return normalize(out)


def fx_defeat():
    seq = arpeggio(["G4", "F4", "D#4", "C4"], 0.22, 0.5, tri, 0.3)
    low = chord(["C3", "D#3", "G3"], 1.2, saw, 900, 0.05, 0.8)
    return normalize(mix(seq, np.pad(low, (int(0.66 * SR), 0)) * 0.7))


def fx_respawn():
    n = 0.7
    rise = sine(300, n, 1400) * env_adsr(int(n * SR), 0.05, 0.2, 0.6, 0.3)
    sparkle = highpass(noise(n), 5000) * env_adsr(int(n * SR), 0.2, 0.2, 0.5, 0.2) * 0.2
    return normalize(mix(rise, sparkle, arpeggio(["G5", "B5", "D6"], 0.08, 0.3, sine, 0.08) * 0.4))


def fx_low_health():
    b1 = sine(55, 0.14) * env_exp(int(0.14 * SR), 0.05)
    b2 = sine(50, 0.14) * env_exp(int(0.14 * SR), 0.05) * 0.7
    return normalize(lowpass(mix(b1, np.pad(b2, (int(0.2 * SR), 0))), 400)) * 0.8


EFFECTS = {
    "ui_hover": fx_ui_hover, "ui_click": fx_ui_click, "ui_back": fx_ui_back, "ui_error": fx_ui_error,
    "shot_rifle": fx_shot_rifle, "shot_scatter": fx_shot_scatter, "shot_rail": fx_shot_rail,
    "shot_rocket": fx_shot_rocket, "shot_bouncer": fx_shot_bouncer, "explosion": fx_explosion,
    "impact": fx_impact, "hit_flesh": fx_hit_flesh, "hitmarker": fx_hitmarker, "kill_confirm": fx_kill_confirm,
    "death": fx_death, "jump": fx_jump, "land": fx_land, "jetpack": fx_jetpack, "dash": fx_dash,
    "reload": fx_reload, "dryfire": fx_dryfire, "switch": fx_switch, "pickup_health": fx_pickup_health,
    "pickup_armor": fx_pickup_armor, "pickup_weapon": fx_pickup_weapon, "pickup_power": fx_pickup_power,
    "pickup_spawn": fx_pickup_spawn, "aegis": fx_aegis, "cloak": fx_cloak, "gravity_well": fx_gravity_well,
    "scan": fx_scan, "adrenaline": fx_adrenaline, "shield_break": fx_shield_break,
    "grenade_throw": fx_grenade_throw, "bounce": fx_bounce, "jumppad": fx_jumppad, "countdown": fx_countdown,
    "fight": fx_fight, "announce": fx_announce, "victory": fx_victory, "defeat": fx_defeat,
    "respawn": fx_respawn, "low_health": fx_low_health,
}


# ---------------------------------------------------------------- music

MSR = 32000


def m_axis(dur):
    return np.arange(int(dur * MSR)) / MSR


def osc_saw(freq, dur, detune=0.0):
    t = m_axis(dur)
    ph = freq * (1 + detune) * t
    return 2.0 * (ph - np.floor(ph + 0.5))


def osc_sine(freq, dur):
    return np.sin(2 * np.pi * freq * m_axis(dur))


def osc_pulse(freq, dur, duty=0.5):
    ph = (freq * m_axis(dur)) % 1.0
    return np.where(ph < duty, 1.0, -1.0)


def smooth(x, cutoff):
    """Cheap low-pass for music: moving average + one-pole via cumulative trick (vectorised)."""
    k = max(1, int(MSR / cutoff / 2))
    c = np.cumsum(np.insert(x, 0, 0.0))
    y = (c[k:] - c[:-k]) / k
    return np.pad(y, (k - 1, 0))


def menv(n, a, d, s, r):
    return env_adsr(n, a, d, s, r, MSR)


def place(buf, sig, start):
    i = int(start * MSR)
    if i >= len(buf):
        return
    j = min(len(buf), i + len(sig))
    buf[i:j] += sig[:j - i]


def place_wrap(buf, sig, start):
    """Adds a signal, wrapping its tail to the start so the loop is seamless."""
    i = int(start * MSR) % len(buf)
    n = len(sig)
    first = min(n, len(buf) - i)
    buf[i:i + first] += sig[:first]
    if first < n:
        buf[:n - first] += sig[first:]


def kick(dur=0.35):
    t = m_axis(dur)
    f = 50 + 110 * np.exp(-t * 28)
    ph = 2 * np.pi * np.cumsum(f) / MSR
    return np.sin(ph) * np.exp(-t * 9) * 1.1


def snare(dur=0.25):
    t = m_axis(dur)
    nz = rng.uniform(-1, 1, len(t))
    body = np.sin(2 * np.pi * 190 * t) * np.exp(-t * 25)
    return (smooth(nz, 6000) * 0.8 + nz * 0.3) * np.exp(-t * 14) + body * 0.5


def hat(dur=0.06, open_=False):
    t = m_axis(dur)
    nz = rng.uniform(-1, 1, len(t))
    hp = nz - smooth(nz, 3000)
    return hp * np.exp(-t * (18 if open_ else 70))


def music_battle():
    bpm = 128
    beat = 60 / bpm
    bars = 32
    total = bars * 4 * beat
    out = np.zeros(int(total * MSR))
    prog = [("D2", ["D4", "F4", "A4"]), ("A#1", ["A#3", "D4", "F4"]), ("F2", ["F4", "A4", "C5"]), ("C2", ["C4", "E4", "G4"])]
    lead_pattern = [0, 2, 1, 2, 0, 2, 1, 3]
    for bar in range(bars):
        root, triad = prog[bar % 4]
        t0 = bar * 4 * beat
        section = bar // 8  # 0 intro-ish, 1 full, 2 breakdown, 3 full
        # Drums
        for b in range(4):
            if section != 2 or b % 2 == 0:
                place_wrap(out, kick() * 0.9, t0 + b * beat)
            if b in (1, 3) and section != 0:
                place_wrap(out, snare() * 0.45, t0 + b * beat)
            for h in range(2 if section == 0 else 4):
                step = beat / (2 if section == 0 else 4)
                place_wrap(out, hat(open_=(h == 2)) * (0.22 if h % 2 == 0 else 0.13), t0 + b * beat + h * step)
        # Bass: driving eighths with octave jumps
        rf = note_hz(root)
        for e in range(8):
            f = rf * (2 if e in (3, 7) else 1)
            n = beat / 2
            s = osc_saw(f, n * 0.95) + osc_pulse(f / 2, n * 0.95, 0.5) * 0.5
            s = smooth(s, 900 if section == 2 else 1600) * menv(len(s), 0.004, 0.08, 0.6, 0.05)
            place_wrap(out, s * 0.33, t0 + e * n)
        # Pad chords (whole bar)
        pad = sum(osc_saw(note_hz(nm), 4 * beat, d) for nm in triad for d in (-0.004, 0.004)) / 6
        pad = smooth(pad, 1200) * menv(len(pad), 0.25, 0.5, 0.7, 0.6)
        place_wrap(out, pad * (0.16 if section != 2 else 0.24), t0)
        # Lead arpeggio (16ths) in full sections
        if section in (1, 3):
            for s16 in range(16):
                nm = triad[lead_pattern[s16 % 8] % 3]
                f = note_hz(nm) * (2 if s16 % 8 >= 4 else 1)
                n = beat / 4
                tone = osc_pulse(f, n * 0.8, 0.25) * menv(int(n * 0.8 * MSR), 0.003, 0.05, 0.3, 0.04)
                place_wrap(out, smooth(tone, 3500) * 0.09, t0 + s16 * n)
    out = np.tanh(out * 1.4) / np.tanh(1.4)
    return normalize(out, 0.85)


def music_menu():
    bpm = 84
    beat = 60 / bpm
    bars = 24
    total = bars * 4 * beat
    out = np.zeros(int(total * MSR))
    prog = [("A2", ["A3", "C4", "E4", "G4"]), ("F2", ["F3", "A3", "C4", "E4"]), ("C3", ["C4", "E4", "G4", "B4"]),
            ("G2", ["G3", "B3", "D4", "F#4"])]
    arp = [0, 1, 2, 3, 2, 1, 2, 3]
    for bar in range(bars):
        root, chord_notes = prog[bar % 4]
        t0 = bar * 4 * beat
        pad = sum(osc_saw(note_hz(nm), 4 * beat + 1.0, d) for nm in chord_notes for d in (-0.006, 0.006)) / 8
        pad = smooth(pad, 900) * menv(len(pad), 1.2, 0.5, 0.8, 1.2)
        place_wrap(out, pad * 0.22, t0)
        bass = osc_sine(note_hz(root), 4 * beat) * menv(int(4 * beat * MSR), 0.05, 0.5, 0.7, 0.4)
        place_wrap(out, bass * 0.25, t0)
        if bar >= 4:
            for e in range(8):
                nm = chord_notes[arp[e]]
                n = beat / 2
                tone = osc_sine(note_hz(nm) * 2, n * 1.6) * menv(int(n * 1.6 * MSR), 0.005, 0.2, 0.2, 0.3)
                place_wrap(out, tone * 0.07, t0 + e * n)
                place_wrap(out, tone * 0.03, t0 + e * n + beat * 0.75)  # soft echo
        if bar >= 8 and bar < 20:
            for b in (0, 2):
                place_wrap(out, kick() * 0.35, t0 + b * beat)
            for b in range(4):
                place_wrap(out, hat() * 0.06, t0 + b * beat + beat / 2)
    return normalize(out, 0.8)


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    sfx_dir = os.path.join(root, "assets", "audio", "sfx")
    for name, fn in EFFECTS.items():
        x = np.clip(fn(), -1.0, 1.0)
        if name != "jetpack":  # the jetpack loop must not fade (it would click at the seam)
            x = fade_tail(x, 0.005)
        write_wav(os.path.join(sfx_dir, name + ".wav"), x)
        print(f"sfx  {name:14s} {len(x) / SR:5.2f}s")
    music_dir = os.path.join(root, "assets", "audio", "music")
    for name, fn in (("menu", music_menu), ("battle", music_battle)):
        x = fn()
        write_wav(os.path.join(music_dir, name + ".wav"), x, MSR)
        print(f"music {name:13s} {len(x) / MSR:5.1f}s")


if __name__ == "__main__":
    main()
