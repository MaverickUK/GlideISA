#!/bin/sh
# WATCOM=/path/to/watcom ./build.sh: builds PCCHECK.COM and WINCHECK.EXE into prebuilt/
cd "$(dirname "$0")" && export WATCOM INCLUDE="$WATCOM/h:$WATCOM/h/nt" PATH="$WATCOM/binl64:$PATH"
INCLUDE="$WATCOM/h" wcl -q -mt -0 -os -bcl=com -fe=../../prebuilt/PCCHECK.COM pccheck.c && wcl386 -q -s -l=nt_win -bt=nt -fe=../../prebuilt/WINCHECK.EXE wincheck.c; rm -f ./*.o ./*.obj
