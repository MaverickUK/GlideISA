# Rev A's checks, run on rev B: see ../../checks/README.md
import pcbnew,xml.etree.ElementTree as E,math,collections
b=pcbnew.LoadBoard('../kicad/GlideISA.kicad_pcb'); mm=pcbnew.ToMM; OX,OY=160,130
net={}
for n in E.parse('net.xml').iter('net'):
    for x in n.iter('node'): net[(x.get('ref'),x.get('pin'))]=n.get('name').lstrip('/')
bad=0; seen=set()
for f in b.GetFootprints():
    for p in f.Pads():
        k=(f.GetReference(),p.GetNumber()); 
        if not k[1]: continue
        seen.add(k); w=net.get(k,''); g=p.GetNetname().lstrip('/')
        if g.startswith('unconnected'): g=''
        if w.startswith('unconnected'): w=''
        if w!=g: bad+=1; print('net diff',k,w,g)
print('sch/pcb pads',len(seen),'diff',bad,'missing',[k for k in net if k not in seen])
# ISA pinout written from the bus standard, checked by physical position and side
A='IOCHCK D7 D6 D5 D4 D3 D2 D1 D0 IOCHRDY AEN SA19 SA18 SA17 SA16 SA15 SA14 SA13 SA12 SA11 SA10 SA9 SA8 SA7 SA6 SA5 SA4 SA3 SA2 SA1 SA0'.split()
B='GND RESET +5V IRQ2 -5V DRQ2 -12V 0WS +12V GND SMEMW# SMEMR# IOW# IOR# DACK3 DRQ3 DACK1 DRQ1 REF CLK IRQ7 IRQ6 IRQ5 IRQ4 IRQ3 DACK2 TC BALE +5V OSC GND'.split()
C='SBHE LA23 LA22 LA21 LA20 LA19 LA18 LA17 MEMR# MEMW# D8 D9 D10 D11 D12 D13 D14 D15'.split()
D='MEMCS16# IOCS16# IRQ10 IRQ11 IRQ12 IRQ15 IRQ14 DACK0 DRQ0 DACK5 DRQ5 DACK6 DRQ6 DACK7 DRQ7 +5V MASTER GND'.split()
j=b.FindFootprintByReference('J1'); e=0; used=0
for p in j.Pads():
    x=(OX-mm(p.GetPosition().x))/2.54; F=p.IsOnLayer(pcbnew.F_Cu); i=round(x)
    if i<=30: nm=(A if F else B)[i]
    else: i=round((mm(OX*0)+OX-mm(p.GetPosition().x)-86.36)/2.54); nm=(C if F else D)[i]
    g=p.GetNetname().lstrip('/').replace('ISA_',''); g='' if g.startswith('unconn') else g
    if g:
        used+=1
        if g!=nm: e+=1; print('ISA',p.GetNumber(),nm,g)
print('ISA contacts used',used,'errors',e)
# Pi header by BCM number (independent table)
hdr={3:2,5:3,7:4,8:14,10:15,11:17,12:18,13:27,15:22,16:23,18:24,19:10,21:9,22:25,23:11,24:8,26:7,29:5,31:6,32:12,33:13,35:19,36:16,37:26,38:20,40:21}
print({hdr.get(int(k[1]),'pwr'+k[1]):v for k,v in sorted(net.items()) if k[0]=='J2' and 'unconn' not in v})
g={}
for (r,p),v in net.items():
    if r=='U1' and 'unconn' not in v: g[p]=v
fing=[(p.GetBoundingBox(),p.GetNetname(),p.IsOnLayer(pcbnew.F_Cu)) for p in j.Pads()]
bt=0
for t in b.GetTracks():
    if t.GetClass()!='PCB_TRACK': 
        if mm(t.GetPosition().y)>OY-3.9: print('via near fingers',t.GetNetname(),mm(t.GetPosition().x),mm(t.GetPosition().y))
        continue
    for q in(t.GetStart(),t.GetEnd()):
        if mm(q.y)>OY-3.2 and not any(bb.Contains(q) and n==t.GetNetname() and f==(t.GetLayer()==pcbnew.F_Cu) for bb,n,f in fing): bt+=1; print('finger track',t.GetNetname())
print('stray finger tracks',bt)
L=collections.Counter()
for t in b.GetTracks():
    if t.GetClass()=='PCB_TRACK': L[t.GetNetname()]+=mm(t.GetLength())
for n in('/PI_D0','/PI_D1','/PI_D2','/PI_D3','/PI_D4','/PI_D5','/PI_D6','/PI_D7','/PI_SOE#','/D0','/D7','/D8','/D15','/SEL#','/IOR#','/XIN'): print(n,round(L[n],1),end=' ')
bb=b.GetBoardEdgesBoundingBox(); print('\nsize',round(mm(bb.GetWidth()),2),round(mm(bb.GetHeight()),2),'min track',min(mm(t.GetWidth()) for t in b.GetTracks() if t.GetClass()=='PCB_TRACK'),'vias',sum(t.GetClass()=='PCB_VIA' for t in b.GetTracks()),{(mm(t.GetWidth()),mm(t.GetDrillValue())) for t in b.GetTracks() if t.GetClass()=='PCB_VIA'})
