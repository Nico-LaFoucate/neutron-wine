#!/usr/bin/env bash
# build-external.sh — build the non-Wine DLLs that ship inside the neutron-wine runtime and
# install them into a built Wine tree.
#
#   external/build-external.sh <wine-tree>
#
# Sources: sources.conf (upstream URL + pinned commit per project) + patches/<project>/*.patch,
# plus our ucrtbase shim in ucrtshim/, our AMD encoder runtime in amfrt64/ and the Windows Media encoders in wmenc/
# (from one pinned FFmpeg tarball that nothing here downloads: external/wmenc/tarball.sh). Installs into <wine-tree>:
#   lib/wine/dxvk/{x86_64,i386}-windows/{d3d8,d3d9,d3d10core,d3d11,dxgi}.dll
#   lib/wine/vkd3d-proton/{x86_64,i386}-windows/{d3d12,d3d12core}.dll
#   lib/wine/nvapi/x86_64-windows/{nvapi64,nvofapi64}.dll   lib/wine/nvapi/i386-windows/nvapi.dll
#   lib/wine/nvidia-libs/x86_64-unix/{nvcuda,nvcuvid,nvencodeapi64,nvoptix}.dll   (ELF winelib)
#   lib/wine/neutron/x86_64-windows/ucrtbase.dll
#   lib/wine/neutron/x86_64-unix/amfrt64.dll   (ELF winelib: AMD AMF on Mesa Vulkan Video)
#   lib/wine/neutron/x86_64-unix/libmfx64-gen.dll   (ELF winelib: Intel Quick Sync / oneVPL on VA-API)
#   lib/wine/neutron/{x86_64,i386}-unix/libneutron-wmenc.so   (Windows Media encoders wmvcore loads: FFmpeg, LGPL)
#   share/neutron/natives.json   what `neutron prefix provision` stages: file, prefix dir,
#                                DLL override, project, commit, sha256
#   licenses/<project>/          each project's license files, submodules included
# Wine never searches subdirectories of lib/wine for builtins, so none of these shadow Wine's
# own d3d11/dxgi/d3d12; provisioning copies them into each prefix's system32/syswow64.
#
# Env:
#   NEUTRON_EXT_WORK=<dir>   work dir (default /var/tmp/neutron-external). Never under $HOME:
#                            build paths end up inside the DLLs.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
TREE="$(cd "${1:?usage: build-external.sh <wine-tree>}" && pwd)"
WORK="${NEUTRON_EXT_WORK:-/var/tmp/neutron-external}"
die() { echo "build-external: $*" >&2; exit 1; }

case "$WORK/" in "$HOME/"*) die "NEUTRON_EXT_WORK ($WORK) is under \$HOME; build paths end up in the DLLs" ;; esac
[ -x "$TREE/bin/winegcc" ] && [ -x "$TREE/bin/widl" ] \
    || die "$TREE has no bin/winegcc + bin/widl (not a built Wine tree?)"
for t in git meson ninja glslangValidator python3 x86_64-w64-mingw32-gcc i686-w64-mingw32-gcc \
         x86_64-w64-mingw32-objdump x86_64-w64-mingw32-strip i686-w64-mingw32-strip strip; do
    command -v "$t" >/dev/null 2>&1 || die "missing build tool: $t"
done
# winegcc, winebuild, widl and the Wine headers come from OUR Wine, never the distro's.
export PATH="$TREE/bin:$PATH"

# --- sources ------------------------------------------------------------------
declare -A URL COMMIT PATCHES
NAMES=()
while read -r name url commit patches; do
    case "$name" in ''|'#'*) continue ;; esac
    URL[$name]="$url"; COMMIT[$name]="$commit"; PATCHES[$name]="$patches"; NAMES+=("$name")
done < "$HERE/sources.conf"

# The Windows Media encoders are built from a tarball that must already be here. Checked first, also when the
# outputs are reused: build/source-archive.sh ships it (LGPL).
FFMPEG_TARBALL="$(bash "$HERE/wmenc/tarball.sh")" || die "no FFmpeg source for external/wmenc (see above)"

