#!/bin/bash
# play.sh [GAME] [--direct]: a DOS game in DOSBox on this computer, drawn by the real Pi. README.md says how to build DOSBox and what goes where.
#   GAME      a folder in build/games. quake and gta start by themselves, others stop at the DOS prompt
#   --direct  the stream goes to the Pi over the network, not through the BB48R and the wires
cd "$(dirname "$0")/build" || exit 1; game=quake; direct=; PI=${PI:-glidezero.local}; PORT=${PORT:-7300}
for a in "$@"; do case $a in --direct) direct=1;; -*) sed -n 2,4p ../play.sh | cut -c3-; exit 2;; *) game=$a;; esac; done
up=$(echo "$game" | tr a-z A-Z); [ -d "games/$up" ] || { echo "There is no build/games/$up"; ls games; exit 1; }
case $up in QUAKE) run=("cd quake" "qglide -mem 24 ${QUAKE:-}");; GTA) run=("cd gta\\gtados" "demofx");; *) run=("cd $up");; esac
printf '[sdl]\noutput=surface\nautolock=true\n[dosbox]\nmemsize=63\n[cpu]\ncore=dynamic\ncycles=max\n' > play.conf
c=(-c "mount c \"$PWD/games\"" -c "c:"); for r in "${run[@]}"; do c+=(-c "$r"); done; export GLIDEISA_VIEW=$PI:$PORT
if [ -n "$direct" ]; then
    # needs a way in to the Pi. SSH="ssh -F file name" for one that needs settings
    f=$(mktemp -u); mkfifo "$f"; ssh=${SSH:-ssh $PI}; trap 'rm -f "$f"; $ssh "sudo pkill -x glide_pi; sudo systemctl start glide_pi"' EXIT
    $ssh "sudo systemctl stop glide_pi; LD_LIBRARY_PATH=/opt/glide/lib \${GLIDE_PI:-glide_pi} --play - --offscreen --view $PORT" < "$f" & GLIDEISA_STREAM=$f ./dosbox -conf play.conf "${c[@]}"
else GLIDEISA_USB=${BB48R:-auto} ./dosbox -conf play.conf "${c[@]}"; fi
