#!/usr/bin/env python3
"""Writes the hum of the lamp and the music of the night into assets/.

Needs only the standard library. Both are made to be repeated without a seam: the hum holds
whole waves only, and what still rings at the end of the music goes on at its beginning.
"""
import math
import pathlib
import struct
import wave

ASSETS = pathlib.Path(__file__).parent / "assets"


def save(name, rate, values):
    with wave.open(str(ASSETS / name), "wb") as out:
        out.setparams((1, 2, rate, 0, "NONE", ""))
        out.writeframes(struct.pack(f"<{len(values)}h", *(round(32767 * v) for v in values)))


def make_hum(rate=22050):
    parts = ((100, 0.10), (200, 0.09), (300, 0.03), (400, 0.05), (600, 0.02), (1000, 0.006))
    values = []
    for i in range(rate):  # one second
        t = i / rate
        flutter = 1 + 0.12 * math.sin(math.tau * 2 * t) + 0.08 * math.sin(math.tau * 5 * t)
        values.append(flutter * sum(a * math.sin(math.tau * f * t) for f, a in parts))
    save("hum.wav", rate, values)


def pitch(note):
    return 440 * 2 ** ((note - 69) / 12)  # as numbered by MIDI


def make_night(rate=16000, seconds=16):
    count = rate * seconds
    values = [0.0] * count

    def add(start, length, frequency, amplitude, envelope):
        first = int(start * rate)
        step = math.tau * frequency / rate
        for i in range(int(length * rate)):
            values[(first + i) % count] += amplitude * envelope(i / rate) * math.sin(step * i)

    def swell(t):  # 6 seconds, overlapping its neighbours by 2
        return math.sin(math.pi * t / 6) ** 2

    def ring(t):
        return min(t / 0.01, 1) * math.exp(-t * 1.6)

    chords = ((45, 57, 60, 64), (41, 57, 60, 65), (48, 55, 60, 64), (43, 55, 59, 62))  # Am F C G
    for bar, chord in enumerate(chords):
        for note in chord:
            for detune in (0.998, 1.002):  # two voices slightly apart sound softer than one
                add(bar * 4 - 1, 6, pitch(note) * detune, 0.022, swell)
                add(bar * 4 - 1, 6, pitch(note) * detune * 2, 0.005, swell)
    for start, note in ((0.5, 76), (1.5, 81), (3, 79), (5, 77), (6.5, 72), (8.5, 79), (9.5, 76), (11, 74),
                        (12.5, 71), (14, 74)):
        add(start, 4, pitch(note), 0.05, ring)
        add(start, 4, pitch(note) * 2, 0.01, ring)
    save("night.wav", rate, values)


make_hum()
make_night()
