#!/usr/bin/env python3
"""Writes assets/diorama.glb: the ground, steps, house, fence, lamp post and some grass.

The names are as in a scene made with Blender: what ends in -nocol is seen but not solid,
and what ends in -colonly is solid but not seen.

Needs only the standard library. Run it again after changing it:
    python3 make_scene.py
Units are metres, Y is up, and +Z points toward the default camera.
"""
import json
import random
import struct
import zlib
from pathlib import Path


def png(pixels):
    """Encodes rows of (r, g, b, a) tuples."""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    rows = b"".join(b"\0" + b"".join(bytes(p) for p in row) for row in pixels)
    header = struct.pack(">IIBBBBB", len(pixels[0]), len(pixels), 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")


def texture(paint, size=16):
    rng = random.Random(1)
    return png([[paint(x, y, rng) for x in range(size)] for y in range(size)])


def shade(color, amount):
    return tuple(max(0, min(255, round(c * amount))) for c in color) + (255,)


def grass(x, y, rng):
    return shade((104, 158, 72), rng.choice((0.9, 0.96, 1.0, 1.0, 1.05)))


def stone(x, y, rng):
    joint = y % 8 == 0 or (x + (y // 8) * 4) % 8 == 0
    return shade((150, 146, 138), 0.72 if joint else rng.uniform(0.94, 1.04))


def plaster(x, y, rng):
    return shade((226, 208, 174), rng.uniform(0.96, 1.02))


def tiles(x, y, rng):
    return shade((186, 84, 62), 0.7 if y % 4 == 3 or (x + (y // 4) * 2) % 4 == 0 else rng.uniform(0.94, 1.04))


def wood(x, y, rng):
    return shade((128, 88, 54), 0.72 if x % 4 == 0 else rng.uniform(0.92, 1.05))


def fence(x, y, rng):
    post, rail = 5 <= x < 11 and y >= 1, y in (4, 5, 10, 11)
    return shade((150, 108, 68), rng.uniform(0.92, 1.05)) if post or rail else (0, 0, 0, 0)


def blades(x, y, rng):
    """Seven blades, some shorter than others."""
    blade, short = x // 2, (x // 2 * 5) % 7
    if x % 2 == 0 and blade < 7 and y >= 3 + short or y >= 14:
        return shade((120, 176, 80), 1.1 - 0.03 * y)
    return (0, 0, 0, 0)


MATERIALS = {  # name: (texture or None, base colour factor, extra material properties)
    "grass": (grass, (1, 1, 1, 1), {}),
    "stone": (stone, (1, 1, 1, 1), {}),
    "plaster": (plaster, (1, 1, 1, 1), {}),
    "tiles": (tiles, (1, 1, 1, 1), {}),
    "wood": (wood, (1, 1, 1, 1), {}),
    "iron": (None, (0.05, 0.05, 0.06, 1), {}),
    "glass": (None, (1.0, 0.80, 0.45, 1), {}),
    "fence": (fence, (1, 1, 1, 1), {"alphaMode": "MASK", "alphaCutoff": 0.5, "doubleSided": True}),
    "blades": (blades, (1, 1, 1, 1), {"alphaMode": "MASK", "alphaCutoff": 0.5, "doubleSided": True}),
}


class Object:
    """A named node with its own position, holding quads grouped by material."""

    def __init__(self, name, position=(0, 0, 0)):
        self.name, self.position, self.quads = name, position, {}

    def quad(self, material, corners, uvs, normal=None):
        """Corners run counter-clockwise, seen from the front, where the normal points unless given."""
        a, b, c = corners[:3]
        u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
        n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        length = sum(x * x for x in n) ** 0.5
        self.quads.setdefault(material, []).append((corners, normal or tuple(x / length for x in n), uvs))

    def box(self, low, high, sides, top=None):
        """A box without a bottom; textures repeat every metre."""
        (x0, y0, z0), (x1, y1, z1) = low, high

        def side(material, corners, u0, u1, v0, v1):
            self.quad(material, corners, [(u0, -v0), (u1, -v0), (u1, -v1), (u0, -v1)])
        side(sides, [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], x0, x1, y0, y1)
        side(sides, [(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], -x1, -x0, y0, y1)
        side(sides, [(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], -z1, -z0, y0, y1)
        side(sides, [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], z0, z1, y0, y1)
        side(top or sides, [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], x0, x1, -z1, -z0)


def build():
    ground = Object("ground")
    ground.box((-10, -1, -2), (10, 0, 8), "stone", "grass")
    ground.box((-10, -1, -9), (10, 1.5, -2), "stone", "grass")
    ground.box((-8.5, 0, 1), (-5.5, 0.6, 4), "stone", "grass")

    steps = Object("steps", (0, 0, -2))
    for i in range(5):
        steps.box((-1.5, 0.3 * i, 0), (1.5, 0.3 * (i + 1), 2.0 - 0.4 * i), "stone")

    house = Object("house", (5, 1.5, -5.5))
    house.box((-2.4, 0, -1.6), (2.4, 2.4, 1.6), "plaster")
    house.box((-0.5, 0, 1.6), (0.5, 1.7, 1.68), "wood")
    for x in (-1.6, 1.6):
        house.box((x - 0.4, 0.9, 1.6), (x + 0.4, 1.6, 1.66), "wood")
    eave, ridge, w, d = 2.2, 4.0, 2.7, 2.0
    slope = ((ridge - eave) ** 2 + d ** 2) ** 0.5
    roof_uv = [(-w, slope), (w, slope), (w, 0), (-w, 0)]
    house.quad("tiles", [(-w, eave, d), (w, eave, d), (w, ridge, 0), (-w, ridge, 0)], roof_uv)
    house.quad("tiles", [(w, eave, -d), (-w, eave, -d), (-w, ridge, 0), (w, ridge, 0)], roof_uv)
    house.quad("wood", [(-w, eave, -d), (w, eave, -d), (w, eave, d), (-w, eave, d)],  # underside
               [(-w, -d), (w, -d), (w, d), (-w, d)])
    for s in (1, -1):  # gables; the last two corners meet at the ridge
        x = s * 2.4
        house.quad("plaster", [(x, eave, s * d), (x, eave, -s * d), (x, ridge, 0), (x, ridge, 0)],
                   [(0, 0), (2 * d, 0), (d, -1.8), (d, -1.8)])

    rail = Object("fence", (0, 1.5, -2.15))
    for x0, x1 in ((-10, -1.5), (1.5, 10)):
        rail.quad("fence", [(x0, 0, 0), (x1, 0, 0), (x1, 0.8, 0), (x0, 0.8, 0)],
                  [(x0 / 0.8, 1), (x1 / 0.8, 1), (x1 / 0.8, 0), (x0 / 0.8, 0)])

    lamp = Object("lamp", (-3, 0, 1.5))
    lamp.box((-0.2, 0, -0.2), (0.2, 0.2, 0.2), "iron")
    lamp.box((-0.05, 0.2, -0.05), (0.05, 2.1, 0.05), "iron")
    lamp.box((-0.15, 2.1, -0.15), (0.15, 2.45, 0.15), "glass")
    lamp.box((-0.2, 2.45, -0.2), (0.2, 2.55, 0.2), "iron")

    tufts = Object("tufts-nocol")  # two crossed cards each
    rng = random.Random(4)
    for low, x0, x1, z0, z1, count in ((0, -5, 9.5, 0.5, 7.5, 26), (1.5, -9.5, 2, -8.5, -3, 14)):
        for _ in range(count):
            x, z, size = rng.uniform(x0, x1), rng.uniform(z0, z1), rng.uniform(0.35, 0.55)
            for dx, dz in ((0.4, 0.3), (0.3, -0.4)):
                tufts.quad("blades", [(x - dx * size, low, z - dz * size), (x + dx * size, low, z + dz * size),
                                      (x + dx * size, low + size, z + dz * size),
                                      (x - dx * size, low + size, z - dz * size)],
                           [(0, 1), (1, 1), (1, 0), (0, 0)], (0, 1, 0))  # as bright as the ground

    edge = Object("edge-colonly")  # keeps the hero from walking off the world
    corners = ((-10, -9), (10, -9), (10, 8), (-10, 8))
    for (x0, z0), (x1, z1) in zip(corners, corners[1:] + corners[:1]):
        edge.quad("stone", [(x0, -1, z0), (x1, -1, z1), (x1, 9, z1), (x0, 9, z0)], [(0, 0)] * 4)
    return [ground, steps, house, rail, lamp, tufts, edge]


def write_glb(path, objects):
    binary = bytearray()
    views, accessors, images, textures, materials, meshes, nodes = [], [], [], [], [], [], []

    def view(data):
        binary.extend(b"\0" * (-len(binary) % 4))
        views.append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(data)})
        binary.extend(data)
        return len(views) - 1

    def accessor(rows, kind, **extra):
        data = b"".join(struct.pack(f"<{len(r)}f", *r) for r in rows)
        accessors.append({"bufferView": view(data), "componentType": 5126, "count": len(rows), "type": kind, **extra})
        return len(accessors) - 1

    for name, (paint, factor, extra) in MATERIALS.items():
        pbr = {"baseColorFactor": factor, "metallicFactor": 0}
        if paint:
            images.append({"name": name, "mimeType": "image/png", "bufferView": view(texture(paint))})
            textures.append({"source": len(images) - 1, "sampler": 0})
            pbr["baseColorTexture"] = {"index": len(textures) - 1}
        materials.append({"name": name, "pbrMetallicRoughness": pbr, **extra})

    for o in objects:
        primitives = []
        for material, quads in o.quads.items():
            positions = [c for corners, _, _ in quads for c in corners]
            indices = [i * 4 + k for i in range(len(quads)) for k in (0, 1, 2, 0, 2, 3)]
            attributes = {
                "POSITION": accessor(positions, "VEC3", min=[min(c) for c in zip(*positions)],
                                     max=[max(c) for c in zip(*positions)]),
                "NORMAL": accessor([n for _, n, _ in quads for _ in range(4)], "VEC3"),
                "TEXCOORD_0": accessor([uv for _, _, uvs in quads for uv in uvs], "VEC2"),
            }
            accessors.append({"bufferView": view(struct.pack(f"<{len(indices)}H", *indices)), "componentType": 5123,
                              "count": len(indices), "type": "SCALAR"})
            primitives.append({"attributes": attributes, "indices": len(accessors) - 1,
                               "material": list(MATERIALS).index(material)})
        meshes.append({"name": o.name, "primitives": primitives})
        nodes.append({"name": o.name, "mesh": len(meshes) - 1, "translation": o.position})

    gltf = {
        "asset": {"version": "2.0", "generator": "make_scene.py"},
        "scene": 0, "scenes": [{"nodes": list(range(len(nodes)))}],
        "nodes": nodes, "meshes": meshes, "materials": materials, "textures": textures, "images": images,
        "samplers": [{"magFilter": 9728, "minFilter": 9728}],
        "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(binary)}],
    }
    text = json.dumps(gltf, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    binary.extend(b"\0" * (-len(binary) % 4))
    body = struct.pack("<II", len(text), 0x4E4F534A) + text + struct.pack("<II", len(binary), 0x004E4942) + binary
    path.write_bytes(struct.pack("<4sII", b"glTF", 2, 12 + len(body)) + body)


if __name__ == "__main__":
    write_glb(Path(__file__).parent / "assets" / "diorama.glb", build())
