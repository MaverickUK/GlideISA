"""Runs ISATEST.COM on an emulated 286-style CPU against a model of the card's registers."""
import sys
from unicorn import *; from unicorn.x86_const import *
code = open('dos/ISATEST.COM', 'rb').read()
def run(fault=None, args=b'', base=0x300):
    mu = Uc(UC_ARCH_X86, UC_MODE_16); mu.mem_map(0, 0x100000); S = 0x1000
    mu.mem_write(S*16 + 0x100, code); mu.mem_write(S*16 + 0x80, bytes([len(args)]) + args + b'\r')
    for r in (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS): mu.reg_write(r, S)
    mu.reg_write(UC_X86_REG_SP, 0xfffe); out = []; c = dict(scr=0, tok=0, test=0, sum=0, n=0, half=None, t=0.0, rc=None)
    def tick(us):
        c['t'] += us; mu.mem_write(0x46c, int(c['t'] / 54925).to_bytes(4, 'little'))
    def rd(uc, port, size, u):
        tick(0.4 if fault != 'hang' else 50); r = port - base
        if fault == 'none' or not 0 <= r < 32: return 0xffff
        su = c['sum'] ^ (1 if fault == 'sum' else 0)
        v = {0x10: 0x4733, 0x12: 2, 0x14: c['tok'] << 8 | 4 | (2 if fault == 'ovf' else 0), 0x16: 0 if fault == 'hang' else (c['n'] // 16) & 0xffff, 0x18: 0, 0x1a: c['scr'], 0x1c: su & 0xffff, 0x1e: su >> 16}[r]
        return v & ~0x20 if fault == 'stuck' and r == 0x1a else v
    def wr(uc, port, size, v, u):
        tick(0.55); r = port - base; assert size == 2 and 0 <= r < 32, hex(port)
        if r == 0x10:
            if v & 1: c['sum'] = c['n'] = 0; c['half'] = None
            c['test'] = v & 2; c['tok'] = v >> 8
        elif r == 0x1a: c['scr'] = v
        elif r < 0x10:
            c['n'] += 2
            if c['half'] is None: c['half'] = v
            else: c['sum'] = (c['sum'] + (c['half'] | v << 16)) & 0xffffffff; c['half'] = None
    def intr(uc, n, u):
        assert n == 0x21, n; ah = uc.reg_read(UC_X86_REG_AH); dx = uc.reg_read(UC_X86_REG_DX)
        if ah == 9:
            b = bytes(uc.mem_read(S*16 + dx, 200)); out.append(b[:b.index(b'$')].decode())
        elif ah == 2: out.append(chr(dx & 255))
        elif ah == 0x4c: c['rc'] = uc.reg_read(UC_X86_REG_AL); uc.emu_stop()
        else: raise SystemExit('int21 %x' % ah)
    mu.hook_add(UC_HOOK_INSN, rd, None, 1, 0, UC_X86_INS_IN); mu.hook_add(UC_HOOK_INSN, wr, None, 1, 0, UC_X86_INS_OUT); mu.hook_add(UC_HOOK_INTR, intr)
    k = [0]
    def blk(uc, a, s, u):
        tick(5)
    mu.hook_add(UC_HOOK_BLOCK, blk)
    mu.emu_start(S*16 + 0x100, 0xfffff); return c['rc'], ''.join(out).replace('\r', ''), c
rc, o, c = run(); print(o); assert rc == 0
rc, o, _ = run(args=b' 340', base=0x340); assert rc == 0 and 'base 0340' in o
for f in ('none', 'stuck', 'sum', 'ovf', 'hang'):
    rc, o, _ = run(f); print(f, '->', o.strip().split('\n')[-2]); assert rc == 1
