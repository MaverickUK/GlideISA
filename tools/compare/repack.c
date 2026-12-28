// repack OLD.gs NEW.gs: sends a recording's triangles through the driver's packing code again. For checking a change to it:
//   gcc -O2 -w -I../../driver/dos/src -I../../pi/src -I../../firmware/src -o repack repack.c -lm
//   ./repack OLD.gs NEW.gs && ./streams OLD.gs NEW.gs         must say "exactly the same"
//   valgrind --tool=callgrind ./repack OLD.gs /dev/null       instructions; build with -m32 -march=pentium for a fairer count
// Only recordings with TRIS and TRIS2 (made before 0.4) are sent again; packed ones pass through.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw.c"
settings_t settings={0,0,0,20,0,2}; static u32 st[4096],pos;static FILE*O;
static void fl(void){fwrite(st,4,pos,O);pos=0;}
u32*cmd_begin(int op,int f,u32 n){if(pos>1024)fl();u32*p=st+pos;p[0]=(u32)GS_HDR(op,f,n);pos+=n+1;return p+1;} void stage_trim(u32*e){pos=e-st;} void tex_flush(void){}
int main(int c,char**v){FILE*f=fopen(v[1],"rb");fseek(f,0,2);long n=ftell(f)/4;rewind(f);u32*d=malloc(n*4);n=fread(d,4,n,f);O=fopen(v[2],"wb");
 for(long i=0;i<n;){u32 h=d[i];if(!h){i++;continue;}int len=h&65535,op=h>>24,a=h>>16&255;u32*p=d+i+1;
  if((op==5||op==13)&&(a&0xe0)<=0x20){int two=op==13,sz=1+(a&1)+!!(a&2)+!!(a&4)+!!(a&8)+2*!!(a&16);if(two)sz+=a&16?2:1;int k=len/sz,t=a&32?k-2:k/3;
   if(a&32){static u32 F[70000];memcpy(F,p,k*sz*4);add_fan(F,k,sz,(a&31)|(two?NEED_ST1:0));}else for(int q=0;q<t;q++)add_triangle(p+(a&32?0:q*3)*sz,p+(a&32?q+1:q*3+1)*sz,p+(a&32?q+2:q*3+2)*sz,sz,(a&31)|(two?NEED_ST1:0));}
  else{prim_close();fl();fwrite(d+i,4,len+1,O);}
  i+=len+1;}
 prim_close();fl();fclose(O);}
