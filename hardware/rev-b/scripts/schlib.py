# Small helpers: read KiCad symbols, place them with a labelled stub on every pin, write a schematic.
import re,uuid
NS=uuid.UUID('e076edda-bf70-5105-a9a9-118d7eecd0c4'); SYM='/usr/share/kicad/symbols/'
POWER={'GND','+5V','+3V3'}
def uid(*a): return str(uuid.uuid5(NS,'|'.join(map(str,a))))
def block(s,i):
    d=0;j=i;q=False
    while True:
        c=s[j]
        if c=='"' and s[j-1]!='\\': q=not q
        if not q:
            if c=='(':d+=1
            elif c==')':
                d-=1
                if d==0:return s[i:j+1]
        j+=1
class Lib:
    def __init__(s): s.sym={}; s.pins={}
    def add_text(s,full,text):
        s.sym[full]=text; s.pins[full]=P={}
        for m in re.finditer(r'\(symbol "[^"]*_(\d+)_(\d+)"',text):
            b=block(text,m.start())
            for p in re.finditer(r'\(pin \w+ \w+',b):
                t=block(b,p.start()); x,y,a=re.search(r'\(at ([-\d.]+) ([-\d.]+) (\d+)\)',t).groups()
                n=re.search(r'\(number "([^"]*)"',t).group(1); P.setdefault(n,(int(m.group(1)),float(x),float(y),int(a)))
    def load(s,full,path=None):
        if full in s.sym: return
        l,n=full.split(':'); t=open(path or f'{SYM}{l}.kicad_sym').read(); b=block(t,t.find(f'(symbol "{n}"'))
        e=re.search(r'\(extends "([^"]+)"',b)
        if e:   # flatten: the parent's drawing with this part's name
            p=e.group(1); props=[block(b,m.start()) for m in re.finditer(r'\(property "',b)]
            b=block(t,t.find(f'(symbol "{p}"')).replace(f'(symbol "{p}_',f'(symbol "{n}_')
            old=[block(b,m.start()) for m in re.finditer(r'\(property "',b)]
            b=b.replace(old[0],'@@',1)
            for o in old[1:]: b=b.replace(o,'',1)
            b=b.replace('@@','\n    '.join(props))
        s.add_text(full,re.sub(r'^\(symbol "[^"]+"',f'(symbol "{full}"',b,1))
class Sheet:
    def __init__(s,lib,project): s.l=lib; s.out=[]; s.comp={}; s.project=project
    def label(s,net,x,y,a):
        # a: direction the label points, in degrees on the sheet (0 right, 90 up, 180 left, 270 down)
        j='right' if a in(180,270) else 'left'
        if net in POWER: s.out.append(f'(global_label "{net}" (shape passive) (at {x:g} {y:g} {a}) (effects (font (size 1.27 1.27)) (justify {j})) (uuid {uid("gl",net,x,y)}))')
        else: s.out.append(f'(label "{net}" (at {x:g} {y:g} {a}) (effects (font (size 1.27 1.27)) (justify {j} bottom)) (uuid {uid("l",net,x,y)}))')
    def text(s,t,x,y,size=1.27,bold=False):
        s.out.append(f'(text "{t}" (at {x:g} {y:g} 0) (effects (font (size {size} {size}){" bold" if bold else ""}) (justify left bottom)) (uuid {uid("t",t,x,y)}))')
    def place(s,ref,full,value,x,y,nets,fp='',lcsc='',dnp=False,unit=1,bom=True,rx=None,ry=None,far=None):
        g=lambda v:round(v/1.27)*1.27
        x,y=g(x),g(y); P=s.l.pins[full]; mine={n:p for n,p in P.items() if p[0] in(0,unit)}
        ys=[p[2] for p in mine.values()]; top=y-max(ys)
        rx=x+2.54 if rx is None else x+rx; ry=y-1.27 if ry is None else y+ry
        hide=' hide' if ref.startswith('#') else ''
        o=[f'(symbol (lib_id "{full}") (at {x:g} {y:g} 0) (unit {unit}) (in_bom {"yes" if bom else "no"}) (on_board yes) (dnp {"yes" if dnp else "no"}) (uuid {uid("s",ref,unit)})',
           f' (property "Reference" "{ref}" (at {rx:g} {ry:g} 0) (effects (font (size 1.27 1.27)) (justify left){hide}))',
           f' (property "Value" "{value}" (at {rx:g} {ry+2.54:g} 0) (effects (font (size 1.27 1.27)) (justify left)))',
           f' (property "Footprint" "{fp}" (at {x:g} {y:g} 0) (effects (font (size 1.27 1.27)) hide))',
           f' (property "Datasheet" "" (at {x:g} {y:g} 0) (effects (font (size 1.27 1.27)) hide))']
        if lcsc: o.append(f' (property "LCSC" "{lcsc}" (at {x:g} {y:g} 0) (effects (font (size 1.27 1.27)) hide))')
        for n in mine: o.append(f' (pin "{n}" (uuid {uid("p",ref,n)}))')
        o.append(f' (instances (project "{s.project}" (path "/{s.root}" (reference "{ref}") (unit {unit})))))'); s.out.append('\n'.join(o))
        seen={}
        for n,(u,px,py,a) in mine.items():
            sx,sy=x+px,y-py; net=nets.get(n)
            if (sx,sy) in seen: assert seen[sx,sy]==net,(ref,n); continue
            seen[sx,sy]=net
            if net is None: s.out.append(f'(no_connect (at {sx:g} {sy:g}) (uuid {uid("nc",ref,n)}))'); continue
            oa=(a+180)%360; dx,dy={0:(1,0),90:(0,-1),180:(-1,0),270:(0,1)}[oa]
            L=(far or {}).get(n,2.54); ex,ey=sx+L*dx,sy+L*dy
            s.out.append(f'(wire (pts (xy {sx:g} {sy:g}) (xy {ex:g} {ey:g})) (stroke (width 0) (type default)) (uuid {uid("w",ref,n)}))')
            s.label(net,ex,ey,oa)
        c=s.comp.setdefault(ref,dict(uuid=uid("s",ref,1),lib=full,value=value,fp=fp,lcsc=lcsc,nets={},dnp=dnp,bom=bom))
        c['nets'].update({n:nets[n] for n in mine if nets.get(n)})