# Rebuild only when something that feeds the build changed.
KEY="$( { cat "$HERE/sources.conf" "$REPO/build/WINE_BASE"
          find "$HERE/patches" "$HERE/ucrtshim" "$HERE/amfrt64" "$HERE/libmfx64-gen" "$HERE/wmenc" -path "$HERE/wmenc/dl" -prune -o -type f -print0 | sort -z | xargs -0 sha256sum
          sha256sum "$0"; } | sha256sum | cut -c1-16 )"
OUT="$WORK/out-$KEY"
B="$WORK/build"

fetch() {  # fetch <name>: $WORK/src/<name>, clean, at the pinned commit, submodules at their pins
    local n="$1" d="$WORK/src/$1" c="${COMMIT[$1]}"
    if [ ! -d "$d/.git" ]; then
        mkdir -p "$WORK/src"
        git clone -q --filter=blob:none --no-checkout "${URL[$n]}" "$d"
    fi
    git -C "$d" cat-file -e "$c^{commit}" 2>/dev/null || git -C "$d" fetch -q --tags origin
    git -C "$d" checkout -q -f --detach "$c"
    git -C "$d" clean -q -ffdx
    git -C "$d" submodule sync -q --recursive
    git -C "$d" submodule update -q --init --recursive --force
    git -C "$d" submodule foreach -q --recursive 'git clean -q -ffdx'
    [ "$(git -C "$d" rev-parse HEAD)" = "$c" ] || die "$n: HEAD is not the pinned $c"
    if git -C "$d" submodule status --recursive | grep -q '^[-+U]'; then
        die "$n: submodules do not match the commits $c pins"
    fi
    local p
    [ "${PATCHES[$n]}" = "-" ] && return 0
    for p in "$HERE/patches/${PATCHES[$n]}"/*.patch; do
        # git apply, not git am: the tree stays "dirty", so DXVK's version reads "...+" and
        # says plainly that this is a modified build.
        git -C "$d" apply --check "$p" || die "$n: $(basename "$p") does not apply to $c"
        git -C "$d" apply "$p"
        echo "  $n: applied $(basename "$p")"
    done
}

build() {  # build <name> <tag> <cross-file> [meson args...]
    local src="$WORK/src/$1" tag="$2" bd="$B/$2" cross="$3"; shift 3
    echo "  building $tag"
    meson setup "$bd" "$src" --cross-file "$src/$cross" --buildtype release --strip "$@" \
        > "$bd.setup.log" 2>&1 || { tail -30 "$bd.setup.log" >&2; die "$tag: meson setup failed (log: $bd.setup.log)"; }
    ninja -C "$bd" > "$bd.build.log" 2>&1 || { tail -30 "$bd.build.log" >&2; die "$tag: build failed (log: $bd.build.log)"; }
}

take() {  # take <tag> <file> <dest dir>: copy the one <file> the build produced, stripped
    local hits out
    hits="$(find "$B/$1" -name "$2" -type f -not -path '*/subprojects/*' -not -path '*/tests/*')"
    [ "$(printf '%s\n' "$hits" | grep -c .)" = 1 ] || die "$1: expected exactly one $2, found: ${hits:-none}"
    mkdir -p "$3"; out="$3/${2%.so}"; cp "$hits" "$out"
    # meson's --strip only applies to `meson install`; we take files from the build dir.
    case "$3" in
        *x86_64-windows) x86_64-w64-mingw32-strip "$out" ;;
        *i386-windows)   i686-w64-mingw32-strip "$out" ;;
        *-unix)          strip "$out" ;;
        *) die "take: no strip rule for $3" ;;
    esac
}

if [ -f "$OUT/.complete" ]; then
    echo "build-external: sources unchanged, reusing $OUT"
else
    echo "build-external: building into $OUT"
    rm -rf "$B" "$OUT"; mkdir -p "$B" "$OUT"
    for n in "${NAMES[@]}"; do fetch "$n"; done

    build dxvk          dxvk64        build-win64.txt
    build dxvk-dxgi     dxvk-dxgi64   build-win64.txt
    build dxvk-stock    dxvk-stock64  build-win64.txt
    build dxvk-stock    dxvk-stock32  build-win32.txt
    build vkd3d-proton  vkd3d64       build-win64.txt
    build vkd3d-x86     vkd3d32       build-win32.txt
    build nvcuda        nvcuda        build-wine64.txt
    build nvenc         nvenc         build-wine64.txt
    build wine-nvoptix  nvoptix       build-wine64.txt
    build dxvk-nvapi    nvapi64       build-win64.txt -Denable_tests=false
    build dxvk-nvapi    nvapi32       build-win32.txt -Denable_tests=false

    L="$OUT/lib/wine"
    take dxvk64      d3d11.dll "$L/dxvk/x86_64-windows"
    take dxvk-dxgi64 dxgi.dll  "$L/dxvk/x86_64-windows"
    for f in d3d8 d3d9 d3d10core;    do take dxvk-stock64 $f.dll "$L/dxvk/x86_64-windows"; done
    for f in d3d8 d3d9 d3d10core d3d11 dxgi; do take dxvk-stock32 $f.dll "$L/dxvk/i386-windows"; done
    for f in d3d12 d3d12core;        do take vkd3d64      $f.dll "$L/vkd3d-proton/x86_64-windows"; done
    for f in d3d12 d3d12core;        do take vkd3d32      $f.dll "$L/vkd3d-proton/i386-windows"; done
    for f in nvapi64 nvofapi64;      do take nvapi64      $f.dll "$L/nvapi/x86_64-windows"; done
    take nvapi32 nvapi.dll "$L/nvapi/i386-windows"
    take nvcuda  nvcuda.dll.so        "$L/nvidia-libs/x86_64-unix"
    take nvenc   nvcuvid.dll.so       "$L/nvidia-libs/x86_64-unix"
    take nvenc   nvencodeapi64.dll.so "$L/nvidia-libs/x86_64-unix"
    take nvoptix nvoptix.dll.so       "$L/nvidia-libs/x86_64-unix"
    mkdir -p "$L/neutron/x86_64-windows"
    bash "$HERE/ucrtshim/build.sh" "$HERE/ucrtshim/ucrtbase-10.0.10586.15.exports" \
        "$L/neutron/x86_64-windows/ucrtbase.dll"

    # amfrt64 (ours): AMD's AMF runtime for Premiere/AME/AE, encoding through Mesa's Vulkan Video.
    # Vulkan headers with the video-encode extensions come from the DXVK checkout fetched above.
    echo "  building amfrt64"
    meson setup "$B/amfrt64" "$HERE/amfrt64" --cross-file "$HERE/amfrt64/build-wine64.txt" \
        --buildtype release -Dvulkan_headers="$WORK/src/dxvk/include/vulkan/include" \
        > "$B/amfrt64.setup.log" 2>&1 || { tail -30 "$B/amfrt64.setup.log" >&2; die "amfrt64: meson setup failed"; }
    ninja -C "$B/amfrt64" > "$B/amfrt64.build.log" 2>&1 \
        || { tail -30 "$B/amfrt64.build.log" >&2; die "amfrt64: build failed (log: $B/amfrt64.build.log)"; }
    take amfrt64 amfrt64.dll.so "$L/neutron/x86_64-unix"

    # libmfx64-gen (ours): Intel's oneVPL (Quick Sync) runtime for the dispatcher applications ship (libvpl.dll:
    # DaVinci Resolve, OBS, HandBrake), encoding through VA-API with amfrt64's vaenc.c built for Intel.
    # Needs the oneVPL API headers (vpl/mfxstructures.h: libvpl / libvpl-devel / libvpl-dev) and libva's.
    echo "  building libmfx64-gen"
    meson setup "$B/libmfx64-gen" "$HERE/libmfx64-gen" --cross-file "$HERE/amfrt64/build-wine64.txt" \
        --buildtype release -Damfrt64_dir="$HERE/amfrt64" \
        > "$B/libmfx64-gen.setup.log" 2>&1 || { tail -30 "$B/libmfx64-gen.setup.log" >&2; die "libmfx64-gen: meson setup failed"; }
    ninja -C "$B/libmfx64-gen" > "$B/libmfx64-gen.build.log" 2>&1 \
        || { tail -30 "$B/libmfx64-gen.build.log" >&2; die "libmfx64-gen: build failed (log: $B/libmfx64-gen.build.log)"; }
    take libmfx64-gen libmfx64-gen.dll.so "$L/neutron/x86_64-unix"

    # wmenc (ours + FFmpeg's wmv1/wmv2/wmav2 encoders, LGPL): what wmvcore encodes Windows Media with. Its own gates
    # check the configuration (LGPL, only these encoders), the exports and that it needs nothing but the C library.
    # Not a prefix DLL, so it is not in natives.json.
    echo "  building libneutron-wmenc (x86_64, i386)"
    bash "$HERE/wmenc/build.sh" "$B/wmenc" "$OUT" || die "wmenc: build failed"

    # Licenses: every LICENSE/COPYING/NOTICE file in each source tree, submodules included.
    declare -A PROJ=( [dxvk]=dxvk [dxvk-dxgi]=dxvk [dxvk-stock]=dxvk [vkd3d-proton]=vkd3d-proton [vkd3d-x86]=vkd3d-proton
                      [nvcuda]=nvcuda [nvenc]=nvenc [wine-nvoptix]=wine-nvoptix [dxvk-nvapi]=dxvk-nvapi )
    for n in "${NAMES[@]}"; do
        ( cd "$WORK/src/$n" && find . -maxdepth 5 -type f \
              \( -iname 'LICENSE*' -o -iname 'COPYING*' -o -iname 'NOTICE*' \) \
              -not -path './.git/*' -not -path '*/test*' -print0 ) \
        | while IFS= read -r -d '' f; do
              mkdir -p "$OUT/licenses/${PROJ[$n]}/$(dirname "$f")"
              cp -n "$WORK/src/$n/$f" "$OUT/licenses/${PROJ[$n]}/$f"
          done
    done
    mkdir -p "$OUT/licenses/ucrtshim"
    printf 'The ucrtbase shim is part of neutron-wine (external/ucrtshim): LGPL-2.1-or-later, see\nlicenses/wine/COPYING.LIB.\n' \
        > "$OUT/licenses/ucrtshim/README"
    mkdir -p "$OUT/licenses/amfrt64"
    printf 'amfrt64 is part of neutron-wine (external/amfrt64): LGPL-2.1-or-later, see\nlicenses/wine/COPYING.LIB.\n' \
        > "$OUT/licenses/amfrt64/README"
    mkdir -p "$OUT/licenses/libmfx64-gen"
    printf 'libmfx64-gen is part of neutron-wine (external/libmfx64-gen): LGPL-2.1-or-later, see\nlicenses/wine/COPYING.LIB.\nIt is built against the oneVPL API headers (MIT, Intel Corporation); none of Intel'"'"'s code is included.\n' \
        > "$OUT/licenses/libmfx64-gen/README"

    # --- gates + natives.json (fail the build, never warn) ----------------------
    SRCJSON="$(for n in "${NAMES[@]}"; do
        ps=""; [ "${PATCHES[$n]}" != "-" ] && ps="$(cat "$HERE/patches/${PATCHES[$n]}"/*.patch | sha256sum | cut -c1-64)"
        printf '%s\t%s\t%s\t%s\n' "$n" "${URL[$n]}" "${COMMIT[$n]}" "$ps"; done)"
    SRCJSON="$SRCJSON" python3 - "$OUT" "$HOME" "$(cat "$HERE/ucrtshim/ucrtbase_orig.sha256")" <<'PY'
