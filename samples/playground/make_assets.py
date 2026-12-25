#!/usr/bin/env python3
"""Makes the playground's textures and sounds in assets/. Needs only the standard library."""
import math
import pathlib
import random
import struct
import wave
import zlib

ASSETS = pathlib.Path(__file__).parent / "assets"


class Image:
    def __init__(self, width, height):
        self.width, self.height = width, height
        self.pixels = bytearray(width * height * 4)

    def rect(self, x, y, w, h, color):
        for py in range(max(y, 0), min(y + h, self.height)):
            for px in range(max(x, 0), min(x + w, self.width)):
                at = (py * self.width + px) * 4
                self.pixels[at:at + 4] = bytes((*color, 255))

    def save(self, name):
        def chunk(kind, data):
            return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

        stride = self.width * 4
        rows = b"".join(b"\0" + self.pixels[y * stride:(y + 1) * stride] for y in range(self.height))
        header = struct.pack(">IIBBBBB", self.width, self.height, 8, 6, 0, 0, 0)
        (ASSETS / name).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                                    + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


HAIR, SKIN, EYE = (92, 52, 30), (240, 190, 150), (30, 26, 40)
COAT, COAT_DARK, SCARF = (46, 92, 168), (32, 64, 124), (214, 64, 56)
TROUSERS, BOOTS = (84, 74, 96), (58, 40, 32)
FRONT, SIDE, BACK = range(3)
CELL_W, CELL_H = 24, 32

# (how far each leg is lifted, how far each leg is ahead, how far the body sinks, arms up)
POSES = [
    ((0, 0), (0, 0), 0, False),   # stand
    ((0, 0), (0, 0), 1, False),   # breathe
    ((0, 0), (4, -4), 1, False),  # walk: left leg ahead
    ((0, 2), (0, 0), 0, False),   # passing
    ((0, 0), (-4, 4), 1, False),  # right leg ahead
    ((2, 0), (0, 0), 0, False),   # passing
    ((3, 1), (3, -3), 0, True),   # jump
]


