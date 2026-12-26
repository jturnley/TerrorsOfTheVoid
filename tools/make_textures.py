"""Makes the black textures the creatures and their weapons wear.

    python tools/make_textures.py <folder with the extracted textures>

The folder holds, from "Skyrim - Textures1.bsa" and "Skyrim - Textures7.bsa", the vanilla textures named in CUTOUTS. Only their alpha channel is
used: it says where rags, chains and fletching have holes, and without it they would be solid sheets. The same input always gives the same output, in
data/textures/TerrorsOfTheVoid.
"""
from pathlib import Path
import struct
import sys

OUT = Path(__file__).resolve().parent.parent / "data" / "textures" / "TerrorsOfTheVoid"

# Vanilla texture -> ours
CUTOUTS = {
    "textures/actors/draugr/armor.dds": "draugr_armor.dds",
    "textures/actors/wisp/wispclothtile.dds": "wisp_cloth.dds",
    "textures/weapons/draugr/draugrarrow.dds": "draugr_arrow.dds",
}
LARGEST = 512 * 512       # More pixels are not needed for an outline

HEADER_FLAGS = 0x1007 | 0x20000 | 0x80000      # Caps, height, width, pixel format; mip count; linear size
SURFACE_CAPS = 0x1000 | 0x400000 | 0x8         # Texture, mipmaps, complex
CUBE_CAPS = 0x200 | 0xFC00                     # A cube map with all six faces


def rgb565(red, green, blue):
    return (red * 31 + 127) // 255 << 11 | (green * 63 + 127) // 255 << 5 | (blue * 31 + 127) // 255


def color_block(red, green, blue):
    """One colour for all 16 pixels. Equal end points would switch a BC1 block to its mode with transparency, where index 0 is still the colour."""
    value = rgb565(red, green, blue)
    return struct.pack("<HHI", value, value, 0)


def alpha_block(alpha):
    return struct.pack("<BB6x", alpha, alpha)


def blocks(width, height):
    return max(1, (width + 3) // 4) * max(1, (height + 3) // 4)


def mips(width, height):
    while True:
        yield width, height
        if width == 1 and height == 1:
            return
        width, height = max(1, width // 2), max(1, height // 2)


def write(name, width, height, code, levels, cube=False):
    """levels: the data of each mip, or for a cube map the data of each mip of one face, which all six share."""
    data = b"".join(levels) * (6 if cube else 1)
    header = struct.pack("<7I44x", 124, HEADER_FLAGS, height, width, len(levels[0]), 0, len(levels))
    header += struct.pack("<2I4s5I", 32, 4, code, 0, 0, 0, 0, 0)
    header += struct.pack("<5I", SURFACE_CAPS, CUBE_CAPS if cube else 0, 0, 0, 0)
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / name).write_bytes(b"DDS " + header + data)
    print(f"{name}: {width}x{height}, {len(levels)} mips, {len(data)} bytes")


def write_plain(name, color, alpha=None, cube=False, size=16):
    block = color_block(*color) if alpha is None else alpha_block(alpha) + color_block(*color)
    write(name, size, size, b"DXT1" if alpha is None else b"DXT5", [block * blocks(w, h) for w, h in mips(size, size)], cube)


def write_cutout(source, name):
    data = source.read_bytes()
    height, width, _, _, count = struct.unpack_from("<5I", data, 12)
    if data[:4] != b"DDS " or data[84:88] != b"DXT5":
        raise ValueError(f"{source}: expected the vanilla texture (DXT5)")
    black = color_block(0, 0, 0)
    offset, levels, size = 128, [], None
    for w, h in list(mips(width, height))[:max(1, count)]:
        length = blocks(w, h) * 16
        if w * h <= LARGEST:
            size = size or (w, h)
            level = data[offset:offset + length]
            # A DXT5 block is 8 bytes of alpha, then 8 bytes of colour.
            levels.append(b"".join(level[i:i + 8] + black for i in range(0, length, 16)))
        offset += length
    # Vanilla chains stop at 4x4 blocks; the last level's alpha serves the smaller ones.
    for w, h in list(mips(*size))[len(levels):]:
        levels.append(levels[-1][:16] * blocks(w, h))
    write(name, *size, b"DXT5", levels)


def write_mote(size=64):
    """The orb: black, with a few dull embers in it. Not quite opaque, so that its edge is soft against the light."""
    embers = ((14, 20, 3.4), (40, 12, 2.4), (50, 40, 3.0), (24, 48, 2.2))

    def glow(x, y):
        return max(max(0.0, 1.0 - (((x - cx) ** 2 + (y - cy) ** 2) ** 0.5) / (radius * 2)) for cx, cy, radius in embers)

    levels = []
    for w, h in mips(size, size):
        level = b""
        for by in range(max(1, (h + 3) // 4)):
            for bx in range(max(1, (w + 3) // 4)):
                strength = glow((bx * 4 + 2) * size / w, (by * 4 + 2) * size / h)
                level += alpha_block(235) + color_block(int(255 * strength), int(70 * strength), int(10 * strength))
        levels.append(level)
    write("mote.dds", size, size, b"DXT5", levels)


def main():
    source = Path(sys.argv[1])
    write_plain("black.dds", (0, 0, 0))
    # Masks, glow and specular: nothing. The alpha of 0 also switches the reflection off where a mesh was made over for physically based rendering.
    write_plain("none.dds", (0, 0, 0), 0)
    # Flat, and without gloss, which a normal map keeps in its alpha.
    write_plain("flat_n.dds", (128, 128, 255), 0)
    write_plain("black_e.dds", (0, 0, 0), cube=True)
    write_mote()
    for vanilla, name in CUTOUTS.items():
        write_cutout(source / vanilla, name)


main()
