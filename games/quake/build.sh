#!/bin/bash
# Builds two DOS programs from id's released source: QGLIDE.EXE (our Glide driver) and QSOFT.EXE (software, plain VGA).
#   WATCOM=/path/to/watcom ./build.sh [folder]        default folder: build
set -e; HERE=$(cd "$(dirname "$0")" && pwd); OUT=${1:-$HERE/build}; LOADER=$HERE/../../driver/dos/tests/dosbox
export PATH=$WATCOM/binl64:$PATH INCLUDE=$WATCOM/h
mkdir -p "$OUT/src" "$OUT/gl" "$OUT/soft"
[ -d "$OUT/id" ] || git clone -q --depth 1 https://github.com/id-Software/Quake "$OUT/id"
cp "$OUT"/id/WinQuake/*.{c,h} "$OUT"/id/WinQuake/progdefs.q* "$OUT/src/"; cp -r "$HERE/../../driver/opengl/"* "$HERE"/src/* "$LOADER"/loadovl.* "$OUT/src/"
cd "$OUT/src"; sed -i 's/#if defined __i386__ .*/#if 0/' quakedef.h                 # the C code, not the assembly
sed -i 's#for (s2 = s ; \*s2 \&\& \*s2 != ./. ; s2--)#for (s2 = s ; s2 >= in \&\& *s2 != 47 ; s2--)#' common.c; grep -q 's2 >= in' common.c   # read before the start of the name
# Whole walls, monsters and particles in one call (driver/opengl/quick.h). If one of these no longer finds its place, the build stops.
at() { grep -q "$2" "$1" || { echo "$1 has no: $2"; exit 1; }; }
at gl_model.h 'int[[:space:]]*flags;.*for SURF_UNDERWATER'; sed -i 's/^\(.*int[[:space:]]*flags;\)\(.*for SURF_UNDERWATER.*\)/\1 unsigned pi_nr;\2/' gl_model.h
at gl_rsurf.c 'glBegin(GL_POLYGON);'; sed -i 's/glBegin(GL_POLYGON);/if (mgl_wall (p->verts[0], p->numverts, \&p->pi_nr)) return; &/' gl_rsurf.c
at gl_rsurf.c 'glBegin (GL_TRIANGLE_FAN);'; sed -i 's/glBegin (GL_TRIANGLE_FAN);/if (mgl_wave (p->verts[0], p->numverts, \&p->pi_nr, realtime)) return; &/' gl_rsurf.c       # under water
for w in Water Sky; do sed -n "/^void Emit${w}Polys/,/^}/p" gl_warp.c | grep -q 'glBegin (GL_POLYGON);' || { echo "gl_warp.c has no Emit${w}Polys"; exit 1; }; done
sed -i -e '/^void EmitWaterPolys/,/^}/s/glBegin (GL_POLYGON);/if (mgl_water (p->verts[0], p->numverts, \&p->pi_nr, realtime)) continue; &/' \
    -e '/^void EmitSkyPolys/,/^}/s/glBegin (GL_POLYGON);/if (mgl_sky (p->verts[0], p->numverts, \&p->pi_nr, r_origin, speedscale)) continue; &/' -e '1i #include "quick.h"' gl_warp.c
at gl_rmain.c 'order = (int \*)((byte \*)paliashdr + paliashdr->commands);'
sed -i '0,/order = (int \*)((byte \*)paliashdr + paliashdr->commands);/s//&\n\tif (mgl_pose (order, verts->v, paliashdr->poseverts, shadedots, shadelight)) return;/' gl_rmain.c
at r_part.c 'VectorScale (vright, 1.5, right);'; at r_part.c 'glColor3ubv ((byte \*)&d_8to24table\[(int)p->color\]);'; at r_part.c 'glVertex3f (p->org\[0\] + right\[0\]\*scale'
sed -i -e 's/VectorScale (vright, 1.5, right);/& mgl_sparks (up, right);/' -e 's/glColor3ubv ((byte \*)&d_8to24table\[(int)p->color\]);/if (!mgl_spark (p->org, scale, (byte *)\&d_8to24table[(int)p->color])) { &/' -e 's/glVertex3f (p->org\[0\] + right\[0\]\*scale.*/& }/' r_part.c
for f in gl_rsurf.c gl_rmain.c r_part.c; do sed -i '1i #include "quick.h"' $f; done
COMMON="cl_demo cl_input cl_main cl_parse cl_tent chase cmd common console crc cvar host host_cmd keys menu mathlib net_loop net_main net_vcr net_none pr_cmds pr_edict pr_exec sbar sv_main sv_phys sv_move sv_user zone view wad world cd_null snd_null in_mouse sys_port"
GL="gl_draw gl_mesh gl_model gl_refrag gl_rlight gl_rmain gl_rmisc gl_rsurf gl_screen gl_warp r_part minigl vid_glide loadovl"
SOFT="draw d_edge d_fill d_init d_modech d_part d_polyse d_scan d_sky d_sprite d_surf d_vars d_zpoint model nonintel r_aclip r_alias r_bsp r_light r_draw r_efrag r_edge r_misc r_main r_sky r_sprite r_surf r_part r_vars screen vid_soft"
CC="wcc386 -zq -bt=dos -mf -5s -fp5 -fpi87 -otexl+ -s -ei -j -w0 -i=. -i=GL -i=$HERE/../../driver/dos/src -i=$HERE/../../pi/src"
for f in $COMMON $GL; do $CC -dGLQUAKE -fo="$OUT/gl/$f.obj" $f.c; done
for f in $COMMON $SOFT; do $CC -fo="$OUT/soft/$f.obj" $f.c; done
cd "$OUT"
# GLQuake recolours the player on the stack, which takes 512 KB.
wlink option quiet disable 1027 option stack=1m sys dos4g name QGLIDE.EXE $(for f in $COMMON $GL; do echo file gl/$f.obj; done)
wlink option quiet disable 1027 option stack=256k sys dos4g name QSOFT.EXE $(for f in $COMMON $SOFT; do echo file soft/$f.obj; done)
cp "$WATCOM/binw/dos4gw.exe" DOS4GW.EXE; ls -la *.EXE
