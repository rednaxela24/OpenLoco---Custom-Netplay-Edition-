"""Preview rendering of building objects (approximate in-game look)."""
from __future__ import annotations

from pathlib import Path

from PIL import Image as PILImage, ImageDraw

from locodat import Building

_HERE = Path(__file__).parent
_pal_img = PILImage.open(_HERE / "palette.png").convert("RGBA")
PALETTE = [_pal_img.getpixel((i % 16, i // 16)) for i in range(256)]

PRIMARY_REMAP = [7, 8, 9] + list(range(246, 255))  # 12 slots, dark -> light

# approximate palette range start (12 shades) per OpenLoco Colour enum value
COLOUR_RANGE = {
    0: 10, 1: 10, 2: 10, 3: 154, 4: 118, 5: 154, 6: 130, 7: 130, 8: 190, 9: 142, 10: 94,
    11: 142, 12: 70, 13: 94, 14: 82, 15: 82, 16: 46, 17: 106, 18: 178, 19: 226, 20: 178,
    21: 106, 22: 46, 23: 214, 24: 34, 25: 166, 26: 166, 27: 166, 28: 58, 29: 58, 30: 22,
}
COLOUR_NAMES = ["black", "grey", "white", "mutedDarkPurple", "mutedPurple", "purple", "darkBlue",
                "blue", "mutedDarkTeal", "mutedTeal", "darkGreen", "mutedSeaGreen", "mutedGrassGreen",
                "green", "mutedAvocadoGreen", "mutedOliveGreen", "yellow", "darkYellow", "orange",
                "amber", "darkOrange", "mutedDarkYellow", "mutedYellow", "brown", "mutedOrange",
                "mutedDarkRed", "darkRed", "red", "darkPink", "pink", "mutedRed"]


def colour_list(mask: int) -> list[int]:
    return [i for i in range(31) if mask & (1 << i)]


G1_PATH = Path(r"F:\Locomotion\Data\g1.DAT")
G1_PALETTE_MAP_BASE = 2170  # ImageIds::paletteMapBlack; + Colour enum value
_palette_maps: dict[int, bytes] | None = None


def _load_palette_maps() -> dict[int, bytes]:
    """Read the real in-game colour remap tables (palette maps) from g1.dat."""
    global _palette_maps
    if _palette_maps is None:
        _palette_maps = {}
        if G1_PATH.exists():
            import struct
            with open(G1_PATH, "rb") as f:
                num, _ = struct.unpack("<II", f.read(8))
                hdrs = f.read(num * 16)
                data_start = 8 + num * 16
                for c in range(31):
                    idx = G1_PALETTE_MAP_BASE + c
                    off, w, h = struct.unpack_from("<Ihh", hdrs, idx * 16)
                    f.seek(data_start + off)
                    _palette_maps[c] = f.read(w * h)[:256]
    return _palette_maps


def _rgba_lut(colour: int | None):
    lut = list(PALETTE)
    if colour is not None:
        pmap = _load_palette_maps().get(colour)
        if pmap and len(pmap) == 256:
            for slot in PRIMARY_REMAP:
                lut[slot] = PALETTE[pmap[slot]]
        else:  # fallback approximation
            base = COLOUR_RANGE.get(colour, 10)
            for i, slot in enumerate(PRIMARY_REMAP):
                lut[slot] = PALETTE[base + i]
    lut[0] = (0, 0, 0, 0)
    return lut


def blit(canvas: PILImage.Image, im, x: int, y: int, lut):
    if im.width <= 0 or im.height <= 0:
        return
    tile = PILImage.new("RGBA", (im.width, im.height))
    tile.putdata([lut[p] if p else (0, 0, 0, 0) for p in im.pixels])
    canvas.alpha_composite(tile, (x + im.x_offset, y + im.y_offset))


def render_variation(b: Building, variation: int, rot: int = 1, colour: int | None = None,
                     size=(200, 300), origin=None, shadow=True) -> PILImage.Image:
    canvas = PILImage.new("RGBA", size, (90, 120, 80, 255))
    ox, oy = origin or (size[0] // 2, size[1] - 50)
    lut = _rgba_lut(colour)
    if shadow and b.has_shadows:
        sh = b.shadow_image(variation, rot)
        shadow_lut = [(0, 0, 0, 90)] * 256
        blit(canvas, sh, ox, oy, shadow_lut)
    y = oy
    for part in b.variations[variation]:
        blit(canvas, b.part_image(part, rot), ox, y, lut)
        y -= b.part_heights[part]
    return canvas


def contact_sheet(b: Building, colour: int | None = None, rot: int = 1, label=True) -> PILImage.Image:
    cols = []
    for v in range(len(b.variations)):
        im = render_variation(b, v, rot, colour)
        if label:
            ImageDraw.Draw(im).text((4, 4), f"var {v}: {b.variations[v]}", fill=(255, 255, 255, 255))
        cols.append(im)
    sheet = PILImage.new("RGBA", (sum(c.width for c in cols), cols[0].height))
    x = 0
    for c in cols:
        sheet.paste(c, (x, 0))
        x += c.width
    return sheet
