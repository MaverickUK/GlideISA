#!/usr/bin/env python3
"""uf2bin.py IN.uf2 OUT.bin: the RP2350 program in a UF2 file as plain bytes, to go at 0x10000000. Stops if anything looks wrong."""
import struct, sys
START, FAMILY, LIMIT = 0x10000000, 0xe48bff59, 2 << 20           # RP2350, Arm. The RP2354B has 2 MB of flash
def convert(d):
    if not d or len(d) % 512: raise ValueError('not a whole UF2 file')
    parts, total = {}, None
    for i in range(0, len(d), 512):
        a, b, flags, addr, n, no, count, family = struct.unpack_from('<8I', d, i)
        if a != 0x0a324655 or b != 0x9e5d5157 or struct.unpack_from('<I', d, i + 508)[0] != 0x0ab16f30: raise ValueError('block %d is damaged' % (i // 512))
        if flags & 1 or not flags & 0x2000 or family != FAMILY: continue      # the SDK adds a block for another family
        if n > 476 or addr < START or addr + n > START + LIMIT: raise ValueError('block at %#x does not belong in the flash' % addr)
        if addr in parts: raise ValueError('%#x is there twice' % addr)
        parts[addr] = d[i + 32:i + 32 + n]; total = count
    if not parts: raise ValueError('nothing in it for an RP2350')
    if len(parts) != total: raise ValueError('%d blocks of %d' % (len(parts), total))
    out = b''
    for addr in sorted(parts):
        if addr < START + len(out): raise ValueError('blocks overlap at %#x' % addr)
        out += b'\xff' * (addr - START - len(out)) + parts[addr]
    if out[:4] == b'\xff' * 4: raise ValueError('it does not begin at the start of the flash')
    return out
if __name__ == '__main__':
    try: b = convert(open(sys.argv[1], 'rb').read())
    except (OSError, ValueError) as e: sys.exit('%s: %s' % (sys.argv[1], e))
    open(sys.argv[2], 'wb').write(b); print('%s: %d KB' % (sys.argv[1], (len(b) + 1023) // 1024))
