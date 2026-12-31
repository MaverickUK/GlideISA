// gcc -O2 -w -o kinds kinds.c
/* kinds FILE [FROM TO [EVERY]]: bytes a frame by kind between two frames, and how much of the textures was sent before, byte for byte */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
typedef uint32_t u; typedef uint64_t U;
static U seen[1<<20]; static struct{U h;int at;} dummy;
static int put(U h){u i=h*11400714819323198485ull>>44;while(seen[i]&&seen[i]!=h)i=i+1&0xfffff;if(seen[i])return 1;seen[i]=h;return 0;}
int main(int c,char**v){FILE*f=fopen(v[1],"rb");fseek(f,0,2);long n=ftell(f)/4;rewind(f);u*d=malloc(n*4+400000);n=fread(d,4,n,f);long A=c>2?atol(v[2]):0,B=c>3?atol(v[3]):1<<30;long fr=0,step=c>4?atol(v[4]):0;double b[32]={0},w[32]={0},again=0,tex=0,wagain=0,cnt=0,cmds[32]={0};
 double peak=0,cur=0;static double all[1000000];
 for(long i=0;i<n;){u h=d[i];int op=h>>24&31,l=h?h&65535:0;double z=4*(l+1);if(h&&op==6&&i+l<n){U x=1469598103934665603ull;for(int k=2;k<=l;k++)x=(x^d[i+k])*1099511628211ull;x^=l;if(!x)x=1;int s=put(x);if(fr>=A&&fr<B){tex+=z;if(s)again+=z;}wagain+=s?z:0;}
  if(fr>=A&&fr<B){b[op]+=z;cmds[op]++;cur+=z;}w[op]+=z;
  i+=l+1;if(h&&op==2){if(fr>=A&&fr<B)all[(int)cnt++]=cur;cur=0;fr++;if(step&&fr%step==0){double t=0;for(int k=0;k<32;k++)t+=w[k];printf("%6ld: %6.1f KB:",fr,t/step/1024);for(int k=0;k<32;k++)if(w[k]/step>200)printf(" %x=%.1f",k,w[k]/step/1024);printf(" again=%.1f\n",wagain/step/1024);memset(w,0,sizeof w);wagain=0;}}}
 printf("%ld frames in all, %.0f counted\n",fr,cnt);double t=0;static const char*nm[32]={[2]="swap",[3]="clear",[4]="state",[5]="triangles",[6]="texture memory",[7]="palette",[9]="fog table",[10]="screen writes",[13]="triangles, two textures",[14]="packed triangles",[15]="screen writes again",[17]="palette again",[18]="copy"};
 for(int k=0;k<32;k++)t+=b[k];for(int k=0;k<32;k++)if(b[k]/cnt>20)printf("  %-24s %7.1f KB  %4.1f%%  %5.0f a frame\n",nm[k]?nm[k]:"?",b[k]/cnt/1024,100*b[k]/t,cmds[k]/cnt);printf("  all %.1f KB; textures sent before: %.0f%% of texture bytes\n",t/cnt/1024,tex?100*again/tex:0);return 0;}
