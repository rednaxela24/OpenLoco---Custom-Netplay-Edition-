"""Draws the route manager logo as a 26x23 pixel grid (PixelIcons format) and a big preview PNG."""
import sys

W, H = 26, 23
g = [['.'] * W for _ in range(H)]


def rect(x0, y0, x1, y1, c):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            g[y][x] = c


# Badge: dark outline, blue face, rounded corners.
rect(0, 0, W - 1, H - 1, 'K')
rect(1, 1, W - 2, H - 2, 'W')
for x, y in [(0, 0), (W - 1, 0), (0, H - 1), (W - 1, H - 1)]:
    g[y][x] = '.'
for x, y in [(1, 1), (W - 2, 1), (1, H - 2), (W - 2, H - 2)]:
    g[y][x] = 'K'

# Route line, two pixels wide, metro-map style: A down and right to B, B right and up to C.
rect(5, 8, 6, 16, 'H')     # down from A
rect(5, 15, 10, 16, 'H')   # right into B
rect(15, 15, 20, 16, 'H')  # right out of B
rect(19, 8, 20, 16, 'H')   # up into C


def stop(x0, y0, fill):
    # 6x6 stop: black ring, coloured disc, white centre.
    rect(x0, y0, x0 + 5, y0 + 5, 'K')
    rect(x0 + 1, y0 + 1, x0 + 4, y0 + 4, fill)
    rect(x0 + 2, y0 + 2, x0 + 3, y0 + 3, 'H')
    for x, y in [(x0, y0), (x0 + 5, y0), (x0, y0 + 5), (x0 + 5, y0 + 5)]:
        g[y][x] = 'W'


stop(3, 3, 'r')    # start, red
stop(10, 13, 'Y')  # middle, yellow
stop(17, 3, 'B')   # end, green

rows = [''.join(r) for r in g]
assert all(len(r) == W for r in rows)
for r in rows:
    print('        "%s",' % r)

if len(sys.argv) > 1:
    from PIL import Image
    pal = {'.': (60, 60, 60), 'K': (0, 0, 0), 'W': (40, 80, 190), 'H': (255, 255, 255),
           'r': (200, 30, 30), 'Y': (240, 200, 0), 'B': (40, 170, 60)}
    img = Image.new('RGB', (W, H))
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            img.putpixel((x, y), pal[c])
    img.resize((W * 12, H * 12), Image.NEAREST).save(sys.argv[1])
