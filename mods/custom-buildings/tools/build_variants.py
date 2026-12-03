"""Generate custom building variants from vanilla Locomotion city buildings.

Output: C:\\OL\\custom-buildings\\objects\\*.DAT  (+ previews in ..\\previews\\new)
"""
from __future__ import annotations

import copy
from pathlib import Path

import locodat
from render import contact_sheet, render_variation, COLOUR_NAMES

OBJDATA = Path(r"F:\Locomotion\ObjData")
ROOT = Path(__file__).parent.parent
OUT = ROOT / "objects"
PREV = ROOT / "previews" / "new"
OUT.mkdir(parents=True, exist_ok=True)
PREV.mkdir(parents=True, exist_ok=True)

NO_OBSOLETE = 65535

# OpenLoco Colour enum values
C = {n: i for i, n in enumerate(COLOUR_NAMES)}

# Real in-game remap targets (g1.dat palette maps): brown=original look, mutedYellow=ochre,
# mutedDarkYellow=sand, mutedOrange=yellow-beige, mutedDarkRed=dusty rose, mutedOliveGreen=bronze,
# grey/white=concrete/plaster, mutedSeaGreen=pale green
FACADE_WARM = ["brown", "mutedYellow", "mutedDarkYellow", "mutedOrange"]
FACADE_PASTEL = ["brown", "mutedYellow", "mutedOrange", "mutedSeaGreen", "white"]
FACADE_MODERN = ["grey", "white", "brown", "mutedYellow", "mutedSeaGreen"]

BROWN = list(range(214, 226))
REMAP = [7, 8, 9] + list(range(246, 255))
# The "brown" palette map renders remap slot j as brown shade j-1, so shift by one shade:
# that way colour "brown" reproduces the original sprite (almost) exactly.
BROWN_TO_REMAP = {b: REMAP[min(k + 1, 11)] for k, b in enumerate(BROWN)}

# Town density bits for generatorFunction: bit0 = outskirts ... bit3 = centre
DENSITY_OUTER, DENSITY_MID, DENSITY_INNER, DENSITY_CENTRE = 1, 2, 4, 8


def colour_mask(names):
    m = 0
    for n in names:
        m |= 1 << C[n]
    return m


def make_facade_remappable(b: locodat.Building, parts: list[int]):
    """Turn brown-range pixels of the given parts (all 4 rotations) into primary-remap pixels."""
    for part in parts:
        for rot in range(4):
            im = b.images[part * 4 + rot]
            im.pixels = bytearray(BROWN_TO_REMAP.get(p, p) for p in im.pixels)


def roof_and_base_parts(b: locodat.Building) -> set[int]:
    s = {0}
    for v in b.variations:
        s.add(v[-1])
    return s


def derive(src: str, new_name: str, de: str, en: str, *, years, population=None, mail=None,
           density=None, variations=None, facade_colours=None, remap_parts=None, avg=None,
           extra_variations=None, remap_roof=False):
    b = locodat.load(OBJDATA / f"{src}.DAT")
    b = copy.deepcopy(b)
    b.name = new_name
    names = dict(b.strings[0])
    names[0] = en.encode("latin-1")
    names[1] = en.encode("latin-1")
    names[3] = de.encode("latin-1")
    b.strings = [names]
    b.designed_year, b.obsolete_year = years
    pop0, mail0 = b.produced_qty
    b.set_produced_qty(population if population is not None else pop0,
                       mail if mail is not None else mail0)
    if density is not None:
        b.generator = density
    if avg is not None:
        b.avg_on_map = avg
    if variations is not None:
        b.variations = variations
    if extra_variations:
        b.variations = b.variations + extra_variations
    if facade_colours:
        if remap_parts is None:
            keep = {0} if remap_roof else roof_and_base_parts(b)
            remap_parts = [p for p in range(b.num_parts()) if p not in keep]
        make_facade_remappable(b, remap_parts)
        b.colours = colour_mask(facade_colours)
    for v in b.variations:
        h = sum(b.part_heights[p] for p in v)
        assert h <= 240, f"{new_name}: variation {v} too tall ({h})"
    return b


def floors(base, ground, mid, n, roof, between=None):
    v = [base] + list(ground) + [mid] * n
    if between is not None:
        v += list(between)
    return v + [roof]


