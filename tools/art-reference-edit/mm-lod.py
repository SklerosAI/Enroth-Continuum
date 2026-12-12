"""Minimal read-only MM6/MM7/MM8 LOD access: directory, sprite palette indices and palettes."""
import mmap, struct, zlib
from pathlib import Path

import numpy as np


class Lod:
    def __init__(self, path):
        self.path = Path(path)
        self._file = self.path.open('rb')
        self.data = mmap.mmap(self._file.fileno(), 0, access=mmap.ACCESS_READ)
        assert self.data[:4] == b'LOD\0', path
        _, base, _, _, count, _ = struct.unpack_from('<16sIIIHH', self.data, 256)
        self.entries = {}
        for i in range(count):
            name, offset, size, _, _, _ = struct.unpack_from('<16sIIIHH', self.data, base + 32 * i)
            self.entries[name.split(b'\0')[0].decode('latin-1').lower()] = (base + offset, size)

    def raw(self, name):
        offset, size = self.entries[name.lower()]
        return self.data[offset:offset + size]


def palette(bitmaps, number):
    """The 256 RGB colours of bitmaps.lod entry palNNN, or None when the game data has no such palette."""
    name = f'pal{number:03}'
    return np.frombuffer(bitmaps.raw(name)[-768:], np.uint8).reshape(256, 3) if name in bitmaps.entries else None


def sprite_indices(raw):
    """Palette indices of a sprites.lod entry, its palette number and its bottom-skip value. Index 0 is transparent."""
    _, packed, w, h, pal, _, bottom, _, unpacked = struct.unpack_from('<12sIHHHHHHI', raw)
    pixels = raw[32 + h * 8:32 + h * 8 + packed]
    pixels = zlib.decompress(pixels) if unpacked else pixels
    idx = np.zeros((h, w), np.uint8)
    for y in range(h):
        lo, hi, offset = struct.unpack_from('<hhI', raw, 32 + 8 * y)
        if lo != hi:
            idx[y, lo:hi] = np.frombuffer(pixels[offset:offset + hi - lo], np.uint8)
    return idx, pal, bottom
