#!/bin/bash
# first_run.sh [SCENES]: everything a bare Pi can tell us before the card arrives, written to glide_report.txt.
# SCENES is a folder of recorded games (*.gs). With a monitor on, add --show to watch them, round and round, after the tests.
cd "$(dirname "$0")/.."; show=; [ "$1" = --show ] && { show=1; shift; }; S=${1:-scenes}; [ "$2" = --show ] && show=1; R=glide_report.txt
play() {      # the last line of the faster of two runs: they are short, and anything else the Pi does in between slows one down
    for i in 1 2; do timeout 90 ./glide_pi --play "$@" --offscreen 2>&1; done | awk '/MESA: error/ && !bad { bad = $0 } / frames\/s/ { split($0, p, ": "); if (p[2] + 0 > most) { most = p[2] + 0; best = $0 } } { last = $0 } END { print bad ? bad : best ? best : last }'
}
{
    echo "Glide ISA, first run on a bare Pi, $(date '+%F %H:%M')"
    [ -r /proc/device-tree/model ] && tr -d '\0' < /proc/device-tree/model && echo; uname -srm; . /etc/os-release 2>/dev/null; echo "$PRETTY_NAME"
    echo; echo "-- Can it read the card's pins fast enough? ISA brings 3 to 4 MB/s, so this must be well above 4."; sudo ./glide_pi --link-speed 2>&1
    echo; echo "-- The GPU. It must name VC4, not llvmpipe."; ./glide_pi --bench 2>&1
    echo; echo "-- What each picture setting costs. A whole picture has to fit in 16.7 ms for 60 a second. \"4 samples\" must not say it is missing."; ./glide_pi --looks 2>&1
    echo; echo "-- Recorded games, as fast as it goes. The card itself cannot bring more than about 3000 KB a second."
    for f in "$S"/*.gs; do [ -f "$f" ] && printf '%-28s %s\n' "$(basename "$f" .gs)" "$(play "$f")"; done
    echo; echo "-- The experiments, on each recording: what they cost. No line may say \"MESA: error\": then something is not drawn."
    for f in "$S"/*.gs; do [ -f "$f" ] && for l in BUMP=2 DETAIL=2 AO=2 BUMP=2,DETAIL=2,AO=2 BETWEEN=1; do
        printf '%-28s %-24s %s\n' "$(basename "$f" .gs)" "$l" "$(play "$f" --lab $l)"; done; done
    echo; echo "-- Heat and power (throttled=0x0 is good)"; vcgencmd measure_temp 2>/dev/null; vcgencmd get_throttled 2>/dev/null
} | tee "$R"
echo; echo "Saved as $PWD/$R"
[ "$show" ] && { echo "Showing the games. Ctrl-C stops."; trap 'exit 0' INT; while :; do for f in "$S"/*.gs; do basename "$f" .gs; ./glide_pi --play "$f" || exit 1; done; done; }
