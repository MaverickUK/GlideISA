#!/bin/bash
# setup.sh           on a bare Pi: installs what glide_pi needs, builds it and tests the build
# setup.sh --card    also gets the Pi ready to live on the card: starts glide_pi with the Pi, frees the data pins, fixes the HDMI mode
# setup.sh --fast    after --card: the quick start. Only glide_pi runs: no network, no login, nothing written to the SD card
# setup.sh --try-fast   the same for one start of 90 seconds, then the normal system comes back with a report in glide_try.log
# setup.sh --normal  ends the quick start. Without a way in: delete the "quick start" lines at the end of config.txt in any PC
# setup.sh --undo    puts the start-up files back as they were and stops glide_pi from starting
set -e; cd "$(dirname "$0")/.."; BOOT=${BOOT:-/boot/firmware}; SUDO=${SUDO-sudo}; KIT=${KIT:-install}; want=$1
say() { printf '\n== %s\n' "$1"; }
case $want in ''|--card|--fast|--try-fast|--normal|--undo) ;; *) sed -n 2,7p "$0" | cut -c3-; exit 2;; esac
mark='# glide_pi quick start: delete from here to the end for the normal system'
no_fast() { $SUDO sed -i "/^$mark/,\$d" "$BOOT/config.txt"; $SUDO rm -f "$BOOT/cmdline_fast.txt" "$BOOT/tryboot.txt" "$BOOT/glide-kernel.img"; }
if [ "$want" = --normal ]; then no_fast; echo "Done. The next start is the normal system."; exit 0; fi
if [ "$want" = --fast ] || [ "$want" = --try-fast ]; then
    grep -q '^# glide_pi$' "$BOOT/config.txt" || { echo "Run setup.sh --card first"; exit 1; }
    no_fast; DEST=${DEST:-}; $SUDO install -D -m 755 install/glide-init "$DEST/usr/local/sbin/glide-init"
    mesa=$KIT/glide-mesa-$(dpkg --print-architecture).tar.gz
    if [ -f "$mesa" ]; then $SUDO rm -rf "$DEST/opt/glide"; $SUDO mkdir -p "$DEST/opt"; $SUDO tar xzf "$mesa" -C "$DEST/opt"
    elif [ ! -e "$DEST/opt/glide/lib/libEGL.so.1" ]; then echo "No $mesa: using the system's Mesa, about 2.4 s slower to start. install/mesa.sh makes it."; fi
    # our own kernel and the small firmware: only tried on a Zero 2 W, the kernel with a 32-bit system
    img=$KIT/glide-kernel-$(dpkg --print-architecture).img; zero2=
    case $(tr -d '\0' < "${MODEL:-/proc/device-tree/model}" 2>/dev/null) in *"Zero 2"*)
        zero2='start_file=start_cd.elf fixup_file=fixup_cd.dat gpu_mem=16'
        if [ -f "$img" ]; then $SUDO cp "$img" "$BOOT/glide-kernel.img"; zero2="$zero2 kernel=glide-kernel.img"
        else echo "No $img: using the system's kernel, about 2 s slower to start. install/kernel.sh makes it."; fi;;
    esac
    trial=; to=config.txt; [ "$want" = --try-fast ] && { trial=' glide.trial=90'; to=tryboot.txt; $SUDO cp "$BOOT/config.txt" "$BOOT/$to"; }
    tr ' ' '\n' < "$BOOT/cmdline.txt" | grep -v -E '^(init=.*|rw|ro|rootwait|)$' | tr '\n' ' ' | sed "s|\$|ro rootwait panic=5 initcall_blacklist=dwc_otg_driver_init init=/usr/local/sbin/glide-init$trial\n|" | $SUDO tee "$BOOT/cmdline_fast.txt" >/dev/null
    printf '%s\n' "$mark" '[all]' cmdline=cmdline_fast.txt auto_initramfs=0 camera_auto_detect=0 display_auto_detect=0 initial_turbo=60 kernel_watchdog_timeout=60 $zero2 | $SUDO tee -a "$BOOT/$to" >/dev/null
    sync; if [ -n "$trial" ]; then echo 'Ready. Start it with: sudo reboot "0 tryboot"'; else echo "Ready. From the next start only glide_pi runs."; fi; exit 0
fi
if [ "$want" = --undo ]; then
    no_fast
    for f in config.txt cmdline.txt; do [ -f "$BOOT/$f.before-glide" ] && $SUDO mv "$BOOT/$f.before-glide" "$BOOT/$f" && echo "$f put back"; done
    $SUDO systemctl disable glide_pi glide_banner; I=${INITRAMFS:-/etc/initramfs-tools}/scripts/init-top/glide_banner; if [ -e "$I" ]; then $SUDO rm "$I"; $SUDO update-initramfs -u; fi; echo "Done. Restart the Pi."; exit 0
fi
model=$(tr -d '\0' < "${MODEL:-/proc/device-tree/model}" 2>/dev/null || true); echo "This is: ${model:-not a Raspberry Pi}"
case $model in *"Zero 2"*) ;; *) echo "The card is made for a Zero 2 W. Going on anyway.";; esac
say "Packages"; $SUDO apt-get update -q; $SUDO apt-get install -y -q build-essential pkg-config libegl-dev libgles-dev libgbm-dev libdrm-dev libgles2 libegl1 libgl1-mesa-dri
say "Building"; make glide_pi; $SUDO usermod -aG video,render,gpio "$(id -un)" || true
if [ "$want" != --card ]; then say "Ready"; echo "Next: log out and in again, then ./install/first_run.sh"; exit 0; fi
say "Start-up files"; no_fast
for f in config.txt cmdline.txt; do [ -f "$BOOT/$f" ] || { echo "$BOOT/$f is missing"; exit 1; }; [ -f "$BOOT/$f.before-glide" ] || $SUDO cp "$BOOT/$f" "$BOOT/$f.before-glide"; done
$SUDO sed -i -E '/^(dtparam=spi=on|enable_uart=.*|disable_splash=.*|boot_delay=.*)$/d; /^# glide_pi$/d' "$BOOT/config.txt"
printf '[all]\n# glide_pi\nenable_uart=0\ndisable_splash=1\nboot_delay=0\n' | $SUDO tee -a "$BOOT/config.txt" >/dev/null
$SUDO python3 - "$BOOT/cmdline.txt" <<'P'
import sys
p = sys.argv[1]; w = open(p).read().split()
# Linux writes to a screen that is not shown (Alt+F3 on a keyboard shows it), and glide_banner to the one that is
w = [x for x in w if not x.startswith(('console=tty', 'console=serial', 'console=ttyS', 'console=ttyAMA', 'isolcpus=', 'video=HDMI-A-1:')) and x not in ('quiet', 'logo.nologo', 'vt.global_cursor_default=0')]
open(p, 'w').write(' '.join(w + ['console=tty3', 'quiet', 'logo.nologo', 'vt.global_cursor_default=0', 'isolcpus=3', 'video=HDMI-A-1:640x480@60D']) + '\n')
P
say "Service"; $SUDO make install; $SUDO systemctl enable glide_pi glide_banner
I=${INITRAMFS:-/etc/initramfs-tools}/scripts/init-top         # and in Linux's first stage, if it has one
if [ -d "$I" ]; then $SUDO install -m 755 install/glide_banner "$I/glide_banner"; $SUDO update-initramfs -u || echo "The banner is not in the first stage. Everything else works"; fi
say "Ready"; echo "Shut down, unplug the Pi's own power, and fit it to the card. To go back: setup.sh --undo"
