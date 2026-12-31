// gcc -O2 -w -o streams streams.c
/* streams A.gs [B.gs]: bytes per frame by kind, and whether the two hold exactly the same triangles in the same order. Own decoder, not the renderer's. 1/w counts as the same if it rounds to the same GS_K_STEPS.
 * Triangles in the GS_K_FROMW form are counted in the bytes but not compared, as their 1/z is not exactly the game's: compare pictures instead. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef uint32_t u;
typedef struct{u*d;long n;u*h;long fr,cap;double*b;long tris;long*ft;}S;
static int cmpv(const void*a,const void*b){return memcmp(a,b,40);}
static uint64_t hv(u t[3][10]){for(int i=0;i<3;i++){u f=t[i][9];int w=1+(f&1);if((f&2)&&!(f&16)){t[i][w]=(t[i][w]+512)>>10;}}qsort(t,3,40,cmpv);uint64_t x=1469598103934665603ull;for(int i=0;i<3;i++)for(int k=0;k<10;k++){x^=t[i][k];x*=1099511628211ull;x^=x>>29;}return x;}
static void load(S*s,const char*fn,uint64_t**H,long*nh){FILE*f=fopen(fn,"rb");fseek(f,0,2);long n=ftell(f)/4;rewind(f);u*d=malloc(n*4+64);n=fread(d,4,n,f);fclose(f);
 long cap=1<<20;uint64_t*o=malloc(cap*8);long m=0;s->b=calloc(200000,8*4);s->fr=0;
 for(long i=0;i<n;){u h=d[i];if(!h){i++;continue;}int len=h&65535,op=h>>24,fl=h>>16&255;u*p=d+i+1;double*b=s->b+s->fr*4;b[op==5||op==13||op==14?0:op==4?1:op==6||op==7?2:3]+=4*(len+1);i+=len+1;
  if(m+140000>cap){cap*=2;o=realloc(o,cap*8);} 
  if(op==2)s->fr++;
  if((op==5||op==13)&&(fl&0xe0)<=0x20){int two=op==13,sz=1+(fl&1)+!!(fl&2)+!!(fl&4)+!!(fl&8)+2*!!(fl&16);if(two)sz+=fl&16?2:1;int k=len/sz,t=fl&32?k-2:k/3;
   for(int q=0;q<t;q++){u T[3][10]={{0}};int id[3]={fl&32?0:q*3,fl&32?q+1:q*3+1,fl&32?q+2:q*3+2};for(int e=0;e<3;e++){memcpy(T[e],p+id[e]*sz,sz*4);T[e][9]=(fl&31)|two<<5;}o[m++]=hv(T);}}
  if(op==14&&(fl&0x18)!=0x18){uint8_t*c=(uint8_t*)p,*E=c+len*4;int two=fl>>5&1,own=fl>>6&1,stp=fl>>7&1;u A[256][10]={{0}},L[3][10]={{0}};int na=0,cr=0;
#define SX(v,b) ((int32_t)((u)(v)<<(32-(b)))>>(32-(b)))
#define PAIR(code,old) ({u r_=0,OO=old;int x=0,y=0;if(code==1){x=(int8_t)c[0];y=(int8_t)c[1];c+=2;}if(code==2){u w=c[0]|c[1]<<8|c[2]<<16;x=SX(w,12);y=SX(w>>12,12);c+=3;}if(code==3){memcpy(&r_,c,4);c+=4;}else r_=(u)(uint16_t)((OO&65535)+x)|(u)(uint16_t)((OO>>16)+y)<<16;r_;})
#define LONG(code,old) ({u r_,OO=old;if(code==3){memcpy(&r_,c,4);c+=4;}else if(code==2){r_=OO+SX(c[0]|c[1]<<8|c[2]<<16,24);c+=3;}else if(code==1){r_=OO+SX(c[0]|c[1]<<8,16);c+=2;}else r_=OO;r_;})
#define STEP(code,old) ({u r_,OO=old;if(code==3){r_=(u)(c[0]|c[1]<<8|c[2]<<16)<<10;c+=3;}else if(code==2){r_=OO+((u)SX(c[0]|c[1]<<8,16)<<10);c+=2;}else if(code==1){r_=OO+((u)(int8_t)c[0]<<10);c++;}else r_=OO;r_;})
   while(c<E&&*c){int a=*c++,j=a>>6;u v[10]={0};if(!(a&0x30)){int back=*c++;memcpy(v,A[na-back],40);}else{int k=(fl&5)||two||own?*c++:0,w=1;u*O=na?A[na-1]:v;u Z[10]={0};if(!na)O=Z;
     v[0]=PAIR((a>>4&3),O[0]);if(fl&1){int q=k&3;u P=O[w];v[w]=q==0?P:q==1?(P&0xff000000)|c[0]*0x10101u:q==2?(P&0xff000000)|c[0]|c[1]<<8|c[2]<<16:(u)(c[0]|c[1]<<8|c[2]<<16)|(u)c[3]<<24;c+=q==0?0:q==1?1:q==2?3:4;w++;}
     if(fl&2){v[w]=stp?STEP((a>>2&3),O[w]):LONG((a>>2&3),O[w]);w++;}if(fl&4){v[w]=LONG((k>>2&3),O[w]);w++;}if(own){v[w]=stp?STEP((k>>6&3),O[w]):LONG((k>>6&3),O[w]);w++;}if(fl&8){v[w]=PAIR((a&3),O[w]);w++;if(two){v[w]=PAIR((k>>4&3),O[w]);w++;}}
     if(fl&16)for(int q=0;q<(two?4:2);q++){memcpy(&v[w++],c,4);c+=4;}
     v[9]=(fl&31)|two<<5;memcpy(A[na++],v,40);}
    if(j){if(j==2){memcpy(L[0],L[1],40);memcpy(L[1],L[2],40);}if(j==3){memcpy(L[1],L[0],40);memcpy(L[0],L[2],40);}memcpy(L[2],v,40);}else{if(cr==3)cr=0;memcpy(L[cr++],v,40);}
    if(cr==3){u T[3][10];memcpy(T,L,120);o[m++]=hv(T);}}}}
 *H=o;*nh=m;free(d);}
static int cd(const void*a,const void*b){double x=*(double*)a-*(double*)b;return x<0?-1:x>0;}
int main(int c,char**v){S s;uint64_t*H[2];long n[2];for(int k=0;k<2&&k+1<c;k++){load(&s,v[k+1],&H[k],&n[k]);long sk=s.fr>40?20:0,m=s.fr-sk;double*x=malloc(m*8);printf("%s: %ld frames, %ld triangles a frame; KB a frame, median / busiest tenth:",v[k+1],s.fr,n[k]/(s.fr?s.fr:1));
  const char*nm[]={"triangles","state","textures","other","TOTAL"};double sum=0;for(int q=0;q<5;q++){for(long i=0;i<m;i++){double*b=s.b+(i+sk)*4;x[i]=(q<4?b[q]:b[0]+b[1]+b[2]+b[3])/1024;if(q==4)sum+=x[i];}qsort(x,m,8,cd);printf(" %s %.1f/%.1f",nm[q],x[m/2],x[m*9/10]);}printf("; 3 MB/s = %.1f fps average\n",3e6/1024*m/sum);}
 if(c>2){long i=0;while(i<n[0]&&i<n[1]&&H[0][i]==H[1][i])i++;printf(n[0]==n[1]&&i==n[0]?"all %ld triangles exactly the same\n":"DIFFERENT from triangle %ld",i);if(i<n[0]||n[0]!=n[1])printf(" of %ld and %ld\n",n[0],n[1]);}
}
