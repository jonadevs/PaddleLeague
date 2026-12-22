"""Compose and render Paddle League's own music: the menu track and the quiet last-minute layer.

Everything is synthesised here from sine series and seeded noise. No samples, presets or borrowed melodies.
Run it with any Python that has numpy (Tools/Audio/BuildMusic.ps1 uses Blender's):

    python RenderMusic.py <output folder>

Both tracks share D major and 96 BPM, so one bar is exactly 2.5 s. The menu track is 40 bars (100 s). The last-minute
layer is 24 bars (60 s), so its position can follow the match clock and its last bar ends on the whistle.

Seams: notes, delays and reverb all wrap around the end of the loop (circular mixing), so the first sample follows the
last one like any other. Nothing fades at the ends.
"""
import json
import sys
import wave
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

RATE = 48000
BPM = 96
BEAT = RATE * 60 // BPM            # 30000 samples
BAR = 4 * BEAT                     # 120000 samples, 2.5 s
STEP = BEAT // 4                   # a sixteenth
TABLE = 2048
NAMES = {"C": 0, "C#": 1, "D": 2, "Eb": 3, "E": 4, "F": 5, "F#": 6, "G": 7, "G#": 8, "A": 9, "Bb": 10, "B": 11}


def hz(note):
    """'F#3' to a frequency."""
    return 440.0 * 2 ** ((NAMES[note[:-1]] + 12 * (int(note[-1]) + 1) - 69) / 12)


# ---------------------------------------------------------------- instruments

