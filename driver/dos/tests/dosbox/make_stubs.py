#!/usr/bin/env python3
"""make_stubs.py exports.txt NAME...  Writes stubs.asm: each Glide call the program makes jumps into the loaded OVL."""
import sys
ex = {l.strip().split('@')[0][1:]: l.strip() for l in open(sys.argv[1]) if l.strip()}
fn = sys.argv[2:]; o = ['.386', '.model flat', '.data', 'public _stub_names, _stub_ptrs']
o += [f"n{i} db '{ex[f.upper()]}',0" for i, f in enumerate(fn)]
o += ['_stub_names dd ' + ('n0' if fn else '0')] + [f'dd n{i}' for i in range(1, len(fn))] + ['dd 0', f'_stub_ptrs dd {len(fn)} dup(0)', '.code']
for i, f in enumerate(fn): s = f"`_{f}@{ex[f.upper()].split('@')[1]}`"; o += [f'public {s}', f'{s}: jmp dword ptr _stub_ptrs[{4*i}]']
print('\n'.join(o + ['end']))
