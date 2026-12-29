#!/bin/bash
# setup.sh           on a bare Pi: installs what glide_pi needs, builds it and tests the build
# setup.sh --card    also gets the Pi ready to live on the card: starts glide_pi with the Pi, frees the data pins, fixes the HDMI mode
# setup.sh --undo    puts the start-up files back as they were and stops glide_pi from starting
set -e; cd "$(dirname "$0")/.."; BOOT=${BOOT:-/boot/firmware}; SUDO=${SUDO-sudo}; want=$1
say() { printf '\n== %s\n' "$1"; }
[ -z "$want" ] || [ "$want" = --card ] || [ "$want" = --undo ] || { sed -n 2,4p "$0" | cut -c3-; exit 2; }
if [ "$want" = --undo ]; then
    for f in config.txt cmdline.txt; do [ -f "$BOOT/$f.before-glide" ] && $SUDO mv "$BOOT/$f.before-glide" "$BOOT/$f" && echo "$f put back"; done
    $SUDO systemctl disable glide_pi; echo "Done. Restart the Pi."; exit 0
fi
model=$(tr -d '\0' < "${MODEL:-/proc/device-tree/model}" 2>/dev/null || true); echo "This is: ${model:-not a Raspberry Pi}"
case $model in *"Zero 2"*) ;; *) echo "The card is made for a Zero 2 W. Going on anyway.";; esac
say "Packages"; $SUDO apt-get update -q; $SUDO apt-get install -y -q build-essential pkg-config libegl-dev libgles-dev libgbm-dev libdrm-dev libgles2 libegl1 libgl1-mesa-dri
say "Building"; make glide_pi; $SUDO usermod -aG video,render,gpio "$(id -un)" || true
if [ "$want" != --card ]; then say "Ready"; echo "Next: log out and in again, then ./install/first_run.sh"; exit 0; fi
say "Start-up files"
for f in config.txt cmdline.txt; do [ -f "$BOOT/$f" ] || { echo "$BOOT/$f is missing"; exit 1; }; [ -f "$BOOT/$f.before-glide" ] || $SUDO cp "$BOOT/$f" "$BOOT/$f.before-glide"; done
$SUDO sed -i -E '/^(dtparam=spi=on|enable_uart=.*|disable_splash=.*|boot_delay=.*)$/d; /^# glide_pi$/d' "$BOOT/config.txt"
printf '[all]\n# glide_pi\nenable_uart=0\ndisable_splash=1\nboot_delay=0\n' | $SUDO tee -a "$BOOT/config.txt" >/dev/null
$SUDO python3 - "$BOOT/cmdline.txt" <<'P'
import sys
p = sys.argv[1]; w = open(p).read().split()
w = [x for x in w if not x.startswith(('console=serial', 'console=ttyS', 'console=ttyAMA', 'isolcpus=', 'video=HDMI-A-1:')) and x != 'quiet']
open(p, 'w').write(' '.join(w + ['quiet', 'isolcpus=3', 'video=HDMI-A-1:640x480@60D']) + '\n')
P
say "Service"; $SUDO make install; $SUDO systemctl enable glide_pi
say "Ready"; echo "Shut down, unplug the Pi's own power, and fit it to the card. To go back: setup.sh --undo"