def hero(image, column, view):
    """Faces right in the side view. The feet touch the bottom of the cell."""
    lifted, ahead, sink, arms_up = POSES[column]
    left, top = column * CELL_W, view * CELL_H

    def part(x, y, w, h, color):
        image.rect(left + x, top + y, w, h, color)

    for leg in (1, 0):
        if view == SIDE:
            x, lift = 10 + ahead[leg], lifted[leg]
        else:  # seen from the front, a leg going ahead or back looks shorter
            x, lift = (7, 13)[leg], lifted[leg] + (1 if ahead[leg] < 0 else 0)
        part(x, 23, 4, 6 - lift, TROUSERS)
        part(x, 29 - lift, 5 if view == SIDE else 4, 3, BOOTS)

    y = sink
    part(6, 13 + y, 12, 11 - y, COAT)
    part(6, 22, 12, 2, COAT_DARK)
    if view == SIDE:
        swing = -ahead[0] // 2
        part(10 + swing, 9 if arms_up else 15 + y, 4, 7, COAT_DARK)
        part(10 + swing, 7 if arms_up else 21 + y, 4, 2, SKIN)
    else:
        for side, x in enumerate((3, 18)):
            up = 5 if arms_up else max(ahead[side] // 2, 0)
            part(x, 14 + y - up, 3, 7, COAT_DARK)
            part(x, (12 if arms_up else 21) + y - up, 3, 2, SKIN)

    part(6, 2 + y, 12, 11, SKIN)
    if view == FRONT:
        part(5, 1 + y, 14, 4, HAIR)
        part(5, 4 + y, 2, 5, HAIR)
        part(17, 4 + y, 2, 5, HAIR)
        part(9, 7 + y, 2, 3, EYE)
        part(13, 7 + y, 2, 3, EYE)
    elif view == SIDE:
        part(5, 1 + y, 13, 4, HAIR)
        part(5, 4 + y, 6, 7, HAIR)
        part(15, 7 + y, 2, 3, EYE)
    else:
        part(5, 1 + y, 14, 11, HAIR)
    part(6, 12 + y, 12, 2, SCARF)
    if view != FRONT:
        part(4 if view == SIDE else 10, 13 + y, 3, 6, SCARF)


def draw_hero():
    image = Image(CELL_W * len(POSES), CELL_H * 3)
    for view in (FRONT, SIDE, BACK):
        for column in range(len(POSES)):
            hero(image, column, view)
    image.save("hero.png")


def draw_items():
    """Cells of 16 x 16. Top row: a gem turning. Bottom row: the sparkle it leaves."""
    image = Image(16 * 6, 32)
    for frame in range(6):
        half = max(abs(math.cos(math.pi * frame / 6)) * 5, 1)
        for y in range(12):
            reach = half * (1 - abs(y - 4) / (5 if y < 4 else 8))
            for x in range(16):
                offset = x + 0.5 - 8
                if abs(offset) < reach:
                    light = 1.0 if offset < -reach * 0.2 else 0.72 if offset < reach * 0.4 else 0.5
                    color = tuple(int(c * light) for c in (120, 255, 210))
                    image.rect(frame * 16 + x, 2 + y, 1, 1, color)
        for ray in range(8):
            angle = math.tau * ray / 8
            distance = 1 + frame * 1.2
            size = 2 if frame < 3 else 1
            image.rect(int(frame * 16 + 8 + math.cos(angle) * distance), int(24 + math.sin(angle) * distance),
                       size, size, (255, 250, 170))
    image.save("items.png")


def draw_block():
    """One square metre of stone, tinted by the sprite's colour. Its border shows the edges of the tiles."""
    image = Image(32, 32)
    for y in range(32):
        for x in range(32):
            speckle = (x * 7 + y * 13 + (x * y) % 11) % 9
            shade = 222 + speckle * 2
            if x in (0, 31) or y in (0, 31):
                shade = 170
            elif x == 1 or y == 1:
                shade = 248
            image.rect(x, y, 1, 1, (shade, shade, shade))
    image.save("block.png")


RATE = 22050


def save_sound(name, seconds, sample):
    """`sample(t)` gives values from -1 to 1. The ends are softened, so that nothing clicks."""
    count = int(RATE * seconds)
    values = []
    for i in range(count):
        edge = min(i / (0.002 * RATE), (count - 1 - i) / (0.02 * RATE), 1)
        values.append(round(32767 * edge * sample(i / RATE)))
    with wave.open(str(ASSETS / name), "wb") as out:
        out.setparams((1, 2, RATE, 0, "NONE", ""))
        out.writeframes(struct.pack(f"<{count}h", *values))


def rumble(smooth):
    """Noise without its high parts: the more so, the larger `smooth`."""
    rng, last = random.Random(1), 0.0

    def sample():
        nonlocal last
        last += (rng.uniform(-1, 1) - last) / smooth
        return last
    return sample


def glide(start, end, seconds):
    """A tone that moves from one pitch to another."""
    return lambda t: math.sin(math.tau * (start * t + (end - start) * t * t / (2 * seconds)))


def make_sounds():
    scuff, thump = rumble(4), glide(150, 80, 0.08)
    save_sound("step.wav", 0.09, lambda t: math.exp(-t * 50) * (0.5 * scuff() + 0.25 * thump(t)))
    dust, thud = rumble(6), glide(150, 50, 0.2)
    save_sound("land.wav", 0.2, lambda t: math.exp(-t * 22) * (0.6 * dust() + 0.4 * thud(t)))
    hop = glide(260, 560, 0.2)
    save_sound("jump.wav", 0.2, lambda t: 0.3 * math.exp(-t * 9) * hop(t))

    def chime(t):  # two notes, the second a fourth above the first
        value = 0
        for start, pitch in ((0, 987.8), (0.08, 1318.5)):
            if t > start:
                ring = math.exp(-(t - start) * 9) * min((t - start) / 0.003, 1)
                value += ring * (math.sin(math.tau * pitch * t) + 0.25 * math.sin(math.tau * 2 * pitch * t))
        return 0.2 * value
    save_sound("gem.wav", 0.6, chime)


ASSETS.mkdir(exist_ok=True)
draw_hero()
draw_items()
draw_block()
make_sounds()
