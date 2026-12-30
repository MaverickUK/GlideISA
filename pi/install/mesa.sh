#!/bin/bash
# mesa.sh [armhf|arm64]   makes glide-mesa-*.tar.gz, the small Mesa for setup.sh --fast: only the Pi's own GPU, no LLVM.
# Run it on a PC or Mac with Docker, not on the Pi. A few minutes. armhf is for a 32-bit Raspberry Pi OS and the only one tried.
set -e -o pipefail
if [ "$1" != inside ]; then
    a=${1:-armhf}; case $a in armhf|arm64) ;; *) sed -n 2,3p "$0" | cut -c3-; exit 2;; esac
    cd "$(dirname "$0")"; exec docker run --rm -v "$PWD":/install debian:trixie bash /install/mesa.sh inside "$a"
fi
arch=$2; V=26.2.8; SHA=58878dbad3a4bf7ec29639f5db8e2905631a52169729282a2f2614adf3cecbcf; export DEBIAN_FRONTEND=noninteractive
if [ "$arch" = armhf ]; then T=arm-linux-gnueabihf; fam=arm; cpu=armv7; flags="'-mcpu=cortex-a53','-mfpu=neon-fp-armv8'"
else T=aarch64-linux-gnu; fam=aarch64; cpu=armv8-a; flags="'-mcpu=cortex-a53'"; fi
dpkg --add-architecture $arch; apt-get update -q >/dev/null
apt-get install -y -q --no-install-recommends crossbuild-essential-$arch gcc g++ libc6-dev meson ninja-build pkgconf bison flex python3-mako python3-yaml python3-packaging glslang-tools xz-utils patch curl ca-certificates \
    libdrm-dev:$arch libexpat1-dev:$arch zlib1g-dev:$arch libudev-dev:$arch >/dev/null
cd /tmp; curl -fsSLO https://archive.mesa3d.org/mesa-$V.tar.xz; echo "$SHA  mesa-$V.tar.xz" | sha256sum -c; tar xf mesa-$V.tar.xz; cd mesa-$V
# Raspberry Pi's own changes to this version, from its package
B=http://archive.raspberrypi.com/debian/pool/main/m/mesa; curl -fsSL "$B/mesa_$V-1~bpo13+0~rpt1.debian.tar.xz" | tar xJ
grep -v '^#\|^$' debian/patches/series | while read -r x _; do patch -p1 -s < "debian/patches/$x"; done
printf '#!/bin/sh\nPKG_CONFIG_LIBDIR=/usr/lib/%s/pkgconfig:/usr/share/pkgconfig exec /usr/bin/pkgconf "$@"\n' $T > /usr/local/bin/pkg-cross; chmod +x /usr/local/bin/pkg-cross
cat > /tmp/cross.ini <<X
[binaries]
c='$T-gcc'
cpp='$T-g++'
ar='$T-ar'
strip='$T-strip'
pkg-config='/usr/local/bin/pkg-cross'
[built-in options]
c_args=[$flags]
cpp_args=[$flags]
[host_machine]
system='linux'
cpu_family='$fam'
cpu='$cpu'
endian='little'
X
meson setup b --cross-file /tmp/cross.ini --prefix=/opt/glide --libdir=lib -Dbuildtype=release -Dgallium-drivers=vc4 -Dvulkan-drivers= -Dplatforms= -Dglx=disabled -Dllvm=disabled -Degl=enabled -Dgbm=enabled \
    -Dgles1=disabled -Dgles2=enabled -Dglvnd=disabled -Dzstd=disabled -Dvalgrind=disabled -Dlibunwind=disabled -Dvideo-codecs= -Dgallium-va=disabled -Dstrip=true > /tmp/setup.log || { tail -40 /tmp/setup.log; exit 1; }
ninja -C b > /tmp/build.log || { tail -40 /tmp/build.log; exit 1; }
DESTDIR=/out ninja -C b install >/dev/null; rm -r /out/opt/glide/include /out/opt/glide/lib/pkgconfig
tar czf "/install/glide-mesa-$arch.tar.gz" --owner=0 --group=0 --mode=go-w -C /out/opt glide; ls -l "/install/glide-mesa-$arch.tar.gz"; echo "Done. Copy it to pi/install on the Pi, then setup.sh --fast"