import hashlib, json, os, re, sys
out, home, orig_sha = sys.argv[1], sys.argv[2], sys.argv[3].strip()
src = {}
for line in os.environ["SRCJSON"].splitlines():
    n, url, commit, psha = line.split("\t")
    src[n] = {"url": url, "commit": commit, **({"patch_sha256": psha} if psha else {})}
L = os.path.join(out, "lib", "wine")
errors = []

def data(rel):
    with open(os.path.join(L, rel), "rb") as f:
        return f.read()

# (file under lib/wine, source, override key, override value)
rows = []
for a, d in (("x86_64-windows", "system32"), ("i386-windows", "syswow64")):
    for dll in ("d3d8", "d3d9", "d3d10core", "d3d11", "dxgi"):
        s = "dxvk-stock"
        if a == "x86_64-windows" and dll == "d3d11": s = "dxvk"
        if a == "x86_64-windows" and dll == "dxgi": s = "dxvk-dxgi"
        rows.append((f"dxvk/{a}/{dll}.dll", s, dll, "native", d))
    for dll in ("d3d12", "d3d12core"):
        rows.append((f"vkd3d-proton/{a}/{dll}.dll", "vkd3d-proton" if a == "x86_64-windows" else "vkd3d-x86", dll, "native", d))
for dll in ("nvapi64", "nvofapi64"):
    rows.append((f"nvapi/x86_64-windows/{dll}.dll", "dxvk-nvapi", dll, "native", "system32"))
