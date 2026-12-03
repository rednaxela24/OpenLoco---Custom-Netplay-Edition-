"""Dump info + round-trip test + preview sheets for building objects."""
import sys
from pathlib import Path

import locodat
from render import contact_sheet, colour_list, COLOUR_NAMES

OBJDATA = Path(r"F:\Locomotion\ObjData")
OUT = Path(__file__).parent.parent / "previews" / "originals"
OUT.mkdir(parents=True, exist_ok=True)

pattern = sys.argv[1] if len(sys.argv) > 1 else "BLDCTY*.DAT"
for f in sorted(OBJDATA.glob(pattern), key=lambda p: p.name.upper()):
    b = locodat.load(f)
    # round trip: re-serialize and reparse
    tmp = OUT / "_rt.dat"
    locodat.save(b, tmp, source=(b.header_flags >> 6) & 3)
    b2 = locodat.load(tmp)
    ok = (locodat.serialize(b2) == locodat.serialize(b))
    tmp.unlink()
    cols = colour_list(b.colours)
    print(f"{b.name:9} {b.display_name()[:28]:28} yrs {b.designed_year}-{b.obsolete_year} "
          f"flags={b.flags:#04x} gen={b.generator:#04x} avg={b.avg_on_map} pop={b.produced_cargo_qty} "
          f"prodQty={b.produced_qty} parts={b.num_parts()} heights={b.part_heights} "
          f"vars={b.variations} anims={[a for a in b.part_anims if a != (1, 0)]} elev={len(b.elevator_seqs)} "
          f"imgs={len(b.images)} cost={b.clear_cost_index}/{b.clear_cost_factor} demol={b.demolish_rating} "
          f"colours={[COLOUR_NAMES[c] for c in cols]} langs={list(b.strings[0].keys())} rt={'OK' if ok else 'FAIL'}")
    contact_sheet(b, cols[0] if cols else None).save(OUT / f"{b.name}.png")
