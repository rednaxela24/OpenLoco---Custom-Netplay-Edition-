"""Overview sheet: every new building (tallest variation) in each of its colours."""
from pathlib import Path

from PIL import Image, ImageDraw

import locodat
from render import render_variation, COLOUR_NAMES

ROOT = Path(__file__).parent.parent
rows = []
for f in sorted((ROOT / "objects").glob("BLDNEU*.DAT")):
    b = locodat.load(f)
    cols = [i for i in range(31) if b.colours & (1 << i)]
    v = max(range(len(b.variations)), key=lambda i: sum(b.part_heights[p] for p in b.variations[i]))
    tiles = []
    for c in cols:
        t = render_variation(b, v, 1, c, size=(150, 280))
        ImageDraw.Draw(t).text((4, 262), COLOUR_NAMES[c], fill=(255, 255, 255, 255))
        tiles.append(t)
    row = Image.new("RGBA", (150 * 6 + 170, 280), (60, 80, 55, 255))
    ImageDraw.Draw(row).text((6, 120), f"{b.name}\n{b.display_name()}\n{b.designed_year}-"
                             f"{'heute' if b.obsolete_year == 65535 else b.obsolete_year}\n"
                             f"Einwohner {b.produced_qty[0]}\n{len(b.variations)} Varianten",
                             fill=(255, 255, 255, 255))
    for i, t in enumerate(tiles):
        row.paste(t, (170 + 150 * i, 0))
    rows.append(row)
sheet = Image.new("RGBA", (rows[0].width, 280 * len(rows)))
for i, r in enumerate(rows):
    sheet.paste(r, (0, 280 * i))
out = ROOT / "previews" / "UEBERSICHT.png"
sheet.save(out)
print(out)
