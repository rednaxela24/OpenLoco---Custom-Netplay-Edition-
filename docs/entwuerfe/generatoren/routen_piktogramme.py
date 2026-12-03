"""Vehicle-type pictograms for the route manager dropdown: white transit-style symbols on a
coloured badge (the line colours of the route manager logo). 26x23 PixelIcons grids."""
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from routen_icons import Grid, W, H, PAL, logo_network

PW = 18  # pictogram width

TRAIN = [
    "    HHHHHHHHHH",
    "  HHHHHHHHHHHHHH",
    " HHHHHHHHHHHHHHHH",
    " HH############HH",
    " HH############HH",
    " HH############HH",
    " HHHHHHHHHHHHHHHH",
    " HHHHHHHHHHHHHHHH",
    " HHLLHHHHHHHHLLHH",
    " HHHHHHHHHHHHHHHH",
    "  HHHHHHHHHHHHHH",
    "   HH        HH",
    "  HH          HH",
    "HHHHHHHHHHHHHHHHHH",
    " H  H  H  H  H  H",
]
BUS = [
    "  HHHHHHHHHHHHHH",
    " HHHHHHHHHHHHHHHH",
    " HH############HH",
    "HHH############HHH",
    "H HH##########HH H",
    "  HH##########HH",
    "  HHHHHHHHHHHHHH",
    "  HHHHHHHHHHHHHH",
    "  HLLHHHHHHHHLLH",
    "  HHHHHHHHHHHHHH",
    "  HH##HHHHHH##HH",
    "  HHH        HHH",
    "  HHH        HHH",
]
TRAM = [
    "    HHHHHHHHHH",
    "       HHHH",
    "        HH",
    "   HHHHHHHHHHHH",
    "  HHHHHHHHHHHHHH",
    "  HH##########HH",
    "  HH##########HH",
    "  HH##########HH",
    "  HHHHHHHHHHHHHH",
    "  HLLHHHHHHHHLLH",
    "  HHHHHHHHHHHHHH",
    "   HH        HH",
    "HHHHHHHHHHHHHHHHHH",
]
TRUCK = [
    "   HHHHHHHHHHHH",
    "  HHHHHHHHHHHHHH",
    "  HH##########HH",
    "HHHH##########HHHH",
    "H HH##########HH H",
    "  HHHHHHHHHHHHHH",
    "  HH#H#H#H#H#HHH",
    "  HH#H#H#H#H#HHH",
    "  HLLHHHHHHHHLLH",
    "  HHHHHHHHHHHHHH",
    " HHHH        HHHH",
    " HHHH        HHHH",
]
PLANE = [
    "        HH",
    "       HHHH",
    "       HHHH",
    "       HHHH",
    "      HHHHHH",
    "    HHHHHHHHHH",
    "  HHHHHHHHHHHHHH",
    "HHHHHHHHHHHHHHHHHH",
    "HHH    HHHH    HHH",
    "       HHHH",
    "       HHHH",
    "       HHHH",
    "     HHHHHHHH",
    "    HHHHHHHHHH",
]
SHIP = [
    "         HH",
    "         HH",
    "       HHHHHH",
    "       H##HHH",
    "    HHHHHHHHHHH",
    "    H#H#H#H#H#H",
    "HHHHHHHHHHHHHHHHHH",
    " HHHHHHHHHHHHHHHH",
    "  HHHHHHHHHHHHHH",
    "   HHHHHHHHHHHH",
    "",
    "HH  HH  HH  HH  HH",
    "  HH  HH  HH  HH",
]


def pictogram(rows, face):
    g = Grid()
    g.rect(0, 0, W - 1, H - 1, 'K')
    g.rect(1, 1, W - 2, H - 2, face)
    for x, y in [(0, 0), (W - 1, 0), (0, H - 1), (W - 1, H - 1)]:
        g.px(x, y, '.')
    for x, y in [(1, 1), (W - 2, 1), (1, H - 2), (W - 2, H - 2)]:
        g.px(x, y, 'K')
    assert all(len(r) <= PW for r in rows), [r for r in rows if len(r) > PW]
    oy = (H - len(rows)) // 2
    ox = (W - PW) // 2
    for y, r in enumerate(rows):
        for x, c in enumerate(r.ljust(PW)):
            if c == ' ':
                continue
            g.px(ox + x, oy + y, face if c == '#' else c)
    return g.out()


# Order = VehicleType order in the game: train, bus, truck, tram, aircraft, ship.
ICONS = [
    ('Zuege', pictogram(TRAIN, 'r')),
    ('Busse', pictogram(BUS, 'O')),
    ('LKW', pictogram(TRUCK, 'B')),
    ('Trams', pictogram(TRAM, 'R')),
    ('Flugzeuge', pictogram(PLANE, 'W')),
    ('Schiffe', pictogram(SHIP, 'U')),
]

if __name__ == '__main__':
    if sys.argv[1] == 'print':
        for name, rows in ICONS:
            print('//', name)
            for r in rows:
                print('            "%s",' % r)
        sys.exit()
    from PIL import Image, ImageDraw, ImageFont
    S = 9
    items = [('Logo A (Knopf und erster Eintrag)', logo_network())] + ICONS
    cw, ch = W * S + 40, H * S + 45
    cols = 4
    img = Image.new('RGB', (cols * cw + 20, ((len(items) + cols - 1) // cols) * ch + 55), (120, 125, 120))
    d = ImageDraw.Draw(img)
    try:
        font = ImageFont.truetype('arial.ttf', 17)
    except OSError:
        font = ImageFont.load_default()
    d.text((10, 10), 'Routen-Manager: Logo und Fahrzeug-Piktogramme (9-fach vergroessert)', fill=(255, 255, 255), font=font)
    for n, (name, rows) in enumerate(items):
        ox = 15 + (n % cols) * cw
        oy = 45 + (n // cols) * ch
        for y, r in enumerate(rows):
            for x, c in enumerate(r):
                if PAL[c]:
                    d.rectangle([ox + x * S, oy + y * S, ox + x * S + S - 1, oy + y * S + S - 1], fill=PAL[c])
        d.text((ox, oy + H * S + 6), name.split(' (')[0], fill=(255, 255, 255), font=font)
    img.save(sys.argv[1])