rows.append(("nvapi/i386-windows/nvapi.dll", "dxvk-nvapi", "nvapi", "native", "syswow64"))
for dll, s in (("nvcuda", "nvcuda"), ("nvcuvid", "nvenc"), ("nvencodeapi64", "nvenc"), ("nvoptix", "wine-nvoptix")):
    rows.append((f"nvidia-libs/x86_64-unix/{dll}.dll", s, dll, "native", "system32"))
# The CUDA driver where NVIDIA's own nvcuda.dll loader looks for it (DaVinci Resolve ships that loader in its folder, so
# it loads before system32's): <driver store>\nvcuda64.dll, the folder win32u reports for the adapter through
# D3DKMTQueryAdapterInfo(KMTQAITYPE_QUERYREGISTRY, DRIVERIMAGEPATH). Same file as system32\nvcuda.dll.
rows.append(("nvidia-libs/x86_64-unix/nvcuda.dll", "nvcuda", "nvcuda64", "native",
             "system32/DriverStore/FileRepository/nv_dispi.inf_amd64"))
rows.append(("neutron/x86_64-windows/ucrtbase.dll", "ucrtshim", "*ucrtbase", "native,builtin", "system32"))
rows.append(("neutron/x86_64-unix/amfrt64.dll", "amfrt64", "amfrt64", "native", "system32"))
# Intel's oneVPL runtime where Intel's dispatcher (libvpl.dll, shipped by applications) looks for it: the driver
# package folder win32u writes as the Intel adapter's "DriverStorePathForVPL" (none without an Intel adapter, so
# the staged file is never looked at on other GPUs).
rows.append(("neutron/x86_64-unix/libmfx64-gen.dll", "libmfx64-gen", "libmfx64-gen", "native",
             "system32/DriverStore/FileRepository/iigd_dch.inf_amd64"))

