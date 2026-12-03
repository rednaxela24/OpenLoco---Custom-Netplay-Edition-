"""Route manager logo variants and vehicle-type icons, 26x23 PixelIcons grids, plus a preview sheet."""
import sys

W, H = 26, 23

# Approximate RGB of the PixelIcons palette letters (Ui/PixelIcons.cpp), for the preview only.
PAL = {
    '.': None, 'K': (0, 0, 0), 'H': (255, 255, 255), 'r': (210, 35, 35), 'R': (130, 30, 30),
    'W': (45, 90, 200), 'U': (40, 110, 120), 'B': (60, 175, 70), 'b': (35, 110, 45),
    'G': (20, 70, 30), 'g': (80, 140, 60), 'Y': (245, 205, 20), 'L': (255, 240, 120),
    'O': (240, 140, 30), 'o': (190, 100, 20), 'M': (215, 215, 215), 'P': (170, 170, 170),
    'S': (140, 140, 140), 'm': (110, 110, 110), 'p': (90, 90, 90), 's': (70, 70, 70),
    'V': (45, 45, 50), 'C': (150, 100, 60), 'c': (110, 70, 40), 'E': (240, 225, 160),
    'Z': (250, 210, 170), 'w': (30, 30, 30),
}


class Grid:
    def __init__(self, fill='.'):
        self.g = [[fill] * W for _ in range(H)]

    def px(self, x, y, c):
        if 0 <= x < W and 0 <= y < H:
            self.g[y][x] = c

    def rect(self, x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.px(x, y, c)

    def frame(self, x0, y0, x1, y1, c):
        for x in range(x0, x1 + 1):
            self.px(x, y0, c)
            self.px(x, y1, c)
        for y in range(y0, y1 + 1):
            self.px(x0, y, c)
            self.px(x1, y, c)

    def rows(self, rows, ox=0, oy=0):
        for y, r in enumerate(rows):
            for x, c in enumerate(r):
                if c != ' ':
                    self.px(ox + x, oy + y, c)

    def out(self):
        rows = [''.join(r) for r in self.g]
        assert len(rows) == H and all(len(r) == W for r in rows)
        return rows


def badge(g, face):
    g.rect(0, 0, W - 1, H - 1, 'K')
    g.rect(1, 1, W - 2, H - 2, face)
    for x, y in [(0, 0), (W - 1, 0), (0, H - 1), (W - 1, H - 1)]:
        g.px(x, y, '.')


def ring(g, cx, cy):
    # 4x4 interchange: black ring, white centre (top-left at cx, cy).
    g.rect(cx, cy, cx + 3, cy + 3, 'K')
    g.rect(cx + 1, cy + 1, cx + 2, cy + 2, 'H')


# --- Logo A: network map - three coloured lines, white interchanges on dark ground -------
def logo_network():
    g = Grid()
    badge(g, 'V')
    for x in range(2, 22):             # green 45 degree line, 2 px, through the centre
        g.px(x, 22 - x, 'B'); g.px(x + 1, 22 - x, 'B')
    g.rect(1, 9, 24, 11, 'r')          # red east-west main line, 3 px
    g.rect(11, 1, 13, 21, 'W')         # blue north-south line
    g.rect(9, 7, 15, 13, 'K'); g.rect(10, 8, 14, 12, 'H')   # central interchange
    ring(g, 1, 8); ring(g, 21, 8)      # termini of the red line
    ring(g, 10, 1); ring(g, 10, 18)    # termini of the blue line
    return g.out()


# --- Logo B: high-speed line - straight red band, speed streaks, two stations -------------
def logo_highspeed():
    g = Grid()
    badge(g, 'H')
    for y, x0, x1 in [(3, 2, 8), (6, 2, 5), (14, 13, 18), (17, 10, 21)]:   # speed streaks
        g.rect(x0, y, x1, y, 'P')
    for x in range(4, 22):             # 45 degree band, 3 px thick
        y = 22 - x
        g.rect(x, y - 1, x, y + 1, 'r')
    g.rect(1, 15, 6, 20, 'K'); g.rect(2, 16, 5, 19, 'H')      # start station
    g.rect(19, 1, 24, 6, 'K'); g.rect(20, 2, 23, 5, 'H')      # end station
    g.frame(0, 0, W - 1, H - 1, 'K')
    for x, y in [(0, 0), (W - 1, 0), (0, H - 1), (W - 1, H - 1)]:
        g.px(x, y, '.')
    return g.out()


# --- Logo C: network on a map - green land, blue river, red double-track with stations ---
def logo_mapnet():
    g = Grid()
    badge(g, 'g')
    for i in range(W):                                  # river
        y = 15 + (i // 5) % 2
        g.rect(i, y, i, y + 2, 'W')
    g.rect(1, 1, W - 2, 1, 'g')
    g.rect(3, 6, 22, 6, 'r'); g.rect(3, 8, 22, 8, 'r')   # double track
    for x in range(4, 22, 3):
        g.rect(x, 7, x, 7, 'K')                          # sleepers
    g.rect(20, 7, 21, 19, 'r')                           # branch south over the river
    g.rect(1, 4, 5, 10, 'K'); g.rect(2, 5, 4, 9, 'H')    # station west
    g.rect(10, 4, 14, 10, 'K'); g.rect(11, 5, 13, 9, 'H')
    g.rect(18, 17, 23, 21, 'K'); g.rect(19, 18, 22, 20, 'H')
    g.frame(0, 0, W - 1, H - 1, 'K')
    for x, y in [(0, 0), (W - 1, 0), (0, H - 1), (W - 1, H - 1)]:
        g.px(x, y, '.')
    return g.out()


# --- Vehicle icons: side views, own style, a coloured route strip below ---------------------
def strip(g, c):
    g.rect(1, 19, 24, 20, c)
    g.rect(4, 19, 5, 20, 'H'); g.rect(20, 19, 21, 20, 'H')


def icon_train():
    g = Grid()
    g.rows([
        "  KKKKKKKKKKKKKKKKK      ",
        " KHHHHHHHHHHHHHHHHHKK    ",
        "KHHKKHKKHKKHKKHHHHHHHKK  ",
        "KHHKWHKWHKWHKWHHHHHKWWHK ",
        "KHHKKHKKHKKHKKHHHHHKKKWHK",
        "KrrrrrrrrrrrrrrrrrrrrrrrK",
        "KHHHHHHHHHHHHHHHHHHHHHHK ",
        " KKKKKKKKKKKKKKKKKKKKKK  ",
        "  KsK KsK      KsK KsK   ",
        "PPPPPPPPPPPPPPPPPPPPPPPPP",
    ], 0, 6)
    strip(g, 'r')
    return g.out()


def icon_bus():
    g = Grid()
    g.rows([
        " KKKKKKKKKKKKKKKKKKKKKK ",
        "KOOOOOOOOOOOOOOOOOOOOOOK",
        "KOKWWKWWKWWKWWKWWKOWWWOK",
        "KOKWWKWWKWWKWWKWWKOWWWOK",
        "KOOOOOOOOOOOOOOOOOOWWWOK",
        "KHHHHHHHHHHHHHHHHHHHHHHK",
        "KOOOOOOOOOOOOOOOOOOOOOLK",
        " KKKKKKKKKKKKKKKKKKKKKK ",
        "   KssK         KssK    ",
        "    KK           KK     ",
    ], 1, 6)
    strip(g, 'O')
    return g.out()


def icon_truck():
    g = Grid()
    g.rows([
        "KKKKKKKKKKKKKKK          ",
        "KMMMMMMMMMMMMMK  KKKKK   ",
        "KMSMSMSMSMSMSMK KBBBWWK  ",
        "KMSMSMSMSMSMSMK KBBBWWBK ",
        "KMSMSMSMSMSMSMK KBBBBBBK ",
        "KMMMMMMMMMMMMMKKKBBBBBBLK",
        "KKKKKKKKKKKKKKKKKKKKKKKKK",
        "  KssK    KssK    KssK   ",
        "   KK      KK      KK    ",
    ], 0, 7)
    strip(g, 'B')
    return g.out()


def icon_tram():
    g = Grid()
    g.rows([
        "           K             ",
        "          K K            ",
        "         KKKKK           ",
        " KKKKKKKKKKKKKKKKKKKKKK  ",
        "KRRRRRRRRRRRRRRRRRRRRRRK ",
        "KEKWWKEKWWKEKWWKEKWWKEEK ",
        "KEKWWKEKWWKEKWWKEKWWKEEK ",
        "KRRRRRRRRRRRRRRRRRRRRRRK ",
        "KEEEEEEEEEEEEEEEEEEEEEEK ",
        " KKKKKKKKKKKKKKKKKKKKKK  ",
        "  KsK KsK      KsK KsK   ",
    ], 0, 2)
    strip(g, 'R')
    return g.out()


def icon_aircraft():
    g = Grid()
    g.rows([
        "  KK                     ",
        "  KWK                    ",
        "  KWWK                   ",
        "  KWWWKKKKKKKKKKKKKKK    ",
        " KHHHHHHHHHHHHHHHHHHHKK  ",
        " KHKWKWKWKWKWKWKWKHHHHWK ",
        " KHHHHHHHHHHHHHHHHHHHHHHK",
        "  KKKKKKKKKKKKHHHHKKKKKK ",
        "          KHHHHHK        ",
        "         KHHHHK          ",
        "         KKKKK           ",
    ], 0, 3)
    strip(g, 'W')
    return g.out()


def icon_ship():
    g = Grid()
    g.rows([
        "            KK           ",
        "           KrrK          ",
        "           KKKK          ",
        "       KKKKKHHKKKKK      ",
        "       KHWHWHHWHWHK      ",
        " KKKKKKKKKKKKKKKKKKKKKKK ",
        " KHHHHHHHHHHHHHHHHHHHHHK ",
        "  KRRRRRRRRRRRRRRRRRRRK  ",
        "   KRRRRRRRRRRRRRRRRRK   ",
        "    KKKKKKKKKKKKKKKKK    ",
        "WWWWWWWWWWWWWWWWWWWWWWWWW",
    ], 0, 5)
    strip(g, 'U')
    return g.out()


LOGOS = {'A: Netzplan': logo_network(), 'B: Schnellstrecke': logo_highspeed(), 'C: Strecke auf Karte': logo_mapnet()}
ICONS = {'Zuege': icon_train(), 'Busse': icon_bus(), 'LKW': icon_truck(), 'Trams': icon_tram(),
         'Flugzeuge': icon_aircraft(), 'Schiffe': icon_ship()}

if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == 'print':
        for name, rows in {**LOGOS, **ICONS}.items():
            print('//', name)
            for r in rows:
                print('        "%s",' % r)
        sys.exit()
    from PIL import Image, ImageDraw, ImageFont
    S = 9
    cell_w, cell_h = W * S + 30, H * S + 40
    items = list(LOGOS.items()) + list(ICONS.items())
    cols = 3
    img = Image.new('RGB', (cols * cell_w + 20, ((len(items) + cols - 1) // cols) * cell_h + 50), (120, 125, 120))
    d = ImageDraw.Draw(img)
    try:
        font = ImageFont.truetype('arial.ttf', 18)
    except OSError:
        font = ImageFont.load_default()
    d.text((10, 10), 'Logo-Entwuerfe (oben) und Fahrzeug-Symbole (unten), 9-fach vergroessert', fill=(255, 255, 255), font=font)
    for n, (name, rows) in enumerate(items):
        ox = 10 + (n % cols) * cell_w + 15
        oy = 45 + (n // cols) * cell_h
        for y, r in enumerate(rows):
            for x, c in enumerate(r):
                if PAL[c]:
                    d.rectangle([ox + x * S, oy + y * S, ox + x * S + S - 1, oy + y * S + S - 1], fill=PAL[c])
        d.text((ox, oy + H * S + 6), name, fill=(255, 255, 255), font=font)
    img.save(sys.argv[1])
