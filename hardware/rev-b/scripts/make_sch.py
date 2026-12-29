# Rev B schematic = rev A's sheet, changed where needed, plus the pass-through. Run from this folder.
import re,json,os
from schlib import *; import passthrough
ROOT='../../kicad/GlideISA.kicad_sch'
t=open(ROOT).read(); root=re.search(r'\(uuid ([-\w]+)\)',t).group(1)
comps=json.load(open('../../checks/comps.json'))
lib=Lib(); ls=block(t,t.find('(lib_symbols')); i=len('(lib_symbols')
for m in re.finditer(r'\n\(symbol "([^"]+)"',ls): lib.add_text(m.group(1),block(ls,m.start()+1))
passthrough.load(lib,ms9292())
s=Sheet(lib,'GlideISA'); s.root=root
def inst(ref):
    for m in re.finditer(r'\(symbol \(lib_id "([^"]+)"\) \(at ([-\d.]+) ([-\d.]+) (\d+)\)',t):
        b=block(t,m.start())
        if f'"Reference" "{ref}"' in b: return m.group(1),float(m.group(2)),float(m.group(3)),int(m.group(4)),b
    raise KeyError(ref)
def connect(ref,pin,net):
    global t
    full,x,y,a,_=inst(ref); assert a==0; _,px,py,pa=lib.pins[full][pin]; sx,sy=x+px,y-py
    for m in re.finditer(r'\(no_connect \(at ([-\d.]+) ([-\d.]+)\)',t):
        if abs(float(m.group(1))-sx)<.01 and abs(float(m.group(2))-sy)<.01:
            t=t.replace(block(t,m.start()),'',1); break
    else: raise KeyError((ref,pin,sx,sy))
    oa=(pa+180)%360; dx,dy={0:(1,0),90:(0,-1),180:(-1,0),270:(0,1)}[oa]
    s.out.append(f'(wire (pts (xy {sx:g} {sy:g}) (xy {sx+2.54*dx:g} {sy+2.54*dy:g})) (stroke (width 0) (type default)) (uuid {uid("w",ref,pin)}))')
    s.label(net,sx+2.54*dx,sy+2.54*dy,oa); comps[ref]['nets'][pin]=net
# Spare RP2354B pins. The monitor's ID lines are 5 V, so they need GPIO26 and 27: GPIO40-47 are not 5 V tolerant.
for pin,net in {'27':'MON_SDA_T','28':'MON_SCL_T','36':'CONV_VS','54':'CONV_RST#','55':'CONV_SDA','56':'CONV_SCL','58':'VGA_SEL'}.items(): connect('U1',pin,net)
for pin in('29','78'): connect('J1',pin,'+5V')
# FLG03 marked 3.3 V as powered although U6 already does
b=inst('#FLG3')[4] if '"#FLG3"' in t else None
if b:
    full,x,y,a,_=inst('#FLG3'); t=t.replace(b,'',1)
    w=[m for m in re.finditer(r'\(wire \(pts \(xy ([-\d.]+) ([-\d.]+)\) \(xy ([-\d.]+) ([-\d.]+)\)\)',t) if abs(float(m.group(1))-x)<.01 and abs(float(m.group(2))-y)<.01]
    for m in re.finditer(r'\(symbol \(lib_id "power:\+3V3"\) \(at ([-\d.]+) ([-\d.]+) 180\)',t):
        if abs(float(m.group(1))-x)<.01 and abs(float(m.group(2))-y)<3: t=t.replace(block(t,m.start()),'',1); break
    w=[m for m in re.finditer(r'\(wire \(pts \(xy ([-\d.]+) ([-\d.]+)\) \(xy ([-\d.]+) ([-\d.]+)\)\)',t) if abs(float(m.group(1))-x)<.01 and abs(float(m.group(2))-y)<.01]
    for m in w[::-1]: t=t[:m.start()]+t[m.start()+len(block(t,m.start())):]
# Address jumpers: pin headers instead of solder pads, and a pull-up so that no jumper means "not selected", not a floating line
lib.load('Jumper:Jumper_2_Open')
for ref in('JP1','JP2','JP3','JP4'):
    full,x,y,a,b=inst(ref); fp='Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical'
    n=re.sub(r'"Jumper:SolderJumper_2_\w+"','"Jumper:Jumper_2_Open"',b,1); n=re.sub(r'"Jumper:SolderJumper-2[^"]*"',f'"{fp}"',n)
    assert n!=b; t=t.replace(b,n,1); comps[ref]['fp']=fp
    for k in(-1,1): 
        w=f'(xy {x+3.81*k:g} {y:g})'; assert w in t; t=t.replace(w,f'(xy {x+5.08*k:g} {y:g})',1)
s.place('R22','Device:R','10k',120,240,{'1':'+3V3','2':'SEL#'},comps['R2']['fp'],'C25744')
t=t.replace('Close exactly one jumper. Cut JP1 before closing another.','Fit one jumper, never two. With none, R22 keeps the card off the bus.')
passthrough.draw(s,30,385,True)
s.text('VGA pass-through (new in rev B)',30,370,4,True)
s.text('Seven spare RP2354B pins now go to the pass-through: see U1 GPIO26, 27, 28, 43, 44, 45 and 47.',30,375)
t=t.replace('(paper "A2")','(paper "A1")').replace('(date "2026-12-28") (rev "A")','(date "2026-12-29") (rev "B")').replace('Untested prototype','Design only: never built').replace('GPIO0-7 carry D8-D15','GPIO0-7 carry D8-D15')
ls2=block(t,t.find('(lib_symbols')); used={k for k in lib.sym if f'(symbol "{k}"' not in ls2}
t=t.replace(ls2,ls2[:-1]+'\n'+'\n'.join(lib.sym[k] for k in sorted(used))+'\n)',1)
k=t.rfind('(sheet_instances') if '(sheet_instances' in t else t.rstrip().rfind(')')
t=t[:k]+'\n'.join(s.out)+'\n'+t[k:]
open('../kicad/GlideISA.kicad_sch','w').write(t)
comps.update({k:v for k,v in s.comp.items() if not k.startswith('#')}); os.makedirs('../checks',exist_ok=True); json.dump(comps,open('../checks/comps.json','w'),indent=1)
open('../kicad/GlideVGA.kicad_sym','w').write('(kicad_symbol_lib (version 20220914) (generator glide)\n'+ms9292().replace('"GlideVGA:MS9292"','"MS9292"')+')\n')
open('../kicad/sym-lib-table','w').write('(sym_lib_table\n  (lib (name "RP")(type "KiCad")(uri "${KIPRJMOD}/RP.kicad_sym")(options "")(descr "RP2354B"))\n  (lib (name "GlideVGA")(type "KiCad")(uri "${KIPRJMOD}/GlideVGA.kicad_sym")(options "")(descr "MS9292"))\n)\n')
open('../kicad/fp-lib-table','w').write(open('../../kicad/fp-lib-table').read())