# Our changes must be in the patched DLLs, and nowhere else.
must = {
    "dxvk/x86_64-windows/d3d11.dll": [b"NEUTRON_GDI_PRESENT", b"NEUTRON_DXVK_EXPORT_TEXTURES",
                                      b"NEUTRON_DXVK_COMPOSITION_PRESENT",    # 0007, 11.10-185
                                      b"NEUTRON_DISABLE_INLINE_COPY_SKIP",    # 0008, 11.10-185
                                      b"NEUTRON_DXVK_SWAPSTATE_UNLOCKED",     # 0009, 11.10-190
                                      b"NEUTRON_DXVK_INTEL_DEVINFO",          # 0010, released in 11.10-206.1/207 as 0009 (#53)
                                      b"NEUTRON_D3D11_SHARED_CLEAR_FLUSH",    # 0012: clears on shared images go out with the flush
                                      b"NEUTRON_DXVK_BAR_BUDGET",             # 0013: per-process share of a small (non-ReBAR) BAR
                                      b"NEUTRON_DXVK_PRESENT_INCOMPLETE",     # 0014: format-count retry; present only an acquired image
                                      b"NEUTRON_DXVK_COMPLETE_FRAME",         # 0016: a dirty-rect frame is whole before the bridge copies it
                                      b"neutron-linear-share"],               # 0017: linear buffers that OpenCL can map (PR 31)
    "dxvk/x86_64-windows/dxgi.dll": [b"dcomp_register_external", b"dcomp_set_pending_hwnd",
                                     b"NEUTRON_DXVK_HIDE_NVIDIA",             # dxvk-dxgi 0007: the real GPU vendor
                                     b"NEUTRON_DXVK_SINGLETON_RETRY",         # dxvk-dxgi 0008: a failed instance is not counted (#78)
                                     b"NEUTRON_DXVK_COMPLETE_FRAME",          # dxvk-dxgi 0009: the bridge gets the completed frame
                                     b"NEUTRON_DXVK_SHARED_BUDGET"],          # dxvk-dxgi 0011: a program behind makes room on the card
    # patches/dxvk-stock 0002: the x86 dxgi reports the real GPU vendor too.
    # patches/dxvk-stock 0005 (#78): a DXVK instance that failed to start is not counted (dxgi + d3d9, both arches).
    # patches/dxvk-stock 0008: a program behind makes room on the card (the same change as dxvk-dxgi 0011).
    "dxvk/i386-windows/dxgi.dll": [b"NEUTRON_DXVK_HIDE_NVIDIA", b"NEUTRON_DXVK_SINGLETON_RETRY", b"NEUTRON_DXVK_SHARED_BUDGET"],
    # patches/dxvk-stock 0001 (11.10-188): a copy-semantics D3D9 chain stays on the window's one surface.
    # patches/dxvk-stock 0003: D3D9 opens D3D11 shared textures and keeps an opened texture's contents; GetRenderTargetData source check.
    # patches/dxvk-stock 0004: transform state values that name no matrix never index the transform array.
    # patches/dxvk-stock 0007: without a usable Vulkan device Direct3DCreate9 answers NULL instead of ending the process.
    "dxvk/x86_64-windows/d3d9.dll": [b"NEUTRON_D3D9_ONE_SURFACE", b"NEUTRON_D3D9_SHARED_OPEN", b"NEUTRON_D3D9_RTD_SOURCE_CHECK", b"neutron-d3d9-transform-range", b"NEUTRON_DXVK_SINGLETON_RETRY", b"NEUTRON_D3D9_CREATE_CATCH"],
    "dxvk/i386-windows/d3d9.dll": [b"NEUTRON_D3D9_ONE_SURFACE", b"NEUTRON_D3D9_SHARED_OPEN", b"NEUTRON_D3D9_RTD_SOURCE_CHECK", b"neutron-d3d9-transform-range", b"NEUTRON_DXVK_SINGLETON_RETRY", b"NEUTRON_D3D9_CREATE_CATCH"],
    "vkd3d-proton/x86_64-windows/d3d12core.dll": [b"NEUTRON_DISABLE_BTW", b"NEUTRON_VKD3D_RT_PROBE",
                                                  b"NEUTRON_VKD3D_SHARED_BUFFERS",    # 0002, 11.10-122
                                                  b"NEUTRON_VKD3D_LIST_KEEPS_ALLOCATOR",    # 0003, 11.10-151
                                                  b"NEUTRON_VKD3D_BTW_IDLE_WAIT",           # 0004, 11.10-186
                                                  b"NEUTRON_VKD3D_LINEAR_ALIAS_FLAG",       # 0005, 11.10-215
                                                  b"NEUTRON_D3D12_HIDDEN_NOWAIT",           # 0006: hidden-window presents never wait (PS Liquify)
                                                  b"NEUTRON_VKD3D_FL_1_0_CORE",             # 0007: compute-only minimum feature levels (#14)
                                                  b"NEUTRON_VKD3D_PRESENT_LOG"],            # 0008: the per-present log line is opt-in (Neutron#82)
    "nvidia-libs/x86_64-unix/nvcuda.dll": [b"NEUTRON_CUDA_PLAYBACK_EXPERIMENT",
                                           b"NEUTRON_CUDA_D3D_INTEROP",                # 0002, 11.10-122
                                           b"NEUTRON_CUDA_D3D_ANY_ADAPTER",            # 0003, 11.10-187
                                           b"NEUTRON_CUDA_SEM_FORGET",                 # 0004 (VEGAS Pro 2027 clip import)
                                           b"NEUTRON_CUDA_D3D11_TWIN",                 # 0005 (VEGAS Pro 2027 NVDEC: shared twin)
                                           b"NEUTRON_CUDA_ARRAY_FORMAT",               # 0005
                                           b"NEUTRON_CUDA_UNMAP_SYNC",                 # 0005
                                           b"NEUTRON_CUDA_D3D11_TWIN_MIPS"],           # 0006 (CapCut export: mip chains; unregister frees)
    # patches/nvenc 0001 (VEGAS Pro 2027 NVENC): D3D11 sessions over CUDA, input formats, async caps;
    # 0002 asynchronous mode (completion thread), 0003 each client's API version before its session open.
    # The 0002/0003 markers carry "=0:": the bare NEUTRON_NVENC_ASYNC is a prefix of NEUTRON_NVENC_ASYNC_CAPS.
    "nvidia-libs/x86_64-unix/nvencodeapi64.dll": [b"NEUTRON_NVENC_D3D11", b"NEUTRON_NVENC_INPUT_FORMATS",
                                                  b"NEUTRON_NVENC_ASYNC_CAPS",
                                                  b"NEUTRON_NVENC_ASYNC=0:",              # 0002, 11.10-236
                                                  b"NEUTRON_NVENC_CLIENT_VERSION=0:"],    # 0003, 11.10-236
    # SveSop's additions (patches/dxvk-nvapi), absent from plain v0.9.2.
    "nvapi/x86_64-windows/nvapi64.dll": [b"NvAPI_GPU_ClientFanCoolersGetStatus", b"NvAPI_GPU_GetGPCMask"],
    "nvapi/i386-windows/nvapi.dll": [b"NvAPI_GPU_ClientFanCoolersGetStatus", b"NvAPI_GPU_GetGPCMask"],
    # ours (external/amfrt64): the AMD-only load gate's dev override, and the real backend's GPU message.
    "neutron/x86_64-unix/amfrt64.dll": [b"NEUTRON_AMF_ANY_GPU", b"AMD hardware encoding needs an AMD graphics card",
                                         b"NEUTRON_AMF_RESOLVE"],
    # ours (external/libmfx64-gen): the kill switch marker and the Intel build of the VA-API backend.
    "neutron/x86_64-unix/libmfx64-gen.dll": [b"NEUTRON_INTEL_VPL libmfx64-gen", b"NEUTRON_VPL_ANY_GPU"],
}
never = [b"neutron-rtlog", b"NEUTRON_VKENC_TEST_STUB",   # the stub backends are test-only
         b"TEST-ONLY libmfx64-gen stub"]
