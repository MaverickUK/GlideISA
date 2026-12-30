import sys; sys.path.insert(0,__file__.rsplit('/',1)[0])
from gs import *
W,H=512,384
def body(t):
    """The solid part of a sprite, without mirrors or an open door: columns that are solid for a good part of the length. Texels: x0,x1,y0,y1"""
    on=t>>15==1; return on
def draw(q,c,ss=2):
    """albedo, height above the street (0 = street), what each pixel is (0 world, 1 car, 2 other sprite, 3 text), car number, cars, tiles"""
    w_,h_=W*ss,H*ss; alb=np.zeros((h_,w_,3),np.float32); z=np.zeros((h_,w_),np.float32); what=np.zeros((h_,w_),np.uint8); num=np.zeros((h_,w_),np.int16)-1; cars=[]; tiles=[]; pic=np.zeros((h_,w_),np.int16); names=[]
    for k in c:
        if k[0]=='tri':
            _,V,T,key,mode=k; t=q.tex[key]; h,w=t.shape; sc=256/max(w,h); col=rgb555(t); flat=V[1][2]>.9; kind=0
            if key not in names: names.append(key)
            if flat:
                s_=[p[3]/sc for p in V[1:]]; t_=[p[4]/sc for p in V[1:]]; on=t[:max(1,round(max(t_))),:max(1,round(max(s_)))]>>15==1; kind=2
                cc=np.where(on.sum(0)>on.shape[0]*.55)[0]; rr=np.where(on.any(1))[0]
                if len(cc) and len(rr) and w>=64: 
                    bw,bh=cc[-1]-cc[0]+1,rr[-1]-rr[0]+1
                    if bh>=50 and 20<=bw<=46:
                        kind=1; P=V[1:]; A=np.array([[p[3]/sc,p[4]/sc,1] for p in P]); M,_,rk,_=np.linalg.lstsq(A,np.array([[p[0],p[1]] for p in P]),rcond=None)
                        f=lambda a,b:np.array([a,b,1])@M; m=(cc[0]+cc[-1]+1)/2
                        if rk==3: cars.append(dict(key=key,front=f(m,rr[-1]),back=f(m,rr[0]),left=f(cc[0]+.5,rr[-1]),right=f(cc[-1]+.5,rr[-1]),bl=f(cc[0]+.5,rr[0]),br=f(cc[-1]+.5,rr[0])))
                        else: kind=2
            else: tiles.append((key,V,T))
            for tr in T:
                g=coverage(V,tr,W,H,ss)
                if g is None: continue
                x,y,_=g; P=[V[n] for n in tr]
                X=x+.5; Y=y+.5; px=[p[0]*ss for p in P]; py=[p[1]*ss for p in P]; A=(px[1]-px[0])*(py[2]-py[0])-(px[2]-px[0])*(py[1]-py[0])
                a=((px[1]-X)*(py[2]-Y)-(px[2]-X)*(py[1]-Y))/A; b=((px[2]-X)*(py[0]-Y)-(px[0]-X)*(py[2]-Y))/A; e=1-a-b
                ow=a*P[0][2]+b*P[1][2]+e*P[2][2]; u=(a*P[0][3]*P[0][2]+b*P[1][3]*P[1][2]+e*P[2][3]*P[2][2])/ow/sc; v=(a*P[0][4]*P[0][2]+b*P[1][4]*P[1][2]+e*P[2][4]*P[2][2])/ow/sc
                on=t[np.floor(v).astype(int)%h,np.floor(u).astype(int)%w]>>15==1
                u0=u-.5; v0=v-.5; i=np.floor(u0).astype(int); j=np.floor(v0).astype(int); fu=(u0-i)[:,None]; fv=(v0-j)[:,None]
                A4=[(j,i,(1-fu)*(1-fv)),(j,i+1,fu*(1-fv)),(j+1,i,(1-fu)*fv),(j+1,i+1,fu*fv)]; cs=0; ws=1e-6
                for jj,ii,wt in A4: o=(t[jj%h,ii%w]>>15)[:,None]*wt; cs=cs+col[jj%h,ii%w]*o; ws=ws+o
                cs=cs/ws; alb[y[on],x[on]]=cs[on]; what[y[on],x[on]]=kind; pic[y[on],x[on]]=names.index(key)
                if kind==1: num[y[on],x[on]]=len(cars)-1
                if not flat: z[y[on],x[on]]=320-1/ow[on]
        else:
            _,x,y,w,h,px,fm,f=k; m=px!=fm>>16 if f&4 else np.ones_like(px,bool); w=min(w,W-x); h=min(h,H-y); m=m[:h,:w].repeat(ss,0).repeat(ss,1); cc=(rgb565 if fm&3==0 else rgb555)(px[:h,:w]).repeat(ss,0).repeat(ss,1)
            sl=(slice(y*ss,(y+h)*ss),slice(x*ss,(x+w)*ss)); alb[sl][m]=cc[m]; what[sl][m]=3
    return dict(alb=alb,z=z,what=what,num=num,cars=cars,tiles=tiles,pic=pic,names=names,ss=ss)
