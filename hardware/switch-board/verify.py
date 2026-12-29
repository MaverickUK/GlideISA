# Every pad against the schematic, and the video corner against rev B. Run from this folder.
import os,sys,pcbnew,xml.etree.ElementTree as T
M=pcbnew.ToMM; L=lambda p,n:({(x.get('ref'),x.get('pin')):y.get('name') for y in T.parse(n).iter('net') for x in y.iter('node')},pcbnew.LoadBoard(p))
net,b=L('GlideSwitch.kicad_pcb','net.xml'); _,r=L('../rev-b/kicad/GlideISA.kicad_pcb','../rev-b/checks/net.xml'); cl=lambda s:'' if (s or '').startswith('unconn') else s or ''
pads={(f.GetReference(),p.GetNumber()):p.GetNetname() for f in b.GetFootprints() for p in f.Pads() if p.GetNumber()}
bad=[(k,cl(net.get(k)),cl(v)) for k,v in pads.items() if cl(net.get(k))!=cl(v)]; print('pads',len(pads),'differences',bad,'missing',[k for k in net if k not in pads])
key=lambda B:{f.GetReference():(f.GetPosition().x,f.GetPosition().y,f.GetOrientationDegrees(),f.GetFPIDAsString()) for f in B.GetFootprints()}
A,R=key(b),key(r); own={'J1','J2','J3','U6','C1','C2','R1','H1','H2','H3'}; print('parts copied',len(set(A)-own),'moved',[k for k in set(A)-own if A[k]!=R.get(k)])
seg=lambda B:{(t.GetNetname(),t.GetLayer(),t.GetWidth())+tuple(sorted([(t.GetStart().x,t.GetStart().y),(t.GetEnd().x,t.GetEnd().y)])) for t in B.GetTracks() if t.GetClass()=='PCB_TRACK'}
a,c=seg(b),seg(r); vid=('/HD','/CONV_R','/CONV_G','/CONV_B','/OUT_','/PC_','/MUX_','/CONV_LX','/+1V2')
new=[s for s in a-c if s[0].startswith(vid) and s[0]!='/CONV_RST#']; gone=[s for s in c-a if s[0].startswith(vid) and s[0]!='/CONV_RST#']; print('video tracks changed',len(new),'lost',len(gone),sorted({s[0] for s in new+gone})); sys.stdout.flush(); os._exit(0)
