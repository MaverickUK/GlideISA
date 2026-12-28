"""Checks src/pins.h and the wait numbers in the .pio files against the KiCad netlist."""
import re, sys, xml.etree.ElementTree as E
net = {}
for n in E.parse(sys.argv[1]).iter('net'):
    for x in n.iter('node'):
        if x.get('ref') in ('U1', 'J2'): net[x.get('ref'), x.get('pinfunction') if x.get('ref') == 'U1' else x.get('pin')] = n.get('name').lstrip('/')
g = {int(re.match(r'GPIO(\d+)', k[1]).group(1)): v for k, v in net.items() if k[0] == 'U1' and k[1] and k[1].startswith('GPIO')}
p = {m[0]: int(m[1]) for m in re.findall(r'#define (PIN_\w+)\s+(\d+)', open('src/pins.h').read())}
want = {p['PIN_IOR_N']: 'IOR#', p['PIN_IOW_N']: 'IOW#', p['PIN_RESET']: 'RESET', p['PIN_SEL_N']: 'SEL#', p['PIN_WAIT']: 'WAIT', p['PIN_PI_DREQ']: 'PI_DREQ',
        p['PIN_PI_SYNC']: 'PI_SYNC', p['PIN_PI_READY']: 'PI_READY', p['PIN_PI_SOE_N']: 'PI_SOE#', p['PIN_PI_SWE_N']: 'PI_SWE#', p['PIN_PI_DACK']: 'PI_DACK', p['PIN_LED']: 'LED'}
want.update({p['PIN_D_BASE'] + i: f'D{(i + 8) % 16}' for i in range(16)}); want.update({p['PIN_SA_BASE'] + i: f'SA{i}' for i in range(5)}); want.update({p['PIN_PI_D_BASE'] + i: f'PI_D{i}' for i in range(8)})
bad = {k: (v, g.get(k)) for k, v in want.items() if g.get(k) != v}
isa = open('src/isa.pio').read().split('\n.program '); 
assert all('gpio 21' not in s for s in isa if s.startswith(('isa_data', 'isa_regs'))) and 'gpio 22' not in [s for s in isa if s.startswith('isa_read')][0]
print('pins checked', len(want), 'bad', bad); sys.exit(bool(bad))
