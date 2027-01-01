"""How the driver's code lies in a Pentium MMX's code cache (16 KB, 4 ways): lines used by each drawing call, and simulated misses a call with
some of the game's own code run in between. Quake's kind of walls went from 1.2 misses to 2-5 when seldom-used code grew in the middle: 3% of its speed.
From the top folder, after building the OVL: python3 tools/speed/lines.py driver/dos/build/GLIDE2X.OVL driver/dos/build/GLIDE2X.MAP"""
import sys,struct,random,re,collections,bisect
OVLF,MAPF=sys.argv[1:3]
src=open('driver/dos/tests/test_ovl.py').read().split("\novl = Ovl(")[0].replace("OVL, SO = sys.argv[1:3]","OVL=%r"%OVLF).replace("__file__","'driver/dos/tests/test_ovl.py'")
exec(src)
from unicorn import UC_HOOK_CODE
g=Ovl(OVLF,{'GLIDEISA.CFG':bytearray(b'port=320\n')}); T=[]; on=[0]
g.u.hook_add(UC_HOOK_CODE,lambda u,a,s,d: T.append(a) if on[0] else None)
syms=[]
for l in open(MAPF):
    m=re.match(r'^(\d{4}):([0-9a-f]{8})[*+s ]*\s+(\S+)',l)
    if m: syms.append((g.obj[int(m[1])-1][0]+int(m[2],16),m[3]))
syms.sort(); K=[s[0] for s in syms]
g('grGlideInit'); g('grSstSelect',0); g('grSstWinOpen',0,7,0,0,0,2,1)
g('guColorCombineFunction',4); R=random.Random(1); g.put(0x40000,bytes(R.getrandbits(8) for _ in range(0x8000)))
t=g.texinfo((8,2,3,5)); g('grTexDownloadMipMap',0,0,3,t); g('grTexSource',0,0,3,t); g('grDepthBufferMode',1); g('grDepthMask',1)
for k in range(4): g.put(0x30000+k*1024,struct.pack('<256I',*[(i*(k+1)*0x010203)&0xffffff for i in range(256)]))
g('grTexDownloadTable',0,2,0x30000)
def V(i,x,y,w,s,tt,c=200): g.put(0x10000+60*i,struct.pack('<15f',x,y,0,c,c*.8,c*.5,65535/w,255,1/w,s/w,tt/w,1/w,s*.25/w,tt*.25/w,1/w))
p=lambda i:0x10000+60*i
def mesh():
    r=random.Random(3)
    for m in range(6):
        N=6; ox=r.uniform(50,400); oy=r.uniform(50,300)
        for i in range(36): V(i,ox+i%N*17+r.uniform(-3,3),oy+i//N*15+r.uniform(-3,3),r.uniform(20,40),i%N*40.,i//N*40.,r.uniform(40,250))
        for j in range(5):
            for i in range(5):
                a=j*N+i; g('grDrawTriangle',p(a),p(a+1),p(a+N)); g('grDrawTriangle',p(a+1),p(a+N+1),p(a+N))
    g('grBufferSwap',0)
def loose():
    r=random.Random(4)
    for m in range(100):
        x,y=r.uniform(50,500),r.uniform(50,400)
        for i in range(3): V(i,x+r.uniform(-40,40),y+r.uniform(-40,40),r.uniform(5,40),r.uniform(0,255),r.uniform(0,255),r.uniform(40,250))
        g('grDrawTriangle',p(0),p(1),p(2))
    g('grBufferSwap',0)
def walls():
    r=random.Random(5); px=[0,50,70,40,-10]; py=[0,-5,30,60,40]
    for m in range(80):
        x,y,s,tt=r.uniform(50,500),r.uniform(50,380),r.uniform(-900,900),r.uniform(-900,900)
        for k in range(5): V(k,x+px[k]+r.uniform(-5,5),y+py[k]+r.uniform(-5,5),r.uniform(5,40),s+px[k]*3,tt+py[k]*3,255)
        g('grTexSource',0,(m&3)*65536,3,t); g('grDrawPolygonVertexList',5,p(0))
    g('grBufferSwap',0)
# depth from 1/w, as Quake
g('grDepthBufferMode',2) 
seq=[]; raw=g
class W:
    def __call__(s,*a):
        n=len(T); r=raw(*a)
        if on[0]: seq.append((a[0],list(dict.fromkeys(x>>5 for x in T[n:]))))
        return r
    def __getattr__(s,n): return getattr(raw,n)
g=W()
def sim(kb):
    c=[[] for _ in range(128)]; miss=0; gp=0; tot=0
    def t(l):
        s=c[l&127]
        if l in s: s.remove(l); s.append(l); return 0
        s.append(l); 
        if len(s)>4: s.pop(0)
        return 1
    for nm,ls in seq:
        for i in range(kb*32//8 if nm!='grBufferSwap' else 0): t((1<<24)+gp%(kb*32 or 1)); gp+=1
        for l in ls: miss+=t(l)
    return miss/len(seq)
for nm,f in (('mesh',mesh),('loose',loose),('walls',walls)):
    f(); T.clear(); seq.clear(); on[0]=1; f(); on[0]=0
    d=[len(l) for n,l in seq if n.startswith('grDraw')]
    c=collections.Counter(l for n,l in ((n,x) for n,ls in seq for x in ls)); hot=[l for l,k in c.items() if k>=10]
    s=collections.Counter(l&127 for l in hot)
    print('%-6s lines a draw %.1f; hot %.1f KB over %.1f KB; fullest sets %s; misses a call with 0/4/8/12/16 KB of game: %s'%(nm,sum(d)/len(d),len(hot)/32,(max(hot)-min(hot))/32,sorted(s.values())[-3:],' '.join('%.2f'%sim(k) for k in (0,4,8,12,16))))