BUILDINGS = [
    # 1) Altbau mit Laden: gelbe / Backstein-Fassaden gemischt, höher, lebt länger
    lambda: derive(
        "BLDCTY25", "BLDNEU01", "Altbau mit Läden", "Old Town Shops & Flats",
        years=(1890, NO_OBSOLETE), population=85, density=DENSITY_INNER | DENSITY_CENTRE,
        facade_colours=FACADE_WARM,
        extra_variations=[
            [0, 1, 2, 6, 6, 7],          # gelber Ladensockel, Backstein-Obergeschosse, Backsteindach
            [0, 1, 5, 3, 3, 4],          # Backstein-Sockel, gelbe Obergeschosse
            [0, 1, 2, 3, 3, 3, 3, 4],    # 5 Etagen gelb
            [0, 1, 5, 6, 6, 6, 6, 7],    # 5 Etagen Backstein
        ]),
    # 2) Gründerzeithaus: frühe Epoche, bunte Fassaden
    lambda: derive(
        "BLDCTY26", "BLDNEU02", "Gründerzeithaus", "Victorian Town House",
        years=(1850, 1965), population=80, density=DENSITY_MID | DENSITY_INNER | DENSITY_CENTRE,
        facade_colours=FACADE_PASTEL,
        extra_variations=[
            [0, 1, 2, 7, 7, 8],
            [0, 5, 6, 3, 3, 4],
            [0, 1, 2, 3, 3, 3, 3, 3, 4],
        ]),
    # 3) Nachkriegs-Wohnhaus mit Läden: spätere Epoche, höher
    lambda: derive(
        "BLDCTY27", "BLDNEU03", "Wohn- und Geschäftshaus", "Shops & Apartments",
        years=(1955, NO_OBSOLETE), population=95, density=DENSITY_INNER | DENSITY_CENTRE,
        facade_colours=FACADE_MODERN,
        extra_variations=[
            [0, 1, 2, 3, 3, 3, 3, 3, 3, 4],
            [0, 5, 6, 7, 7, 7, 7, 7, 7, 8],
            [0, 1, 2, 7, 7, 7, 8],
        ]),
    # 4) Kleiner Wohnblock (1x1), bunt, auch in Außenbezirken
    lambda: derive(
        "BLDCTY24", "BLDNEU04", "Bunter Wohnblock", "Colourful Apartment Block",
        years=(1945, NO_OBSOLETE), population=75, density=DENSITY_MID | DENSITY_INNER | DENSITY_CENTRE,
        facade_colours=FACADE_PASTEL,
        extra_variations=[
            [0, 1, 2, 2, 2, 2, 2, 2, 3],
            [0, 1, 2, 2, 3],
        ]),
    # 5) Plattenbau: hohe Wohnscheibe (2x2), bis 13 Etagen
    lambda: derive(
        "BLDCTY17", "BLDNEU05", "Plattenbau", "Prefab Tower Block",
        years=(1962, NO_OBSOLETE), population=230, density=DENSITY_INNER | DENSITY_CENTRE,
        facade_colours=["grey", "white", "mutedYellow", "brown", "mutedSeaGreen", "mutedOrange"],
        remap_roof=True,
        extra_variations=[
            [0, 1] + [2] * 11 + [3],
            [0, 1] + [2] * 13 + [3],
        ]),
    # 6) Geschäftshaus: Läden und Büros, länger verfügbar, höher
    lambda: derive(
        "BLDCTY8", "BLDNEU06", "Geschäftshaus", "Commercial Building",
        years=(1880, 1995), population=150, density=DENSITY_INNER | DENSITY_CENTRE,
        facade_colours=FACADE_WARM, remap_roof=True,
        extra_variations=[
            [0, 1, 2, 2, 2, 2, 2, 3, 4, 5],
            [0, 1, 2, 3, 4, 5],
        ]),
    # 7) Büroturm XL: Rundturm mit bis zu 15 Etagen
    lambda: derive(
        "BLDCTY12", "BLDNEU07", "Büroturm XL", "Office Tower XL",
        years=(1972, NO_OBSOLETE), population=240, mail=40, density=DENSITY_CENTRE,
        facade_colours=["brown", "grey", "white", "mutedSeaGreen", "mutedYellow"],
        extra_variations=[
            [0, 1, 2] + [3] * 13 + [4],
            [0, 1, 2] + [3] * 15 + [4],
        ]),
    # 8) Kleiner Wohnblock (1x1), Zwischenkriegszeit bis heute, auch Kleinstädte
    lambda: derive(
        "BLDCTY22", "BLDNEU08", "Stadtwohnhaus", "Town Apartments",
        years=(1905, NO_OBSOLETE), population=60,
        density=DENSITY_OUTER | DENSITY_MID | DENSITY_INNER | DENSITY_CENTRE,
        facade_colours=FACADE_WARM,
        extra_variations=[
            [0, 1, 2, 3],
            [0, 1, 2, 2, 2, 2, 2, 2, 3],
        ]),
]


def main():
    for make in BUILDINGS:
        b = make()
        path = OUT / f"{b.name}.DAT"
        locodat.save(b, path, source=0)
        chk = locodat.load(path)  # re-read: validates encoding + checksum
        assert locodat.serialize(chk) == locodat.serialize(b)
        cols = [i for i in range(31) if b.colours & (1 << i)]
        print(f"{b.name}  {b.display_name():26} {b.designed_year}-{b.obsolete_year}  pop={b.produced_qty[0]:3} "
              f"vars={len(b.variations):2} maxH={max(sum(b.part_heights[p] for p in v) for v in b.variations):3} "
              f"dens={b.generator:#04x} colours={[COLOUR_NAMES[c] for c in cols]}  {path.stat().st_size} B")
        # previews: all variations in first colour + variation 0 in every colour
        contact_sheet(b, cols[0] if cols else None).save(PREV / f"{b.name}_variations.png")
        from PIL import Image as PILImage
        strip = [render_variation(b, len(b.variations) - 1, 1, c, size=(160, 300)) for c in cols]
        sheet = PILImage.new("RGBA", (160 * len(strip), 300))
        for i, s in enumerate(strip):
            sheet.paste(s, (160 * i, 0))
        sheet.save(PREV / f"{b.name}_colours.png")


if __name__ == "__main__":
    main()

