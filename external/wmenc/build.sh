#!/usr/bin/env bash
# build.sh -- build libneutron-wmenc.so (Windows Media Video V7/V8 and Windows Media Audio 9.2 encoders for wmvcore).
#
#   build.sh <work dir> <out dir>
#
# Installs <out dir>/lib/wine/neutron/{x86_64,i386}-unix/libneutron-wmenc.so and <out dir>/licenses/ffmpeg/.
# Both arches: a 32-bit program runs 32-bit unix libraries (the runtime has no wow64 thunks), so it needs its own copy.
#
# The encoders are FFmpeg's (LGPL-2.1-or-later configuration, no GPL and no nonfree part), linked statically into our
# library with every FFmpeg symbol hidden: the host's libavcodec is neither needed nor touched.
#
# The FFmpeg source is one pinned release tarball (ffmpeg.conf). It is never downloaded here: put it at
# <repo>/external/wmenc/dl/ or point NEUTRON_FFMPEG_TARBALL at it. build/source-archive.sh ships the same file.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="${1:?usage: build.sh <work dir> <out dir>}"; OUT="${2:?usage: build.sh <work dir> <out dir>}"
die() { echo "wmenc: $*" >&2; exit 1; }
. "$HERE/ffmpeg.conf"

TARBALL="$(bash "$HERE/tarball.sh")" || exit 1

CONFIGURE=(--disable-everything --disable-autodetect --disable-programs --disable-doc --disable-debug
    --disable-avdevice --disable-avformat --disable-avfilter --disable-swresample --disable-swscale --disable-network
    --disable-shared --enable-static --enable-pic --disable-x86asm
    --enable-encoder=wmv1,wmv2,wmav2)

SRC="$WORK/ffmpeg-$FFMPEG_VERSION"
rm -rf "$WORK"; mkdir -p "$WORK"
tar -C "$WORK" -xJf "$TARBALL" || die "cannot unpack $TARBALL"

for arch in x86_64 i386; do
    bd="$WORK/$arch"; mkdir -p "$bd"
    if [ $arch = i386 ]; then m=(-m32 -msse2 -mfpmath=sse -mstackrealign); fa=x86_32; else m=(-m64); fa=x86_64; fi
    flags="${m[*]} -O3 -fvisibility=hidden -ffunction-sections -fdata-sections -ffile-prefix-map=$WORK=."
    # -mstackrealign: Wine's 32-bit unix calls arrive with whatever stack alignment the program had.
    ( cd "$bd" && ../ffmpeg-$FFMPEG_VERSION/configure --prefix=/usr --cc=gcc --arch=$fa --target-os=linux \
          --extra-cflags="$flags" --extra-ldflags="${m[*]}" "${CONFIGURE[@]}" ) > "$bd.configure.log" 2>&1 \
        || { tail -30 "$bd.configure.log" >&2; die "$arch: FFmpeg configure failed (log: $bd.configure.log)"; }
    # LGPL only: refuse to go on if a configuration change ever turns on a GPL, version 3 or nonfree part.
    for k in CONFIG_GPL CONFIG_NONFREE CONFIG_VERSION3 CONFIG_GPLV3 CONFIG_LGPLV3; do
        grep -q "^#define $k 0\$" "$bd/config.h" || die "$arch: $k is not 0 in config.h"
    done
    # FFmpeg's configure adds h263: the Windows Media Video encoders share its code.
    codecs="$(sed -nE 's/^#define CONFIG_([A-Z0-9_]+_(EN|DE)CODER) 1$/\1/p' "$bd/config_components.h" | LC_ALL=C sort | tr '\n' ' ')"
    [ "$codecs" = "H263_ENCODER WMAV2_ENCODER WMV1_ENCODER WMV2_ENCODER " ] || die "$arch: unexpected codecs enabled: $codecs"
    make -C "$bd" -j"$(nproc)" libavcodec/libavcodec.a libavutil/libavutil.a > "$bd.make.log" 2>&1 \
        || { tail -30 "$bd.make.log" >&2; die "$arch: FFmpeg build failed (log: $bd.make.log)"; }
    dest="$OUT/lib/wine/neutron/$arch-unix"; mkdir -p "$dest"
    printf '{ global: nwmenc_*; local: *; };\n' > "$bd/wmenc.map"
    # --wrap: sinh/cosh (only FFmpeg's expression parser names them) would bind to GLIBC_2.44 on a new build machine, above
    # the runtime's glibc floor (package.sh checks it); wmenc.c has its own.
    # shellcheck disable=SC2086
    gcc $flags -fPIC -shared -Wall -I"$bd" -I"$SRC" -o "$bd/libneutron-wmenc.so" "$HERE/wmenc.c" \
        "-DNWMENC_BUILD_ID=\"neutron-wmenc 1, FFmpeg $FFMPEG_VERSION\"" \
        "$bd/libavcodec/libavcodec.a" "$bd/libavutil/libavutil.a" \
        -Wl,--version-script="$bd/wmenc.map" -Wl,--exclude-libs,ALL -Wl,--gc-sections -Wl,-Bsymbolic -Wl,-z,defs -Wl,--wrap=sinh,--wrap=cosh \
        -Wl,-soname,libneutron-wmenc.so -static-libgcc -lm -lpthread || die "$arch: link failed"
    cp "$bd/libneutron-wmenc.so" "$dest/"; strip --strip-unneeded "$dest/libneutron-wmenc.so"

    # Gates: only our six calls are exported, nothing of the host's FFmpeg is needed, no build path inside.
    syms="$(nm -D --defined-only "$dest/libneutron-wmenc.so" | awk '{print $3}' | LC_ALL=C sort | tr '\n' ' ')"
    [ "$syms" = "nwmenc_create nwmenc_destroy nwmenc_drain nwmenc_get_format nwmenc_pull nwmenc_push " ] \
        || die "$arch: unexpected exports: $syms"
    if readelf -d "$dest/libneutron-wmenc.so" | grep NEEDED | grep -vE '\[(libc|libm|libpthread)\.so\.[0-9]+\]|\[ld-linux'; then
        die "$arch: links against more than the C library"
    fi
    if grep -qF "$WORK" "$dest/libneutron-wmenc.so"; then die "$arch: contains the build path"; fi
done

lic="$OUT/licenses/ffmpeg"; mkdir -p "$lic"
cp "$SRC/COPYING.LGPLv2.1" "$SRC/LICENSE.md" "$SRC/CREDITS" "$lic/"
cat > "$lic/README" <<R
libneutron-wmenc.so (lib/wine/neutron/{x86_64,i386}-unix/) contains the wmv1, wmv2 and wmav2 encoders of FFmpeg
$FFMPEG_VERSION, unmodified, LGPL-2.1-or-later (COPYING.LGPLv2.1). No GPL, version 3 or nonfree part is enabled.

Source:     $FFMPEG_URL
sha256:     $FFMPEG_SHA256
Configure:  ${CONFIGURE[*]}
Our part:   external/wmenc/wmenc.c (LGPL-2.1-or-later) in neutron-wine

The FFmpeg tarball and our sources are in this release's -source.tar.xz. To use a changed FFmpeg, run
external/wmenc/build.sh with your own tarball (edit ffmpeg.conf) and replace the two libneutron-wmenc.so files.
R
