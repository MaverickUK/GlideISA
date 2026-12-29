# Rev B board, last step: two ground pads freed by hand (U2 pin 10 and C41), and leftover stubs removed.
import os,pcbnew
from pcbnew import FromMM as F, ToMM as M, VECTOR2I
p='../kicad/GlideISA.kicad_pcb'; b=pcbnew.LoadBoard(p); T=list(b.GetTracks())
near=lambda q,x,y: abs(M(q.x)-x)<.02 and abs(M(q.y)-y)<.02
def cut(net,l,*pts):
    for x0,y0,x1,y1 in pts:
        h=[t for t in T if t.GetNetname()==net and (t.GetClass()=='PCB_VIA' or t.GetLayer()==l) and ((near(t.GetStart(),x0,y0) and near(t.GetEnd(),x1,y1)) or (near(t.GetStart(),x1,y1) and near(t.GetEnd(),x0,y0)))]
        assert h,(net,x0,y0,x1,y1)
        for t in h: T.remove(t); b.Delete(t)
def trk(net,l,w,*pts):
    for a,c in zip(pts,pts[1:]):
        t=pcbnew.PCB_TRACK(b); t.SetStart(VECTOR2I(F(a[0]),F(a[1]))); t.SetEnd(VECTOR2I(F(c[0]),F(c[1]))); t.SetWidth(F(w)); t.SetLayer(l); t.SetNet(b.FindNet(net)); b.Add(t)
def via(net,x,y):
    t=pcbnew.PCB_VIA(b); t.SetPosition(VECTOR2I(F(x),F(y))); t.SetWidth(F(.5)); t.SetDrill(F(.3)); t.SetNet(b.FindNet(net)); b.Add(t)
def ends(net,x,y,l): return [e for t in T if t.GetNetname()==net and t.GetClass()=='PCB_TRACK' and t.GetLayer()==l for e in(t.GetStart(),t.GetEnd()) if near(e,x,y)][0]
E=lambda q:(M(q.x),M(q.y))
f=E(ends('/ISA_D14',41.23,124.29,0)); e=E(ends('/ISA_D14',47.36,116.54,0)); g=E(ends('/ISA_D9',47.69,116.35,0)); h=E(ends('/ISA_D9',45.915,121.31,31)); k=E(ends('/ISA_D9',45.915,126.336,31))
cut('/ISA_D14',0,(47.36,116.54,47.36,118.16),(47.36,118.16,41.23,124.29))
s=f[0]+f[1]; trk('/ISA_D14',0,.15,e,(e[0],116.9),(47.75,116.9+47.75-e[0]),(47.75,120.1),(47,120.85),(s-120.85,120.85),f)
cut('/ISA_D9',0,(47.69,116.35,47.69,119.54),(47.69,119.54,47.69,119.54)); cut('/ISA_D9',31,(45.915,121.31,47.69,119.54),(45.915,121.31,45.915,126.336)); cut('GND',0,(48.55,119.77,48.55,119.77))
trk('/ISA_D9',0,.15,g,(48.05,g[1]+48.05-g[0]),(48.05,119.54),(48.3,119.79)); via('/ISA_D9',48.3,119.79); trk('/ISA_D9',31,.15,(48.3,119.79),(h[0],119.79+48.3-h[0]),k)
trk('GND',0,.25,(46.925,117.3625),(46.925,119.3),(47.1,119.6)); via('GND',47.1,119.6)
a=E(ends('+3V3',157.36,76.68,0)); c=E(ends('+3V3',163.02,76.29,0)); d=E(ends('+3V3',159.86,72.14,0))
cut('+3V3',0,(157.75,76.29,157.36,76.68),(163.02,76.29,159.86,76.29),(159.86,76.29,157.75,76.29),(159.86,76.29,159.86,72.14))
trk('+3V3',0,.25,c,(d[0]+76.5-c[1],c[1]),(d[0],76.5),(a[0]+a[1]-76.5,76.5),a); trk('+3V3',0,.25,d,(d[0],76.5))
via('GND',158.885,75.95)
# four data lines change side just above the gold fingers: move those vias up, clear of them
for t in list(b.GetTracks()):
    if t.GetNetname() in('/ISA_D9','/ISA_D10','/ISA_D11','/ISA_D12'):
        for get,put in((t.GetStart,t.SetStart),(t.GetEnd,t.SetEnd)):
            q=get()
            if 126.2<M(q.y)<126.4: put(VECTOR2I(F(41.3742),F(126.09)) if t.GetNetname()=='/ISA_D11' else VECTOR2I(q.x,F(125.9)))
T=list(b.GetTracks())
for net,l,x,y in(('/+1V1',31,111.8,96.5916),('/XTAL2',0,121.9706,93.3344),('/CONV_REXT',0,169.65,67.0328),('/CONV_REXT',0,169.55,67.1328),('/XTAL2',0,122.165,93.3425),('/CONV_B',0,166.8,73.6137)):
    for t in [t for t in T if t.GetNetname()==net and t.GetClass()=='PCB_TRACK' and t.GetLayer()==l and t.GetLength()<F(.7) and (near(t.GetStart(),x,y) or near(t.GetEnd(),x,y))]: print('stub',net,round(M(t.GetLength()),3)); T.remove(t); b.Delete(t)
# look-alike 3D bodies where KiCad has none (pictures only)
for r,m,k in(('U1','Package_DFN_QFN.3dshapes/QFN-76-1EP_9x9mm_P0.4mm_EP3.8x3.8mm.wrl',10/9),('L1','Inductor_SMD.3dshapes/L_Cenker_CKCS201610.wrl',1)):
    ms=b.FindFootprintByReference(r).Models(); ms.clear(); q=pcbnew.FP_3DMODEL(); q.m_Filename='${KICAD7_3DMODEL_DIR}/'+m; q.m_Scale=pcbnew.VECTOR3D(k,k,1); ms.push_back(q)
pcbnew.ZONE_FILLER(b).Fill(b.Zones()); b.Save(p); print('saved',flush=True); os._exit(0)
