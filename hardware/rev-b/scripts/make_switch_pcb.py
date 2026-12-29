# The switch test board: rev B's video corner, copied with its positions and tracks, plus a strip on the left for power and control.
# Then: mend.py (signals), mend.py ground. Coordinates are rev B's, so the two boards can be laid over each other.
import os,sys,json,math,pcbnew
import xml.etree.ElementTree as T
from pcbnew import FromMM as F, ToMM as M, VECTOR2I
V=lambda x,y: VECTOR2I(F(x),F(y)); D='../../switch-board/'; L,TOP,R,BOT=138,53.5,185.13,126; CUT=157.6
b=pcbnew.LoadBoard('../kicad/GlideISA.kicad_pcb'); comps={k:v for k,v in json.load(open(D+'comps.json')).items() if k[0]!='#'}
nets={(x.get('ref'),x.get('pin')):n.get('name') for n in T.parse(D+'net.xml').iter('net') for x in n.iter('node')}
names=set(nets.values()); new=['J1','J2','J3','U6','C1','C2','R1']
for z in [b.GetArea(i) for i in range(b.GetAreaCount())]: b.Delete(z)
for f in list(b.GetFootprints()):
    if f.GetReference() not in comps or f.GetReference() in new: b.Delete(f)
for t in list(b.GetTracks()):
    if min(M(t.GetStart().x),M(t.GetEnd().x))<CUT or max(M(t.GetStart().y),M(t.GetEnd().y))>BOT-.8 or (t.GetNetname()=='GND' and math.hypot(M(t.GetStart().x)-181,M(t.GetStart().y)-122)<3.6) or t.GetNetname() not in names: b.Delete(t)
for d in list(b.GetDrawings()):
    keep=hasattr(d,'GetText') and d.GetText() in('VGA IN','VGA OUT','SDA','SCL','JP5 INV H','JP6 INV V','JP9 EXT MCU','VGA IN, from the PC','VGA OUT, to the monitor')
    if not keep: b.Delete(d)
def net(n):
    x=b.FindNet(n)
    if not x: x=pcbnew.NETINFO_ITEM(b,n); b.Add(x)
    return x
def add(ref,x,y,a=0):
    c=comps[ref]; l,n=c['fp'].split(':'); f=pcbnew.FootprintLoad(f'/usr/share/kicad/footprints/{l}.pretty',n); f.SetFPID(pcbnew.LIB_ID(l,n)); f.SetReference(ref); b.Add(f); f.SetPosition(V(x,y)); f.SetOrientationDegrees(a)
    f.Reference().SetTextSize(V(.8,.8)); f.Reference().SetTextThickness(F(.12)); return f
add('J1',142.5,62.5); add('C1',145.8,64.6,90); add('U6',152.6,64.5); add('C2',152,70.2,0)
add('J3',142.5,77); add('R1',146.6,77,90); add('J2',146.5,92)
for f in b.GetFootprints():
    c=comps[f.GetReference()]; f.SetPath(pcbnew.KIID_PATH('/'+c['uuid'])); f.SetValue(c['value'])
    for p in f.Pads():
        n=nets.get((f.GetReference(),p.GetNumber()),'')
        if p.GetNumber(): p.SetNet(net(n)) if n else p.SetNetCode(0)
for r in('C1','C2','R1'): b.FindFootprintByReference(r).Reference().SetVisible(False)
for r in('J1','J2','J3'): b.FindFootprintByReference(r).Reference().SetVisible(False)
pts=[(L,TOP),(R,TOP),(R,BOT),(L,BOT)]
for p,q in zip(pts,pts[1:]+pts[:1]):
    s=pcbnew.PCB_SHAPE(b); s.SetShape(pcbnew.SHAPE_T_SEGMENT); s.SetStart(V(*p)); s.SetEnd(V(*q)); s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(F(.1)); b.Add(s)
for i,(x,y) in enumerate(((142,57.1),(142,122),(181,122))):   # M3 holes for standoffs
    f=pcbnew.FootprintLoad('/usr/share/kicad/footprints/MountingHole.pretty','MountingHole_3.2mm_M3'); f.SetReference(f'H{i+1}'); f.SetPosition(V(x,y)); f.Reference().SetVisible(False); f.Value().SetVisible(False); f.SetAttributes(pcbnew.FP_EXCLUDE_FROM_POS_FILES|pcbnew.FP_EXCLUDE_FROM_BOM|pcbnew.FP_BOARD_ONLY); b.Add(f)
def text(s,x,y,h=1,just=0,a=0,layer=pcbnew.F_SilkS):
    t=pcbnew.PCB_TEXT(b); t.SetText(s); t.SetLayer(layer); t.SetTextSize(V(h,h)); t.SetTextThickness(F(h*.15)); t.SetPosition(V(x,y)); t.SetTextAngleDegrees(a)
    t.SetHorizJustify({0:pcbnew.GR_TEXT_H_ALIGN_CENTER,1:pcbnew.GR_TEXT_H_ALIGN_LEFT,-1:pcbnew.GR_TEXT_H_ALIGN_RIGHT}[just]); b.Add(t)
text('5V IN',146.3,61.6)
text('+',140.3,62.5,1.2); text('GND',139.95,65.04,.8)
text('PICTURE',142.5,73.6); text('jumper on: HDMI',139.2,82,.9,1); text('jumper off: PC',139.2,83.6,.9,1)
text('CONTROL',147.8,89.2)
for i,(l,r) in enumerate((('5V','GND'),('SEL','VSYNC'),('RESET','3V3'),('DATA','CLOCK'),('ID SDA (5V)','ID SCL (5V)'))):
    if i<4: text(l,144.6,92+2.54*i,.8,-1); text(r,150.9,92+2.54*i,.8,1)
text('ID',144.6,102.16,.8,-1); text('ID',150.9,102.16,.8,1); text('ID pins carry 5 V',139.2,105,.8,1)
text('GLIDE ISA',139.2,109.5,2,1); text('VGA switch test board',139.2,112.6,1,1); text('rev 1   2026-12-29',139.2,114.8,1,1)
text('HDMI IN',160.3,58,.8,0,90)
for l in(0,31):
    z=pcbnew.ZONE(b); z.SetLayer(l); z.SetNet(net('GND')); z.SetLocalClearance(F(.2)); z.SetMinThickness(F(.2)); z.SetThermalReliefGap(F(.25)); z.SetThermalReliefSpokeWidth(F(.3)); z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    o=z.Outline(); o.NewOutline()
    for x,y in((L+.5,TOP+.5),(R-.5,TOP+.5),(R-.5,BOT-.5),(L+.5,BOT-.5)): o.Append(F(x),F(y))
    b.Add(z)
tb=b.GetTitleBlock(); tb.SetTitle('Glide ISA switch board'); tb.SetRevision('1'); tb.SetDate('2026-12-29'); b.SetTitleBlock(tb)
b.Save('/tmp/sw0.kicad_pcb'); print('footprints',len(b.GetFootprints()),'tracks kept',len(b.GetTracks()),flush=True); os._exit(0)
