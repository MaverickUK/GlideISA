# Rev B board: address jumpers JP1-JP4 become pin headers, and R22 (pull-up on SEL#) is added. Then run mend.py twice (signals, ground).
import os,sys,json,pcbnew
from pcbnew import FromMM as F, ToMM as M, VECTOR2I
src,dst=sys.argv[1:3]; b=pcbnew.LoadBoard(src); comps=json.load(open('../checks/comps.json')); V=lambda x,y: VECTOR2I(F(x),F(y))
XS={'JP1':100.8,'JP2':104.4,'JP3':108.0,'JP4':111.6}; new=[]
for r in [*XS,'R22']:
    c=comps[r]; l,n=c['fp'].split(':'); old=b.FindFootprintByReference(r)
    if old: b.Delete(old)
    f=pcbnew.FootprintLoad(f'/usr/share/kicad/footprints/{l}.pretty',n); f.SetFPID(pcbnew.LIB_ID(l,n)); f.SetReference(r); f.SetValue(c['value']); f.SetPath(pcbnew.KIID_PATH('/'+c['uuid'])); b.Add(f)
    f.SetPosition(V(XS[r],109.74) if r in XS else V(96.4,106)); f.SetOrientationDegrees(180 if r in XS else 0)
    if r in XS: f.SetAttributes(f.GetAttributes()|pcbnew.FP_EXCLUDE_FROM_POS_FILES|pcbnew.FP_EXCLUDE_FROM_BOM)
    t=f.Reference(); t.SetTextSize(V(.8,.8)); t.SetTextThickness(F(.12)); t.SetPosition(V(XS[r],103.9) if r in XS else V(93.9,106)); t.SetTextAngleDegrees(0); t.SetKeepUpright(True)
    for p in f.Pads(): nn=c['nets'][p.GetNumber()]; p.SetNet(b.FindNet(nn if nn[0]=='+' else '/'+nn))
    new+=[p for p in f.Pads()]
txt={'I/O BASE: close one jumper, cut JP1 first':'I/O BASE: fit one jumper only'}
for d in list(b.GetDrawings()):
    if not hasattr(d,'GetText'): continue
    t=d.GetText()
    if t in txt: d.SetText(txt[t])
    elif t in('300','320','340','240') and M(d.GetPosition().y)>100: d.SetPosition(V({'300':100.8,'320':104.4,'340':108.0,'240':111.6}[t],105.15))
gone=[]
for t in list(b.GetTracks()):
    if any((p.GetNetname()!=t.GetNetname()) and (t.GetClass()=='PCB_VIA' or p.IsOnLayer(t.GetLayer())) and p.GetEffectivePolygon().Collide(t.GetEffectiveShape(),F(.16)) for p in new) or t.GetNetname() in('/Y300#','/Y320#','/Y340#','/Y240#'): gone.append((t.GetNetname(),t.IsLocked())); b.Delete(t)
print('lifted',sorted(set(gone))); b.Save(dst); print('saved',flush=True); os._exit(0)
