/* Replaces main.c of nostalgic-glide-demo: loads our OVL, then runs the demo. */
#include <stdio.h>
#include "sys.h"
#include "math3d.h"
#include "bumpmain.h"
#include "loadovl.h"
extern char *_cdecl stub_names[]; extern void *_cdecl stub_ptrs[];
int main() { int i, r; ovl_load("GLIDE2X.OVL"); for (i = 0; stub_names[i]; i++) stub_ptrs[i] = ovl_proc(stub_names[i]);
  printf("OVL loaded, %d calls connected\n", i); compute_lookup_tables(); clock_init(); r = do_bump_mapping(); clock_shutdown(); printf("finished, result %d\n", r); return r != 1; }
