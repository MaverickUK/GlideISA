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
