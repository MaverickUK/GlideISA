# Rev B board, step 1: rev A's board with the Pi turned, the RP2354B block moved and the pass-through added.
import os,pcbnew,json,xml.etree.ElementTree as T
from pcbnew import FromMM as F, ToMM as M, VECTOR2I
V=lambda x,y: VECTOR2I(F(x),F(y))
b=pcbnew.LoadBoard('../../kicad/GlideISA.kicad_pcb'); comps=json.load(open('../checks/comps.json')); DY=6
fp=lambda r:b.FindFootprintByReference(r)
nets={}
for n in T.parse('../checks/net.xml').iter('net'):
    for x in n.iter('node'): nets[x.get('ref'),x.get('pin')]=n.get('name')
def net(name):
    n=b.FindNet(name)
    if not n: n=pcbnew.NETINFO_ITEM(b,name); b.Add(n)
    return n
CL='U1 C3 C4 C5 C6 C7 C8 C9 C10 C11 C12 C13 C14 C15 C16 C17 C18 C20 C21 L1 R2 R3 R5 R7 R8 Y1'.split()
LOCAL={'/XIN','/XOUT','/XTAL2','/VREG_LX','/VREG_AVDD','/+1V1','/USB_DM','/USB_DP','GND','+3V3'}
inside=lambda p: 99<=M(p.x)<=129.3 and 76.5<=M(p.y)<=98
Z=[b.GetArea(i) for i in range(b.GetAreaCount())]; FPS=list(b.GetFootprints()); DR=list(b.GetDrawings()); TR=list(b.GetTracks())
keep=[]; dead=[]
for t in TR:
    pts=[t.GetPosition()] if t.GetClass()=='PCB_VIA' else [t.GetStart(),t.GetEnd()]
    five=t.GetNetname()=='+5V' and t.GetClass()=='PCB_TRACK' and t.GetLayer()==0 and M(t.GetWidth())>=1 and max(M(p.x) for p in pts)<154
    reg=t.GetNetname()=='+3V3' and t.GetClass()=='PCB_TRACK' and M(t.GetWidth())==1
    if t.GetNetname() in LOCAL and all(inside(p) for p in pts) and not five: t.Move(V(0,DY)); keep.append(t)
    elif five or reg: keep.append(t)
    else: dead.append(t)
for t in dead: b.Delete(t)
for i in(0,2,3,4,5,7,8,9,10): Z[i].Move(V(0,DY))
def outline(z,pts):
    o=z.Outline(); o.RemoveAllContours(); o.NewOutline()
    for p in pts:o.Append(F(p[0]),F(p[1]))
outline(Z[6],[(99,83.4),(153.5,83.4),(153.5,100.8),(147,100.8),(147,103.4),(99,103.4)])
outline(Z[11],[(93.5,53.8),(158,53.8),(158,75.2),(93.5,75.2)])
for r in CL: fp(r).Move(V(0,DY))
def put(r,x,y,a=None):
    f=fp(r); 
    if a is not None: f.SetOrientationDegrees(a)
    f.SetPosition(V(x,y))
put('J2',149.63,78.75,90); put('J3',86,97,0); put('D1',160,57.2,90); put('R10',160,60.8,90)
def add(ref,x,y,a):
    c=comps[ref]; l,n=c['fp'].split(':'); path='../kicad/GlideISA.pretty' if l=='GlideISA' else f'/usr/share/kicad/footprints/{l}.pretty'
    f=pcbnew.FootprintLoad(path,n); f.SetFPID(pcbnew.LIB_ID(l,n)); f.SetReference(ref); f.SetValue(c['value']); b.Add(f)
    f.SetPath(pcbnew.KIID_PATH('/'+c['uuid'])); f.SetPosition(V(x,y)); f.SetOrientationDegrees(a)
    s=.8 if ref[0] in 'CRJ' or ref[:2]=='JP' else 1
    f.Reference().SetTextSize(V(.8,.8)); f.Reference().SetTextThickness(F(.12))
    if c['dnp']: f.SetAttributes(f.GetAttributes()|pcbnew.FP_EXCLUDE_FROM_POS_FILES|pcbnew.FP_EXCLUDE_FROM_BOM)