# dxgi must behave like the validated 2026-07-23 build plus the 11.10-121 background color: the bridge
# hooks above, Get/SetBackgroundColor implemented (so the stubs' "BackgroundColor: Not implemented"
# strings are gone; the implementation logs nothing), and nothing else.
dxgi_never = [b"\xa1\xf6\xd0\xb5\x4e\x7c\x2a\x4d\x9b\x8e\x3f\x5a\x2c\x1d\x0e\x9f",  # IID_INeutronBoundedAcquire
              b"neutron-acq", b"neutron-sctrace", b"GetBackgroundColor -> S_OK",
              b"BackgroundColor"]
# ...and no NEUTRON_ switch but the ones a dxvk-dxgi patch declares: 0004 (11.10-183) logs the bridge's PresentBase line
# once per swap chain, NEUTRON_DXVK_PRESENT_LOG=1 brings back the per-Present line; 0005 (11.10-185) makes WaitForVBlank
# sleep instead of spin, NEUTRON_DXVK_VBLANK_SPIN=1 brings back the spin.
# 0006 (11.10-188) never reports a vblank early or twice.
dxgi_switches = {b"NEUTRON_DXVK_PRESENT_LOG", b"NEUTRON_DXVK_VBLANK_SPIN",
                 b"NEUTRON_DXVK_VBLANK_EARLY",   # 0006 (11.10-188): =1 brings back 0005's single sleep
                 b"NEUTRON_DXVK_HIDE_NVIDIA",    # 0007: =1 brings back upstream's AMD vendor id for NVIDIA without NVAPI
                 b"NEUTRON_DXVK_SINGLETON_RETRY",  # 0008 (#78): =0 brings back upstream's count-before-construct
                 b"NEUTRON_DXVK_COMPLETE_FRAME",  # 0009: =0 calls the bridge before the frame is complete, as before
                 b"NEUTRON_DXVK_SHARED_BUDGET"}  # 0011: =0 tells every program own use + free, wherever its window is
