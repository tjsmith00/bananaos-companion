#!/bin/sh
# The app as the Store installs it: dist/bananaos-companion-<version>.zip, built for the handhelds (aarch64).
#   CROSS=<prefix> tools/package.sh
# CROSS: a compiler for the BananaOS image, e.g. <BananaLinux>/output/rgds-plus/host/bin/aarch64-linux- (its sysroot has
# the freetype and zlib the image has). The archive's times and order are fixed: the same source gives the same file.
set -eu
cd "$(dirname "$0")/.."
CROSS=${CROSS:-aarch64-linux-gnu-}
V=$(cat VERSION)
PC=${PKG_CONFIG:-pkg-config}
[ -x "${CROSS}pkg-config" ] && PC=${CROSS}pkg-config
[ -x "$(dirname "$CROSS")/pkg-config" ] && PC=$(dirname "$CROSS")/pkg-config
make -s -j"$(nproc)" B=build-aarch64 CXX="${CROSS}g++" CC="${CROSS}gcc" AR="${CROSS}ar" PKG_CONFIG="$PC" build-aarch64/companion
D=dist/bananaos-companion
rm -rf "$D"
mkdir -p "$D/assets/rnds" "$D/assets/banana"
"${CROSS}strip" -o "$D/companion" build-aarch64/companion
chmod 755 "$D/companion"
cp app/launch.sh app/remove.sh app/companion.conf VERSION LICENSE README.md "$D/"
cp -r assets/rnds/fonts "$D/assets/rnds/"
cp -r assets/banana/fonts "$D/assets/banana/"
cp -r guides games lang app/images "$D/"
Z=$PWD/dist/bananaos-companion-$V.zip
rm -f "$Z"
python3 -I - "$D" "$Z" <<'EOF'
import os, sys, zipfile
src, out = sys.argv[1:]
files = sorted(os.path.relpath(os.path.join(d, f), src) for d, _, fs in os.walk(src) for f in fs)
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for f in files:
        i = zipfile.ZipInfo(f, (2026, 1, 1, 0, 0, 0))
        i.compress_type = zipfile.ZIP_DEFLATED
        i.create_system = 3
        i.external_attr = (0o100755 if f in ("companion", "launch.sh", "remove.sh") else 0o100644) << 16
        z.writestr(i, open(os.path.join(src, f), "rb").read(), compresslevel=9)
EOF
ls -l "$Z"
sha256sum "$Z"
