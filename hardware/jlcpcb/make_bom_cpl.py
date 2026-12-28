import pcbnew,json,csv,collections
b=pcbnew.LoadBoard('../kicad/GlideISA.kicad_pcb'); c=json.load(open('../checks/comps.json')); mm=pcbnew.ToMM
rot=lambda n: 180 if n.startswith(('SOT-223','SOT-23','L_pol')) else 270 if n.startswith(('TSSOP','SOIC')) else 0
g=collections.OrderedDict(); pos=[]
for f in sorted([f for f in b.GetFootprints() if f.GetReference() in c],key=lambda f:(f.GetReference()[0],int(f.GetReference().lstrip('ABCDEFGHIJKLMNOPQRSTUVWXYZ')))):
    r=f.GetReference(); d=c[r]
    if not d['lcsc'] or d['dnp']: continue
    n=d['fp'].split(':')[1]; g.setdefault((d['value'],d['lcsc']),[n,[]])[1].append(r)
    p=f.GetPosition(); pos.append([r,d['value'],n,f'{mm(p.x):.4f}mm',f'{-mm(p.y):.4f}mm','Top',f'{(f.GetOrientationDegrees()+rot(n))%360:g}'])
w=csv.writer(open('GlideISA_BOM_JLCPCB.csv','w',newline='')); w.writerow(['Comment','Designator','Footprint','LCSC Part #'])
for (v,l),(n,r) in g.items(): w.writerow([v,','.join(r),n,l])
w=csv.writer(open('GlideISA_CPL_JLCPCB.csv','w',newline='')); w.writerow(['Designator','Val','Package','Mid X','Mid Y','Layer','Rotation']); w.writerows(pos)
print(len(g),'lines',len(pos),'parts', sum(f.GetPadCount() for f in b.GetFootprints() if c.get(f.GetReference(),{}).get('lcsc')),'joints')