home_needles = [home.encode() + b"/", (home + "/").encode("utf-16-le"),
                home.replace("/", "\\").encode(), home.replace("/", "\\").encode("utf-16-le")]
# DXVK's version is `git describe --dirty=+`; the hash abbreviation length varies by clone.
dxvk_ver = {"dxvk": rb"v2\.7\.1-634-g3c6f508[0-9a-f]*\+", "dxvk-dxgi": rb"v2\.7\.1-634-g3c6f508[0-9a-f]*\+", "dxvk-stock": rb"v2\.7\.1-609-g02bcc98[0-9a-f]*\+"}
files = []
for rel, s, key, val, dest in rows:
    p = os.path.join(L, rel)
    if not os.path.isfile(p):
        errors.append(f"missing {rel}"); continue
    b = data(rel)
    for m in must.get(rel, []):
        if m not in b: errors.append(f"{rel}: marker {m.decode()} missing")
    if rel not in must and s not in ("ucrtshim",) and b"NEUTRON_" in b:
        errors.append(f"{rel}: built from unmodified {s} but contains NEUTRON_ strings")
    for m in never:
        if m in b: errors.append(f"{rel}: contains {m.decode()}")
    if rel == "dxvk/x86_64-windows/dxgi.dll":
        for m in dxgi_never:
            if m in b: errors.append(f"{rel}: contains {m!r}, which the validated dxgi did not have")
        for m in sorted(set(re.findall(rb"NEUTRON_[A-Z0-9_]+", b)) - dxgi_switches):
            errors.append(f"{rel}: contains {m.decode()}, a switch no dxvk-dxgi patch declares")
    for m in home_needles:
        if m in b: errors.append(f"{rel}: contains the builder's home path")
    if "-unix/" in rel:
        if b[:4] != b"\x7fELF" or b[4] != 2 or b[18] != 0x3e:
            errors.append(f"{rel}: not an ELF x86-64 winelib")
    else:
        pe = int.from_bytes(b[0x3c:0x40], "little")
        mach = int.from_bytes(b[pe + 4:pe + 6], "little") if b[:2] == b"MZ" else None
        want = 0x8664 if "x86_64-windows" in rel else 0x14c
        if mach != want: errors.append(f"{rel}: PE machine {mach!r}, expected {hex(want)}")
    if rel.startswith("dxvk/") and key in ("d3d9", "d3d11", "dxgi") and not re.search(dxvk_ver[s], b):
        errors.append(f"{rel}: version string is not {dxvk_ver[s].decode()}")
    row = {"dll": key.lstrip("*"), "file": "lib/wine/" + rel, "prefix_dir": dest,
           "override": {key: val}, "source": s, "sha256": hashlib.sha256(b).hexdigest()}
    if s in src:
        row["commit"] = src[s]["commit"]
        row["patched"] = "patch_sha256" in src[s]
    if key == "*ucrtbase":
        row["requires"] = {"file": "ucrtbase_orig.dll", "sha256": orig_sha}
    files.append(row)

