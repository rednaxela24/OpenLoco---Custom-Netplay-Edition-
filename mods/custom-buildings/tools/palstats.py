"""Histogram of palette ranges used per building (to plan recolouring)."""
import sys
from collections import Counter
from pathlib import Path

import locodat

RANGES = [("black", 10), ("bronze", 22), ("copper", 34), ("yellow", 46), ("rose", 58), ("grassGreen", 70),
          ("avocado", 82), ("green", 94), ("brass", 106), ("lavender", 118), ("blue", 130),
          ("seaGreen", 142), ("purple", 154), ("red", 166), ("orange", 178), ("teal", 190),
          ("secRemap", 202), ("brown", 214), ("amber", 226), ("misc238", 238)]


def range_of(i):
    if i in (7, 8, 9) or 246 <= i <= 254:
        return "primRemap"
    for name, start in reversed(RANGES):
        if i >= start:
            return name if i < start + 12 else "other"
    return "special"


for name in sys.argv[1:]:
    b = locodat.load(Path(r"F:\Locomotion\ObjData") / f"{name}.DAT")
    c = Counter()
    for im in b.images[: b.num_parts() * 4]:
        for p in im.pixels:
            if p:
                c[range_of(p)] += 1
    tot = sum(c.values())
    print(name, ", ".join(f"{k}:{v * 100 // tot}%" for k, v in c.most_common(8)))
