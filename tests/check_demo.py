"""Verify PNG pixels without depending on the compression library version."""

import struct
import zlib
from pathlib import Path


def pixels(path):
    data = path.read_bytes()
    assert data.startswith(b'\x89PNG\r\n\x1a\n'), path
    assert struct.unpack('>IIBB', data[16:26]) == (640, 640, 8, 2), path
    offset = 8
    scan = bytearray()
    while offset < len(data):
        size, tag = struct.unpack_from('>I4s', data, offset)
        if tag == b'IDAT':
            scan.extend(data[offset + 8:offset + 8 + size])
        offset += size + 12
    raw = zlib.decompress(scan)
    # render.py always uses PNG filter 0.
    assert len(raw) == 640 * 1921 and not any(raw[::1921]), path
    return raw


for name in ('F000.png', 'F001.png'):
    actual = pixels(Path('out') / name)
    expected = pixels(Path('examples/berry-pop/reference') / name)
    assert actual == expected, f'{name}: pixels changed; inspect renderer and toolchain'
    print(f'{name}: exact RGB match')