P=dict(J6=(168,60.8,180),U7=(166.6,70,-90),J7=(178.14,65.6,90),J8=(178.14,97.55,90),
 L2=(173.5,72.3,0),C43=(174.2,75.9,0),C52=(171.3,75.75,-90),C42=(174.6,67.05,90),C46=(173.6,69.4,0),C45=(170.62,65.43,90),R40=(169.65,65.4,90),C50=(172.8,64.6,90),C40=(174.9,63.5,90),
 C51=(163.3,65,90),C47=(162.2,65,90),R47=(160.9,64.6,90),R48=(159.8,64.6,90),R45=(158.9,67.3,0),C48=(161.4,69.6,90),C41=(159.4,70.4,90),
 R42=(167.9,75.6,-90),R43=(166.9,75.6,-90),R44=(165.9,75.6,-90),R41=(164.9,75.6,-90),C49=(168.9,76.4,-90),C44=(161.6,75.2,0),R49=(170.2,77.6,90),R50=(171.2,77.9,90),JP7=(174,79),JP8=(174,82.2),JP9=(160.6,78.6),
 U8=(166.5,85.3,0),C53=(171.6,84.6,90),R46=(161.4,82,90),
 U9=(166.5,97.6,0),C54=(171.4,92.6,90),R51=(172.6,96,0),R52=(172.6,97.4,0),R53=(172.6,99,0),R54=(172.6,100.4,0),R55=(160.6,88,0),R56=(160.6,89.4,0),
 U10=(166.5,109.6,0),C55=(171.4,104.9,90),R57=(161.4,106.4,90),R58=(161.4,109.6,90),JP5=(173.2,108.3),JP6=(173.2,111.8),
 U11=(161.6,118.6,0),C56=(166.4,117.6,90))
for r,p in P.items(): add(r,p[0],p[1],p[2] if len(p)>2 else 0)
for f in b.GetFootprints():
    for p in f.Pads():
        k=(f.GetReference(),p.GetNumber())
        if k[1]: 
            n=nets.get(k,''); p.SetNet(net(n)) if n else p.SetNetCode(0)
for p in fp('U7').Pads():   # thermal vias: 0.3 mm holes, the smallest JLCPCB makes at no extra cost
    if p.GetAttribute()==pcbnew.PAD_ATTRIB_PTH: p.SetDrillSize(V(.3,.3)); p.SetSize(V(.6,.6))
ms=fp('U7').Models(); ms.clear(); q=pcbnew.FP_3DMODEL(); q.m_Filename='${KICAD7_3DMODEL_DIR}/Package_DFN_QFN.3dshapes/UQFN-48-1EP_6x6mm_P0.4mm_EP4.45x4.45mm.wrl'; ms.push_back(q)   # KiCad has no model of this size
# text
txt={'rev A   2026-12-28   untested prototype':'rev B   2026-12-29'}
for d in DR:
    if not hasattr(d,'GetText'): continue
    t=d.GetText(); x,y=M(d.GetPosition().x),M(d.GetPosition().y)
    if t in txt: d.SetText(txt[t])
    elif t=='Nostalgia by Peter Bridger': d.SetPosition(V(159,96))
    elif t in('CLK','DIO','SWD') or (t=='GND' and x>120): d.SetPosition(V(*{'CLK':(81.6,97),'GND':(81.6,99.54),'DIO':(81.6,102.08),'SWD':(86,104.4)}[t]))
def text(s,x,y,h=1,a=0,layer=pcbnew.F_SilkS):
    t=pcbnew.PCB_TEXT(b); t.SetText(s); t.SetLayer(layer); t.SetTextSize(V(h,h)); t.SetTextThickness(F(h*.15)); t.SetPosition(V(x,y)); t.SetTextAngleDegrees(a); b.Add(t)
text('VGA IN',173.4,87.2,.8); text('VGA OUT',172.6,115.4,.8)
for r,t in(('JP5','INV H'),('JP6','INV V'),('JP7','SDA'),('JP8','SCL'),('JP9','EXT MCU')):
    f=fp(r); f.Reference().SetVisible(False); q=f.GetPosition(); text(t if r in('JP7','JP8') else r+' '+t,M(q.x),M(q.y)-(1.55 if r=='JP8' else 1.75),.8)
for r in P:
    if r[0] in 'CR': fp(r).Reference().SetVisible(False)   # too tight to print; see the schematic and the assembly files
