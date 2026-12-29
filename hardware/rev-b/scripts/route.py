# Rev B board, step 2: hand everything but ground to the Freerouting autorouter, then pour and stitch ground.
import os,re,sys,pcbnew
B='/tmp/placed.kicad_pcb'
if len(sys.argv)>1: B=sys.argv[1]   # a partly routed board
b=pcbnew.LoadBoard(B)
ns=b.GetDesignSettings().m_NetSettings
pcbnew.ExportSpecctraDSN(b,'/tmp/r.dsn'); s=open('/tmp/r.dsn').read()
def block(s,i):
    d=0;j=i
    while True:
        if s[j]=='(':d+=1
        elif s[j]==')':
            d-=1
            if d==0:return s[i:j+1]
        j+=1
# pours are not planes for the router: it must connect 3.3 V and 1.2 V itself
while True:
    m=re.search(r'\(plane ',s)
    if not m: break
    s=s.replace(block(s,m.start()),'',1)
# ground is left to the pours: tell the router the net exists but has nothing to join
m=re.search(r'\(net GND\s',s); g=block(s,m.start()); s=s.replace(g,'(net GND (pins U1-81))',1)
# wider tracks for the supplies
VID=tuple((n,250) for n in sorted({p.GetNetname() for f in list(b.GetFootprints()) if f.GetReference() in('J7','J8') for p in f.Pads() if p.GetNumber() in '1 2 3'.split()}|{p.GetNetname() for f in list(b.GetFootprints()) if f.GetReference() in('R42','R43','R44') for p in f.Pads() if p.GetNetname()!='GND'}))
c=re.search(r'\(class kicad_default',s); k=block(s,c.start()); k2=k; pw=[]
for n,w in(('+3V3',250),('"/+1V2"',250),('/+1V2',250),('/CONV_LX',400),('+5V',600))+VID:
    if re.search(r'(?<=\s)'+re.escape(n)+r'(?=\s)',k2): k2=re.sub(r'(?<=\s)'+re.escape(n)+r'(?=\s)','',k2,1); pw.append((n,w))
cls=''.join(f'\n    (class P{i} {n} (circuit (use_via Via[0-1]_600:300_um)) (rule (width {w}) (clearance 150)))' for i,(n,w) in enumerate(pw)); s=s.replace(k,k2+cls,1)
v=re.findall(r'use_via "?([^\s")]+)',s); s=s.replace('Via[0-1]_600:300_um',v[0]) if v else s
# keep tracks out from between the gold fingers
fx=sorted({round(pcbnew.ToMM(p.GetPosition().x),2) for f in list(b.GetFootprints()) if f.GetReference()=='J1' for p in f.Pads()})
ko=''
for x in [fx[0]-1.27]+[v+1.27 for v in fx]:
    for l in('F.Cu','B.Cu'):
        X=[(x-.1,127.3),(x+.1,127.3),(x+.1,133.5),(x-.1,133.5),(x-.1,127.3)]
        ko+=f'\n    (keepout "" (polygon {l} 0 '+' '.join(f'{u*1000:.0f} {-v*1000:.0f}' for u,v in X)+'))'
for l in('F.Cu','B.Cu'): ko+=f'\n    (keepout "" (polygon {l} 0 184750 -54000  185100 -54000  185100 -125900  184750 -125900  184750 -54000))'
j=s.index('(via ',s.index('(structure')); s=s[:j]+ko.strip()+'\n    '+s[j:]
# the router's own vias: 0.5 mm with a 0.3 mm hole; fixed ones keep their size
if '_500:300_um"' not in s.split('(library')[1].split('(network')[0]:
    m=re.search(r'\(padstack "?Via\[0-1\]_600:300_um',s); k=block(s,m.start()); s=s.replace(k,k+'\n    '+k.replace('600','500'),1)
h,n=s.split('(network',1); n=n.split('(wiring',1); s=h+'(network'+n[0].replace('_600:300_um','_500:300_um')+'(wiring'+n[1]
s=re.sub(r'\(via "?Via\[0-1\]_600:300_um"?',lambda q:q.group(0),s)
open('/tmp/r.dsn','w').write(s); print('classes',pw,'via',v[:1],flush=True)
b=None; os._exit(0)   # then: java -jar freerouting.jar -de /tmp/r.dsn -do /tmp/r.ses -mp 60 -mt 1
