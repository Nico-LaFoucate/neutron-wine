# external/: the non-Wine half of the runtime

The neutron-wine runtime also carries the graphics and NVIDIA translation layers that the Adobe
apps run on. They are built from upstream source at pinned commits, with our patches where we
needed changes, and installed under `lib/wine/<project>/` in the runtime. `neutron prefix
provision` copies them into each prefix and writes their DLL overrides.

| Project | Upstream | Ships | Neutron patch | License |
|---|---|---|---|---|
| DXVK | [doitsujin/dxvk](https://github.com/doitsujin/dxvk) | x64 `d3d11` | yes | zlib |
| DXVK (bridge hooks + background color) | same | x64 `dxgi` | yes (`patches/dxvk-dxgi`) | zlib |
| DXVK (unmodified) | same | x64 `d3d8`, `d3d9`, `d3d10core`; all x86 | no | zlib |
| vkd3d-proton | [HansKristian-Work/vkd3d-proton](https://github.com/HansKristian-Work/vkd3d-proton) | x64 `d3d12`, `d3d12core` | yes | LGPL-2.1 |
| vkd3d-proton v3.0.1 | same | x86 `d3d12`, `d3d12core` | no | LGPL-2.1 |
| nvcuda | [SveSop/nvcuda](https://github.com/SveSop/nvcuda) | `nvcuda` | yes | LGPL-2.1 |
| nvenc | [SveSop/nvenc](https://github.com/SveSop/nvenc) | `nvcuvid`, `nvencodeapi64` | no | LGPL-2.1 |
| wine-nvoptix | [SveSop/wine-nvoptix](https://github.com/SveSop/wine-nvoptix) | `nvoptix` | no | LGPL-2.1 / MIT |
| dxvk-nvapi v0.9.2 | [jp7677/dxvk-nvapi](https://github.com/jp7677/dxvk-nvapi) | `nvapi64`, `nvofapi64`, x86 `nvapi` | SveSop's | MIT |
| ucrtbase shim | this repo (`ucrtshim/`) | x64 `ucrtbase` | ours | LGPL-2.1-or-later |
| amfrt64 (AMD AMF runtime) | this repo (`amfrt64/`) | x64 `amfrt64` (ELF winelib) | ours | LGPL-2.1-or-later |

Exact commits are in [`sources.conf`](sources.conf).

## amfrt64: AMD hardware encoding on Mesa

On Windows with an AMD GPU, Premiere Pro, Media Encoder and After Effects encode H.264 and HEVC through
AMD's AMF runtime, `amfrt64.dll`. `amfrt64/` is our own: `amfrt64.c` answers the AMF calls those apps
make (laid out the way MSVC builds AMF's C++ interfaces), and the encoder encodes the frames through
Mesa, so AMD users install nothing extra: `vkenc.c` uses the Vulkan Video driver (RADV); where RADV
hides its encoder (older VCN firmware, Polaris/Vega, the Steam Deck), `vaenc.c` uses Mesa's VA-API
driver (`encoder.c` picks; `NEUTRON_AMF_BACKEND=vulkan|vaapi` forces one). Each load writes
`<prefix>/neutron-amf.json` (what works, and why not), which `neutron doctor` reads. The DLL loads only on a
machine with an AMD GPU, as on Windows; `NEUTRON_AMF_ANY_GPU=1` lets it run on another GPU for
development. `test-vkenc.sh` tests the encoder on its own;
`preserved-fixes/harnesses/amf/amfprobe.c` (Neutron repo) calls the DLL exactly the way Adobe does.

## What the patches do

- **DXVK** (`patches/dxvk/`): presents the app's swapchain through GDI into the window
  (`NEUTRON_GDI_PRESENT`), which is what makes Premiere Pro's GPU-drawn interface reach the
  screen under Wayland. Also exports textures for CUDA interop and adds bounded-wait acquire.
  `0002` adds d3d11's two WinRT interop exports, `CreateDirect3D11SurfaceFromDXGISurface` and
  `CreateDirect3D11DeviceFromDXGIDevice`, which WinRT media and capture APIs take their surfaces
  from (Lightroom Classic's video toolkit imports the first).
- **dxgi** (`patches/dxvk-dxgi/`): `0001` is the two hooks that hand swapchains to Wine's
  DirectComposition bridge, exactly what the validated dxgi carried. `0002` (11.10-121) stores and
  returns the swap chain's background color instead of failing with E_NOTIMPL: Premiere 2026's
  DirectX display calls SetBackgroundColor every frame and never presents while it fails
  (Neutron#21). `0009` with DXVK's `0016` (11.10-273) hands the bridge a frame presented with dirty rects only
  after it was completed from the previous one, so a WebView2 page no longer turns black or shows older content around
  a small change (kill switch `NEUTRON_DXVK_COMPLETE_FRAME=0`). `0011` (and `0008` of `patches/dxvk-stock` for 32 bit)
  tells a program behind to make room on the graphics card, as Windows does (kill switch `NEUTRON_DXVK_SHARED_BUDGET=0`). DXVK's `0017` (Willian Zanella,
  willzmkv, pull request 31) gives Wine's opencl.dll linear buffers in GPU memory that ROCm can map; nothing uses it unless
  `NEUTRON_CL_D3D11_LINEAR_SHARE=1` is set. `patches/dxvk` also changes dxgi (forwarding the bounded-wait handshake, tracing),
  but those changes never ran in daily use, so dxgi is built without them and the build checks that.
- **vkd3d-proton** (`patches/vkd3d-proton/`): the blit-to-window present path
  (`libs/vkd3d/blit_to_window.h`) and `NEUTRON_DISABLE_BTW`, which apps that draw better without
  it (Photoshop, Lightroom Classic, After Effects) set in their launch profiles. `0002`
  (11.10-122) exports shared committed buffers the way vkd3d-proton already exports shared
  committed textures, so CreateSharedHandle returns a real handle for them (kill switch
  `NEUTRON_VKD3D_SHARED_BUFFERS=0`). `0003` (11.10-151) keeps a command allocator alive while a
  closed command list recorded into it still exists, so a list executed after its allocator was
  released (Illustrator's Image Trace) no longer submits freed command buffers (kill switch
  `NEUTRON_VKD3D_LIST_KEEPS_ALLOCATOR=0`). `0007` accepts the compute-only minimum feature levels
  `D3D_FEATURE_LEVEL_1_0_CORE` / `1_0_GENERIC` in D3D12CreateDevice, as Windows does on a GPU, so
  DirectML-based features start (Photoshop's on-device Select Subject / Remove Background,
  neutron-wine#14; kill switch `NEUTRON_VKD3D_FL_1_0_CORE=0`). `0008` makes the one-line-per-present
  `vkd3d-presentlog` diagnostic opt-in (`NEUTRON_VKD3D_PRESENT_LOG=1`); it had shipped on, one line per frame in every
  Premiere Pro 2026 log (GitHub Neutron#82).
- **nvcuda** (`patches/nvcuda/`): `cuGraphicsD3D11RegisterResource` and the D3D11/CUDA interop
  that After Effects needs to render compositions. `0002` (11.10-122) imports D3D12 heaps,
  resources and fences (and D3D11 resources and fences) through their D3DKMT objects: Premiere
  2026's DirectX display hands every frame between CUDA and D3D12 this way (Neutron#21; kill
  switch `NEUTRON_CUDA_D3D_INTEROP=0`).
- **dxvk-nvapi** (`patches/dxvk-nvapi/`): not ours. These are Sveinar Søpler's 11 commits from
  [SveSop/dxvk-nvapi](https://github.com/SveSop/dxvk-nvapi), exported with `git format-patch`
  so his authorship is kept. They add the V2 `NvAPI_GPU_CudaEnumComputeCapableGpus`, newer GPU
  architectures in `NvAPI_GPU_GetGPUInfo`, and clock, P-state and fan queries. This is the exact
  build (`69998887`) the runtime was validated with. He has since rebased these commits onto newer
  upstream code, so that commit is on no branch any more; the patches keep it buildable.

A few log lines are always on, as they were in the validated builds (for example dxgi's
`dcomp-hook PresentBase` on every present). The patches also keep diagnostics and tuning switches
that do nothing unless their environment variable is set: `NEUTRON_TRACE`, `NEUTRON_ROOTDUMP`, `NEUTRON_UXP_PROBE`,
`NEUTRON_SC_TRACE`, `NEUTRON_DIRTYRECTS`, `NEUTRON_ACQUIRE_TIMEOUT_NS`, `NEUTRON_VKD3D_RT_PROBE`,
`NEUTRON_CUDA_PLAYBACK_EXPERIMENT`.

The ucrtbase shim (`ucrtshim/`) forwards every export to Microsoft's UCRT, which `neutron setup`
downloads from Microsoft and installs as `ucrtbase_orig.dll`. On top of that it adds
`__CxxFrameHandler4` and lets `_wstat64` accept `\\?\` paths, which Premiere's hardware-export
muxer needs. `ucrtbase-10.0.10586.15.exports` is the list of export names it forwards.

The Windows Media encoders (`wmenc/`) are `libneutron-wmenc.so`: a small library with six calls (`wmenc.h`) around FFmpeg's
`wmv1`, `wmv2` and `wmav2` encoders, for 64-bit and 32-bit programs. Our `wmvcore.dll` loads it to write Windows Media Video 7
and 8 and Windows Media Audio 9.2. FFmpeg is configured LGPL-only and linked in statically with its symbols hidden, so the
FFmpeg of the machine is neither needed nor used. The source is one pinned release tarball (`wmenc/ffmpeg.conf`); the build
never downloads it. Put it in `external/wmenc/dl/` or set `NEUTRON_FFMPEG_TARBALL`; without it the build stops and says so.
Kill switch at run time: `NEUTRON_WM_ENCODERS=0`.

## Building

```sh
external/build-external.sh <built-wine-tree>
```

`build/package.sh` runs this for every release. It clones each project at its pinned commit into
`/var/tmp/neutron-external`, applies the patches, builds with meson (release, stripped), checks the
results and installs them into the tree. It needs `meson`, `ninja`, `glslang`, `mingw-w64-gcc` and
`git`; Wine's own tools (`winegcc`, `widl`) come from the tree being packaged. The build fails if:

- a patched DLL lacks its Neutron markers, or an unmodified one contains any;
- a file has the wrong architecture;
- any file contains the builder's home directory.
