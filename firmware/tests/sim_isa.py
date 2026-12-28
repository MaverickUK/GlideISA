#!/usr/bin/env python3
"""Cycle-level simulation of the assembled ISA PIO programs against a bus model.
Reads the opcodes that pioasm generated, so it tests what is flashed.
Bus timing is a model of 16-bit I/O cycles, not a measurement of a real PC."""
import random, re, sys
HDR = sys.argv[1] if len(sys.argv) > 1 else 'build/isa.pio.h'
src = open(HDR).read()
def prog(n):
    b = re.search(r'%s_program_instructions\[\] = \{(.*?)\};' % n, src, re.S).group(1)
    return [int(x, 16) for x in re.findall(r'^\s*(0x[0-9a-f]{4}),', b, re.M)]
M32 = 0xffffffff
IOR, IOW, SEL, WAIT = 21, 22, 24, 25

class SM:
    def __init__(s, code, side_bits=0, autopush=0, regs=None):
        s.c, s.side, s.ap, s.regs = code, side_bits, autopush, regs
        s.pc = s.x = s.y = s.osr = s.isr = s.icnt = s.delay = 0
        s.fifo, s.out, s.oe, s.wait, s.tx = [], 0, 0, 0, []
    def step(s, pins):
        if s.delay: s.delay -= 1; return
        i = s.c[s.pc]; op = i >> 13; f = (i >> 8) & 31; a = (i >> 5) & 7; n = i & 31; d = f
        if s.side:                                   # 1 side bit + enable, 3 delay bits
            d = f & 7
            if f & 16: s.wait = (f >> 3) & 1
        nxt = 0 if s.pc == len(s.c) - 1 else s.pc + 1
        if op == 0:
            t = {0: 1, 1: s.x == 0, 2: s.x != 0, 3: s.y == 0, 4: s.y != 0, 6: (pins >> SEL) & 1}[a]
            if a == 2: s.x = (s.x - 1) & M32
            if t: nxt = n
        elif op == 1:
            assert (a & 3) == 0
            if ((pins >> n) & 1) != (a >> 2): return   # stall
        elif op == 2:
            assert a == 0; n = n or 32
            s.isr = ((s.isr << n) | (pins & (M32 >> (32 - n)))) & M32; s.icnt += n
            if s.ap and s.icnt >= s.ap: s.fifo.append(s.isr); s.isr = s.icnt = 0
        elif op == 3:
            n = n or 32; v = s.osr & (M32 >> (32 - n)); s.osr = s.osr >> n if n < 32 else 0
            if a == 0: s.out = v
            elif a == 1: s.x = v
            elif a == 2: s.y = v
            elif a == 4: s.oe = v
            else: assert a == 3
        elif op == 4:
            if i & 0xe0ff == 0x8080: s.osr = s.tx.pop(0) if s.tx else s.x          # pull noblock
            else: assert i & 0xf0f8 == 0x8090 or i & 0xe0ff == 0x8090, hex(i); s.osr = s.regs[s.y & 3]
        elif op == 5:
            v = {0: pins, 3: 0}[n & 7]
            if (n >> 3) == 1: v = ~v & M32
            assert a == 7; s.osr = v
        s.pc, s.delay = nxt, d

