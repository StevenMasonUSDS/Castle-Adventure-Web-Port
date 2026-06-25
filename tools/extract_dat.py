#!/usr/bin/env python3
"""
Extract sprites from an Allegro 4 .dat file.

Format summary:
  File:    F_PACK_MAGIC(4) + LZss-compressed body (no mungify, ring buffer init to 0)
  Body:    DAT_MAGIC(4) + count(4BE) + [entry ...]
  Entry:   type(4BE) + { if DAT_PROPERTY: prop_type(4)+size(4)+data
                          else:           chunk_filesize(4BE)+chunk_datasize(4BE neg=packed)
                                          + chunk_data }
  Bitmap chunk data: bits(2BE) + w(2BE) + h(2BE) + w*h*2 bytes RGB565-LE pixels
"""

import struct
import os
import sys

# ------------------------------------------------------------------
# Allegro 4 magic constants
# ------------------------------------------------------------------
F_PACK_MAGIC   = 0x736C6821
F_NOPACK_MAGIC = 0x736C682E

def _id(a, b, c, d):
    return (ord(a) << 24) | (ord(b) << 16) | (ord(c) << 8) | ord(d)

DAT_MAGIC    = _id('A', 'L', 'L', '.')
DAT_BITMAP   = _id('B', 'M', 'P', ' ')
DAT_FONT     = _id('F', 'O', 'N', 'T')
DAT_PROPERTY = _id('p', 'r', 'o', 'p')
DAT_NAME     = _id('N', 'A', 'M', 'E')
DAT_END      = 0xFFFFFFFF

# ------------------------------------------------------------------
# LZss decompressor (Allegro 4 lzss.c port)
# ------------------------------------------------------------------
N         = 4096
F_LOOK    = 18
THRESHOLD = 2

def lzss_decompress(data: bytes) -> bytes:
    text_buf = bytearray(N + F_LOOK - 1)   # init to 0
    r = N - F_LOOK
    flags = 0
    pos = 0
    out = bytearray()

    while True:
        flags >>= 1
        if (flags & 0x100) == 0:
            if pos >= len(data):
                break
            c = data[pos]; pos += 1
            flags = c | 0xFF00

        if flags & 1:
            # literal byte
            if pos >= len(data):
                break
            c = data[pos]; pos += 1
            out.append(c)
            text_buf[r] = c
            r = (r + 1) & (N - 1)
        else:
            # back-reference
            if pos + 1 >= len(data):
                break
            i = data[pos]; pos += 1
            j = data[pos]; pos += 1
            i |= (j & 0xF0) << 4
            j = (j & 0x0F) + THRESHOLD
            for k in range(j + 1):
                c = text_buf[(i + k) & (N - 1)]
                out.append(c)
                text_buf[r] = c
                r = (r + 1) & (N - 1)

    return bytes(out)

# ------------------------------------------------------------------
# Datafile stream reader
# ------------------------------------------------------------------
class Stream:
    def __init__(self, data: bytes):
        self.data = data
        self.pos  = 0

    def remaining(self):
        return len(self.data) - self.pos

    def read(self, n: int) -> bytes:
        chunk = self.data[self.pos: self.pos + n]
        self.pos += n
        return chunk

    def read_u8(self) -> int:
        b = self.data[self.pos]; self.pos += 1
        return b

    def read_be16(self) -> int:                  # pack_mgetw
        return struct.unpack_from('>H', self.data, self._advance(2))[0]

    def read_be32(self) -> int:                  # pack_mgetl
        return struct.unpack_from('>I', self.data, self._advance(4))[0]

    def read_le16(self) -> int:                  # pack_igetw
        return struct.unpack_from('<H', self.data, self._advance(2))[0]

    def _advance(self, n: int) -> int:
        p = self.pos; self.pos += n; return p

