#!/bin/bash
# kernel.sh   makes glide-kernel-armhf.img, the small Linux for setup.sh --fast: only what glide_pi needs, all built in.
# Run it on a PC or Mac with Docker, not on the Pi. A few minutes. For a Zero 2 W with a 32-bit Raspberry Pi OS, the only one tried.
# No network, USB, Wi-Fi or modules, so the normal system cannot run on it. The source stays in the Docker volume glide-kernel.
set -e -o pipefail
if [ "$1" != inside ]; then
    [ -z "$1" ] || { sed -n 2,4p "$0" | cut -c3-; exit 2; }
    cd "$(dirname "$0")"; exec docker run --rm -v glide-kernel:/k -v "$PWD":/install debian:trixie bash /install/kernel.sh inside
fi
T=stable_20261127; SHA=a763da73670e659df47b6345b2ade0021c3bcb550bd90c76037ce3277761e443; export DEBIAN_FRONTEND=noninteractive  # Linux 6.18.65
apt-get update -q >/dev/null
apt-get install -y -q --no-install-recommends crossbuild-essential-armhf gcc libc6-dev make bc bison flex libssl-dev lz4 xz-utils curl ca-certificates python3 perl >/dev/null
cd /k; if [ "$(cat done 2>/dev/null)" != $T ]; then
    rm -rf linux done; mkdir linux; curl -fsSL https://github.com/raspberrypi/linux/archive/refs/tags/$T.tar.gz -o l.tgz
    echo "$SHA  l.tgz" | sha256sum -c; tar xzf l.tgz -C linux --strip-components=1; rm l.tgz; echo $T > done
fi
cd linux; export ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- LOCALVERSION=-glide KBUILD_BUILD_USER=glide KBUILD_BUILD_HOST=glide
make -s bcm2709_defconfig; on() { for x; do scripts/config -e $x; done; }; off() { for x; do scripts/config -d $x; done; }
# the screen (its driver also needs I2C and the sound parts), the pins, and FAT for the report of --try-fast
on DRM DRM_VC4 SOUND SND SND_PCM SND_SOC SND_SOC_HDMI_CODEC I2C I2C_BCM2835 RASPBERRYPI_GPIOMEM SENSORS_RASPBERRYPI_HWMON VFAT_FS NLS_CODEPAGE_437 NLS_ISO8859_1 NLS_ASCII KERNEL_LZ4 PANIC_ON_OOPS
# tracing alone costs 1.36 s at each start
off FTRACE KPROBES PROFILING PERF_EVENTS BPF_SYSCALL KGDB MODVERSIONS IKCONFIG LOCALVERSION_AUTO KERNEL_GZIP LOGO
off WIRELESS WLAN BT CAN NFC HAMRADIO INET NETFILTER NETDEVICES NETWORK_FILESYSTEMS USB_SUPPORT MEDIA_SUPPORT STAGING
off MD BTRFS_FS XFS_FS F2FS_FS CGROUPS SWAP SECURITY AUDIT BLK_DEV_INITRD HIBERNATION DRM_PANEL_BRIDGE
make -s olddefconfig; make -s mod2noconfig
off MODULES SCSI ATA HID_SUPPORT INPUT_KEYBOARD INPUT_MOUSE INPUT_MOUSEDEV INPUT_JOYSTICK INPUT_TOUCHSCREEN INPUT_MISC SPI W1 IIO MTD KEYS CRYPTO_USER_API_HASH CRYPTO_KRB5 CRYPTO_KRB5ENC CRYPTO_CAMELLIA CRYPTO_DES CRYPTO_DH CRYPTO_LZO
off KALLSYMS DEBUG_FS DEBUG_MISC MAGIC_SYSRQ_SERIAL QUOTA FUSE_FS OVERLAY_FS AUTOFS_FS ZRAM ZSWAP BLK_DEV_LOOP BLK_DEV_RAM
on MAGIC_SYSRQ; make -s olddefconfig
for x in DRM_VC4 SND_SOC_HDMI_CODEC I2C_BCM2835 RASPBERRYPI_GPIOMEM BCM_VCIO DEVMEM DMA_BCM2835 DEVTMPFS EXT4_FS VFAT_FS MMC_BCM2835 BCM2835_WDT BCM2835_THERMAL ARM_RASPBERRYPI_CPUFREQ RASPBERRYPI_POWER SMP TMPFS UNIX MAGIC_SYSRQ; do
    grep -q "^CONFIG_$x=y" .config || { echo "$x is missing from the settings"; exit 1; }
done
if grep -q '^CONFIG_\(FTRACE\|MODULES\|STRICT_DEVMEM\)=y' .config; then echo "a setting did not stay off"; exit 1; fi
make -j"$(nproc)" zImage > /tmp/build.log 2>&1 || { grep -B2 -A8 -E 'error|Error' /tmp/build.log | head -40; exit 1; }
cp arch/arm/boot/zImage /install/glide-kernel-armhf.img; chmod 644 /install/glide-kernel-armhf.img; ls -l /install/glide-kernel-armhf.img
echo "Done. Copy it to pi/install on the Pi, then setup.sh --fast"