for r in('D1','J3','J7','J8','R10'): fp(r).Reference().SetVisible(False)
fp('J6').Reference().SetPosition(V(172.4,63)); fp('U7').Reference().SetPosition(V(162.4,72.6)); fp('L2').Reference().SetVisible(False)
for s_,x,y in(('VGA IN, from the PC',181,70),('VGA OUT, to the monitor',181,102)):
    t=pcbnew.PCB_TEXT(b); t.SetText(s_); t.SetLayer(pcbnew.B_SilkS); t.SetMirrored(True); t.SetTextSize(V(1,1)); t.SetTextThickness(F(.15)); t.SetPosition(V(174.6,y)); t.SetTextAngleDegrees(90); b.Add(t)
# wide 5 V feed on the back, from the edge contact to the Pi
def trk(n,l,w,*pts,lock=True):
    for p,q in zip(pts,pts[1:]):
        t=pcbnew.PCB_TRACK(b); t.SetStart(V(*p)); t.SetEnd(V(*q)); t.SetWidth(F(w)); t.SetLayer(l); t.SetNet(net(n)); t.SetLocked(lock); b.Add(t)
def via(n,x,y,d=.6,h=.3,lock=True):
    t=pcbnew.PCB_VIA(b); t.SetPosition(V(x,y)); t.SetWidth(F(d)); t.SetDrill(F(h)); t.SetNet(net(n)); t.SetLocked(lock); b.Add(t)
trk('+5V',31,.3,(154.92,130),(154.92,127.3)); trk('+5V',31,1.5,(154.92,127.3),(154.92,86.6),(149.63,81.29),(147.09,81.29))
trk('+5V',0,1.5,(148.8,105.7),(154.92,105.7))
for x,y in((154.5,105.3),(155.35,105.3),(154.5,106.15),(155.35,106.15)): via('+5V',x,y)
# HDMI pairs: straight from the socket to the MS9292, opened out to let its supplies out between them
S=lambda n:168-3.6+.4*(n-1); U=lambda p:166.6+2.2-.4*(p-1)
for nm,sp,cp,lane in(('/HD2+',2,11,164.775),('/HD2-',3,10,165.075),('/HD1+',5,8,166.025),('/HD1-',6,7,166.325),('/HD0+',8,5,167.275),('/HD0-',9,4,167.575),('/HDC+',11,2,168.525),('/HDC-',12,1,168.83)):
    a,c=S(sp),U(cp); d=abs(lane-a); e=abs(lane-c)
    trk(nm,0,.15,(a,60.8),(a,63.2),(lane,63.2+d),(lane,65.9-e),(c,65.9),(c,66.8))
for n,p,x in(('/+1V2',3,168.05),('+3V3',6,166.8),('/+1V2',9,165.55)):
    trk(n,0,.15,(U(p),66.8),(U(p),65.2),(x,65.2-abs(x-U(p))),(x,64.6)); via(n,x,64.6,.5,.3)
# converter's right side by hand: its pins come out in the same order as the socket's
for nm,y,lane,sx,ty in(('/HD_SCL',68.6,171.19,170.0,61.92),('/HD_SDA',69.0,171.5,170.4,61.8),('/HD_5V',69.4,171.81,171.2,61.92),('/HD_HPD',69.8,172.12,171.6,61.8)):
    trk(nm,0,.15,(169.55,y),(lane-.4,y),(lane,y-.4),(lane,ty+lane-sx),(sx,ty),(sx,60.8))