sw = lambda v: ((v & 255) << 8) | (v >> 8)
def run(bclk_mhz, sys_mhz, seed, n=400, wait_ok=True):
    r = random.Random(seed); T = 1000 / bclk_mhz; tc = 1000 / sys_mhz; BUF = 6.0; DEC = 7.0
    vals = [r.getrandbits(16) for _ in range(8)]
    regs = [sw(vals[2*k]) | sw(vals[2*k+1]) << 16 for k in range(4)]
    data, rgs, rd = SM(prog('isa_data'), 0, 32), SM(prog('isa_regs'), 0, 32), SM(prog('isa_read'), 1, 0, regs)
    # bus state as (time, field, value) history, so buffers and skew can look back
    st = dict(A=0, sel=1, ior=1, iow=1, D=0, Dv=0); hist = {k: [(-1e9, v)] for k, v in st.items()}
    def setv(t, k, v): hist[k].append((t, v))
    def at(k, t):
        h = hist[k]; i = len(h) - 1
        while h[i][0] > t: i -= 1
        del h[:max(0, i - 4)]
        return h[max(0, min(i, len(h)-1))][1] if h else 0
    back = [r.getrandbits(16) for _ in range(n)]; taken = 0; rd.tx = [sw(v) * 0x10001 for v in back[:n // 20]]   # runs dry: then zeros
    exp_d, exp_r, res = [], [], dict(lat=0, waitlat=0, hold=1e9, pulse=0, bad=0, reads=0)
    now = [r.random() * tc]; sync = [0, 0, 0]; noise = r.getrandbits
    def pins(t):
        rdn = not at('ior', t - 2*BUF)
        if at('sel', t - DEC): d = noise(16)                     # buffers off: floating
        elif rdn: d = rd.out if rd.oe else noise(16)             # bus is being driven by the card
        else: d = sw(at('D', t - BUF)) if at('Dv', t - BUF) else noise(16)
        a = at('A', t - BUF)
        return d | a << 16 | at('ior', t - BUF) << IOR | at('iow', t - BUF) << IOW | at('sel', t - DEC) << SEL
    ev = dict(wait=None, oe=None)
    def tick():
        now[0] += tc; sync.append(pins(now[0])); p = sync[-3]; sync.pop(0)
        w, o = rd.wait, rd.oe
        for m in (data, rgs, rd): m.step(p)
        if rd.wait and not w: ev['wait'] = now[0]
        if rd.oe and not o: ev['oe'] = now[0]
        if o and not rd.oe: ev['off'] = now[0]
    def until(t):
        while now[0] + tc <= t: tick()
    t = 200.0
    for _ in range(n):
        kind = r.choice(['data', 'data', 'data', 'reg', 'read', 'read', 'back', 'other_w', 'other_r'])
        cnt = 2 if kind == 'data' else 1
        for k in range(cnt):
            sa = {'data': r.choice([0, 0 if k == 0 else 2]), 'reg': r.choice([0x10, 0x1a]), 'read': 0x10 + 2*r.randrange(8), 'back': 2*r.randrange(8)}.get(kind, r.randrange(32))
            v = r.getrandbits(16); mine = kind in ('data', 'reg', 'read', 'back'); wr = kind in ('data', 'reg', 'other_w')
            setv(t, 'A', sa); setv(t, 'sel', 0 if mine else 1)
            cs = t + 0.75 * T; ce = cs + 1.5 * T                 # 3-clock 16-bit cycle
            if wr:
                until(cs); setv(cs, 'iow', 0); setv(cs + 40, 'D', v); setv(cs + 40, 'Dv', 1)
                until(ce); setv(ce, 'iow', 1); setv(ce + 25, 'Dv', 0)
                if kind == 'data': exp_d.append(v)
                if kind == 'reg': exp_r.append((sa, v))
            else:
                until(cs); setv(cs, 'ior', 0); ev.update(wait=None, oe=None, off=None)
                if mine:
                    until(ce - 0.5 * T)
                    if ev['wait'] is not None: res['waitlat'] = max(res['waitlat'], ev['wait'] + 15 - cs)
                    if wait_ok:
                        while rd.wait: tick()                     # IOCHRDY low stretches the cycle
                        k2 = 0
                        while ce < now[0] + 15 + 0.5*T: ce += T
                    until(ce)
                    res['reads'] += 1
                    res['lat'] = max(res['lat'], (ev['oe'] or 1e9) + BUF - cs); res['pulse'] = max(res['pulse'], ce - cs)
                    if kind == 'back': want = back[taken] if taken < n // 20 else 0; taken += 1
                    else: want = vals[(sa >> 1) & 7]
                    if not rd.oe or sw(rd.out) != want or (ev['oe'] + BUF + 25 > ce): res['bad'] += 1
                else: until(ce)
                setv(ce, 'ior', 1)
                until(ce + 0.6*T)
                if mine and (rd.oe or ev['off'] is None): res['bad'] += 1
                if not mine and rd.oe: res['bad'] += 1
            t = max(ce, t + 3*T) + 0.25*T + r.choice([0, 0, T, 5*T]) + r.random() * 3
            until(t - 1)
    until(t + 300)
    got = [x for w in data.fifo for x in (sw(w >> 16), sw(w & 0xffff))]
    gr = [((x >> 16) & 0x1f, sw(x & 0xffff)) for x in rgs.fifo]
    return dict(res, data_ok=got == exp_d, regs_ok=gr == exp_r, words=len(exp_d))
fail = 0
for b in (4.77, 6, 8, 8.33, 10, 12, 16):
    w = dict(lat=0, waitlat=0, pulse=0, bad=0, d=0, r=0, words=0, reads=0)
    for s in range(12):
        q = run(b, 150, s * 7 + 1)
        for k in ('lat', 'waitlat', 'pulse'): w[k] = max(w[k], q[k])
        w['bad'] += q['bad']; w['d'] += not q['data_ok']; w['r'] += not q['regs_ok']; w['words'] += q['words']; w['reads'] += q['reads']
    ok = not (w['bad'] or w['d'] or w['r']); fail += (not ok and b <= 12)
    print(f"ISA {b:5} MHz: {'ok  ' if ok else 'FAIL'} writes {w['words']} (bad runs {w['d']}+{w['r']}), reads {w['reads']} (bad {w['bad']}), "
          f"data out after {w['lat']:.0f} ns, IOCHRDY low after {w['waitlat']:.0f} ns, needed within ~{1000/b*0.75:.0f} ns, longest read strobe {w['pulse']:.0f} ns")
sys.exit(1 if fail else 0)
