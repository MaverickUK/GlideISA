"""How many instructions the real GLIDE2X.OVL runs for each triangle, on an emulated 386: python3 driver/dos/tests/count.py, from the top folder,
after building the OVL. Names are the nearest public ones, so prim_close stands for all of the packing and to_argb for encoding vertices."""
import sys,struct,random,re,collections
src=open('driver/dos/tests/test_ovl.py').read().split("\novl = Ovl(")[0].replace("OVL, SO = sys.argv[1:3]","OVL='driver/dos/build/GLIDE2X.OVL'").replace("__file__","'driver/dos/tests/test_ovl.py'")
exec(src)
from unicorn import UC_HOOK_CODE
o=Ovl(OVL,{'GLIDEISA.CFG':bytearray(b'port=320\n')}); n=[0]; cnt=collections.Counter()
def h(u,a,s,d): n[0]+=1; cnt[a]+=1
o.u.hook_add(UC_HOOK_CODE,h)
g=o; g('grGlideInit'); g('grSstSelect',0); g('grSstWinOpen',0,7,0,0,0,2,1)
g('guColorCombineFunction',4); g.put(0x40000,bytes(random.Random(1).getrandbits(8) for _ in range(65536)))
t=g.texinfo((2,2,3,10)); g('grTexDownloadMipMap',0,0,3,t); g('grTexSource',0,0,3,t); g('grDepthBufferMode',1); g('grDepthMask',1)
def V(at,x,y,w,s,tt): g.put(at,struct.pack('<15f',x,y,0,200,180,60,65535/w,255,1/w,s/w,tt/w,1/w,0,0,0))
def meas(name,f,tri):
    f(); g('grBufferSwap',1); a=n[0]; b=len(g.stream); cnt.clear(); f(); print(name,'instructions a triangle',round((n[0]-a)/tri),'bytes',round((len(g.stream)-b)/tri,1))
    syms=[]
    for l in open('driver/dos/build/GLIDE2X.MAP'):
        m=re.match(r'^(\d{4}):([0-9a-f]{8})[*+s ]*\s+(\S+)',l)
        if m: syms.append((o.obj[int(m[1])-1][0]+int(m[2],16),m[3]))
    syms.sort(); import bisect; K=[s[0] for s in syms]; c=collections.Counter()
    for a_,k in cnt.items(): c[syms[bisect.bisect(K,a_)-1][1]]+=k
    print('   ',[(k,round(v/tri)) for k,v in c.most_common(9)])
def mesh():
    r=random.Random(3)
    for m in range(12):
        N=6; ox=r.uniform(50,400); oy=r.uniform(50,300)
        for i in range(N*N): V(0x10000+60*i,ox+i%N*17+r.uniform(-3,3),oy+i//N*15+r.uniform(-3,3),r.uniform(20,40),i%N*40.,i//N*40.)
        p=lambda i:0x10000+60*i
        for j in range(N-1):
            for i in range(N-1):
                a=j*N+i; g('grDrawTriangle',p(a),p(a+1),p(a+N)); g('grDrawTriangle',p(a+1),p(a+N+1),p(a+N))
meas('joined mesh',mesh,600)
def loose():
    r=random.Random(4)
    for m in range(400):
        x,y=r.uniform(50,500),r.uniform(50,400)
        for i in range(3): V(0x10000+60*i,x+r.uniform(-40,40),y+r.uniform(-40,40),r.uniform(5,40),r.uniform(0,255),r.uniform(0,255))
        g('grDrawTriangle',0x10000,0x10000+60,0x10000+120)
meas('loose triangles',loose,400)