trk('/CONV_REXT',0,.2,(169.65,67.8),(169.65,65.91)); trk('+3V3',0,.2,(169.55,68.2),(170.3,68.2),(170.62,67.88),(170.62,65.91))
trk('+3V3',0,.2,(169.55,70.2),(170.7,70.2),(170.9,70.4)); via('+3V3',170.9,70.4,.5,.3)
trk('/CONV_LX',0,.2,(169.55,70.6),(170.1,70.6),(170.5,71),(171.9,71))
trk('/+1V2',0,.2,(169.55,71),(170,71),(170.4,71.4),(170.4,72.2),(169.55,72.2)); trk('/+1V2',0,.25,(170.4,72.2),(170.4,74.37),(171.3,75.27))
trk('/CONV_R',0,.25,(167.6,72.95),(167.6,74.2),(167.9,74.5),(167.9,75.09)); trk('/CONV_G',0,.2,(167.2,72.95),(167.2,74.3),(166.9,74.6),(166.9,75.09)); trk('/CONV_B',0,.2,(166.8,72.95),(166.8,74.0),(165.9,74.9),(165.9,75.09))
trk('/CONV_DACREF',0,.15,(166,72.95),(166,73.9),(164.9,75),(164.9,75.09))
trk('/CONV_DDC_SDA',0,.15,(168.4,72.95),(168.4,73.8)); trk('/CONV_DDC_SCL',0,.15,(168.8,72.95),(168.8,73.55))
trk('+3V3',0,.2,(168,72.95),(168,74),(168.55,74.55),(168.55,75.6),(168.87,75.92))
for t in keep: t.SetLocked(True)
# drop kept 3.3 V, GND and 1.1 V stubs that no longer lead anywhere
ALL=list(b.GetFootprints())
for _ in range(30):
    bad=[]
    for t in [t for t in keep if t.GetClass()=='PCB_TRACK']:
        for e in(t.GetStart(),t.GetEnd()):
            hit=any(p.GetNetCode()==t.GetNetCode() and p.IsOnLayer(t.GetLayer()) and p.HitTest(e) for f in ALL for p in f.Pads()) or any(o is not t and o.m_Uuid.AsString()!=t.m_Uuid.AsString() and o.GetNetCode()==t.GetNetCode() and o.HitTest(e) and (o.GetClass()=='PCB_VIA' or o.GetLayer()==t.GetLayer()) for o in list(b.GetTracks()))
            if not hit and t.GetNetname() in('+3V3','GND','/+1V1'): bad.append(t.m_Uuid.AsString()); break
    for t in [t for t in keep if t.m_Uuid.AsString() in bad]: keep.remove(t); b.Delete(t)
    if not bad: break
# ground: MS9292 pins straight in to its centre pad, gold fingers up to the pour, and a via beside each regulator and pass-through part
for n,dx,dy in((17,1,0),(19,1,0),(30,0,-1),(38,-1,0),(39,-1,0)):
    q=[p for p in fp('U7').Pads() if p.GetNumber()==str(n)][0].GetPosition(); x,y=M(q.x),M(q.y); trk('GND',0,.2,(x,y),(x+dx*1.2,y+dy*1.2))
for p in fp('J1').Pads():
    if p.GetNetname()=='GND': l=0 if p.IsOnLayer(0) else 31; x=M(p.GetPosition().x); trk('GND',l,.8,(x,130),(x,124.9)); via('GND',x,124.9)
P_=lambda r,n:(lambda q:(M(q.x),M(q.y)))([p for p in fp(r).Pads() if p.GetNumber()==str(n)][0].GetPosition())
#   Pi header: a ground line above it, with the inner pads brought up between the pins
JY=76.1; trk('GND',0,.4,(99,JY),(147,JY))
for n in(9,25,39): x,y=P_('J2',n); trk('GND',0,.4,(x,y),(x,JY))
for n in(20,30): x,y=P_('J2',n); trk('GND',0,.25,(x,y),(x-1.27,y-1.27),(x-1.27,JY))
#   under the HDMI pairs: the socket's grounds and the converter's centre pad joined on the back
for n in(4,7,10,13): x,y=P_('J6',n); trk('GND',0,.2,(x,y),(x,59.6)); via('GND',x,59.6)
trk('GND',0,.2,(164.4,60.8),(163.6,60.0),(162.575,60.0)); trk('GND',31,.5,(162.575,60.2),(169.8,60.2)); 
for x in(165.6,166.8,168,169.2): trk('GND',31,.4,(x,59.6),(x,60.2))
trk('GND',31,.4,(167.425,60.2),(167.425,69)); trk('GND',31,.5,(164.8,69.2),(162.3,69.2),(161.42,68.32))
#   unused inputs of the switches tied together along their pins
for r,run in(('U8',(12,15)),('U9',(10,11)),('U9',(13,15)),('U10',(9,10)),('U10',(12,13))): trk('GND',0,.4,P_(r,run[0]),P_(r,run[1]))
import gnd as G; G.setup(b); print('ground vias before routing',G.by_pads({'U6','C30','C31','C32','C33','R46','C48','C44','C47','U8','U9','U10'}))
tb=b.GetTitleBlock(); tb.SetRevision('B'); tb.SetDate('2026-12-29'); b.SetTitleBlock(tb)
b.Save('/tmp/placed.kicad_pcb'); print('placed',len(b.GetFootprints()),'footprints',len(b.GetTracks()),'kept tracks',flush=True); os._exit(0)
