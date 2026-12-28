#!/usr/bin/env python3
"""wlink upper-cases the module name and sets slightly different flags. Games ask for a module
called "glide2x", so put both back to what 3dfx's own file has."""
import struct, sys
p = sys.argv[1]; d = bytearray(open(p, 'rb').read())
le = struct.unpack_from('<I', d, 0x3c)[0]
assert d[le:le + 2] == b'LE', 'not an LE file'
n = le + struct.unpack_from('<I', d, le + 0x58)[0]
assert d[n:n + 8].lower() == b'\x07glide2x', d[n:n + 8]
d[n + 1:n + 8] = b'glide2x'
struct.pack_into('<I', d, le + 0x10, 0x8200)
open(p, 'wb').write(d)
