# Rev B board, step 3: bring the routing back, add ground stitching, pour, save.
import os,sys,math,pcbnew
from pcbnew import FromMM as F, ToMM as M, VECTOR2I
DONE='/tmp/mended.kicad_pcb'
b=pcbnew.LoadBoard('/tmp/placed.kicad_pcb' if sys.argv[1:]==['partial'] else DONE)
if sys.argv[1:]==['partial']:
    import ses
    W,VV=ses.load('/tmp/r.ses'); W=[w for w in W if w[0]!='GND']; VV=[v for v in VV if v[0]!='GND']   # ground is done here, not by the router
    old=[t for t in list(b.GetTracks()) if t.GetNetname()!='GND']   # the router hands the fixed tracks back too; keep ours and skip its copies
    def same(n,l,p,q):
        for t in old:
            if t.GetClass()=='PCB_TRACK' and t.GetNetname()==n and b.GetLayerName(t.GetLayer())==l:
                a,c=t.GetStart(),t.GetEnd(); z=lambda u,v: abs(M(u.x)-v[0])<.01 and abs(M(u.y)-v[1])<.01
                if (z(a,p) and z(c,q)) or (z(a,q) and z(c,p)): return True
    nt=0
    for n,l,w,pts in W:
        for p,q in zip(pts,pts[1:]):
            if p==q or same(n,l,p,q): continue
            t=pcbnew.PCB_TRACK(b); t.SetStart(VECTOR2I(F(p[0]),F(p[1]))); t.SetEnd(VECTOR2I(F(q[0]),F(q[1]))); t.SetWidth(F(w)); t.SetLayer(b.GetLayerID(l)); t.SetNet(b.FindNet(n)); b.Add(t); nt+=1
    nv=0
    for n,st,x,y in VV:
        if any(t.GetClass()=='PCB_VIA' and t.GetNetname()==n and abs(M(t.GetPosition().x)-x)<.01 and abs(M(t.GetPosition().y)-y)<.01 for t in old): continue
        d,h=[int(v)/1000 for v in __import__('re').search(r'_(\d+):(\d+)_um',st).groups()]
        t=pcbnew.PCB_VIA(b); t.SetPosition(VECTOR2I(F(x),F(y))); t.SetWidth(F(d)); t.SetDrill(F(h)); t.SetNet(b.FindNet(n)); b.Add(t); nv+=1
    print('routed: tracks',nt,'vias',nv)
    if sys.argv[1:]==['partial']: import gnd as G; G.setup(b); k0=len(G.vias); t0=len(G.tr); print('early ground vias',G.by_pads()); [t.SetLocked(True) for t in G.tr[t0:]]; b.Save('/tmp/partial.kicad_pcb'); print('partial saved',flush=True); os._exit(0)   # for another routing round

# loose ends: signal stubs that lead nowhere
P=[p for f in list(b.GetFootprints()) for p in f.Pads()]
while True:
    T=[t for t in list(b.GetTracks()) if t.GetNetname()!='GND']; bad=[]
    for t in T:
        if t.GetClass()!='PCB_TRACK' or t.GetWidth()>F(.3): continue
        for e in(t.GetStart(),t.GetEnd()):
            if not any(p.GetNetname()==t.GetNetname() and p.IsOnLayer(t.GetLayer()) and p.HitTest(e) for p in P) and not any(o.m_Uuid.AsString()!=t.m_Uuid.AsString() and o.GetNetname()==t.GetNetname() and (o.GetClass()=='PCB_VIA' or o.GetLayer()==t.GetLayer()) and o.HitTest(e) for o in T): bad.append(t); break
    for t in bad: b.Delete(t)
    print('loose ends removed',len(bad))
    if not bad: break
import gnd as G; G.setup(b)
n,miss=G.by_pads()
free,vias,add=G.free,G.vias,G.add; gnd=G.gnd
m=0; y=55
while y<125.5:
    x=29.5
    while x<185:
        if all(math.hypot(M(v.GetPosition().x)-x,M(v.GetPosition().y)-y)>3.4 for v in vias if v.GetNetCode()==gnd.GetNetCode()) and free(x,y): add(x,y); m+=1
        x+=1.27
    y+=1.27
print('ground vias by pads',n,'grid',m,'no room beside',miss)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
# join ground islands: put a via wherever two pieces of pour that are not yet connected overlap
GZ=[z for z in G.ZN if not z.GetIsRuleArea() and z.GetNetname()=='GND']
for rnd in range(6):
    P=[]
    for z in GZ:
        for l in(0,31):
            if z.IsOnLayer(l):
                q=z.GetFilledPolysList(l)
                P+=[(l,pcbnew.SHAPE_POLY_SET(q.Outline(i))) for i in range(q.OutlineCount())]
    par=list(range(len(P)))
    def root(i):
        while par[i]!=i: i=par[i]
        return i
    joins=[t.GetPosition() for t in G.tr if t.GetClass()=='PCB_VIA' and t.GetNetname()=='GND']+[p.GetPosition() for p in G.pads if p.GetNetname()=='GND' and p.GetAttribute()==pcbnew.PAD_ATTRIB_PTH]
    for c in joins:
        h=[i for i,(l,q) in enumerate(P) if q.Collide(c,F(.45))]
        for i in h[1:]: par[root(i)]=root(h[0])
    comp={}
    for i in range(len(P)): comp.setdefault(root(i),[]).append(i)
    main=max(comp,key=lambda c:sum(P[i][1].Area() for i in comp[c])); added=0
    for c,ids in comp.items():
        if c==main: continue
        done=False
        for i in ids:
            l,q=P[i]; bb=q.BBox(); x=M(bb.GetLeft())
            while x<M(bb.GetRight()) and not done:
                y=M(bb.GetTop())
                while y<M(bb.GetBottom()):
                    p=VECTOR2I(F(x),F(y))
                    if q.Contains(p) and free(x,y,.25,.16) and any(root(o)==main and P[o][0]!=l and P[o][1].Contains(p) for o in range(len(P))): add(x,y,.5,.3); added+=1; done=True; break
                    y+=.2
                x+=.2
            if done: break
    print('ground islands',len(comp)-1,'joined',added)
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    if not added: break
b.Save('../kicad/GlideISA.kicad_pcb'); print('saved',flush=True); os._exit(0)
