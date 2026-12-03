"""Minimal reader/writer for Locomotion building objects (.dat).

Format reference: OpenLoco ObjectEditor (Dat/FileParsing, Dat/Loaders/BuildingObjectLoader.cs)
and OpenLoco src/Objects/BuildingObject.{h,cpp}, src/Paint/PaintBuilding.cpp.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass, field
from pathlib import Path

OBJTYPE_BUILDING = 28
STRUCT_SIZE = 0xBE
TERMINATOR = 0xFF

# G1 element flags
F_HAS_TRANSPARENCY = 1 << 0
F_RLE = 1 << 2
F_DUPLICATE_PREVIOUS = 1 << 6


# --------------------------------------------------------------------------- encoding

def _ror8(x: int, s: int) -> int:
    return ((x >> s) | (x << (8 - s))) & 0xFF


def decode_chunk(encoding: int, data: bytes) -> bytes:
    if encoding == 0:
        return bytes(data)
    if encoding == 1:
        return _rle_single_decode(data)
    if encoding == 2:
        return _rle_multi_decode(_rle_single_decode(data))
    if encoding == 3:
        out = bytearray(len(data))
        code = 1
        for i, b in enumerate(data):
            out[i] = _ror8(b, code)
            code = (code + 2) & 7
        return bytes(out)
    raise ValueError(f"unknown encoding {encoding}")


def _rle_single_decode(data: bytes) -> bytes:
    out = bytearray()
    i = 0
    n = len(data)
    while i < n:
        c = data[i]
        if c & 0x80:
            out += bytes([data[i + 1]]) * (257 - c)
            i += 2
        else:
            out += data[i + 1:i + 2 + c]
            i += c + 2
    return bytes(out)


def _rle_multi_decode(data: bytes) -> bytes:
    out = bytearray()
    i = 0
    while i < len(data):
        b = data[i]
        if b == 0xFF:
            out.append(data[i + 1])
            i += 2
        else:
            off = (b >> 3) - 32
            src = len(out) + off
            for j in range((b & 7) + 1):
                out.append(out[src + j])
            i += 1
    return bytes(out)


def rle_single_encode(data: bytes) -> bytes:
    out = bytearray()
    i = 0
    n = len(data)
    lit = bytearray()

    def flush():
        nonlocal lit
        while lit:
            chunk = lit[:128]
            out.append(len(chunk) - 1)
            out.extend(chunk)
            lit = lit[128:]

    while i < n:
        run = 1
        while i + run < n and run < 128 and data[i + run] == data[i]:
            run += 1
        if run >= 3:
            flush()
            out.append(257 - run)
            out.append(data[i])
            i += run
        else:
            lit.extend(data[i:i + run])
            i += run
    flush()
    return bytes(out)


def checksum(flag_byte: int, name8: bytes, data: bytes) -> int:
    c = 0xF369A75B
    for b in bytes([flag_byte]) + name8 + data:
        c ^= b
        c = ((c << 11) | (c >> 21)) & 0xFFFFFFFF
    return c


# --------------------------------------------------------------------------- images

@dataclass
class Image:
    width: int
    height: int
    x_offset: int
    y_offset: int
    flags: int
    zoom_offset: int
    pixels: bytearray  # width*height palette indices, 0 = transparent

    def copy(self) -> "Image":
        return Image(self.width, self.height, self.x_offset, self.y_offset, self.flags,
                     self.zoom_offset, bytearray(self.pixels))


def _rle_image_decode(src: bytes, w: int, h: int) -> bytearray:
    dst = bytearray(w * h)
    for y in range(h):
        nxt = src[y * 2] | (src[y * 2 + 1] << 8)
        while True:
            si = nxt
            size = src[si]
            x = src[si + 1]
            si += 2
            eol = bool(size & 0x80)
            size &= 0x7F
            nxt = si + size
            cnt = min(size, w - x)
            if cnt > 0:
                dst[y * w + x:y * w + x + cnt] = src[si:si + cnt]
            if eol:
                break
    return dst


def _rle_image_encode(px: bytes, w: int, h: int) -> bytes:
    lines = []
    for y in range(h):
        row = px[y * w:(y + 1) * w]
        runs = []
        x = 0
        while x < w:
            while x < w and row[x] == 0:
                x += 1
            if x >= w:
                break
            start = x
            while x < w and row[x] != 0 and x - start < 127:
                x += 1
            runs.append((start, bytes(row[start:x])))
        line = bytearray()
        if not runs:
            line += bytes([0x80, 0])
        else:
            for k, (start, chunk) in enumerate(runs):
                size = len(chunk) | (0x80 if k == len(runs) - 1 else 0)
                line += bytes([size, start]) + chunk
        lines.append(bytes(line))
    out = bytearray(h * 2)
    pos = h * 2
    for y, line in enumerate(lines):
        struct.pack_into("<H", out, y * 2, pos)
        pos += len(line)
    for line in lines:
        out += line
    if pos > 0xFFFF:
        raise ValueError("RLE image too large")
    return bytes(out)


def read_image_table(data: bytes) -> list[Image]:
    if len(data) < 8:
        return []
    num, _total = struct.unpack_from("<II", data, 0)
    hdrs = [struct.unpack_from("<IhhhhHh", data, 8 + i * 16) for i in range(num)]
    blob = data[8 + num * 16:]
    imgs: list[Image] = []
    for i, (off, w, h, xo, yo, fl, zo) in enumerate(hdrs):
        if fl & F_DUPLICATE_PREVIOUS:
            prev = imgs[i - 1]
            imgs.append(Image(w, h, xo, yo, fl & ~F_DUPLICATE_PREVIOUS, zo, bytearray(prev.pixels)))
            continue
        j = i + 1
        while j < num and hdrs[j][5] & F_DUPLICATE_PREVIOUS:
            j += 1
        end = hdrs[j][0] if j < num else len(blob)
        raw = blob[off:end]
        if fl & F_RLE:
            px = _rle_image_decode(raw, w, h)
        else:
            px = bytearray(raw[:w * h].ljust(w * h, b"\0"))
        imgs.append(Image(w, h, xo, yo, fl & ~F_RLE, zo, px))
    return imgs


def write_image_table(imgs: list[Image]) -> bytes:
    hdr = bytearray()
    blob = bytearray()
    for im in imgs:
        if im.width * im.height == 0:
            hdr += struct.pack("<IhhhhHh", len(blob), im.width, im.height, im.x_offset, im.y_offset,
                               im.flags & ~F_RLE, im.zoom_offset)
            continue
        enc = _rle_image_encode(im.pixels, im.width, im.height)
        hdr += struct.pack("<IhhhhHh", len(blob), im.width, im.height, im.x_offset, im.y_offset,
                           (im.flags | F_RLE | F_HAS_TRANSPARENCY) & ~F_DUPLICATE_PREVIOUS, im.zoom_offset)
        blob += enc
    return struct.pack("<II", len(imgs), len(blob)) + bytes(hdr) + bytes(blob)


# --------------------------------------------------------------------------- building object

@dataclass
class Building:
    name: str
    header_flags: int
    fixed: bytearray                 # 0xBE bytes, pointers zeroed on write
    strings: list[dict[int, bytes]]  # one table entry (building name): {lang_id: latin1 bytes}
    part_heights: list[int]
    part_anims: list[tuple[int, int]]   # (numFrames, animationSpeed)
    variations: list[list[int]]
    cargo_raw: bytes                 # produced(2) + consumed(2) S5 headers, 16 bytes each
    elevator_seqs: list[bytes]
    images: list[Image] = field(default_factory=list)

    # ---- fixed field accessors (offsets from BuildingObject.h)
    def _u8(self, off): return self.fixed[off]
    def _set_u8(self, off, v): self.fixed[off] = v & 0xFF
    def _u16(self, off): return struct.unpack_from("<H", self.fixed, off)[0]
    def _set_u16(self, off, v): struct.pack_into("<H", self.fixed, off, v)
    def _i16(self, off): return struct.unpack_from("<h", self.fixed, off)[0]
    def _set_i16(self, off, v): struct.pack_into("<h", self.fixed, off, v)

    colours = property(lambda s: struct.unpack_from("<I", s.fixed, 0x90)[0],
                       lambda s, v: struct.pack_into("<I", s.fixed, 0x90, v))
    designed_year = property(lambda s: s._u16(0x94), lambda s, v: s._set_u16(0x94, v))
    obsolete_year = property(lambda s: s._u16(0x96), lambda s, v: s._set_u16(0x96, v))
    flags = property(lambda s: s._u8(0x98), lambda s, v: s._set_u8(0x98, v))
    clear_cost_index = property(lambda s: s._u8(0x99), lambda s, v: s._set_u8(0x99, v))
    clear_cost_factor = property(lambda s: s._u16(0x9A), lambda s, v: s._set_u16(0x9A, v))
    scaffolding_type = property(lambda s: s._u8(0x9C), lambda s, v: s._set_u8(0x9C, v))
    scaffolding_colour = property(lambda s: s._u8(0x9D), lambda s, v: s._set_u8(0x9D, v))
    generator = property(lambda s: s._u8(0x9E), lambda s, v: s._set_u8(0x9E, v))
    avg_on_map = property(lambda s: s._u8(0x9F), lambda s, v: s._set_u8(0x9F, v))
    demolish_rating = property(lambda s: s._i16(0xAA), lambda s, v: s._set_i16(0xAA, v))
    amenity = property(lambda s: s._u8(0xAC), lambda s, v: s._set_u8(0xAC, v))

    @property
    def produced_qty(self): return [self.fixed[0xA0], self.fixed[0xA1]]
    @property
    def produced_cargo_qty(self): return [self.fixed[0xA6], self.fixed[0xA7]]  # population for passengers
    def set_produced_cargo_qty(self, a, b): self.fixed[0xA6], self.fixed[0xA7] = a, b
    def set_produced_qty(self, a, b): self.fixed[0xA0], self.fixed[0xA1] = a, b

    @property
    def has_shadows(self): return bool(self.flags & 0x10)
    @property
    def large_tile(self): return bool(self.flags & 0x01)

    def num_parts(self): return len(self.part_heights)

    def part_image(self, part: int, rot: int) -> Image:
        return self.images[part * 4 + rot]

    def shadow_image(self, variation: int, rot: int) -> Image:
        return self.images[(self.num_parts() + len(self.elevator_seqs) + variation) * 4 + rot]

    def set_name(self, text_by_lang: dict[int, str]):
        self.strings = [{k: v.encode("latin-1") for k, v in text_by_lang.items()}]

    def display_name(self) -> str:
        t = self.strings[0] if self.strings else {}
        for lang in (3, 0, 1):
            if lang in t:
                return t[lang].decode("latin-1")
        return next(iter(t.values()), b"").decode("latin-1")

    def validate(self):
        np = self.num_parts()
        assert 0 < np <= 63, f"numParts {np}"
        assert 0 < len(self.variations) <= 31, f"numVariations {len(self.variations)}"
        assert len(self.part_anims) == np
        for v in self.variations:
            for p in v:
                assert p < np, f"variation references part {p} >= {np}"
        need = np * 4 + len(self.elevator_seqs) * 4 + (len(self.variations) * 4 if self.has_shadows else 0)
        assert len(self.images) >= need, f"images {len(self.images)} < required {need}"
        assert len(self.name) <= 8


def load(path: str | Path) -> Building:
    raw = Path(path).read_bytes()
    hflags, name, chk = struct.unpack_from("<I8sI", raw, 0)
    enc, length = struct.unpack_from("<BI", raw, 16)
    data = decode_chunk(enc, raw[21:21 + length])
    if (hflags & 0x3F) != OBJTYPE_BUILDING:
        raise ValueError(f"{path}: not a building object (type {hflags & 0x3F})")
    calc = checksum(hflags & 0xFF, name, data)
    if calc != chk:
        raise ValueError(f"{path}: checksum mismatch {calc:#x} != {chk:#x}")

    fixed = bytearray(data[:STRUCT_SIZE])
    p = STRUCT_SIZE
    num_parts, num_vars = fixed[6], fixed[7]
    num_elev = fixed[0xAD]

    # string table: 1 string (name)
    strings = []
    entry = {}
    while data[p] != TERMINATOR:
        lang = data[p]
        e = data.index(0, p + 1)
        entry[lang] = data[p + 1:e]
        p = e + 1
    p += 1
    strings.append(entry)

    heights = list(data[p:p + num_parts]); p += num_parts
    anims = [(data[p + 2 * i], data[p + 2 * i + 1]) for i in range(num_parts)]; p += 2 * num_parts
    variations = []
    for _ in range(num_vars):
        e = data.index(TERMINATOR, p)
        variations.append(list(data[p:e]))
        p = e + 1
    cargo = data[p:p + 64]; p += 64
    elev = []
    for _ in range(num_elev):
        (sz,) = struct.unpack_from("<H", data, p)
        elev.append(bytes(data[p + 2:p + 2 + sz]))
        p += 2 + sz
    images = read_image_table(data[p:])
    return Building(name.decode("ascii").rstrip(" \0"), hflags, fixed, strings, heights, anims,
                    variations, bytes(cargo), elev, images)


def serialize(b: Building) -> bytes:
    b.validate()
    fixed = bytearray(b.fixed)
    fixed[0:6] = b"\0" * 6
    fixed[6] = b.num_parts()
    fixed[7] = len(b.variations)
    fixed[0x08:0x90] = b"\0" * (0x90 - 0x08)
    fixed[0xA2:0xA6] = b"\0" * 4
    fixed[0xAD] = len(b.elevator_seqs)
    fixed[0xAE:0xBE] = b"\0" * 16

    out = bytearray(fixed)
    for entry in b.strings:
        for lang, txt in entry.items():
            out.append(lang)
            out += txt + b"\0"
        out.append(TERMINATOR)
    out += bytes(b.part_heights)
    for nf, sp in b.part_anims:
        out += bytes([nf, sp])
    for v in b.variations:
        out += bytes(v) + bytes([TERMINATOR])
    out += b.cargo_raw
    for seq in b.elevator_seqs:
        out += struct.pack("<H", len(seq)) + seq
    out += write_image_table(b.images)
    return bytes(out)


def save(b: Building, path: str | Path, source: int = 0):
    data = serialize(b)
    hflags = (b.header_flags & ~0xFF) | OBJTYPE_BUILDING | ((source & 3) << 6)
    name8 = b.name.ljust(8).encode("ascii")
    chk = checksum(hflags & 0xFF, name8, data)
    enc = rle_single_encode(data)
    Path(path).write_bytes(struct.pack("<I8sI", hflags, name8, chk) + struct.pack("<BI", 1, len(enc)) + enc)
