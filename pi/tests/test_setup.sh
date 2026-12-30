#!/bin/bash
# setup.sh on a made-up Pi: the start-up files must come out right, twice in a row, and --undo must put them back
cd "$(dirname "$0")/.." || exit 1; T=$(mktemp -d); trap 'rm -r "$T"' EXIT; bad=0; mkdir "$T/bin" "$T/boot" "$T/kit"; mkdir -p "$T/initramfs/scripts/init-top"
printf '#!/bin/sh\necho armhf\n' >"$T/bin/dpkg"
for c in apt-get systemctl usermod make update-initramfs; do printf '#!/bin/sh\necho "%s $*" >>%s/log\n' $c "$T" >"$T/bin/$c"; done; chmod +x "$T"/bin/*
printf 'Raspberry Pi Zero 2 W Rev 1.0\0' >"$T/model"
printf '# some comment\ndtparam=audio=on\ndtparam=spi=on\nenable_uart=1\ndtoverlay=vc4-kms-v3d\n[cm5]\ndtoverlay=dwc2\n' >"$T/boot/config.txt"
printf 'console=serial0,115200 console=tty1 root=PARTUUID=ab-02 rootfstype=ext4 rootwait\n' >"$T/boot/cmdline.txt"; cp -r "$T/boot" "$T/was"
run() { PATH="$T/bin:$PATH" SUDO= KIT="$T/kit" DEST="$T/root" BOOT="$T/boot" MODEL="$T/model" INITRAMFS="$T/initramfs" ./install/setup.sh "$@" >"$T/out" 2>&1; }
ok() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; bad=1; fi; }
C=$T/boot/config.txt L=$T/boot/cmdline.txt
run --card; ok "runs" "[ $? = 0 ]"; cp "$C" "$T/c1"; cp "$L" "$T/l1"
ok "SPI off, other settings kept" "! grep -q spi=on $C && grep -q vc4-kms-v3d $C && grep -q audio=on $C"
ok "serial port off, for every model" "[ \$(grep -c enable_uart $C) = 1 ] && [ \"\$(sed -n '/^\\[all\\]/,\$p' $C | grep enable_uart)\" = enable_uart=0 ]"
ok "command line" "[ \"\$(cat $L)\" = 'root=PARTUUID=ab-02 rootfstype=ext4 rootwait console=tty3 quiet logo.nologo vt.global_cursor_default=0 isolcpus=3 video=HDMI-A-1:640x480@60D' ]"
ok "service enabled" "grep -q 'systemctl enable glide_pi' $T/log"
ok "the banner is in the first stage" "[ -x $T/initramfs/scripts/init-top/glide_banner ] && grep -q update-initramfs $T/log"
run --card; ok "a second time changes the command line no further" "cmp -s $L $T/l1"; ok "nor the settings" "[ \$(grep -c enable_uart $C) = 1 ]"
cp "$C" "$T/c2"
run --try-fast; ok "one quick start: only the trial's own file changes" "[ $? = 0 ] && cmp -s $C $T/c2 && cmp -s $L $T/l1 && grep -q '^cmdline=cmdline_fast.txt' $T/boot/tryboot.txt && grep -q glide.trial=90 $T/boot/cmdline_fast.txt"
run --fast; run --fast; F=$T/boot/cmdline_fast.txt
ok "quick start, twice: one block at the end, the trial gone" "[ \$(grep -c '^cmdline=' $C) = 1 ] && [ ! -e $T/boot/tryboot.txt ] && [ -x $T/root/usr/local/sbin/glide-init ]"
ok "its command line" "[ \"\$(cat $F)\" = 'root=PARTUUID=ab-02 rootfstype=ext4 console=tty3 quiet logo.nologo vt.global_cursor_default=0 isolcpus=3 video=HDMI-A-1:640x480@60D ro rootwait panic=5 initcall_blacklist=dwc_otg_driver_init init=/usr/local/sbin/glide-init' ]"
ok "no raised speed at the start: src/speed.c does that" "! grep -q -E '^(arm_freq|core_freq|v3d_freq|gpu_freq|sdram_freq|force_turbo|over_voltage)' $C"
ok "the normal command line is left alone" "cmp -s $L $T/l1"
ok "without our kernel, the system's own" "! grep -q '^kernel=' $C"
echo k >"$T/kit/glide-kernel-armhf.img"; run --fast
ok "with it, only in the quick start's block" "[ \$(grep -c '^kernel=glide-kernel.img' $C) = 1 ] && [ \"\$(cat $T/boot/glide-kernel.img)\" = k ]"
printf 'Raspberry Pi 4 Model B Rev 1.1\0' >"$T/model"; run --fast; ok "neither that, the small firmware nor the raised speed on another Pi" "! grep -q -E '^(kernel|start_file|arm_freq|arm_freq_min)=' $C && grep -q '^initial_turbo=60$' $C && ! grep -q cpufreq $F"; printf 'Raspberry Pi Zero 2 W Rev 1.0\0' >"$T/model"; run --fast
run --normal; ok "back to normal" "cmp -s $C $T/c2 && [ ! -e $F ] && [ ! -e $T/boot/glide-kernel.img ]"
run --fast; run --undo; ok "undo" "cmp -s $C $T/was/config.txt && cmp -s $L $T/was/cmdline.txt"
run; ok "a bare Pi: the start-up files are left alone" "cmp -s $C $T/was/config.txt && cmp -s $L $T/was/cmdline.txt"
run --fast; ok "no quick start before --card" "[ $? = 1 ] && cmp -s $C $T/was/config.txt"
run --nonsense; ok "an unknown option is refused" "[ $? = 2 ]"
exit $bad