# ------------------------------------------------------------------
# BMP writer (24-bit BGR, no alpha, standard Windows BMP)
# ------------------------------------------------------------------
def write_bmp(path: str, w: int, h: int, pixels_rgb: list):
    row_size = (w * 3 + 3) & ~3   # 4-byte aligned
    pixel_data_size = row_size * h
    file_size = 54 + pixel_data_size

    with open(path, 'wb') as f:
        # File header (14 bytes)
        f.write(b'BM')
        f.write(struct.pack('<I', file_size))
        f.write(struct.pack('<HH', 0, 0))
        f.write(struct.pack('<I', 54))
        # DIB header (40 bytes)
        f.write(struct.pack('<I', 40))
        f.write(struct.pack('<i', w))
        f.write(struct.pack('<i', -h))   # negative height = top-down
        f.write(struct.pack('<HH', 1, 24))
        f.write(struct.pack('<I', 0))    # BI_RGB
        f.write(struct.pack('<I', pixel_data_size))
        f.write(struct.pack('<i', 2835))
        f.write(struct.pack('<i', 2835))
        f.write(struct.pack('<II', 0, 0))
        # Pixel data
        padding = bytes(row_size - w * 3)
        for row in pixels_rgb:
            for (r, g, b) in row:
                f.write(bytes([b, g, r]))
            f.write(padding)

# ------------------------------------------------------------------
# RGB565 -> RGB888 conversion
# ------------------------------------------------------------------
_scale5 = [int(i * 255 / 31 + 0.5) for i in range(32)]
_scale6 = [int(i * 255 / 63 + 0.5) for i in range(64)]

def rgb565_to_rgb888(pixel: int):
    r = _scale5[(pixel >> 11) & 0x1F]
    g = _scale6[(pixel >>  5) & 0x3F]
    b = _scale5[ pixel        & 0x1F]
    return (r, g, b)

# ------------------------------------------------------------------
# Chunk reader (handles inner LZss if datasize is negative)
# ------------------------------------------------------------------
def read_chunk(s: Stream) -> bytes:
    _filesize = s.read_be32()
    datasize  = struct.unpack('>i', struct.pack('>I', s.read_be32()))[0]

    if datasize < 0:
        compressed_size = -datasize
        raw = s.read(compressed_size)
        return lzss_decompress(raw)
    else:
        return s.read(datasize)

# ------------------------------------------------------------------
# Name lookup from data.h
# ------------------------------------------------------------------
DATA_H_NAMES = {
    0: "BLANK", 1: "CHARACTER", 2: "FLOOR",
    3: "ITEM000", 4: "ITEM001", 5: "ITEM002", 6: "ITEM003",
    7: "ITEM004", 8: "ITEM005", 9: "ITEM006", 10: "ITEM007",
    11: "ITEM008", 12: "ITEM009", 13: "ITEM010", 14: "ITEM011",
    15: "ITEM012", 16: "ITEM013", 17: "ITEM014", 18: "ITEM015",
    19: "ITEM016", 20: "ITEM017", 21: "ITEM018", 22: "ITEM019",
    23: "ITEM020", 24: "ITEM021",
    25: "MON0000", 26: "MON0001", 27: "MON0002", 28: "MON0003",
    29: "MON0004", 30: "MON0005", 31: "MON0006", 32: "MON0007",
    33: "MON1000", 34: "MON1001", 35: "MON1002", 36: "MON1003",
    37: "MON1004", 38: "MON1005", 39: "MON1006", 40: "MON1007",
    41: "MON2000", 42: "MON2001", 43: "MON2002", 44: "MON2003",
    45: "MON2004", 46: "MON2005", 47: "MON2006", 48: "MON2007",
    49: "MON3000", 50: "MON3001", 51: "MON3002", 52: "MON3003",
    53: "MON3004", 54: "MON3005", 55: "MON3006", 56: "MON3007",
    57: "MON4000", 58: "MON4001", 59: "MON4002", 60: "MON4003",
    61: "MON4004", 62: "MON4005", 63: "MON4006", 64: "MON4007",
    65: "MON5000", 66: "MON5001", 67: "MON5002", 68: "MON5003",
    69: "MON5004", 70: "MON5005", 71: "MON5006", 72: "MON5007",
    73: "MON6000", 74: "MON6001", 75: "MON6002", 76: "MON6003",
    77: "MON6004", 78: "MON6005", 79: "MON6006", 80: "MON6007",
    81: "MON7000", 82: "MON7001", 83: "MON7002", 84: "MON7003",
    85: "MON7004", 86: "MON7005", 87: "MON7006", 88: "MON7007",
    89: "MY_FONT",
    90: "TILE000", 91: "TILE001", 92: "TILE002", 93: "TILE003",
    94: "TILE004", 95: "TILE005", 96: "TILE006", 97: "TILE007",
    98: "TILE008", 99: "TILE009", 100: "TILE010", 101: "TILE011",
    102: "TILE012", 103: "TILE013", 104: "TILE014", 105: "TILE015",
    106: "TILE016", 107: "TILE017", 108: "TILE018", 109: "TILE019",
}