def table(freq, cutoff, shape="saw", slope=12.0):
    """One cycle with its harmonics already rolled off, so nothing can alias and every tone starts out warm."""
    count = max(1, min(TABLE // 2 - 1, int(16000 / freq)))
    n = np.arange(1, count + 1)
    if shape == "saw":
        level = 1.0 / n
    elif shape == "square":
        level = np.where(n % 2 == 1, 1.0 / n, 0.12 / n)
    else:  # triangle
        level = np.where(n % 2 == 1, 1.0 / n**2, 0.05 / n**2)
    level = level / np.sqrt(1 + (n * freq / cutoff) ** (slope / 3))
    spectrum = np.zeros(TABLE // 2 + 1, complex)
    # A fixed scatter of phases keeps the peaks low without touching the tone.
    spectrum[1:count + 1] = level * np.exp(1j * (n * n * 0.7 - np.pi / 2))
    return np.fft.irfft(spectrum, TABLE) * TABLE / 2


def read(cycle, phase):
    """Linear table lookup. Phase counts cycles."""
    x = (phase % 1.0) * TABLE
    i = x.astype(np.int64)
    part = x - i
    i %= TABLE
    return cycle[i] * (1 - part) + cycle[(i + 1) % TABLE] * part


def envelope(length, attack, hold, release, curve=1.0):
    """Raised-cosine attack and release around a hold, in samples. No corners, so no clicks."""
    env = np.ones(length)
    a = min(attack, length)
    env[:a] = 0.5 - 0.5 * np.cos(np.pi * np.arange(a) / a)
    start = min(hold, length)
    r = min(release, length - start)
    if r:
        env[start:start + r] *= (0.5 + 0.5 * np.cos(np.pi * np.arange(r) / r)) ** curve
        env[start + r:] = 0
    return env


def edge(length, samples=160):
    """Bring a decaying sound to exactly zero."""
    env = np.ones(length)
    env[-samples:] = 0.5 + 0.5 * np.cos(np.pi * np.arange(1, samples + 1) / samples)
    return env


class Mix:
    """A stereo loop. Anything past the end lands at the start."""

    def __init__(self, bars):
        self.length = bars * BAR
        self.data = np.zeros((2, self.length))

    def add(self, at, sound, gain=1.0, pan=0.0):
        """Mono (n,) or stereo (2, n) at a sample position. Constant-power pan."""
        if sound.ndim == 1:
            angle = (pan + 1) * np.pi / 4
            sound = np.stack((sound * np.cos(angle), sound * np.sin(angle))) * np.sqrt(2)
        at = int(at) % self.length
        while sound.shape[1]:
            part = min(self.length - at, sound.shape[1])
            self.data[:, at:at + part] += gain * sound[:, :part]
            sound, at = sound[:, part:], 0


def pad(notes, bars, rng, bright=2500.0, swell=0.5):
    """Three detuned saws a side for each note, opening slowly."""
    hold = int(bars * BAR)
    length = hold + int(1.3 * RATE)
    t = np.arange(length) / RATE
    amp = envelope(length, int(0.55 * RATE), hold - int(0.1 * RATE), int(1.35 * RATE))
    open_up = swell * (0.5 - 0.5 * np.cos(2 * np.pi * np.minimum(t / (hold / RATE), 1.0)))
    out = np.zeros((2, length))
    for note in notes:
        f = hz(note)
        dark, light = table(f, 750), table(f, bright)
        for side in (0, 1):
            for cents in ((-7.0, 1.5, 6.0), (-5.5, -1.0, 8.0))[side]:
                drift = 1.2 * np.sin(2 * np.pi * (0.17 * t + rng.random()))
                phase = np.cumsum(f * 2 ** ((cents + drift) / 1200)) / RATE + rng.random()
                out[side] += (1 - open_up) * read(dark, phase) + open_up * read(light, phase)
    return out * amp / (3 * np.sqrt(len(notes)))


def pluck(note, velocity, rng, decay=0.42, bright=5200.0):
    """A soft picked synth: the top closes faster than the note fades."""
    length = int(decay * 3.2 * RATE)
    t = np.arange(length) / RATE
    f = hz(note)
    phase = f * t + rng.random()
    tone = np.zeros(length)
    for cents, level in ((-3.0, 0.5), (3.5, 0.5)):
        p = phase * 2 ** (cents / 1200)
        top = np.exp(-t / (decay * 0.36))
        tone += level * (read(table(f, 900, "square"), p) + velocity * top * read(table(f, bright, "saw"), p))
    amp = np.minimum(t / 0.004, 1) * np.exp(-t / decay)
    return tone * amp * velocity * edge(length)


def bass(note, beats, velocity=1.0, bright=420.0):
    """Round triangle with a little saw on top and a clean sine underneath."""
    hold = int(beats * BEAT * 0.94)
    length = hold + int(0.09 * RATE)
    t = np.arange(length) / RATE
    f = hz(note)
    tone = 0.62 * np.sin(2 * np.pi * f * t) + 0.42 * read(table(f, 700, "triangle"), f * t)
    tone += 0.36 * read(table(f, bright, "saw"), f * t) * (0.45 + 0.55 * np.exp(-t / 0.16))
    amp = envelope(length, int(0.009 * RATE), hold, int(0.085 * RATE)) * (0.72 + 0.28 * np.exp(-t / 0.3))
    return np.tanh(1.15 * tone * amp) * velocity


def lead(note, beats, velocity=1.0):
    """A mellow, breathy voice with late vibrato."""
    hold = int(beats * BEAT)
    length = hold + int(0.42 * RATE)
    t = np.arange(length) / RATE
    f = hz(note)
    vibrato = 7.0 * np.clip((t - 0.28) / 0.5, 0, 1) * np.sin(2 * np.pi * 4.7 * t)
    scoop = -28.0 * np.exp(-t / 0.035)
    phase = np.cumsum(f * 2 ** ((vibrato + scoop) / 1200)) / RATE
    tone = 0.7 * read(table(f, 1800, "triangle"), phase) + 0.42 * read(table(f, 2200, "square"), phase * 1.0015)
    return tone * velocity * envelope(length, int(0.045 * RATE), hold - int(0.05 * RATE), int(0.45 * RATE))


def band(noise, low, high):
    """Smooth band-pass of a short noise burst."""
    f = np.fft.rfftfreq(noise.size, 1 / RATE)
    shape = 1 / np.sqrt(1 + (f / high) ** 6) * (f / low) ** 3 / np.sqrt(1 + (f / low) ** 6)
    return np.fft.irfft(np.fft.rfft(noise) * shape, noise.size)


def kick(velocity=1.0):
    t = np.arange(int(0.34 * RATE)) / RATE
    phase = np.cumsum(47 + 88 * np.exp(-t / 0.028)) / RATE
    tone = np.sin(2 * np.pi * phase) * np.exp(-t / 0.105) * np.minimum(t / 0.0025, 1)
    return np.tanh(1.5 * tone) * velocity * edge(t.size, 900)


def snare(rng, velocity=1.0):
    """Soft and wide, with the short held tail of the period instead of a crack."""
    t = np.arange(int(0.42 * RATE)) / RATE
    body = 0.55 * np.sin(2 * np.pi * np.cumsum(172 + 46 * np.exp(-t / 0.02)) / RATE) * np.exp(-t / 0.07)
    gate = np.where(t < 0.15, 0.36, 0.36 * np.exp(-(t - 0.15) / 0.035))
    out = []
    for _ in range(2):
        noise = rng.standard_normal(t.size)
        out.append(body + 0.5 * band(noise, 900, 5200) * (0.7 * np.exp(-t / 0.05) + gate))
    return np.stack(out) * np.minimum(t / 0.002, 1) * velocity * edge(t.size, 900)


def hat(rng, velocity=1.0, decay=0.028):
    t = np.arange(int(max(decay * 7, 0.06) * RATE)) / RATE
    return band(rng.standard_normal(t.size), 6200, 11500) * np.exp(-t / decay) * np.minimum(t / 0.001, 1) * velocity * edge(t.size)


def tom(note, velocity=1.0):
    t = np.arange(int(0.45 * RATE)) / RATE
    f = hz(note)
    phase = np.cumsum(f * (1 + 0.5 * np.exp(-t / 0.03))) / RATE
    return np.sin(2 * np.pi * phase) * np.exp(-t / 0.13) * np.minimum(t / 0.003, 1) * velocity * edge(t.size, 900)


# ---------------------------------------------------------------- loop-wide processing, all circular

def convolve(data, impulse):
    """Circular convolution, so tails from the last bar ring over the first."""
    size = data.shape[1]
    if impulse.ndim == 1:
        impulse = np.stack((impulse, impulse))
    return np.fft.irfft(np.fft.rfft(data, axis=1) * np.fft.rfft(impulse, size, axis=1), size, axis=1)


def room(rng, seconds, dark=3600.0):
    """A plate from decaying noise. High notes die sooner."""
    n = int(seconds * 1.6 * RATE)
    t = np.arange(n) / RATE
    out = []
    for _ in range(2):
        low = band(rng.standard_normal(n), 180, dark * 0.45) * np.exp(-6.9 * t / seconds)
        high = band(rng.standard_normal(n), dark * 0.45, dark) * np.exp(-6.9 * t / (seconds * 0.55))
        out.append((low + 0.7 * high) * np.minimum(t / 0.018, 1) * edge(n, 4000))
    impulse = np.stack(out)
    return impulse / np.sqrt((impulse**2).sum(axis=1, keepdims=True))


def echo(steps, feedback, repeats=6):
    """Ping-pong echo as an impulse, each repeat darker."""
    n = steps * STEP * (repeats + 1)
    out = np.zeros((2, n))
    for r in range(1, repeats + 1):
        width = 6 + 5 * r
        tap = np.hanning(width + 2)[1:-1]
        at = r * steps * STEP
        for side in (0, 1):
            level = feedback**r * (1.0 if (r + side) % 2 else 0.35)
            out[side, at - width // 2:at - width // 2 + width] += level * tap / tap.sum()
    return out


def pump(length, hits, depth, recover=0.24):
    """The pads lean back from each kick."""
    gain = np.ones(length)
    n = int(recover * 1.6 * RATE)
    t = np.arange(n) / RATE
    dip = 1 - depth * np.exp(-t / (recover * 0.45)) * np.minimum(t / 0.008, 1) * edge(n, 2000)
    for at in hits:
        where = (int(at) + np.arange(n)) % length
        gain[where] = np.minimum(gain[where], dip)
    return gain


def equalise(data, points):
    """A smooth curve through (Hz, dB) points on a log axis."""
    f = np.fft.rfftfreq(data.shape[1], 1 / RATE)
    x = np.log2(np.maximum(f, 1.0))
    curve = np.interp(x, [np.log2(p[0]) for p in points], [p[1] for p in points])
    return np.fft.irfft(np.fft.rfft(data, axis=1) * 10 ** (curve / 20), data.shape[1], axis=1)


# ---------------------------------------------------------------- composition

# Voicings are spread by hand: root for the bass, four or five pad notes that move as little as possible, and the
# notes the arpeggio walks through.
CHORDS = {
    "Dmaj9":  ("D2", ["A3", "C#4", "E4", "F#4"], ["A3", "F#4", "A4", "C#5", "E5", "F#5"]),
    "F#m7":   ("F#2", ["A3", "C#4", "E4", "F#4"], ["C#4", "E4", "A4", "C#5", "E5", "F#5"]),
    "Bm9":    ("B1", ["A3", "D4", "F#4", "C#5"], ["B3", "F#4", "A4", "C#5", "D5", "F#5"]),
    "Gmaj9":  ("G1", ["A3", "B3", "D4", "F#4"], ["D4", "F#4", "A4", "B4", "D5", "F#5"]),
    "Em9":    ("E2", ["G3", "B3", "D4", "F#4"], ["B3", "E4", "F#4", "B4", "D5", "F#5"]),
    "A9sus":  ("A1", ["G3", "B3", "D4", "E4"], ["A3", "D4", "G4", "B4", "D5", "E5"]),
    "A13":    ("A1", ["G3", "B3", "C#4", "F#4"], ["A3", "E4", "F#4", "B4", "C#5", "F#5"]),
    "D/F#":   ("F#2", ["A3", "D4", "E4", "A4"], ["D4", "F#4", "A4", "D5", "E5", "A5"]),
    "Bbmaj9": ("Bb1", ["A3", "C4", "D4", "F4"], ["D4", "F4", "A4", "C5", "D5", "F5"]),
    "C6/9":   ("C2", ["G3", "A3", "D4", "E4"], ["C4", "E4", "A4", "C5", "D5", "G5"]),
    "Gm9":    ("G1", ["Bb3", "D4", "F4", "A4"], ["D4", "G4", "A4", "C5", "D5", "F5"]),
}

VERSE = ["Dmaj9", "Dmaj9", "F#m7", "Bm9", "Gmaj9", "Gmaj9", "Em9", "A9sus"]
ANSWER = ["Dmaj9", "Dmaj9", "D/F#", "Gmaj9", "Em9", "Em9", "A9sus", "A13"]
LIFT = ["Bbmaj9", "C6/9", "Dmaj9", "Dmaj9", "Bbmaj9", "Gm9", "Em9", "A9sus"]
OPEN_ROAD = ["Em9", "Em9", "Gmaj9", "Gmaj9", "F#m7", "Bm9", "Gmaj9", "A9sus"]
HOME = ["Dmaj9", "Dmaj9", "F#m7", "Bm9", "Gmaj9", "Em9", "A9sus", "A13"]

# Which arpeggio note sounds on each sixteenth, or None. Two bars, with holes so it breathes.
ARP = [0, None, 2, 3, None, 4, 2, None, 3, None, 5, 4, None, 2, 3, None,
       1, None, 3, 2, None, 5, 3, None, 4, None, 2, 3, None, 1, 4, None]
# The sparse version for the open middle section.
ARP_OPEN = [0, None, None, 3, None, None, 4, None, None, None, 5, None, None, None, 2, None,
            1, None, None, 2, None, None, 5, None, None, None, 4, None, None, None, 3, None]

# Melody: (bar, beat, note, beats, velocity). Long notes on colour tones, answered by short falling figures.
TUNE = [
    # Answer: two calls and a reply that climbs instead of falling
    (8, 1.5, "E5", 1.75, .8), (8, 3.5, "C#5", .5, .6), (9, 0, "F#5", 2.25, .85), (9, 2.75, "A4", .75, .6),
    (10, .5, "D5", 1.0, .7), (10, 1.75, "E5", 2.0, .8), (11, 1.0, "B4", 2.5, .75),
    (12, 1.5, "D5", 1.25, .75), (12, 3.0, "E5", .75, .7), (13, 0, "F#5", 2.75, .85),
    (14, 1.0, "E5", .75, .7), (14, 2.0, "D5", 1.5, .75), (15, 0, "B4", 1.5, .75), (15, 2.0, "C#5", 1.5, .7),
    # Lift: held notes over the borrowed chords
    (16, .5, "A4", 1.5, .7), (16, 2.5, "C5", 1.0, .7), (17, 0, "D5", 1.0, .75), (17, 1.5, "G5", 2.0, .8),
    (18, 0, "F#5", 3.0, .85), (19, 1.5, "E5", .75, .65), (19, 2.5, "A4", 1.25, .65),
    (20, .5, "F5", 2.0, .8), (20, 3.0, "D5", .75, .65), (21, 0, "A4", 2.5, .75), (22, 1.0, "B4", 1.0, .7),
    (22, 2.5, "D5", 1.25, .75), (23, 0, "E5", 3.0, .8),
    # Home: the first call returns an octave of space later, ending open so the loop can start again
    (32, 1.5, "E5", 1.75, .8), (32, 3.5, "C#5", .5, .6), (33, 0, "A4", 2.75, .75),
    (34, .5, "C#5", 1.0, .7), (34, 1.75, "E5", 1.75, .8), (35, 1.0, "C#5", 2.25, .75),
    (36, 1.5, "F#5", 2.0, .8), (37, .5, "E5", 1.0, .75), (37, 2.0, "D5", 1.5, .7),
    (38, 0, "B4", 1.75, .7), (38, 2.5, "E5", 1.25, .7), (39, .5, "C#5", 2.0, .65),
]


def menu():
    rng = np.random.default_rng(1986)
    chords = VERSE + ANSWER + LIFT + OPEN_ROAD + HOME
    bars = len(chords)
    pads, arps, low, tune, drums, wash = (Mix(bars) for _ in range(6))
    kicks = []

    bar = 0
    while bar < bars:
        run = 2 if bar + 1 < bars and chords[bar + 1] == chords[bar] else 1
        lifted = 16 <= bar < 24
        pads.add(bar * BAR, pad(CHORDS[chords[bar]][1], run, rng, 3200 if lifted else 2500, .62 if lifted else .5))
        bar += run

    for bar, name in enumerate(chords):
        root, _, walk = CHORDS[name]
        section = bar // 8
        pattern = ARP_OPEN if section == 3 else ARP
        # Rises over the first section and stays below the melody later.
        shade = (.55 + .45 * min(bar / 6, 1)) if section == 0 else (.86, .8, .9, .92)[section - 1]
        for step in range(16):
            index = pattern[(bar % 2) * 16 + step]
            if index is None:
                continue
            accent = 1.0 if step % 8 == 0 else .82 if step % 2 == 0 else .68
            late = (STEP // 9 if step % 2 else 0) + int(rng.normal(0, 70))
            arps.add(bar * BAR + step * STEP + late, pluck(walk[index], accent * shade * rng.uniform(.93, 1.05), rng),
                     pan=.38 * np.sin(2 * np.pi * (bar * 16 + step) / 23))

        fifth = {"D2": "A2", "F#2": "C#3", "B1": "F#2", "G1": "D2", "E2": "B2", "A1": "E2", "Bb1": "F2", "C2": "G2"}[root]
        if section == 3:
            low.add(bar * BAR, bass(root, 3.6, .72, 300))
        else:
            for beat, note, beats, velocity in ((0, root, 1.4, 1.0), (1.5, root, .9, .74), (2.5, fifth, .45, .62), (3, root, .9, .8)):
                low.add(bar * BAR + beat * BEAT, bass(note, beats, velocity))

        drive = section != 3 or bar >= 30
        if drive:
            for beat, velocity in ((0, 1.0), (2.5, .8)) + (((1.75, .45),) if bar % 2 else ()):
                kicks.append(bar * BAR + beat * BEAT)
                drums.add(kicks[-1], kick(velocity))
        if section != 3:
            for beat in (1, 3):
                hit = snare(rng, .5 if section == 0 and bar < 4 else .62)
                drums.add(bar * BAR + beat * BEAT + 380, hit)
                wash.add(bar * BAR + beat * BEAT + 380, hit, .5)
        for step in range(0, 16, 2 if section in (0, 3) else 1):
            level = (.33 if step % 4 == 2 else .2 if step % 2 == 0 else .1) * (.6 if section == 3 else 1)
            drums.add(bar * BAR + step * STEP + (STEP // 8 if step % 2 else 0),
                      hat(rng, level * rng.uniform(.85, 1.1), .075 if step == 14 and bar % 4 == 3 else .028),
                      pan=.22 if step % 4 else .1)
        if bar in (15, 31, 39):
            for beat, note, velocity in ((3.0, "D3", .5), (3.5, "A2", .55), (3.75, "F#2", .5)):
                drums.add(bar * BAR + beat * BEAT, tom(note, velocity), pan=.5 * (beat - 3.4))

    for bar, beat, note, beats, velocity in TUNE:
        tune.add(bar * BAR + beat * BEAT, lead(note, beats, velocity), pan=-.08)

    duck = pump(pads.length, kicks, .3)
    delay = echo(3, .46)
    plate = room(np.random.default_rng(41), 2.6)
    arp_wet = convolve(arps.data, delay)
    tune_wet = convolve(tune.data, echo(6, .36, 4))
    dry = (.215 * pads.data * duck + .165 * arps.data + .25 * low.data * (.35 + .65 * duck)
           + .155 * tune.data + .58 * drums.data + .105 * arp_wet + .075 * tune_wet)
    send = (.12 * pads.data * duck + .065 * arps.data + .05 * arp_wet + .085 * tune.data + .05 * tune_wet + .16 * wash.data)
    mix = dry + .85 * convolve(send, plate)
    mix = equalise(mix, [(20, -30), (32, -9), (45, -4), (70, -1.5), (180, -.5), (320, -2.5), (700, -.5), (1500, 1.5), (4000, 3), (9000, 2),
                         (12000, -1), (16000, -9), (20000, -30)])
    return finish(mix, -18.0)


def last_minute():
    """Pulse, ticks and a tight arpeggio. Kept out of the engine's lows and the bright band of boost and ball hits."""
    rng = np.random.default_rng(60)
    chords = (["Bm9"] * 2 + ["Gmaj9"] * 2 + ["Em9"] * 2 + ["A9sus"] * 2) * 2 \
        + ["Bm9", "Bm9", "Gmaj9", "Gmaj9", "Em9", "F#m7", "Gmaj9", "A9sus"]
    bars = len(chords)
    pads, arps, pulse, ticks = (Mix(bars) for _ in range(4))
    for bar in range(0, bars):
        if bar % 2 == 0 or chords[bar] != chords[bar - 1]:
            run = 2 if bar + 1 < bars and chords[bar + 1] == chords[bar] else 1
            pads.add(bar * BAR, pad(CHORDS[chords[bar]][1], run, rng, 1150, .4), .8)
    figure = [0, 2, 1, 3, 2, 4, 3, 1]
    for bar, name in enumerate(chords):
        root, _, walk = CHORDS[name]
        # Steps up at 0:30 and again for the last ten seconds.
        heat = .62 + .16 * (bar >= 12) + .22 * (bar >= 20)
        note = root[:-1] + str(int(root[-1]) + 1)
        for step in range(8):
            pulse.add(bar * BAR + step * 2 * STEP, bass(note, .3, (.9 if step % 4 == 0 else .62) * heat, 520))
        for step in range(16):
            if step % 2 and bar < 12:
                continue
            index = figure[(step // 2 + bar) % 8] if step % 2 == 0 else figure[(step // 2 + bar + 3) % 8]
            arps.add(bar * BAR + step * STEP + int(rng.normal(0, 50)),
                     pluck(walk[index], (.95 if step % 4 == 0 else .7 if step % 2 == 0 else .46) * heat, rng, .2, 1700),
                     pan=.45 if step % 4 < 2 else -.45)
        for beat in range(4):
            ticks.add(bar * BAR + beat * BEAT, hat(rng, .5 * heat, .012), pan=.15)
            if bar >= 20:
                ticks.add(bar * BAR + beat * BEAT + BEAT // 2, hat(rng, .3, .012), pan=-.15)
    wet = convolve(arps.data, echo(3, .34, 4))
    mix = (.24 * pads.data + .2 * arps.data + .20 * pulse.data + .45 * ticks.data + .075 * wet
           + .5 * convolve(.13 * pads.data + .07 * arps.data + .04 * wet, room(np.random.default_rng(42), 1.7, 2800)))
    mix = equalise(mix, [(20, -40), (60, -24), (95, -7), (160, -1), (400, 0), (1500, 0), (2600, -4), (4500, -6), (9000, -3),
                         (13000, -10), (20000, -30)])
    return finish(mix, -20.0)


def finish(mix, target):
    """Light tape-style rounding, then the target loudness. DC is removed over the whole loop."""
    mix = mix - mix.mean(axis=1, keepdims=True)
    mix = mix * 10 ** ((-16.0 - loudness(mix)) / 20)
    mix = np.tanh(1.25 * mix) / 1.25
    mix = mix - mix.mean(axis=1, keepdims=True)
    return mix * 10 ** ((target - loudness(mix)) / 20)


# ---------------------------------------------------------------- measurement

def weighted(data):
    """BS.1770 K-weighting at 48 kHz, applied circularly."""
    z = np.exp(-2j * np.pi * np.fft.rfftfreq(data.shape[1], 1 / RATE) / RATE)
    shelf = (1.53512485958697 - 2.69169618940638 * z + 1.19839281085285 * z**2) / \
        (1 - 1.69065929318241 * z + .73248077421585 * z**2)
    high = (1 - 2 * z + z**2) / (1 - 1.99004745483398 * z + .99007225036621 * z**2)
    return np.fft.irfft(np.fft.rfft(data, axis=1) * shelf * high, data.shape[1], axis=1)


def blocks(data, seconds):
    power = (weighted(data) ** 2).sum(axis=0)
    total = np.concatenate(([0.0], np.cumsum(np.concatenate((power, power[:int(seconds * RATE)])))))
    size = int(seconds * RATE)
    starts = np.arange(0, data.shape[1], size // 4)
    return -.691 + 10 * np.log10(np.maximum((total[starts + size] - total[starts]) / size, 1e-12))


def loudness(data):
    """Integrated loudness in LUFS with both gates."""
    level = blocks(data, .4)
    level = level[level > -70]
    gate = -.691 + 10 * np.log10(np.mean(10 ** ((level + .691) / 10))) - 10
    return -.691 + 10 * np.log10(np.mean(10 ** ((level[level > gate] + .691) / 10)))


def true_peak(data):
    """Four times oversampled."""
    size = data.shape[1]
    wide = np.fft.irfft(np.fft.rfft(data, axis=1), 4 * size, axis=1) * 4
    return 20 * np.log10(np.abs(wide).max())


def report(name, data):
    db = lambda x: 20 * np.log10(max(float(x), 1e-9))
    mono = data.mean(axis=0)
    spectrum = np.abs(np.fft.rfft(mono)) ** 2
    f = np.fft.rfftfreq(mono.size, 1 / RATE)
    share = {}
    for low, high in ((20, 60), (60, 120), (120, 250), (250, 500), (500, 1000), (1000, 2000), (2000, 4000), (4000, 8000), (8000, 16000)):
        share[f"{low}-{high} Hz"] = round(10 * np.log10(spectrum[(f >= low) & (f < high)].sum() / spectrum.sum()), 1)
    # The seam against every other sample step and against the energy just before and after it.
    step = np.abs(np.diff(np.concatenate((data, data[:, :1]), axis=1), axis=1))
    bend = np.abs(np.diff(np.concatenate((data[:, -2:], data, data[:, :1]), axis=1), n=2, axis=1))
    near = lambda part: db(np.sqrt((part**2).mean()))
    short = blocks(data, 3.0)
    side = (data[0] - data[1]) / 2
    return {
        "track": name,
        "seconds": data.shape[1] / RATE,
        "loudness LUFS": round(loudness(data), 2),
        "short-term LUFS min/max": [round(float(short.min()), 1), round(float(short.max()), 1)],
        "true peak dBTP": round(true_peak(data), 2),
        "samples at full scale": int((np.abs(data) >= 1).sum()),
        "DC offset dBFS": [round(db(abs(x)), 1) for x in data.mean(axis=1)],
        "seam step": round(float(step[:, -1].max()), 5),
        "99.9% of steps below": round(float(np.quantile(step, .999)), 5),
        "seam bend": round(float(bend[:, [0, 1, -1]].max()), 6),
        "99.9% of bends below": round(float(np.quantile(bend, .999)), 6),
        "50 ms before/after seam dBFS": [round(near(data[:, -RATE // 20:]), 1), round(near(data[:, :RATE // 20]), 1)],
        "side to mid dB": round(db(np.sqrt((side**2).mean())) - db(np.sqrt((mono**2).mean())), 1),
        "spectrum dB of total": share,
    }


def check(result):
    problems = []
    if result["samples at full scale"] or result["true peak dBTP"] > -1:
        problems.append("peaks too high")
    if max(result["DC offset dBFS"]) > -80:
        problems.append("DC offset")
    if result["seam step"] > result["99.9% of steps below"] or result["seam bend"] > result["99.9% of bends below"]:
        problems.append("audible seam")
    return problems


def save(path, data):
    """16-bit PCM with triangular dither from a fixed seed, so every render is identical."""
    noise = np.random.default_rng(16).random((2,) + data.shape)
    samples = np.clip(np.round(data * 32767 + noise[0] - noise[1]), -32768, 32767).astype("<i2")
    with wave.open(str(path), "wb") as out:
        out.setnchannels(2)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(samples.T.tobytes())


def render(name, folder):
    data = {"Menu": menu, "LastMinute": last_minute}[name]()
    save(folder / f"{name}.wav", data)
    return report(name, data)


def main():
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    with ProcessPoolExecutor(2) as pool:
        results = list(pool.map(render, ("Menu", "LastMinute"), (folder, folder)))
    print(json.dumps(results, indent=1))
    problems = [f"{result['track']}: {problem}" for result in results for problem in check(result)]
    if problems:
        raise SystemExit(", ".join(problems))
    (folder / "Measurements.json").write_text(json.dumps(results, indent=1) + "\n")
    print("Music render passed")


if __name__ == "__main__":
    main()
