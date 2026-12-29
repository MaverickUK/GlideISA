# Gerbers, parts list and placement file for JLCPCB. Run from this folder, with KiCad 7.
import pcbnew,json,csv,collections,os,sys,subprocess,tempfile,zipfile
B='../GlideSwitch.kicad_pcb'; T=tempfile.mkdtemp()+'/'
q=dict(check=True,stdout=subprocess.DEVNULL)
subprocess.run(['kicad-cli','pcb','export','gerbers','--no-x2','-l','F.Cu,B.Cu,F.Paste,F.Silkscreen,B.Silkscreen,F.Mask,B.Mask,Edge.Cuts','-o',T,B],**q)
subprocess.run(['kicad-cli','pcb','export','drill','--format','excellon','--excellon-separate-th','-o',T,B],**q)
with zipfile.ZipFile('GlideSwitch_gerbers.zip','w',zipfile.ZIP_DEFLATED) as z: [z.write(T+n,n) for n in sorted(os.listdir(T))]
b=pcbnew.LoadBoard(B); c=json.load(open('../comps.json')); mm=pcbnew.ToMM
# KiCad to JLCPCB. SOT-223 and SOIC: known from rev A's order. SOIC (U8) and the MS9292 (0) checked against the JLCEDA/EasyEDA Official Library.
rot=lambda n: 180 if n.startswith('SOT-223') else 270 if n.startswith('SOIC') else 0
g=collections.OrderedDict(); pos=[]
for f in sorted((f for f in b.GetFootprints() if f.GetReference() in c),key=lambda f:(f.GetReference().rstrip('0123456789'),int(f.GetReference().lstrip('ABCDEFGHIJKLMNOPQRSTUVWXYZ')))):
    r=f.GetReference(); d=c[r]
    if not d['lcsc'] or d['dnp']: continue
    n=d['fp'].split(':')[1]; g.setdefault(('VGA socket' if r in('J7','J8') else d['value'],d['lcsc']),[n,[]])[1].append(r); p=f.GetPosition()
    if r[0]=='J':
        P=[a.GetPosition() for a in f.Pads()]; p=pcbnew.VECTOR2I((min(a.x for a in P)+max(a.x for a in P))//2,(min(a.y for a in P)+max(a.y for a in P))//2)
    pos.append([r,d['value'],n,f'{mm(p.x):.4f}mm',f'{-mm(p.y):.4f}mm','Top',f'{(f.GetOrientationDegrees()+rot(n))%360:g}'])
with open('GlideSwitch_BOM_JLCPCB.csv','w',newline='') as o: w=csv.writer(o); w.writerow(['Comment','Designator','Footprint','LCSC Part #']); w.writerows([v,','.join(r),n,l] for (v,l),(n,r) in g.items())
with open('GlideSwitch_CPL_JLCPCB.csv','w',newline='') as o: w=csv.writer(o); w.writerow(['Designator','Val','Package','Mid X','Mid Y','Layer','Rotation']); w.writerows(pos)
print(len(g),'lines',len(pos),'parts'); sys.stdout.flush(); os._exit(0)