# ------------------------------------------------------------------
# Main extraction logic
# ------------------------------------------------------------------
def extract(dat_path: str, out_dir: str):
    with open(dat_path, 'rb') as f:
        raw = f.read()

    magic = struct.unpack_from('>I', raw, 0)[0]
    if magic == F_PACK_MAGIC:
        print(f"Decompressing LZss stream ({len(raw)-4} compressed bytes)...")
        body = lzss_decompress(raw[4:])
        print(f"Decompressed to {len(body)} bytes")
    elif magic == F_NOPACK_MAGIC:
        print("Uncompressed datafile")
        body = raw[4:]
    else:
        print(f"ERROR: unknown magic {magic:08x}", file=sys.stderr)
        sys.exit(1)

    s = Stream(body)

    dat_magic = s.read_be32()
    if dat_magic != DAT_MAGIC:
        print(f"ERROR: expected DAT_MAGIC 0x{DAT_MAGIC:08x}, got 0x{dat_magic:08x}", file=sys.stderr)
        print(f"First 32 bytes of decompressed body: {body[:32].hex()}")
        sys.exit(1)

    count = struct.unpack('>i', struct.pack('>I', s.read_be32()))[0]
    print(f"DAT_MAGIC OK. Object count: {count}")

    os.makedirs(out_dir, exist_ok=True)

    obj_index = 0
    pending_name = None

    while obj_index < count and s.remaining() > 0:
        type_id = s.read_be32()

        if type_id == DAT_PROPERTY:
            prop_type = s.read_be32()
            prop_size = s.read_be32()
            prop_data = s.read(prop_size)
            if prop_type == DAT_NAME:
                pending_name = prop_data.rstrip(b'\x00').decode('latin-1', errors='replace')
            continue

        # --- It's an actual object ---
        chunk_data = read_chunk(s)
        cs = Stream(chunk_data)

        name = pending_name or DATA_H_NAMES.get(obj_index, f"OBJ{obj_index:03d}")
        pending_name = None

        if type_id == DAT_BITMAP:
            bits = cs.read_be16()
            w    = cs.read_be16()
            h    = cs.read_be16()
            print(f"  [{obj_index:3d}] {name}: {w}x{h} {bits}-bit bitmap")

            if bits == 16:
                pixels = []
                for y in range(h):
                    row = [rgb565_to_rgb888(cs.read_le16()) for _ in range(w)]
                    pixels.append(row)
                out_path = os.path.join(out_dir, name + '.bmp')
                write_bmp(out_path, w, h, pixels)
            elif bits == 8:
                # 8-bit indexed – read raw bytes, save as grayscale BMP
                raw_pixels = cs.read(w * h)
                pixels = [[(v, v, v) for v in raw_pixels[y*w:(y+1)*w]] for y in range(h)]
                out_path = os.path.join(out_dir, name + '.bmp')
                write_bmp(out_path, w, h, pixels)
            else:
                print(f"    WARNING: unsupported bit depth {bits}, skipping")

        elif type_id == DAT_FONT:
            print(f"  [{obj_index:3d}] {name}: font (skipping – will use TTF replacement)")

        else:
            type_str = ''.join(chr((type_id >> s2) & 0xFF) for s2 in (24, 16, 8, 0))
            print(f"  [{obj_index:3d}] {name}: type '{type_str}' – skipping")

        obj_index += 1

    print(f"\nDone. Extracted to {out_dir}/")

if __name__ == '__main__':
    dat  = sys.argv[1] if len(sys.argv) > 1 else 'Extras/data.dat'
    dest = sys.argv[2] if len(sys.argv) > 2 else 'data'
    extract(dat, dest)
