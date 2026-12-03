"""Sanity checks for generated objects: reload, structure, brown == original look."""
from pathlib import Path

import locodat
from render import render_variation, COLOUR_NAMES

ROOT = Path(__file__).parent.parent
SRC = {"BLDNEU01": "BLDCTY25", "BLDNEU02": "BLDCTY26", "BLDNEU03": "BLDCTY27", "BLDNEU04": "BLDCTY24",
       "BLDNEU05": "BLDCTY17", "BLDNEU06": "BLDCTY8", "BLDNEU07": "BLDCTY12", "BLDNEU08": "BLDCTY22"}
BROWN = COLOUR_NAMES.index("brown")

existing = {p.stem.upper() for p in Path(r"F:\Locomotion\ObjData").glob("*.dat")} | \
           {p.stem.upper() for p in Path(r"F:\Locomotion\ObjData").glob("*.DAT")}

for new, src in SRC.items():
    n = locodat.load(ROOT / "objects" / f"{new}.DAT")   # raises on bad checksum/encoding
    o = locodat.load(Path(r"F:\Locomotion\ObjData") / f"{src}.DAT")
    n.validate()
    raw = (ROOT / "objects" / f"{new}.DAT").read_bytes()
    src_bits = (raw[0] >> 6) & 3
    a = render_variation(o, 0, 1, None).tobytes()
    b = render_variation(n, 0, 1, BROWN).tobytes()
    diff = sum(1 for i in range(0, len(a), 4) if a[i:i + 4] != b[i:i + 4])
    total = sum(1 for i in range(3, len(a), 4) if a[i] and a[i - 3:i] != bytes((90, 120, 80)))
    print(f"{new}: ok  source={src_bits} (0=custom)  name-collision={'JA' if new in existing else 'nein'}  "
          f"brown-vs-original: {diff} von ~{total} Pixeln abweichend")