if errors:
    print("build-external: ⛔ gate failures:", file=sys.stderr)
    for e in errors: print("   " + e, file=sys.stderr)
    sys.exit(1)
os.makedirs(os.path.join(out, "share", "neutron"), exist_ok=True)
with open(os.path.join(out, "share", "neutron", "natives.json"), "w") as f:
    json.dump({"format": 1, "sources": src, "files": files}, f, indent=2)
    f.write("\n")
print(f"build-external: gates passed, {len(files)} DLLs")
PY
    touch "$OUT/.complete"
fi

# The FFmpeg source travels with the other external sources (build/source-archive.sh packs $WORK/src).
rm -rf "$WORK/src/ffmpeg"; mkdir -p "$WORK/src/ffmpeg"
cp "$FFMPEG_TARBALL" "$HERE/wmenc/ffmpeg.conf" "$WORK/src/ffmpeg/"

# --- install into the Wine tree -----------------------------------------------
rm -rf "$TREE"/lib/wine/{dxvk,vkd3d-proton,nvapi,nvidia-libs,neutron} "$TREE/share/neutron"
mkdir -p "$TREE/lib/wine" "$TREE/share" "$TREE/licenses"
cp -a "$OUT/lib/wine/." "$TREE/lib/wine/"
cp -a "$OUT/share/neutron" "$TREE/share/neutron"
for d in "$OUT"/licenses/*; do rm -rf "$TREE/licenses/$(basename "$d")"; cp -a "$d" "$TREE/licenses/"; done
echo "build-external: installed into $TREE"
