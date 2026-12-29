#!/usr/bin/env bash
# tarball.sh -- print the path of the pinned FFmpeg tarball (ffmpeg.conf), or say what is missing and fail.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
. "$HERE/ffmpeg.conf"
f="${NEUTRON_FFMPEG_TARBALL:-$HERE/dl/ffmpeg-$FFMPEG_VERSION.tar.xz}"
if [ ! -f "$f" ]; then
    { echo "wmenc: the FFmpeg source tarball is missing: $f"
      echo "       The Windows Media encoders are built from it and nothing downloads it for you. Get"
      echo "       $FFMPEG_URL"
      echo "       (sha256 $FFMPEG_SHA256)"
      echo "       and put it there, or set NEUTRON_FFMPEG_TARBALL to its path."; } >&2
    exit 1
fi
got="$(sha256sum "$f" | cut -d' ' -f1)"
[ "$got" = "$FFMPEG_SHA256" ] || { echo "wmenc: $f has sha256 $got, expected $FFMPEG_SHA256" >&2; exit 1; }
echo "$f"
