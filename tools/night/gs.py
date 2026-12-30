import struct,zlib,numpy as np
def png(path,a):
    a=np.clip(a,0,255).astype(np.uint8); h,w=a.shape[:2]; raw=b''.join(b'\0'+a[y].tobytes() for y in range(h)); c=lambda t,d:struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
    open(path,'wb').write(b'\x89PNG\r\n\x1a\n'+c(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2 if a.shape[2]==3 else 6,0,0,0))+c(b'IDAT',zlib.compress(raw,6))+c(b'IEND',b''))
s8=lambda v:v-256 if v>127 else v
def s(v,b): return v-(1<<b) if v>>(b-1) else v
def unpack(p,f):
    b=struct.pack('<%dI'%len(p),*p); i=0; seen=[(0,0,0)]; out=[]; tri=[]
    def pair(k,old):
        nonlocal i
        if k==0: return old
        a,c=s(old&0xffff,16),s(old>>16,16)
        if k==1: a+=s(b[i],8); c+=s(b[i+1],8); i+=2
        elif k==2: v=b[i]|b[i+1]<<8|b[i+2]<<16; i+=3; a+=s(v&0xfff,12); c+=s(v>>12,12)
        else: v=struct.unpack_from('<I',b,i)[0]; i+=4; return v
        return (a&0xffff)|(c&0xffff)<<16
    def lng(k,old):
        nonlocal i
        if k==0: return old
        if k==1: v=s(b[i]|b[i+1]<<8,16); i+=2
        elif k==2: v=s(b[i]|b[i+1]<<8|b[i+2]<<16,24); i+=3
        else: v=struct.unpack_from('<I',b,i)[0]; i+=4; return v
        return old+v&0xffffffff
    assert f==10
    while i<len(b) and b[i]:
        one=b[i]; i+=1; j=one>>6
        if not one>>4&3: now=len(seen)-b[i]; i+=1
        else:
            o=seen[-1]; xy=pair(one>>4&3,o[0]); w=lng(one>>2&3,o[1]); st=pair(one&3,o[2]); seen.append((xy,w,st)); now=len(seen)-1
        if j==2: tri=[tri[1],tri[2],now]
        elif j==3: tri=[tri[2],tri[0],now]      # corners: the edge 2-0, then this one
        elif j==1: tri=[tri[0],tri[1],now]
        else:
            if len(tri)==3: tri=[]
            tri.append(now)
        if len(tri)==3: out.append(tuple(tri))
    V=[(s(x&0xffff,16)/16,s(x>>16,16)/16,struct.unpack('<f',struct.pack('<I',w))[0],s(t&0xffff,16)/16,s(t>>16,16)/16) for x,w,t in seen]
    return V,out
def dims(f,l):
    z=256>>l; a=f>>16&7; return max(1,z>>(a-3) if a>3 else z),max(1,z>>(3-a) if a<3 else z)
class Stream:
    """Yields frames: a list of ('tri', V, tris, texkey) and ('lfb', x, y, w, h, rgba)."""
    def __init__(s_,path):
        d=open(path,'rb').read(); n=len(d)//4; s_.w=np.frombuffer(d[:n*4],'<u4'); s_.mem=np.zeros(8<<20,np.uint8); s_.keep=np.zeros(0x80000,'<u4'); s_.r=[0]*32; s_.tex={}; s_.stamp=0; s_.cache={}
    def texture(s_):
        a,f=s_.r[13],s_.r[14]; k=(a,f,s_.stamp)
        if k in s_.cache: return s_.cache[k]
        w,h=dims(f,f>>12&15); assert f>>8&15 and f&15==11,hex(f); t=s_.mem[a:a+w*h*2].view('<u2').reshape(h,w); key='%08x'%zlib.crc32(t.tobytes())+'_%dx%d'%(w,h); s_.tex.setdefault(key,t.copy()); s_.cache[k]=key; return key
    def frames(s_,only=None):
        w=s_.w; i=0; cur=[]; n=len(w); fr=0
        while i<n:
            h=int(w[i]); op=h>>24; l=h&0xffff; f=h>>16&255; p=w[i+1:i+1+l]; i+=1+l; want=only is None or fr in only
            if op==4:
                for k,v in enumerate(p): s_.r[f+k]=int(v)
            elif op==6: s_.mem[int(p[0]):int(p[0])+(l-1)*4]=p[1:].view(np.uint8); s_.stamp+=1; s_.cache.clear()
            elif op==14 and want: V,T=unpack([int(x) for x in p],f); cur.append(('tri',V,T,s_.texture(),s_.r[15]))
            elif op in(10,15):
                x,y,W,H=int(p[0])&0xffff,int(p[0])>>16,int(p[1])&0xffff,int(p[1])>>16; fm=int(p[2]); m=(W+1)//2*H
                if op==10:
                    if f&8: s_.keep[int(p[3]):int(p[3])+m]=p[4:4+m]; q=p[4:4+m]
                    else: q=p[3:3+m]
                else: q=s_.keep[int(p[3]):int(p[3])+m].copy()
                if want: cur.append(('lfb',x,y,W,H,q.view('<u2').reshape(H,(W+1)//2*2)[:,:W].copy(),fm,f))
            elif op==2:
                if want: yield fr,cur
                cur=[]; fr+=1
def rgb565(t): r,g,b=t>>11,t>>5&63,t&31; return np.stack([r<<3|r>>2,g<<2|g>>4,b<<3|b>>2],-1).astype(np.float32)
def rgb555(t): r,g,b=t>>10&31,t>>5&31,t&31; return np.stack([r<<3|r>>2,g<<3|g>>2,b<<3|b>>2],-1).astype(np.float32)
def coverage(V,t,W,H,ss=1):
    """Yields the pixels of one triangle and their 1/w, s/w... interpolated linearly on the screen."""
    P=[V[k] for k in t]; x=[p[0]*ss for p in P]; y=[p[1]*ss for p in P]; A=(x[1]-x[0])*(y[2]-y[0])-(x[2]-x[0])*(y[1]-y[0])
    if abs(A)<1e-6: return None
    x0,x1,y0,y1=max(0,int(min(x))),min(W*ss,int(max(x))+2),max(0,int(min(y))),min(H*ss,int(max(y))+2)
    if x0>=x1 or y0>=y1: return None
    X,Y=np.meshgrid(np.arange(x0,x1)+.5,np.arange(y0,y1)+.5); a=((x[1]-X)*(y[2]-Y)-(x[2]-X)*(y[1]-Y))/A; b=((x[2]-X)*(y[0]-Y)-(x[0]-X)*(y[2]-Y))/A; c=1-a-b; m=(a>=0)&(b>=0)&(c>=0)
    return X[m].astype(int),Y[m].astype(int),[a[m]*P[0][q]+b[m]*P[1][q]+c[m]*P[2][q] for q in(2,3,4)]
