#!/bin/bash
# play.sh [GAME] [--direct] [--tour]: a DOS game in DOSBox on this computer, drawn by the real Pi. README.md says how to build DOSBox and what goes where.
#   GAME      a folder in build/games. quake, gta, tomb (tomb.py makes it) and blood start by themselves, others stop at the DOS prompt
#   --direct  the stream goes to the Pi over the network, not through the BB48R and the wires
#   --tour    once the 3D has started, shows the Pi's picture settings one after the other, 6 seconds each
cd "$(dirname "$0")/build" || exit 1; game=quake; direct=; tour=; PI=${PI:-glidezero.local}; PORT=${PORT:-7300}
for a in "$@"; do case $a in --direct) direct=1;; --tour) tour=1;; -*) sed -n 2,5p ../play.sh | cut -c3-; exit 2;; *) game=$a;; esac; done
up=$(echo "$game" | tr a-z A-Z); [ -d "games/$up" ] || { echo "There is no build/games/$up"; ls games; exit 1; }
case $up in QUAKE) run=("cd quake" "qglide -mem 24 ${QUAKE:-}");; GTA) run=("cd gta\\gtados" "demofx");; TOMB) run=("mount d \"$PWD/games/TOMB\" -t cdrom" "cd tomb" "tomb");; BLOOD) run=("imgmount d \"$PWD/games/BLOOD/data.cue\" -t iso" "cd blood" "go");; *) run=("cd $up");; esac
# not cycles=max: DOSBox takes waiting for the card for overload, and turns itself down for good
printf '[sdl]\noutput=surface\nautolock=true\n[dosbox]\nmemsize=63\n[cpu]\ncore=dynamic\ncycles=%s\n' "${CYCLES:-fixed 200000}" > play.conf
c=(-c "mount c \"$PWD/games\"" -c "c:"); for r in "${run[@]}"; do c+=(-c "$r"); done; export GLIDEISA_VIEW=$PI:$PORT
[ -z "$tour" ] || { ../tour.py "$PI" ${EACH:-6} & t=$!; trap 'kill $t 2>/dev/null' EXIT; }
if [ -n "$direct" ]; then
    # needs a way in to the Pi. SSH="ssh -F file name" for one that needs settings
    f=$(mktemp -u); mkfifo "$f"; ssh=${SSH:-ssh $PI}; trap 'kill $t 2>/dev/null; rm -f "$f"; $ssh "sudo pkill -x glide_pi; sudo systemctl start glide_pi"' EXIT
    $ssh "sudo systemctl stop glide_pi; sudo LD_LIBRARY_PATH=/opt/glide/lib \${GLIDE_PI:-/usr/local/bin/glide_pi} --play - --view $PORT --web 8080" < "$f" & GLIDEISA_STREAM=$f ./dosbox -conf play.conf "${c[@]}"
else
    # other devices may have a serial port too: on a Mac, look for the BB48R's own name
    [ -n "$BB48R" ] || ! command -v ioreg >/dev/null || { BB48R=$(ioreg -r -n Pico -l | sed -n 's/.*"IOCalloutDevice" = "\(.*\)"/\1/p' | head -1); [ -n "$BB48R" ] || { echo "No BB48R on USB"; exit 1; }; }
    GLIDEISA_USB=${BB48R:-auto} ./dosbox -conf play.conf "${c[@]}"
fi
