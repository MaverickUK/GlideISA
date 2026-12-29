# Switch test board: lift loose ends, then ground vias by the pads and across the open area.
import os,sys,math,pcbnew
from pcbnew import ToMM as M
import gnd as G
b=pcbnew.LoadBoard(sys.argv[1]); P=[p for f in list(b.GetFootprints()) for p in f.Pads()]
while True:
    T=list(b.GetTracks()); bad=[]
    for t in T:
        if t.GetClass()!='PCB_TRACK' or t.GetNetname()=='GND': continue
        for e in(t.GetStart(),t.GetEnd()):
            if not any(p.GetNetname()==t.GetNetname() and p.IsOnLayer(t.GetLayer()) and p.HitTest(e) for p in P) and not any(o.m_Uuid.AsString()!=t.m_Uuid.AsString() and o.GetNetname()==t.GetNetname() and (o.GetClass()=='PCB_VIA' or o.GetLayer()==t.GetLayer()) and o.HitTest(e) for o in T): bad.append(t); break
    for t in bad: b.Delete(t)
    if not bad: break
G.setup(b); print('by pads',G.by_pads(skip=())); n=0; y=54.8
while y<125:
    x=139.3
    while x<184.5:
        if all(math.hypot(M(v.GetPosition().x)-x,M(v.GetPosition().y)-y)>3.4 for v in G.vias if v.GetNetname()=='GND') and all(math.hypot(x-a,y-c)>3.7 for a,c in((142,57.1),(142,122),(181,122))) and G.free(x,y): G.add(x,y); n+=1
        x+=1.27
    y+=1.27
print('grid',n); pcbnew.ZONE_FILLER(b).Fill(b.Zones()); b.Save(sys.argv[2]); print('saved',flush=True); os._exit(0)
