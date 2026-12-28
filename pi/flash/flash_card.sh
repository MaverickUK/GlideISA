#!/bin/bash
# Loads firmware into the card's RP2354B from the Pi that sits on it. See the README beside this file.
set -u
here=$(cd "$(dirname "$0")" && pwd); tool=${GLIDE_OPENOCD:-/opt/glide-openocd}; commit=3c89be3cfd206b7cc95b8e6565812b918619a059
cfg=${GLIDE_SWD_CFG:-$here/swd.cfg}; file=$here/../../prebuilt/glide_isa.uf2; yes=; what=flash
say() { echo "$*" >&2; }
die() { say "$*"; exit 1; }
usage() { cat <<'T'
sudo ./flash_card.sh [FILE.uf2]   load firmware (default: prebuilt/glide_isa.uf2)
sudo ./flash_card.sh --check      only look whether the chip answers. Restarts it, changes nothing
sudo ./flash_card.sh --setup      build the programmer. Once, needs the internet
  -y   do not ask
T
}
for a in "$@"; do case $a in
    --setup) what=setup;; --check) what=check;; -y) yes=1;; -h|--help) usage; exit 0;;
    -*) usage >&2; exit 2;; *) file=$a;; esac; done
[ "$(id -u)" = 0 ] || [ -n "${GLIDE_TEST:-}" ] || die "Run it with sudo."

if [ $what = setup ]; then
    set -e
    apt-get install -y git build-essential automake autoconf libtool pkg-config python3
    src=$(mktemp -d /var/tmp/glide-openocd.XXXX); trap 'rm -rf "$src"' EXIT        # not /tmp, which may be memory
    cd "$src"; git init -q; git remote add origin https://github.com/raspberrypi/openocd.git
    git fetch -q --depth 1 origin $commit; git checkout -q FETCH_HEAD; git submodule update --init --depth 1 jimtcl
    ./bootstrap nosubmodule
    ./configure --prefix="$tool" --enable-bcm2835gpio --enable-internal-jimtcl --disable-internal-libjaylink --disable-werror
    make -j2; make install                                                         # two at a time: the Pi has 512 MB
    say "Done. Now: sudo $here/flash_card.sh --check"; exit 0
fi

ocd=$tool/bin/openocd
[ -x "$ocd" ] || die "The programmer is not there yet. Run: sudo $0 --setup"
tmp=$(mktemp -d); service=
finish() {
    pins 4 ip pn; rm -rf "$tmp"
    if [ -n "$service" ]; then systemctl start glide_pi && say "glide_pi started again."; fi
}
# RUN is low = the chip is held in reset. Never driven high: a resistor on the card does that.
pins() { if [ -n "${GLIDE_TEST:-}" ]; then echo "pin $*" >> "$GLIDE_TEST"; else pinctrl set "$@" 2>/dev/null; fi; }
restart_chip() { pins 4 op dl; sleep 0.05; pins 4 ip pn; sleep 0.3; }
trap finish EXIT; trap 'exit 130' INT TERM
if [ -z "${GLIDE_TEST:-}" ]; then command -v pinctrl >/dev/null || die "pinctrl is missing: sudo apt install raspi-utils"; fi

if [ $what = flash ]; then
    [ -r "$file" ] || die "$file: not found"
    python3 "$here/uf2bin.py" "$file" "$tmp/fw.bin" >&2 || exit 1
fi
if [ -z "$yes" ]; then
    read -r -p "This restarts the card. Quit any 3D game on the PC first. Go on? [y/N] " a || a=
    case $a in y|Y|yes) ;; *) die "Nothing done.";; esac
fi
if [ -z "${GLIDE_TEST:-}" ] && systemctl is-active -q glide_pi; then systemctl stop glide_pi; service=1; fi

run() { # speed in kHz, commands
    "$ocd" -s "$tool/share/openocd/scripts" -f "$cfg" -f target/rp2350.cfg -c "adapter speed $1" -c "$2" > "$tmp/log" 2>&1
}
cmd="init; targets; shutdown"
[ $what = flash ] && cmd="program $tmp/fw.bin verify exit 0x10000000"
ok=
for speed in 1000 200; do                                                          # a second, slower try from a fresh start
    restart_chip
    if run $speed "$cmd" && { [ $what = check ] || grep -q "Verified OK" "$tmp/log"; }; then ok=1; break; fi
    say "No luck at $speed kHz."
done
if [ -z "$ok" ]; then
    say; tail -n 12 "$tmp/log" >&2; say
    if [ $what = flash ] && grep -q "Programming Started" "$tmp/log"; then
        die "It stopped part-way, so the card has no working firmware now. Run this again. If it keeps failing, load it over USB (firmware/README.md): that always works."
    fi
    die "The chip does not answer. Is the card powered, and the Pi seated on all 40 pins? USB (firmware/README.md) does not need the Pi."
fi
if [ $what = check ]; then say "The chip answers."; else restart_chip; say "Firmware loaded and checked. The card's LED blinks slowly, then stays on once glide_pi runs."; fi
