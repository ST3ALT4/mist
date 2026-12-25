#!/usr/bin/env python3
"""Makes slime.png and hurt.wav in assets/. Needs only the standard library. The other files
there are those of the diorama and the playground."""
import math
import pathlib
import struct
import wave
import zlib

ASSETS = pathlib.Path(__file__).parent / "assets"

SLIME = """
................
................
.....######.....
...##oooooo##...
..#oo++oooooo#..
..#o+oooooooo#..
.#ooooooooooooo#
.#oo@@ooo@@oooo#
.#oo@@ooo@@oooo#
#oooooooooooooo#
#ooooo@@@ooooo-#
#oooooooooooo--#
#-oooooooooo---#
.##----------##.
...##########...
""".strip().split("\n")
COLORS = {".": (0, 0, 0, 0), "#": (36, 84, 40, 255), "o": (110, 200, 80, 255), "+": (220, 255, 190, 255),
          "-": (74, 150, 62, 255), "@": (24, 40, 30, 255)}


def save_png(name, rows):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    data = b"".join(b"\0" + b"".join(bytes(COLORS[c]) for c in row) for row in rows)
    header = struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 6, 0, 0, 0)
    (ASSETS / name).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                                + chunk(b"IDAT", zlib.compress(data, 9)) + chunk(b"IEND", b""))


def save_hurt(name, seconds=0.35, rate=22050):
    count = int(seconds * rate)
    values = []
    for i in range(count):
        t = i / rate
        wobble = math.sin(math.tau * (320 * t - 380 * t * t))  # falls from 320 Hz
        edge = min(i / 40, (count - 1 - i) / 400, 1)
        values.append(round(32767 * 0.35 * edge * math.exp(-t * 6) * math.copysign(abs(wobble) ** 0.5, wobble)))
    with wave.open(str(ASSETS / name), "wb") as out:
        out.setparams((1, 2, rate, 0, "NONE", ""))
        out.writeframes(struct.pack(f"<{count}h", *values))


save_png("slime.png", SLIME)
save_hurt("hurt.wav")