def ms9292():
    # Pin names and numbers from the MS9292 datasheet, HJ-BMJL-PD-002 rev B/0, pages 6, 8 and 9
    L='HDRXCN HDRXCP AVDD12 HDRX0N HDRX0P AVDD33 HDRX1N HDRX1P AVDD12 HDRX2N HDRX2P MCUSEL'.split()
    B='SDA SCL RSTN DVDD33 VSS AROUT VREFL VREFH ALOUT SPDIFOUT HSOUT VSOUT'.split()
    R='VMID NC NC NC DACREF VSS BOUT GOUT ROUT AVDD33 VGADDCSDA VGADDCSCL'.split()
    T='DVDD12 VSS VSS FB V12OUT V33IN HDRXHPD HDRXDET RXDDCSDA RXDDCSCL AVDD33 REXT'.split()
    f='(effects (font (size 1.27 1.27)))'
    def ty(n): return 'power_in' if n in('AVDD12','AVDD33','DVDD12','DVDD33','VSS','V33IN','VREFL','VREFH','EP') else 'passive' if n=='NC' else 'output' if n in('HSOUT','VSOUT','BOUT','GOUT','ROUT','AROUT','ALOUT','SPDIFOUT','HDRXHPD') else 'bidirectional' if 'SDA' in n else 'input' if n in('MCUSEL','RSTN') else 'passive'
    pins=[]
    def pin(n,nm,x,y,a): pins.append(f'(pin {ty(nm)} line (at {x:g} {y:g} {a}) (length 5.08) (name "{nm}" {f}) (number "{n}" {f}))')
    for i in range(12):
        o=27.94-5.08*i
        pin(1+i,L[i],-45.72,o,0); pin(13+i,B[i],-o,-45.72,90); pin(25+i,R[i],45.72,-o,180); pin(37+i,T[i],o,45.72,270)
    pin(49,'EP',33.02,-45.72,90)
    return ('(symbol "GlideVGA:MS9292" (pin_names (offset 1.016)) (in_bom yes) (on_board yes) (property "Reference" "U" (at 0 2.54 0) '+f+') (property "Value" "MS9292" (at 0 0 0) '+f+') (property "Footprint" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide)) (property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))\n(symbol "MS9292_0_1" (rectangle (start -40.64 40.64) (end 40.64 -40.64) (stroke (width 0.254) (type default)) (fill (type background))))\n(symbol "MS9292_1_1" '+'\n'.join(pins)+'))')
