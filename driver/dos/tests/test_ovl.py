#!/usr/bin/env python3
"""Runs the real GLIDE2X.OVL on an emulated 386 (pip install unicorn) and makes the same calls to a
PC build of the same source. Both must send the same bytes to the card, give or take the last bit of a rounded number. Also checks the calling
convention (stack and registers preserved), the exported names, the settings file and the log."""
import ctypes as C, faulthandler, random, struct, sys; faulthandler.enable()
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_INSN, UC_HOOK_INTR, UC_HOOK_MEM_INVALID
from unicorn.x86_const import *

OVL, SO = sys.argv[1:3]
RETAIL = open(__file__.replace('test_ovl.py', 'exports.txt')).read().split()

class Ovl:
    """A small LE loader, a DOS that knows files and memory, and the card's ports."""
    def __init__(s, path, files, env=None):
        d = s.d = open(path, 'rb').read(); s.files = files; s.handles = {}; s.stream = bytearray(); s.token = 0; s.half = None
        s.swaps = s.left = s.clock = s.taken = s.ready = 0; s.version = 2; s.heap = 0x4000000; s.u = u = Uc(UC_ARCH_X86, UC_MODE_32)
        u.mem_map(0, 0x100000); u.mem_map(0x1000000, 0x800000); u.mem_map(0x4000000, 0x1000000)
        le = struct.unpack_from('<I', d, 0x3c)[0]; w = lambda o: struct.unpack_from('<I', d, le + o)[0]
        assert d[le:le + 2] == b'LE'
        page, nobj, objs, pmap = w(0x28), w(0x44), le + w(0x40), le + w(0x48); s.obj = []
        for i in range(nobj): s.obj.append([0x1000000 + i * 0x100000] + list(struct.unpack_from('<6I', d, objs + 24 * i)))
        fixtab, fixrec, data = le + w(0x68), le + w(0x6c), w(0x80)
        for base, size, _, _, first, count, _ in s.obj:
            for k in range(count):
                n = int.from_bytes(d[pmap + 4 * (first - 1 + k):][:3], 'big')
                last = n == w(0x14); u.mem_write(base + k * page, d[data + (n - 1) * page:][:w(0x2c) if last else page])
        for base, size, _, _, first, count, _ in s.obj:            # after all pages are in
            for k in range(count):
                p = fixrec + struct.unpack_from('<I', d, fixtab + 4 * (first - 1 + k))[0]; e = fixrec + struct.unpack_from('<I', d, fixtab + 4 * (first + k))[0]
                while p < e:
                    src, fl = d[p], d[p + 1]; p += 2; assert fl & 3 == 0, 'only internal references'
                    if src & 0x20: n = d[p]; p += 1
                    else: at = [struct.unpack_from('<h', d, p)[0]]; p += 2
                    o = d[p]; p += 1; assert not fl & 0x40; toff = 0
                    if src & 15 != 2:
                        toff = struct.unpack_from('<I' if fl & 0x10 else '<H', d, p)[0]; p += 4 if fl & 0x10 else 2
                    if src & 0x20: at = struct.unpack_from('<%dh' % n, d, p); p += 2 * n
                    t = s.obj[o - 1][0] + toff
                    for a in at:
                        a += base + k * page
                        if src & 15 == 7: u.mem_write(a, struct.pack('<I', t))
                        elif src & 15 == 8: u.mem_write(a, struct.pack('<I', (t - a - 4) & 0xffffffff))
                        else: raise SystemExit('fixup type %d' % src)
        names = {}; r = le + w(0x58)
        while d[r]: n = d[r]; names[d[r + 1:r + 1 + n].decode()] = struct.unpack_from('<H', d, r + 1 + n)[0]; r += n + 3
        s.module = next(iter(names)); ordn = {}; r, o = le + w(0x5c), 1
        while d[r]:
            n, typ = d[r], d[r + 1]; r += 2
            if typ == 0: o += n; continue
            assert typ == 3; ob = struct.unpack_from('<H', d, r)[0]; r += 2
            for _ in range(n): ordn[o] = s.obj[ob - 1][0] + struct.unpack_from('<I', d, r + 1)[0]; r += 5; o += 1
        s.proc = {k: ordn[v] for k, v in names.items() if v in ordn}
        u.hook_add(UC_HOOK_INSN, s.on_in, None, 1, 0, UC_X86_INS_IN); u.hook_add(UC_HOOK_INSN, s.on_out, None, 1, 0, UC_X86_INS_OUT)
        u.reg_write(UC_X86_REG_FPCW, 0x7f); u.reg_write(UC_X86_REG_FPTAG, 0xffff)
        # flat code and stack segments, as a DOS extender has (without them the emulator stops at the first segment load), then the program's PSP and its environment
        gate = lambda base, last, kind, big=0x40: struct.pack('<HHBBBB', last & 0xffff, base & 0xffff, base >> 16 & 255, kind, big | last >> 16 & 15, base >> 24)
        s.psp, s.env = 0x28, 0x30; text = env if env is not None else b'PATH=C:\\\0BLASTER=A220\0\0\1\0C:\\QUAKE\\QGLIDE.EXE\0'
        u.mem_write(0x60000, bytes(8) + gate(0, 0xfffff, 0x9b, 0xc0) + gate(0, 0xfffff, 0x93, 0xc0) + bytes(16) + gate(0x61000, 255, 0x92) + (gate(0x62000, len(text) - 1, 0x92) if text else bytes(8)))
        u.mem_write(0x6102c, struct.pack('<H', s.env)); u.mem_write(0x62000, text); u.reg_write(UC_X86_REG_GDTR, (0, 0x60000, 0x37, 0)); u.reg_write(UC_X86_REG_CS, 8)
        for r in (UC_X86_REG_SS, UC_X86_REG_DS, UC_X86_REG_ES): u.reg_write(r, 0x10)
        u.hook_add(UC_HOOK_INTR, s.on_int); u.hook_add(UC_HOOK_MEM_INVALID, s.on_bad)
    def on_bad(s, u, kind, addr, size, v, _): print('bad memory access %x at eip %x' % (addr, u.reg_read(UC_X86_REG_EIP))); return False
    PORT = 0x320
    def on_in(s, u, port, size, _):
        if port == 0x71: s.clock += s.reg == 0; return {0: 0x59, 2: 0x09, 4: 0x10, 11: 2}[s.reg] if size == 1 else 0     # BCD
        r = port - s.PORT
        if not 0 <= r < 32: return 0xffff
        assert size == 2, '16-bit reads only'
        if r == 0: s.taken += 1; return s.taken * 7 & 0xffff if s.taken > 8 else 0      # the first eight: what an earlier program left
        if r == 0x1C: s.ready += 1000; return s.ready & 0xffff
        return {0x10: 0x4733, 0x12: s.version, 0x14: 5 | s.token << 8, 0x16: len(s.stream) // 16 & 0xffff, 0x18: s.swaps & 0xffff}[r]
    def on_out(s, u, port, size, v, _):
        if port == 0x70: s.reg = v; return
        r = port - s.PORT
        if r == 0x10: s.token = v >> 8 & 255; return
        assert r == 0 and size == 4, 'stream writes are dwords'; s.stream += struct.pack('<I', v)
        if s.left: s.left -= 1
        else: s.left = v & 0xffff; s.swaps += v >> 24 == 2
    def on_int(s, u, n, _):
        a, b, c, dx = (u.reg_read(r) for r in (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX)); fl = u.reg_read(UC_X86_REG_EFLAGS); err = 0
        if n == 0x31:
            assert a == 0x501; at = s.heap; s.heap += (b & 0xffff) << 16 | c & 0xffff; u.reg_write(UC_X86_REG_EBX, at >> 16); u.reg_write(UC_X86_REG_ECX, at & 0xffff)
            u.reg_write(UC_X86_REG_ESI, 0xdead); u.reg_write(UC_X86_REG_EDI, 0xdead)
        elif n == 0x21:
            f = a >> 8 & 255
            if f in (0x3d, 0x3c):
                nm = bytes(u.mem_read(dx, 40)).split(b'\0')[0].decode()
                if f == 0x3d and nm not in s.files: a, err = 2, 1
                else:
                    if f == 0x3c: s.files[nm] = bytearray()
                    a = 5 + len(s.handles); s.handles[a] = [nm, 0]
            elif f == 0x3f: h = s.handles[b]; q = s.files[h[0]][h[1]:h[1] + c]; u.mem_write(dx, bytes(q)); h[1] += len(q); a = len(q)
            elif f == 0x40: h = s.handles[b]; s.files[h[0]][h[1]:] = u.mem_read(dx, c); h[1] += c; a = c
            elif f == 0x42: h = s.handles[b]; h[1] = len(s.files[h[0]])
            elif f == 0x62: u.reg_write(UC_X86_REG_EBX, 0xdead0000 | s.psp)
            elif f != 0x3e: raise SystemExit('int 21h %04x' % a)
            u.reg_write(UC_X86_REG_EAX, a)
        else: raise SystemExit('int %x' % n)
        u.reg_write(UC_X86_REG_EFLAGS, fl & ~1 | err)
    KEEP = (UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP)
    def __call__(s, name, *args):
        up = [k for k in s.proc if k.startswith('_' + name.upper() + '@')][0]; assert int(up.split('@')[1]) == 4 * len(args), up
        raw = b''.join(struct.pack('<f', a) if isinstance(a, float) else struct.pack('<I', a & 0xffffffff) for a in args); sp = 0xf0000
        s.u.mem_write(sp, struct.pack('<I', 0x500) + raw); s.u.reg_write(UC_X86_REG_ESP, sp)
        for i, r in enumerate(s.KEEP): s.u.reg_write(r, 0x11110000 + i)
        s.u.emu_start(s.proc[up], 0x500)
        assert s.u.reg_read(UC_X86_REG_ESP) == sp + 4 + len(raw), name + ' leaves the stack wrong'
        assert s.u.reg_read(UC_X86_REG_FS) == 0, name + ' spoils FS'
        for i, r in enumerate(s.KEEP): assert s.u.reg_read(r) == 0x11110000 + i, name + ' spoils a register'
        assert s.u.reg_read(UC_X86_REG_FPTAG) == 0xffff, name + ' leaves the FPU stack in use'
        return s.u.reg_read(UC_X86_REG_EAX)
    def put(s, at, data): s.u.mem_write(at, data)
    def texinfo(s, i): s.put(0x20000, struct.pack('<4iI', *i, 0x40000)); return 0x20000
    def ptr(s, at): return at
    def lock(s, *a): s.put(0x20100, bytes(20)); r = s('grLfbLock', *a, 0x20100); s.lfb = struct.unpack('<iIIii', s.u.mem_read(0x20100, 20)); return r
    def lfb_put(s, o, data): s.put(s.lfb[1] + o, data)
    def bytes(s): return bytes(s.stream)

class Host:
    def __init__(s, so): s.l = C.CDLL(so); s.mem = C.create_string_buffer(0x100000); s.at = C.addressof(s.mem)
    def __call__(s, name, *args): return getattr(s.l, name)(*[C.c_float(a) if isinstance(a, float) else C.c_uint64(a if a >= 0 else a & 0xffffffff) for a in args]) & 0xffffffff
    def put(s, at, data): C.memmove(s.at + at, data, len(data))
    def ptr(s, at): return s.at + at
    def texinfo(s, i): s.put(0x20000, struct.pack('<4iQ', *i, s.at + 0x40000)); return s.at + 0x20000
    def lock(s, *a): r = s('grLfbLock', *a, s.at + 0x20100); s.lfb = struct.unpack('<iiQIii', bytes(s.mem[0x20100:0x20100 + 28])); return r
    def lfb_put(s, o, data): C.memmove(s.lfb[2] + o, data, len(data))
    def bytes(s): n = C.c_uint32.in_dll(s.l, 'cap_n').value; return bytes((C.c_uint32 * n).in_dll(s.l, 'cap'))

def close(a, b):
    """Rounding only: neighbouring floats, or packed fields one apart."""
    near = lambda bits: all(min((a >> k) - (b >> k) & (1 << bits) - 1, (b >> k) - (a >> k) & (1 << bits) - 1) <= 1 for k in range(0, 32, bits))
    return abs(a - b) <= 4 or near(16) or near(8)

def scene(g, seed):
    """Calls with values from the same random sequence for both."""
    R = random.Random(seed); f = lambda a, b: struct.unpack('<f', struct.pack('<f', R.uniform(a, b)))[0]; out = []
    out.append(g('grSstWinOpen', 0, R.choice([1, 3, 7, 8]), 0, seed & 3, seed >> 2 & 1, 2, 1))
    g.put(0x40000, bytes(R.getrandbits(8) for _ in range(60000))); g.put(0x30000, bytes(R.getrandbits(8) for _ in range(1200)))
    def vertex(at, x, y):
        w = f(0.6, 300); v = [x, y, 0.0, f(-20, 280), f(0, 255), f(0, 255), 65535 / w, f(0, 255), 1 / w, f(-200, 400) / w, f(0, 256) / w, 1 / w, 0.0, 0.0, 0.0]
        if R.random() < .02: v[9] = 9000 / w
        g.put(at, struct.pack('<15f', *v))
    for _ in range(140):
        k = R.randrange(24)
        if k < 9:
            x, y = f(-50, 700), f(-50, 500)
            for i in range(9): vertex(0x10000 + 60 * i, x + f(-60, 60) if k < 6 else x + i % 3 * 20.0, y + f(-60, 60) if k < 6 else y + i // 3 * 20.0)
            p = lambda i: g.ptr(0x10000 + 60 * i)
            if k < 5: g('grDrawTriangle', p(0), p(1), p(2)); g('grDrawTriangle', p(0), p(2), p(3)); g('grDrawTriangle', p(3), p(2), p(4))
            elif k < 7: g('grDrawPolygonVertexList', R.randrange(3, 9), p(0))
            elif k == 7: g('guDrawTriangleWithClip', p(0), p(1), p(5))
            else: g.put(0x21000, struct.pack('<4i', 0, 1, 4, 3)); g('grDrawPolygon', 4, g.ptr(0x21000), p(0)); g('grDrawLine', p(5), p(6)); g('grDrawPoint', p(7))
        elif k == 9: g('guColorCombineFunction', R.randrange(17)); g('guAlphaSource', R.randrange(4)); g('grConstantColorValue4', f(0, 255), f(0, 255), f(0, 255), f(0, 255))
        elif k == 10: g('grColorCombine', R.choice([0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 16]), R.choice([0, 1, 2, 3, 4, 5, 8, 9, 10, 11]), R.randrange(2), R.randrange(3), R.randrange(2))
        elif k == 11: g('grAlphaBlendFunction', *[R.randrange(8) for _ in range(4)]); g('grAlphaTestFunction', R.randrange(8)); g('grAlphaTestReferenceValue', R.randrange(256))
        elif k == 12: g('grDepthBufferMode', R.randrange(5)); g('grDepthBufferFunction', R.randrange(8)); g('grDepthMask', R.randrange(2)); g('grDepthBiasLevel', R.randrange(-300, 300))
        elif k == 13: g('grBufferClear', R.getrandbits(32), R.randrange(256), R.randrange(65536)); g('grBufferSwap', R.randrange(4))
        elif k == 14: g('grConstantColorValue', R.getrandbits(32)); g('grChromakeyValue', R.getrandbits(32)); g('grChromakeyMode', R.randrange(2)); g('grCullMode', R.randrange(3)); g('grColorMask', 1, R.randrange(2))
        elif k in (15, 16):
            l = R.randrange(1, 9); i = (R.randrange(l, 9), l, R.randrange(7), R.choice([0, 1, 2, 5, 9, 10, 11, 12, 14])); at = R.randrange(0, 400) * 8192; t = g.texinfo(i)
            out.append(g('grTexTextureMemRequired', 3, t)); u = R.randrange(2); g('grTexDownloadMipMap', u, at, 3, t); g('grTexSource', u, at, 3, t)
        elif k == 17: u = R.randrange(2); g('grTexDownloadTable', u, 2, g.ptr(0x30000)); g('grTexDownloadTable', u, R.randrange(2), g.ptr(0x30000 + 4 * R.randrange(20))); g('grTexNCCTable', u, R.randrange(2))
        elif k == 18: u = R.randrange(2); g('grTexFilterMode', u, R.randrange(2), R.randrange(2)); g('grTexClampMode', u, R.randrange(2), R.randrange(2)); g('grTexMipMapMode', u, R.randrange(3), 0); g('grTexLodBiasValue', u, f(-4, 4)); g('guTexCombineFunction', u, R.randrange(11))
        elif k == 19: getattr(g, '__call__')('guFogGenerateExp' + R.choice(['', '2']), g.ptr(0x22000), f(0.00001, 0.05)); g('grFogTable', g.ptr(0x22000)); g('grFogMode', R.choice([0, 1, 2, 0x102, 0x202])); g('grFogColorValue', R.getrandbits(32))
        elif k == 20: g('guFogGenerateLinear', g.ptr(0x22000), 1.0, f(20, 5000)); g('grFogTable', g.ptr(0x22000)); g('grClipWindow', R.randrange(100), R.randrange(100), R.randrange(100, 900), R.randrange(100, 700)); g('grGammaCorrectionValue', f(1, 2))
        elif k == 21:
            m = R.choice([0, 1, 2, 4, 5, 12, 15]); out.append(g.lock(1, 2 if m == 15 else R.randrange(2), m, R.randrange(2), R.randrange(2)))
            for _ in range(30): g.lfb_put(R.randrange(200) * (2048 if m < 4 or m == 15 else 4096) + 4 * R.randrange(60), bytes(R.getrandbits(8) for _ in range(4 * R.randrange(1, 20))))
            b = 0
            for b in (0, 1, 2): out.append(g('grLfbUnlock', 1, b))
        elif k == 22: g('grLfbWriteRegion', 1, R.randrange(300), R.randrange(200), R.choice([0, 1, 2, 5]), R.randrange(1, 70), R.randrange(1, 30), 300, g.ptr(0x40000))
        else:
            u = R.randrange(2); a = g('guTexAllocateMemory', u, 3, 64, 64, 10, 1, 4, 2, R.randrange(7), 0, 1, 1, 0, f(-2, 2), 0); out.append(a); g('guTexDownloadMipMap', a, g.ptr(0x40000), 0); g('guTexSource', a)
            out.append(g('guTexMemQueryAvail', 0)); g('grGlideGetState', g.ptr(0x23000)); g('grHints', 0, R.randrange(4)); g('grCullMode', 1); g('grGlideSetState', g.ptr(0x23000))
    g('grSstWinClose'); return out

def corners(g, seed):
    """What games send, for the layouts that the OVL has in assembly (corner.h): shared corners, grey ones, one 1/w for a whole shape, moved and huge s and t,
    corners on every side of the window, and now and then a number out of range."""
    R = random.Random(seed); f = lambda a, b: struct.unpack('<f', struct.pack('<f', R.uniform(a, b)))[0]; p = lambda i: g.ptr(0x10000 + 60 * i)
    g('grSstWinOpen', 0, 7, 0, 0, 0, 2, 1); g('grTexSource', 0, 0, 3, g.texinfo((8, 2, 3, 5))); g('grTexSource', 1, 0, 3, g.texinfo((8, 2, 3, 5)))
    for part in range(8):
        two, solid = R.randrange(2), R.random() < .7; far = R.choice([0, 0, 0, 500, 2500, 60000, 300000])
        g('guColorCombineFunction', R.choice([4, 4, 6, 6, 7])); g('grConstantColorValue4', f(0, 255), f(0, 255), f(0, 255), f(0, 255)); g('grDepthBufferMode', R.randrange(3)); g('grCullMode', R.randrange(3))
        g('grTexCombine', 0, *((3, 1, 3, 1) if two else (1, 0, 1, 0)), 0, 0); g('grTexCombine', 1, 1, 0, 1, 0, 0, 0); g('grHints', 0, R.choice([16, 16, 16, 1 | 16, 2 | 16]) if two else R.choice([0, 0, 0, 1]))
        g('grTexClampMode', 0, *R.choice([(0, 0), (0, 0), (1, 0), (1, 1)])); g('grClipWindow', *R.choice([(0, 0, 640, 480), (100, 80, 500, 400)]))
        for group in range(5):
            flat, x, y, s, t = R.random() < .3, f(0, 640), f(0, 480), f(-far, far), f(-far, far); w = f(1, 300)
            for i in range(24):
                if not flat: w = f(1, 300)
                c = f(0, 255) if R.random() < .97 else f(-300, 600); rgb = (c, c, c) if solid else (f(0, 255), f(0, 255), f(0, 255)); a = 255.0 if solid or R.random() < .3 else f(-5, 260)
                spread = R.choice([5, 60, 200, 700]); d = R.choice([5, 90, 600]); u, v = (s + f(-d, d), t + f(-d, d)) if R.random() < .8 else (s, t)
                g.put(0x10000 + 60 * i, struct.pack('<15f', x + f(-spread, spread) if R.random() < .98 else f(-90000, 90000), y + f(-spread, spread), 0, *rgb, R.choice([65535 / w, 65000 + f(0, 1)]), a, 1 / w if R.random() < .99 else 0.0,
                                                     u / w, v / w, 1 / w, (u if R.random() < .1 else f(-300, 300)) / w, f(-300, 300) / w, 1 / w))
            for _ in range(22):
                k = R.randrange(24)
                if R.random() < .6: g('grDrawTriangle', p(k), p((k + 1) % 24), p((k + R.choice([2, 2, 5, 9])) % 24))
                else: g('grDrawPolygonVertexList', R.randrange(3, 9), p(R.randrange(16)))
        g('grBufferSwap', 0)
    g('grSstWinClose'); return []

def tiles(g, seed):
    """A whole texture on every surface: s and t are its corners (0 and 255), or only nearly, in the layouts with and without room to say so in no bytes."""
    R = random.Random(seed); f = lambda a, b: struct.unpack('<f', struct.pack('<f', R.uniform(a, b)))[0]; p = lambda i: g.ptr(0x10000 + 60 * i)
    g('grSstWinOpen', 0, 7, 0, 0, 0, 2, 1); g('grTexSource', 0, 0, 3, g.texinfo((8, 2, 3, 5))); g('grTexSource', 1, 0, 3, g.texinfo((8, 2, 3, 5)))
    for part in range(16):
        two = R.random() < .2; g('guColorCombineFunction', R.choice([4, 6, 6])); g('grDepthBufferMode', R.choice([0, 0, 1, 2])); g('grCullMode', 0); g('grHints', 0, 16 if two else 0)
        g('grTexCombine', 0, *((3, 1, 3, 1) if two else (1, 0, 1, 0)), 0, 0); g('grTexCombine', 1, 1, 0, 1, 0, 0, 0)
        for k in range(60):
            x, y, w, c = f(0, 600), f(0, 440), f(1, 300), f(0, 255); turn = R.randrange(4)
            for i in range(4):
                e = (i ^ i >> 1) ^ turn; s, t = [(0.0, 255.0)[v] if R.random() < .9 else R.choice([254.9375, 255.0625, 256.0, -1.0, 1.0, 15.9375, 16.0, 31.875, 510.0, -255.0]) for v in (e & 1, e >> 1)]
                g.put(0x10000 + 60 * i, struct.pack('<15f', x + (i in (1, 2)) * 40, y + (i > 1) * 30, 0, c, c, c, 65535 / w, 255.0, 1 / w, s / w, t / w, 1 / w, s / w, t / w, 1 / w))
            g('grDrawTriangle', p(0), p(1), p(2)); g('grDrawTriangle', p(0), p(2), p(3))
        g('grBufferSwap', 0)
    g('grSstWinClose'); return []

def from_w(g, seed):
    """Games with a z-buffer, or a fog 1/w of its own: 1/z on a line in 1/w, mostly, and corners that come again with another shade or place in the texture."""
    R = random.Random(seed); f = lambda a, b: struct.unpack('<f', struct.pack('<f', R.uniform(a, b)))[0]; p = lambda i: g.ptr(0x10000 + 60 * i)
    g('grSstWinOpen', 0, 7, 0, 0, 0, 2, 1); g('grTexSource', 0, 0, 3, g.texinfo((8, 2, 3, 5))); g('grTexSource', 1, 0, 3, g.texinfo((8, 2, 3, 5)))
    a, b = R.choice([(65646.54, -3938.8), (0, 65535), (65535, -65535)]); odd = R.choice([0, 0, .03, .5, 1]); fog, two = R.randrange(2), R.randrange(2); other = R.choice([0, .05, .5])
    g('guColorCombineFunction', R.choice([4, 6])); g('guAlphaSource', R.randrange(2)); g('grAlphaBlendFunction', 1, 5, 1, 5); g('grTexCombine', 0, *((3, 1, 3, 1) if two else (1, 0, 1, 0)), 0, 0); g('grTexCombine', 1, 1, 0, 1, 0, 0, 0)
    g('grHints', 0, (10 if fog else 0) | (16 if two else 0)); g('grFogMode', 2 * fog)
    for part in range(24):
        g('grDepthBufferMode', R.choice([1, 1, 1, 2])); g('grCullMode', R.randrange(3))
        if part == 12 and R.random() < .3: a, b = a * .9, b * 1.3
        for group in range(3):
            x, y = f(0, 640), f(0, 480); solid = R.random() < .8
            for i in range(24):
                if i > 12 and R.random() < .7:         # the same place as an earlier one
                    v = list(kept[R.randrange(12)]); v[7] = R.choice([v[7], f(0, 255)]); c = R.choice([v[3], f(0, 255)]); v[3:6] = [c, c, c]
                    if R.random() < .5: v[9] = f(0, 256) * v[11]
                else:
                    w = f(1, 60); c = f(0, 255); o = 1 / w * (R.choice([1.3, .7, 1.001]) if R.random() < other else 1); z = a + b * o if R.random() >= odd else f(0, 65535)
                    v = [x + f(-90, 90), y + f(-90, 90), 0, *((c, c, c) if solid else (c, f(0, 255), f(0, 255))), z, R.choice([255.0, f(0, 255)]), o, f(-200, 300) / w, f(0, 256) / w, 1 / w, f(0, 256) / w, f(0, 256) / w, 1 / w]
                if not i: kept = []
                kept.append(v); g.put(0x10000 + 60 * i, struct.pack('<15f', *v))
            for _ in range(22):
                k = R.randrange(24)
                if R.random() < .7: g('grDrawTriangle', p(k), p((k + 1) % 24), p((k + R.choice([2, 2, 5, 9])) % 24))
                else: g('grDrawPolygonVertexList', R.randrange(3, 9), p(R.randrange(16)))
        if part % 4 == 3: g('grBufferSwap', 0)
    g('grSstWinClose'); return []

def lines(g, seed):
    """Columns and rows one pixel wide, as in Blood: each next to the last, and now and then something else."""
    R = random.Random(seed); f = lambda a, b: struct.unpack('<f', struct.pack('<f', R.uniform(a, b)))[0]; p = lambda i: g.ptr(0x10000 + 60 * i)
    g('grSstWinOpen', 0, 7, 0, 0, 0, 2, 1); g('guColorCombineFunction', 4); g('grTexCombine', 0, 1, 0, 1, 0, 0, 0); g('grTexSource', 0, 0, 3, g.texinfo((8, 2, 3, 5))); g('grTexClampMode', 0, R.randrange(2), R.randrange(2)); g('grCullMode', R.randrange(2))
    for run in range(20):
        row, at, a, b, w = R.randrange(2), R.randrange(600) + .5, R.randrange(300) + .5, R.randrange(300, 600) + .5, R.choice([1.0, 1.0, 1.0, f(1, 90)]); s, t, s1, t1 = (f(-400, 400) for _ in range(4)); m = [f(-4, 4) for _ in range(4)]
        for k in range(R.randrange(3, 200)):
            pos = ((a, at), (b, at + 1), (b, at)) if row else ((at, a), (at + 1, a), (at, b))
            for i in range(3): u, v = (s, t) if not i else (s1, t1); g.put(0x10000 + 60 * i, struct.pack('<15f', *pos[i], 0, 255, 255, 255, 65535, 255, 1 / w, u / w, v / w, 1 / w, 0, 0, 0))
            g('grDrawTriangle', p(0), p(1), p(2)); at += 1; s += m[0]; t += m[1]; s1 += m[2]; t1 += m[3]; r = R.randrange(40)
            if r < 20: a += R.choice([0, 1, -1]); b += R.choice([0, 1, -1, R.randrange(-200, 200)])
            elif r == 20: a += f(0, 1)
            elif r == 21: t += f(-900, 900)
            elif r == 22: at += R.choice([0, 1, 7])
            elif r == 23: w = f(1, 90)
            elif r == 24: g('grTexFilterMode', 0, R.randrange(2), 0)
            elif r == 25: g('grDrawTriangle', p(1), p(0), p(2))
            elif r == 26: m = [f(-4, 4) for _ in range(4)]
        if run % 5 == 4: g('grBufferSwap', 0)
    g('grSstWinClose'); return []
def packed_forms(d):
    i = 0; n = [0, 0]
    while i < len(d):
        h, = struct.unpack_from('<I', d, i); i += 4 + 4 * (h & 0xffff)
        if h >> 24 == 0x0e: n[h >> 19 & 3 == 3] += 1
    return n

ovl = Ovl(OVL, {'GLIDEISA.CFG': bytearray(b'; a comment\r\nport = 320\r\nLog=1\r\n')}); host = Host(SO)
assert ovl.module == 'glide2x' and set(ovl.proc) == set(RETAIL), set(ovl.proc) ^ set(RETAIL)
for g in (ovl, host): g('grGlideInit')
assert ovl('grSstQueryHardware', 0x24000) == 1 and struct.unpack('<8i', ovl.u.mem_read(0x24000, 32)) == (1, 0, 2, 2, 2, 0, 1, 4)
n = 200; rounded = 0; new_form = 0
for seed in range(n):
    C.c_uint32.in_dll(host.l, 'cap_n').value = 0; a = len(ovl.stream); draw = scene if seed < 40 else corners if seed < 80 else from_w if seed < 140 else lines if seed < 170 else tiles; r = draw(ovl, seed), draw(host, seed); x, y = bytes(ovl.stream[a:]), host.bytes()
    assert r[0] == r[1], ('answers differ', seed, r)
    if seed >= 80: new_form += packed_forms(y)[1]
    if x != y:
        i = next((i for i in range(0, min(len(x), len(y)), 4) if not close(*struct.unpack('<2I', x[i:i + 4] + y[i:i + 4]))), -1)
        rounded += sum(x[i:i + 4] != y[i:i + 4] for i in range(0, len(x), 4)) if len(x) == len(y) else 0
        if i < 0 and len(x) == len(y): continue
        raise SystemExit('scene %d differs at dword %d of %d/%d: dos %s pc %s' % (seed, i // 4, len(x) // 4, len(y) // 4, x[i - 8:i + 16].hex(' ', 4), y[i - 8:i + 16].hex(' ', 4)))
assert new_form > 300, ('GS_K_FROMW was hardly used', new_form)
# reading the picture back: a card with firmware 0.3 that answers with a count
ovl.version = 3; assert ovl('grSstWinOpen', 0, 7, 0, 0, 0, 2, 1); a = len(ovl.stream)
assert ovl('grLfbReadRegion', 1, 10, 20, 101, 33, 256, ovl.ptr(0x40000)) == 1
assert struct.pack('<3I', 0x10000002, 10 | 20 << 16, 101 | 33 << 16) == bytes(ovl.stream[-12:]), 'the request'
for y in range(33): assert struct.unpack('<101H', ovl.u.mem_read(0x40000 + 256 * y, 202)) == tuple((9 + y * 101 + x) * 7 & 0xffff for x in range(101)), y
assert ovl.lock(0, 1, 0, 0, 0) and struct.unpack('<2H', ovl.u.mem_read(ovl.lfb[1] + 2048 * 479 + 1276, 4))[1] == (8 + 101 * 33 + 1 + 640 * 480) * 7 & 0xffff
ovl('grLfbUnlock', 0, 1); ovl('grSstWinClose'); ovl.version = 2; n += 1
assert ovl.clock, 'the clock was read'
log = bytes(ovl.files['GLIDEISA.LOG']).decode(); assert log.startswith('Glide ISA 0.21\r\n') and log.count(', frames ') == n and log.count('\n') == n + 1, log
# the player's picture settings and the start-up animation, from the file to the stream
def look(text, op=0x13):
    o = Ovl(OVL, {'GLIDEISA.CFG': bytearray(text.replace(' ', '\r\n').encode())}); o('grGlideInit'); assert o('grSstWinOpen', 0, 7, 0, 0, 0, 2, 1); d = bytes(o.stream); i = 0; got = None
    while i < len(d):
        h, = struct.unpack_from('<I', d, i)
        if h >> 24 == op: assert h & 0xffff == 1 and [d[k + 3] for k in range(16, i, 8)] in ([], [0x13], [0x15], [0x13, 0x15])[:4 if op == 0x14 else 2 if op == 0x15 else 1], 'straight after HELLO'; got, = struct.unpack_from('<I', d, i + 4)
        i += 4 + 4 * (h & 0xffff)
    return got
looks = {'LOG=1': None, 'AA=0 SCALE=1 COLOR=32 STYLE=0': None, 'AUTHENTIC=1': 0x700, 'authentic=on aa=4 bloom=3 dither=0': 0x500, 'AUTHENTIC=1 OUTFILTER=2 STATS=1': 0x100b00, 'COLOR=16': 0x100, 'COLOR=16 DITHER=1 OUTFILTER=VOODOO3': 0xb00, 'DITHER=1': None,
         'AA=4': 2, 'AA=MSAA': 2, 'AA=FXAA': 1, 'aa=tbuffer': 3, 'AA=NONSENSE': None, 'AA=FX': None, 'SCALE=2': 0x6000000, 'SCALE=800': 0x2000000, 'SCALE=1024': 0x4000000, 'SCALE=1': None, 'FILTER=TRILINEAR': 0x30, 'FILTER=POINT SHARP=3': 0xd0, 'BLUR=HIGH DOF=2 BLOOM=1 VIBRANCE=3': 0xdb000, 'STATS=2': 0x200000, 'STYLE=CEL': 0x1000000, 'STYLE=1': 0x400000, 'STYLE=VGA': 0x1400000, 'style=ega': 0x1800000, 'STYLE=CGA': 0x1c00000, 'STYLE=7': 0x1c00000, 'STYLE=8': None}
for text, want in looks.items(): assert look(text) == want, (text, look(text), want)
for text, want in {'LOG=1': 1, 'INTRO=OFF': None, 'intro=0 AA=4': None, 'INTRO=FIRST AA=4': 2, 'INTRO=1': 1, 'INTRO=2': 2, 'INTRO=9': 1, 'AUTHENTIC=1': 1}.items(): assert look(text, 0x14) == want, (text, look(text, 0x14), want)
G = 1 << 16
for text, want in {'LOG=1': None, 'PISPEED=1150': 1150, 'pispeed=1239 AA=4': 1225, 'PISPEED=NORMAL': None, 'PISPEED=1000': None, 'PISPEED=900': None, 'PISPEED=1024': None, 'PISPEED=5000 INTRO=OFF': 1300, 'PISPEED=FAST': 1100, 'PISPEED=1': 1100, 'PISPEED=0': None, 'PISPEED=': None, 'PIGRAPHICS=325': 325 * G, 'PIGRAPHICS=400 PISPEED=1300 AA=4': 400 * G + 1300, 'PIGRAPHICS=999': 400 * G, 'PIGRAPHICS=310': None, 'PIGRAPHICS=NORMAL': None, 'AUTHENTIC=1 PISPEED=1125': 1125}.items(): assert look(text, 0x15) == want, (text, look(text, 0x15), want)
assert look('AA=4 PISPEED=FAST INTRO=ON', 0x14) == 1
# the program's name, out of an environment that may be anything
def name(env):
    o = Ovl(OVL, {'GLIDEISA.CFG': bytearray(b'INTRO=OFF')}, env); o('grGlideInit'); assert o('grSstWinOpen', 0, 7, 0, 0, 0, 2, 1); h, = struct.unpack_from('<I', o.stream, 16)
    return bytes(o.stream[20:20 + 4 * (h & 0xffff)]).rstrip(b'\0').decode() if h >> 24 == 0x16 else None
for env, want in {b'A=1\0\0\1\0C:\\GTA\\DEMOFX.EXE\0': 'DEMOFX.EXE', b'\0\0\1\0X.EXE\0': 'X.EXE', b'A=1\0\0\1\0C:\\CUT': None, b'A=1': None, b'A=1\0\0': None, b'A=1\0\0\1\0\0': None, b'A=1\0\0\1\0\x07\xff\0': None, b'': None}.items(): assert name(env) == want, (env, name(env), want)
print('ovl: ok, %d scenes, %.1f MB sent, %d dwords rounded differently, %d exports, settings and log work' % (n, len(ovl.stream) / 1e6, rounded, len(ovl.proc)))
if len(sys.argv) > 3: open(sys.argv[3], 'wb').write(ovl.stream)
