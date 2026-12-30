# Patch manifest

Patches are applied on top of the upstream Wine base (see `../build/WINE_BASE`) by `../build/build.sh`,
which drops them into `wine-tkg-git/wine-tkg-userpatches/` (wine-tkg applies every `*.mypatch` there).

⚠️ **Order matters for the `neutron-d2d1-*` set** (2026-07-29): those patches touch the
same regions of `geometry.c`/`device.c` and build on each other — e.g.
`neutron-d2d1-stroke-join-bound-miter-limit` edits the join code introduced by
`neutron-d2d1-outline-join-collinear-spur`. wine-tkg applies `*.mypatch` **in C (byte) order**, and the names are
chosen so that order is correct (hence the `zz-` prefix). **Verify the d2d1 set in C (byte) order, not the
order you generated them in** — a `g`-named stencil patch failed 6 of 8 hunks before being renamed.

Order matters across the rest of the set too: later `zz…` patches build on code that earlier ones
introduce, and the `zz…` prefixes encode the apply order. `build.sh` pins `LC_COLLATE=C` so wine-tkg
applies them in byte order (another locale's collation reverses pairs that differ only by a separator),
and `build/check-patch-order.py` fails the build when a patch does not sort after a patch its header
says it applies after. Each patch is generated against the **staging-applied base** plus every earlier
patch, not plain upstream. `build.sh` also forces `_user_patches_no_confirm="true"`, without which
userpatches are silently skipped on a non-interactive build.

## Production (`patches/`)

### `neutron-wgl-nv-dx-interop.mypatch`  🔑 NEW 2026-08-03
**`WGL_NV_DX_interop` / `_interop2`** — the OpenGL↔DirectX sharing extension. `dlls/win32u/opengl.c`
advertises it and implements the 8 entry points; `dlls/opengl32/wgl.c` adds the D3D-object
inspection it needs; `make_opengl` + the generated `thunks.c/h` + `include/wine/wgl.h` carry the
plumbing.

**Why it matters:** Premiere's display surface runs on the **OpenGL** backend
(`DS.DisableDirectXDisplay=true`), so without this extension its **Program Monitor renders BLACK**
while the rest of the UI looks perfectly fine. Bisected in both directions 2026-08-03: reverting
these three binaries alone blacks the monitor; reverting `dxcore` alone does not.

⛔ **The three binaries move as ONE SET** (`win32u.so`, `opengl32.so`, `opengl32.dll`) — they share
the `dlls/opengl32/unixlib.h` win32u↔opengl32 interface. Mixing vintages gives
`cuGLGetDevices ret=219` and a **"display surface initialization failed"** dialog at startup.

Base: plain upstream HEAD is correct here — **wine-staging touches none of these 7 files** (checked).
Verified: applies with no rejects and reproduces all 7 files **byte-for-byte**.

### `neutron-zzzzz-d2d1-effect-passthrough-scope.mypatch`  NEW 2026-08-03
Captures the d2d1 dev-tree work no patch covered. Chiefly the **regression fix** to
`d2d_effect_image_get_source()`: it returned `inputs[0]` for **any** effect with an input, and
`DrawImage()` follows that chain — so every app drawing through a **real** effect got the effect's
**INPUT drawn instead of its OUTPUT**. Invisible in AE (its `Unpremultiply` IS a stub, so the
fallback is correct); it blacked Premiere's Program Monitor. Now whitelisted to
`CLSID_D2D1UnPremultiply` / `CLSID_D2D1Premultiply` via `d2d_effect.neutron_passthrough`.
Also carries the previously-uncaptured `neutron_skipempty` DC-direct work.

**Named `zzzzz` deliberately: it must collate LAST among the d2d1 set.** It was generated as
base(HEAD + all 50 earlier patches) → dev tree, which is only valid for a patch nothing follows.
⚠️ `neutron-d2d1-unpremultiply-effect.mypatch` is a MIDDLE patch and therefore **cannot** be
regenerated this way — later patches also edit `d2d1_private.h`/`device.c`, so a regeneration
would swallow their hunks. Leave it alone; add to `zzzzz` instead.
Verified: full-set apply reproduces `effect.c` and `d2d1_private.h` byte-for-byte.

### Regenerating a patch
Rebuild the true base (HEAD + every earlier patch in **C collation order**, the `LC_COLLATE=C` that
`build.sh` pins, seeding every file they touch) and diff your working tree against it. **Only valid when no later patch touches the same
files** — otherwise you capture theirs too. Don't do it for a file wine-staging modifies, since HEAD
is then the wrong base. For a new patch, use [`../build/mkpatch.sh`](../build/mkpatch.sh).



### `neutron-winewayland.mypatch`
Combined `winewayland.drv` patch — fractional-scale + xdg_popup menus + client-side decorations. These
three were originally separate patches but overlap heavily in the same `winewayland.drv` files and are
interdependent, so they're maintained as one patch that applies cleanly on the staging base.
- **fractional-scale**: `wp_fractional_scale_v1` so the UI buffer maps **1:1** to a fractional-scaled
  output (e.g. 4K @ 1.7×) instead of being compositor-upscaled (blurry). Binds the manager, uses
  `preferred_scale` for `conf->scale`. Pairs with engine `LogPixels = round(96 × scale)`.
- **xdg_popup menus**: renders Premiere's menu-bar dropdowns as `xdg_popup` (not `wl_subsurface`) so KWin
  positions/constrains/displays them fully (subsurface popups get bottom-clipped). Lightweight SHM menus
  only; bumps `xdg_wm_base` to v3 (set_offset/reposition; must not exceed v3). Backport/adaptation of
  Proton-EM / proton-cachyos 11.0-20260601 (@Etaash-mathamsetty).
- **CSD decoration**: Wine draws its own non-client frame, themed dark via the prefix Control Panel colors
  (default; `WAYLANDDRV_SSD=1` opts into compositor-drawn frames). Self-contained in the prefix, no
  multi-monitor overflow, independent of KWin's global decoration theme. Also implements
  `zxdg_decoration_manager_v1` + `pGetWindowStyleMasks` for the SSD opt-in.

Also carries the **owner-process consumer thread** for the cross-process CEF/WebView2 present path
(`dllmain.c`): it opens each registered host hwnd's shared pixel section and blits it same-process, the
counterpart to `neutron-dcomp-crossproc`. Plus `wayland_pointer.c` and `window_surface.c` present-path
updates from the proven dev tree.

**Photoshop 2026 layout/present fixes (2026-07-13):**
- **maximized bottom-strip fix** (`display.c`): reserve the compositor SSD titlebar in `rc_work`
  (`rc_work.top += round(32×mode/logical)`), so a maximized window's client no longer overhangs the
  compositor-constrained window and clips the bottom row (Photoshop's new-layer button / status bar).
- **snap-maximize positioning** (`window.c`): position a *compositor-initiated* maximize (KWin drag-to-top
  snap) at the target monitor's work-area origin — gated on `MAXIMIZED && !WS_MAXIMIZE` so the win32u
  maximize-button path (which already positioned it) is untouched and its restore rect isn't corrupted.
- **flush commit-gate** (`window_surface.c` + `wayland_surface.c` `wayland_surface_can_reconfigure` +
  `window.c` `wayland_window_can_commit`): skip the SHM buffer copy at the top of the flush when the xdg
  config isn't commit-compatible yet (the maximize/un-maximize transition), instead of copying tens of MB
  that get discarded — removes the multi-second maximize-settle lag. Output-neutral (win32u retries).
- **SHM buffer pool** (`window_surface.c`): pool 3→4 + a bounded non-blocking free-buffer wait (no second
  fd reader contending with the event thread) — fixes the interactive-resize freeze.
- **per-monitor DPI step ①** (`display.c`): report each output's real DPI (`round(96×mode/logical)`) to
  win32u's per-monitor-DPI engine instead of one system DPI (foundation for correct rendering on a
  mixed-scale multi-monitor desktop; harmless alone — unchanged on the primary).
- **gated diagnostics** (`window.c`): the `neutron-role`/`neutron-chain`/`neutron-rects`/`neutron-decor`
  probes are behind `NEUTRON_WL_DIAG=1` (off by default; the syscall-heavy loops no longer run in normal use).

Touches: `dlls/winewayland.drv/{Makefile.in, fractional-scale-v1.xml, xdg-decoration-unstable-v1.xml,
wayland.c, wayland_surface.c, waylanddrv.h, waylanddrv_main.c, window.c, dllmain.c, wayland_pointer.c,
window_surface.c, display.c}`.

### `neutron-wl-permonitor-scale.mypatch`
Per-monitor DPI, step ②: derive winewayland's presentation scale (`conf->scale` in
`wayland_win_data_get_config`) from the window's monitor **raw dpi** (`NtUserGetWinMonitorDpi`, which
reads win32u's now-correct per-monitor model — see `neutron-win32u-monitor-position`) instead of the
compositor's `preferred_scale`. Because win32u builds the driver buffer at that same monitor raw dpi,
`buffer_px / scale` is a dpi-independent **logical** size, and the compositor then maps it to physical px
per the *actual* output — so a window is presented at the correct **physical** size on whichever monitor
the surface is on (a 4K@1.7× app window dragged to a 1080p@1.0× renders correctly-sized, not 1.7× too
large). The compositor's exact fractional scale is preferred only when it agrees with win32u's monitor
dpi (within ~1 dpi). Named to sort **after** `neutron-winewayland` in any locale (same file, disjoint
`conf->scale` region). Touches: `dlls/winewayland.drv/window.c`.

### `neutron-wintab.mypatch`
Native pen/graphics-tablet (**WinTab**) support for winewayland — pressure-sensitive pen input from a
Wacom on Wayland, so Photoshop brush pressure works. Binds `zwp_tablet_manager_v2` + tablet-v2 tool
events (new `wayland_tablet.c`), bridges them to `wintab32` through the win32u `pWintabProc` seam
(`WAYLAND_WintabProc` + a per-tool packet FIFO in new `wintab.c`), advertises a `WTI_CURSORS` pen cursor
(apps classify the tool via cursor 0 — without it Photoshop won't build a pen stroke), and injects a
synthetic system mouse for cursor tracking + stroke arming (untagged, so PS samples it). Vendors
`tablet-v2.xml`. **Also fixes wintab32 itself** (`dlls/wintab32/wintab32.c`): the internal tablet
message-window is moved onto a dedicated **pump thread**. It previously lived on whichever app thread
first called `WTOpen`; an app that busy-polls `WTPacketsGet` inside an hwnd-filtered stroke loop
(Photoshop) never dispatched the `WT_PACKET` messages, so **zero** packets reached the app mid-stroke
(down+up only = a straight line). A private always-pumping thread makes delivery asynchronous to the
app, matching a real Windows WinTab driver. Sorts **after** `neutron-winewayland` (extends
`waylanddrv.h`/`wayland.c`/`Makefile.in`, removes the obsolete `zwp_tablet_tool_v2_interface` stub).
Touches: `dlls/winewayland.drv/` (`Makefile.in`, `waylanddrv.h`, `wayland.c`, `waylanddrv_main.c`,
`wayland_pointer.c`, new `wayland_tablet.c`/`wintab.c`/`tablet-v2.xml`), `dlls/wintab32/` (`wintab32.c`,
`context.c`, `wintab_internal.h`).
**Tilt + eraser** are implemented: tilt→`pkOrientation` (azimuth/altitude); the eraser end is a second
cursor (`CSR_TYPE_ERASER`, slot 2) so flipping the stylus switches Photoshop to the Eraser tool.
**First-stroke stray fix:** the WinTab system context declared `lcOutExt` in tablet units where a real
Wacom driver declares screen pixels, so Photoshop mapped the first stroke of a session from the wrong
origin; `lcOutExt` now equals `lcSysExt` (screen pixels). The proximity-enter packet is also kept
origin-neutral (`pkChanged=0`), so it cannot set the stroke anchor.

### `neutron-caption-buttons.mypatch`
Flat, dark caption buttons for the client-side decorations, so the `_ [] X` buttons match modern
Adobe/Windows chrome instead of the classic raised 3D bevel. A released, non-hot button uses
`COLOR_ACTIVECAPTION` so it blends into the title bar (only the Marlett glyph shows); the **close**
button turns Windows-red on hover/press with a forced-white glyph; minimize/maximize get a subtle
`COLOR_BTNHIGHLIGHT` hover shade; pressed non-close buttons darken via `COLOR_BTNSHADOW`. Rendered
through the **`NtUserDrawNonClientButton` user-mode callback** (the path uxtheme / MDI menu buttons use)
rather than inline in win32u — `win32u/defwnd.c`'s `draw_{close,max,min}_button` pack `(type, down,
grayed, hot)` into a new `draw_caption_button` and the flat renderer lives in `user32`
(`user_draw_caption_button`). **Optional custom icons** (off by default): when
`HKCU\Software\Neutron\Caption` `Enabled`=1, `user_draw_caption_button` draws `IconDir\{close,min,max,
restore}.ico` (optional `_hover`/`_press` variants) over the themed background via `LoadImageW` +
`NtUserDrawIconEx` (`.ico` only — no WIC/COM in NC paint), falling back to the Marlett glyph when a
file is missing. `neutron theme icons` writes the keys and copies the `.ico` set into the prefix;
Collider ships the sets and calls it. Adds `CAPTION_*` to
`enum NONCLIENT_BUTTON_TYPE` and a trailing `hot` to the
`pNonClientButtonDraw` hook + `draw_non_client_button_params`. Hover via a `(hwnd, hittest)` hot-button
pair driven by `handle_nc_mouse_move` (arming `NtUserTrackMouseEvent` `TME_NONCLIENT|TME_LEAVE`) and
cleared by `handle_nc_mouse_leave`; `set_nc_hot_button()`/`redraw_nc_button()` repaint only the affected
button. `uxtheme` routes `CAPTION_*` to the default (user32) drawer so the flat buttons survive an active
visual style. Pairs with the CSD decoration in `neutron-winewayland` + the prefix's dark Control Panel colors.
Touches: `include/winuser.h`, `include/ntuser.h`, `dlls/win32u/defwnd.c`,
`dlls/user32/{nonclient.c,user_main.c,user_private.h}`, `dlls/uxtheme/{window.c,uxthemedll.h}`.

### `neutron-present-pacer.mypatch`
X11 software frame pacer in `winex11.drv : X11DRV_client_surface_present`. Sleeps to the next refresh
tick (real per-monitor rate via xcb-randr) before the `StretchBlt`, gated to active program-monitor
playback, VRR-aware. Removes beat-frequency judder that the un-vsync'd X11 present causes. Enabled with
`NEUTRON_PRESENT_PACE=1`; quiet unless `NEUTRON_PRESENT_DEBUG=1`. (True vblank phase-lock is impossible for
an X11 client under a compositor — this is the universal X11 floor; Wayland gets native pacing for free.)
Touches: `winex11.drv/{neutron_pacer.c,init.c}`, `Makefile.in` (`-lxcb -lxcb-randr`).

### `neutron-dcomp-bridge.mypatch`
Working `IDCompositionDevice` implementation (replaces Wine's stub `dlls/dcomp/device.c`) + a present
bridge that DXVK/vkd3d hand their windowed swapchains to (`dcomp_register_external` /
`dcomp_set_pending_hwnd`), blitted to the window. Load-bearing for surfaces that bypass DirectComposition.

### `neutron-dcomp-crossproc.mypatch`
**Cross-process present path for CEF/WebView2 panels — the fix for the BLANK Adobe sign-in.** Applies on
top of `neutron-dcomp-bridge` (touches the same `dlls/dcomp/device.c`, so it sorts/applies after it).
Adobe's in-app sign-in (and CEP panels) run their renderer/compositor in a **separate process**
(`msedgewebview2.exe` / `CEPHtmlEngine`), but the host window belongs to the Adobe app process. Wine's
`window_surface` is per-process, so a cross-process `GetDC`+`StretchDIBits` writes into a **detached DC**
(verified: `GetPixel` readback = `CLR_INVALID`) and never reaches the owner's surface → **the sign-in
paints white**. This patch hands the swapchain pixels to the owner via a named shared section keyed by the
host hwnd (`__neutron_dcomp_px_<hwnd>` + a shared hwnd registry); the owner-process consumer
(`neutron-winewayland` `dllmain.c` thread) blits them same-process and flushes so the subsurface commits.
Adds `dcomp_get_pending_hwnd` to the spec. This present path is present in the proven dev-tree wine but was
**missing from the v11.10-1 packaged runtime**, which is exactly why the packaged build rendered the
WebView2 sign-in blank while the dev-tree build rendered it. Pairs with `neutron-cep-child-surface`.

### `neutron-dcomp-resize-fixes.mypatch`
Resize/maximize robustness for the dcomp GPU-canvas present path — applies on top of `neutron-dcomp-bridge`
+ `neutron-dcomp-crossproc` (same `dlls/dcomp/device.c`; sorts/applies after both). Three fixes in
`blit_swapchain_to_hwnd` / `presentations_proc`: (1) **SEH page-fault guard** around the swapchain read
(`GetBuffer`/`CopyResource`/`Map`) so a resize/recreate race on maximize/un-maximize drops the frame instead
of crashing deep in vkd3d `d3d12core` (the observed AV) — `mt_entered`/`have_pixels` are `volatile` so the
`ID3D10Multithread` lock is always released; (2) **pause blits while the target is mid-resize** (skip while
`GetClientRect` is changing) so a stale readback isn't stretched into the resizing window; (3) **cache the
staging texture**, recreate only on size/swapchain change instead of allocating ~33 MB every 16 ms tick.

### `neutron-dcomp-swapchain-reaper.mypatch`
Premiere Edit↔Export tab-switch stall fix — applies on top of the three dcomp patches above (same
`dlls/dcomp/device.c`; the name sorts last so it applies after `resize-fixes`, whose `p->staging` cache it
references). On a workspace switch CEF's GPU process (`CEPHtmlEngine --type=gpu-process`) recreates its
swapchain for the resized panel and `register_presentation` dropped the **last** reference to the retired
swapchain **synchronously on the app's Present thread, under `presentations_cs`**; DXVK's
`Presenter::destroyResources` then waits unbounded on an abandoned present that never completes → the
GPU-process main thread hung ≥120 s holding the lock, Chromium killed it (`exit_code=2`) + respawned it, and
the multi-second Vulkan re-init was the visible stall. Fix: swap the new swapchain in under the lock, then
hand the retired swapchain to a **one-shot reaper thread** off the Present thread / outside `presentations_cs`
(`release_swapchain_async` / `swapchain_reaper_proc`); same hazard fixed in `unregister_presentations_for_hwnd`.
Worst case on this side = one parked ~0%-CPU thread + one leaked presenter per switch instead of
GPU-process death; the DXVK side of that wait is bounded by the presenter drain-cancel in
`external/patches/dxvk`. Emits `ERR "neutron-reap: queued/released … in N ms"` for A/B observability.
Touches: `dlls/dcomp/device.c`.

### `neutron-cep-child-surface.mypatch`
The owner-process half of the cross-process present path: in `win32u/window.c`, CEF/CEP/WebView2 panel-host
**child** windows are denied their own `window_surface` (`needs_surface = FALSE`) so the consumer blits the
shared pixels through the child's DC into the **toplevel** surface, which GDI clips to the child's visible
region and tracks as the panel moves/resizes/occludes — content renders **inside** the panel, not as an
on-top overlay subsurface. Also carries the OWL welcome-screen dismiss-on-doc-appear logic. Touches:
`dlls/win32u/window.c`.

### `neutron-mshtml-querycommandsupported.mypatch`
`mshtml` `IHTMLDocument2::queryCommandSupported` returned `E_NOTIMPL`, which throws an uncaught JS exception
in pages that feature-detect clipboard support via `document.queryCommandSupported("copy")` (e.g. Adobe's
`darq` sign-in page), halting their init. Return `VARIANT_FALSE`/`S_OK` ("not supported") so the page's
fallback path runs. Touches: `dlls/mshtml/htmldoc.c`.

### `neutron-win32k-ntoskrnl-forwards.mypatch`
Fills in `win32k.sys` exports that were `stub`s (`RtlLookupFunctionEntry`, `RtlVirtualUnwind`,
`RtlUnwindEx`, `RtlPcToFileHeader`, `__C_specific_handler`, `__chkstk`, `RtlRestoreContext`,
`RtlCopyMemoryNonTemporal`) as forwards to `ntoskrnl.exe`, arch-gated `-arch=!i386`. Touches:
`dlls/win32k.sys/win32k.sys.spec`.

### `neutron-jsonobject-homescreen.mypatch` — RETIRED in 11.10-266 (moved to patches/retired/)
UXP home-screen locale/i18n fix (storage-based loader) so the Premiere home screen loads. It answered JsonObject's
IMap<HSTRING, IJsonValue> IID with the backing PropertySet's untyped IMap<HSTRING, IInspectable>. Superseded by
`windows-web-zjson-collections.mypatch` (a real typed IMap on JsonObject, same key order); its ERR lines are gone.

### `windows-web-jsonobjectstatics.mypatch`
Supporting JSONObject statics fix (pairs with the home-screen fix).

### `neutron-srw-wake-fastpath.mypatch`
Suite-wide sync-primitive speedup in `dlls/ntdll/sync.c` (helps Chromium/CEF's `base::Lock`=SRWLOCK and
MSVC `std::mutex`/`condition_variable`-heavy Adobe apps; found while profiling the Premiere tab-switch
stall). Wine took a **global** 256-bucket futex spinlock on every `RtlReleaseSRWLock*` / `RtlWakeAddress*`
even with zero waiters — and all page-aligned locks hash to bucket 0, so a 339-thread app bounced that one
cacheline across all cores. Fix: no-waiter wake fast path — lock-free empty-bucket check in
`RtlWakeAddress*`, skip the wake in `RtlReleaseSRWLockShared` unless `exclusive_waiters` is set, and
register the waiter **before** comparing the value in `RtlWaitOnAddress` with a full barrier between
(store-buffer pairing) — lost-wakeup-safe (SB-litmus reasoned). Microbench (8 threads, worst-case same
bucket): uncontended SRW excl 22×, shared 38×, no-waiter `WakeConditionVariable` ~90×; contended handoff
~5–8% slower. Independent of every other patch (nothing else touches `sync.c`). Touches: `dlls/ntdll/sync.c`.

### `neutron-iocp-completion.mypatch`
Wineserver fix in `async_set_result()` (`server/async.c`): queue an IOCP completion packet for
async I/O on an fd bound to a completion port that has **no APC context**. Premiere's UXP layer
(libuv) drives file reads off its IOCP without an APC context; stock wine never queues the packet,
so libuv's loop blocks forever → **blank UXP home screen**. Reuses `add_async_completion` (no-ops
without a port), honors `FILE_SKIP_COMPLETION_PORT_ON_SUCCESS`. A per-completion debug trace is gated
behind `NEUTRON_IOCP_DEBUG` (off by default — it spams stderr and drags playback otherwise). Was
previously a manual wineserver build; captured here so package rebuilds include it. Load-bearing.
Touches: `server/async.c`.

### `neutron-dxcore-xpuinfo.mypatch`
Implements the `DXCoreAdapterProperty` values Adobe **LibXPUInfo.dll** queries during GPU/compute
enumeration (`DedicatedAdapterMemory`, `DedicatedSystemMemory`, `SharedSystemMemory`, `IsIntegrated`,
`IsDetachable`). Upstream Wine left these unimplemented → `get_property_size` returned
`DXGI_ERROR_INVALID_CALL` → LibXPUInfo threw an unhandled C++ exception → **Photoshop 2025 aborted at
init** ("An unrecoverable problem has occurred"). Memory figures come from the wined3d adapter
identifier; integrated/detachable default to FALSE (discrete desktop GPU). Touches: `dlls/dxcore/dxcore.c`.

### `neutron-dxcore-event-notification.mypatch`
Implements `IDXCoreAdapterFactory`'s three notification methods, which upstream Wine left as stubs
(`IsNotificationTypeSupported` → FALSE, `Register`/`UnregisterEventNotification` → `E_NOTIMPL`).
**After Effects 2025** calls `RegisterEventNotification(AdapterBudgetChange)` while bringing up its
Direct3D 12 display layer and was refused outright. Accepting a registration that never fires is
correct — Windows invokes the callback only when the adapter set or memory budget actually changes,
and it is legal for that never to happen; refusing to register is not. Bookkeeping is real (64-slot
table, unique cookies, a reference held on the registered object, working Unregister), so
register/unregister/re-register behaves correctly; Wine simply has no event source yet.
⚠️ **This did NOT fix the AE composition viewer** (measured: still no swapchain, still blank) — it is
a real defect fixed on its own merits, not the cause of that bug. Applies on top of
`neutron-dxcore-xpuinfo.mypatch`. Touches: `dlls/dxcore/dxcore.c`.

### `neutron-user32-windowfeedbacksetting.mypatch`
Adds the missing `SetWindowFeedbackSetting` (USER32) export as a no-op touch/pen feedback stub.
Photoshop calls it during document-window creation; without a real export the import stub raises an
unimplemented-function exception and **crashes the app on File → New**. Touches: `dlls/user32/input.c`,
`dlls/user32/user32.spec`.

### `neutron-adobe-winrt-launch.mypatch`
The WinRT/launch fixes genuine Photoshop 2026 (27.8) needs to reach its licensed home screen
(snapshot 2026-07-08):
- **windows.graphics**: implements the `DisplayInformation` WinRT class (`GetForCurrentView`,
  DPI/orientation properties) with a `weakref.{c,h}` helper (copied verbatim from upstream
  `dlls/windows.ui/weakref.{c,h}`). PS queries display info via WinRT at startup.
- **windows.ui/inputpane.c**: `InputPane` gains `IWeakReferenceSource` (weakref-managed lifetime)
  so Adobe's touch-keyboard probing doesn't fail QueryInterface.
- **dwmapi**: `DwmGetWindowAttribute` `DWMWA_CAPTION_BUTTON_BOUNDS` (attr 5) returns real
  caption-button bounds instead of `E_NOTIMPL`. Hardened (11.10-3): the bounds are window-relative so
  only the window WIDTH matters; when `GetWindowRect` is degenerate (negative width — a maximized
  window can report a stale/garbage Win32 origin under winewayland, e.g. Photoshop 2026's main window
  reports `left`≈2.6e7) it falls back to the client width so the bounds stay on-window. NOTE: this is
  a correctness fix for the reported bounds. The black caption-button box itself was fixed separately
  (Wine drew nothing in the area Photoshop reserves for the buttons): `neutron-caption-buttons` and
  `neutron-zzzzzzzzzp-caption-buttons-use-caption-palette`.
- **d2d1**: `DrawGeometryRealization` implemented (was a semi-stub) — Wine keeps the realization's
  source geometry, so it renders as Fill/DrawGeometry on that geometry.
Touches: `dlls/d2d1/device.c`, `dlls/dwmapi/dwmapi_main.c`,
`dlls/windows.graphics/{Makefile.in,main.c,private.h,weakref.c,weakref.h}`,
`dlls/windows.ui/inputpane.c`.

### `neutron-win32u-wmpaint-circuitbreaker.mypatch`
A `WM_PAINT` circuit-breaker in `win32u`. Once Photoshop's home screen shows, OWL's menu bar can storm
millions of unvalidated `WM_PAINT`s while holding the AdobeOwl critical section, wedging the whole app
shell so it never finishes loading. Drains the paint after a threshold of unvalidated repaints; a real
`NtUserBeginPaint` resets the counter so legitimate paint/resize loops never trip it. Touches:
`dlls/win32u/dce.c`, `dlls/win32u/message.c`.

### `neutron-win32u-surface-init-dark.mypatch`
Initialize a fresh `win32u` `window_surface` to a dark neutral (`0x20`) instead of white (`0xff`) in
`create_window_surface` (`dce.c`). The content is only visible transiently before a window first paints,
but `window_surface` recreation during an interactive resize (every 128px bucket) exposes it as a
full-window flash — white flashes hard against a dark (Adobe) UI, dark gray blends in. Single, isolated
one-line hunk (line ~573); disjoint from the wmpaint patch's regions so it applies cleanly in either order.
Touches: `dlls/win32u/dce.c`.

### `neutron-win32u-monitor-position.mypatch`
Preserve each display source's arranged desktop position through `win32u`'s virtual-mode path
(`sysparams.c` `add_modes`). The `physical` devmode is taken from a host mode (position `(0,0)`) and,
once per-monitor DPI makes `get_virtual_modes()` generate scaled modes, `current` is reassigned to a
locally-built `virtual` devmode that also carries `(0,0)` — so a non-primary monitor's real arranged
position is dropped, every extra monitor collapses onto the origin, the virtual desktop never extends,
and `MonitorFromWindow` can't disambiguate which monitor a window is on (per-monitor DPI can never
apply). Capture the driver-supplied `dmPosition` on entry and stamp it back onto `physical`/`virtual`.
Position is canonical (`EnumDisplaySettings` reads it too); no-op for the primary / single-monitor case.
Enables correct mixed-DPI multi-monitor arrangement (e.g. 4K@1.7× + 1080p@1.0× side by side) — the
prerequisite for per-monitor-DPI rendering. Gated diag via `NEUTRON_MON_DIAG=1`.
Touches: `dlls/win32u/sysparams.c`.

### `neutron-server-scale-dpi-sign.mypatch`
Upstream wineserver bug: `scale_dpi()` computes `val * dpi_to` with `int * unsigned`, promoting a
NEGATIVE coordinate to unsigned so it wraps to a huge positive value (a maximized window's physical
origin `-5,-5` scaled 163→96 dpi becomes `26349489` ≈ 2.6e7, and the reported rect goes degenerate,
`left > right`). Every maximized window has a negative origin (it extends past the screen edge by its
frame), so under a fractional-scale prefix (`LogPixels`≠96) every cross-process
`GetWindowRect`/`GetWindowPlacement`/`ClientToScreen` of a maximized window returned a garbage origin
(this is the "PS 2026 reports a ~2.6e7 corner" measurement). Do the arithmetic in signed 64-bit.
Touches: `server/user.h`.

### `neutron-winrt-memstream.mypatch`
Implements the WinRT in-memory stream stack that Adobe Camera Raw's `WML_LoadFromData` (AI Denoise,
Select Subject/Sky masks — and likely PS neural filters) builds on. Adobe's path: activate
`Windows.Storage.Streams.InMemoryRandomAccessStream` → wrap with a `DataWriter` → `WriteBytes(model)`
→ `StoreAsync` → `RandomAccessStreamReference.CreateFromStream` → `LearningModel.LoadFromStream(ref)`;
the real `Microsoft.AI.MachineLearning.dll` then `OpenReadAsync()`s the ref and reads the model bytes.
Upstream Wine had none of the producer half — `InMemoryRandomAccessStream` unregistered, `CreateFromStream`
an `E_NOTIMPL` stub, and wintypes `DataWriter` a pure `IActivationFactory` skeleton with **no**
`IDataWriterFactory` (so `RoGetActivationFactory(DataWriter, IDataWriterFactory)` → `E_NOINTERFACE`) —
so `WML_LoadFromData` failed with Adobe "code 1" on every attempt. Everything downstream (DirectML on
vkd3d-proton, D3D12 compute-queue device via the native `ILearningModelDeviceFactoryNative` route,
session, Evaluate) already worked. Adds `dlls/windows.storage/memstream.c` (the `InMemoryRandomAccessStream`
object over shared refcounted bytes — IRandomAccessStream + IInputStream/IOutputStream + IClosable +
IContentTypeProvider + IRandomAccessStreamWithContentType; the stream reference; `CreateFromStream`; and
four **born-completed** async operations that invoke the completion handler inline so C++/WinRT `.get()`
returns), wires it in `main.c`/`streams.c`/`private.h`/`classes.idl`/`Makefile.in`, and rewrites
`dlls/wintypes/storage.c` into a functional `DataWriter` (`CreateDataWriter` + WriteByte/Bytes/Buffer/
numeric/String buffering + `StoreAsync` flushing to the stream's `WriteAsync` via a wintypes `Buffer` +
DetachStream/DetachBuffer/FlushAsync). Fresh prefixes auto-register the new class via `classes.idl`
(`#pragma makedep register`) at wineboot; existing prefixes need the `ActivatableClassId` key added.
Validated end-to-end through the real WinML binary and confirmed live: LrC AI Denoise runs, "code 1"
gone. Upstreamable. Touches: `dlls/windows.storage/*`, `dlls/wintypes/storage.c`.

### `neutron-win32u-setwindowplacement-noclamp.mypatch`
Lets `SetWindowPlacement` honor full 32-bit rects, fixing scroll-content windows wider/taller than
32,767 px. Win32's `SetWindowPos` clamps coordinates to signed 16-bit — on Windows too — so apps that
need larger extents use `SetWindowPlacement` as the documented 32-bit escape hatch. Adobe's
scroll views (Lightroom's filmstrip, large grid views) size a scroll-content **child** window to the
full content extent this way (a 1113-photo filmstrip ≈ 131k px), then read `GetWindowRect` back to
compute the scrollbar. Wine's `NtUserSetWindowPlacement` forwards into `NtUserSetWindowPos`, which
clamped to 32,767 (in `set_window_pos` + `fixup_swp_flags`) — defeating Adobe's workaround and capping
the filmstrip at ~photo 278/1113. Fix: a private `SWP_NEUTRON_NOCLAMP` flag set only on the
`SetWindowPlacement` path skips the 16-bit clamp (leaving `SetWindowPos`'s clamp intact = matches
Windows) and is masked off before the app/server see `winpos->flags`; also skips the child-coord
`make_rect_onscreen` snap for `WS_CHILD`. Root cause traced to Lightroom's scroll views sizing a
child window through `SetWindowPlacement`; confirmed live — all 1113 filmstrip photos scroll. Upstreamable.
Touches: `dlls/win32u/window.c`. (Applies after `neutron-cep-child-surface` which also touches this
file; order-safe.)

### `neutron-version-datafile-fast.mypatch`
`GetFileVersionInfoSize`/`GetFileVersionInfo` map the target PE with `LOAD_LIBRARY_AS_DATAFILE` instead
of `LOAD_LIBRARY_AS_IMAGE_RESOURCE`. The `AS_IMAGE_RESOURCE` (`SEC_IMAGE`) mapping does eager
section-layout work proportional to the image's virtual size — ~60 ms on a 208 MB binary
(`Photoshop.exe`) — and the version APIs map twice (size + read). Lightroom Classic reads Photoshop's
version resource on every "Edit In" menu validation (~40× per submenu open), turning that into a ~10 s
stall. The datafile mapping is demand-paged (no section layout), ~190× faster (0.3 ms vs 60 ms), and
the version-resource `FindResource`/`LoadResource` path returns byte-identical data (verified: same
816-byte `VS_VERSION_INFO`, same parsed ProductVersion). Measured: Size+Get on Photoshop.exe
121.7 ms → 0.42 ms (288×); the LrC submenu stall dropped ~10 s → ~100 ms. Touches:
`dlls/kernelbase/version.c`. Upstreamable.

### ~~`neutron-adobe-libxml2-embedded-decl.mypatch`~~ (REMOVED — now in wine-staging v11.10)
Wine's bundled libxml2 rejects `<?xml …?>` declarations embedded inside elements; Adobe's Creative
Cloud / HyperDrive installer emits exactly that in its config XML, so the install aborts. The fix
(tolerate embedded XML declarations in `xmlParsePITarget`/`xmlParsePI`, as Windows MSXML does — from
PhialsBasement/wine-adobe-installers) **now ships in wine-staging v11.10 itself** as
`patches/mshtml-adobe/0002-libs-xml2-Tolerate-embedded-XML-declarations-inside-.patch`, which the
wine-tkg staging pass applies before userpatches — our copy then fails as "previously applied" and
aborts the build. Removed as redundant; the fix is still in every build via staging. If a future
`WINE_BASE` bump drops the staging patchset, re-add it from git history.

### `neutron-adobe-msvcrt-findframe-null.mypatch`
`msvcrt!_FindAndUnlinkFrame` dereferenced NULL when the frame list is empty and the unlinked frame
isn't the head — hit during the Adobe installer's C++ exception unwinding. One-line guard. Ported from
PhialsBasement/wine-adobe-installers.

### `neutron-d2d1-unpremultiply-effect.mypatch` (2026-08-02) — After Effects composition viewer
Wine's `dlls/d2d1/effect.c` registered 17 built-in effects; `CLSID_D2D1UnPremultiply` was not one of
them ("premultiply" appeared nowhere in d2d1). After Effects' hardware blit
(in `aedisplay.dll`) calls
`ID2D1DeviceContext::CreateEffect(CLSID_D2D1UnPremultiply)` on every blit, turns the failed HRESULT
into `0xA00F0001`, and **throws it as a bare `int`**; the blit loop catches it,
logs `Permanent failure: -1609629695`, and sets a **process-wide
latch** that kills the hardware blit for the rest of the session. Measured:
`warn:d2d:d2d_effect_create Effect id {fb9ac489-…} not found.` ×13, matching 13 latch messages, on
AE's blit thread. No other D2D effect failed to be created: the blit needs exactly one missing effect,
this one.
Registers `CLSID_D2D1UnPremultiply` and `CLSID_D2D1Premultiply` in the same stub form as the other
built-ins, and adds `d2d_effect_image_get_source()` so a stub effect's output image can be resolved
to its source input.
✅ **CAPTURE NOW COMPLETE (2026-08-03).** The matching `d2d_device_context_DrawImage()` hunk is
included, so the patch matches the binary that was actually tested. The patch was also
**regenerated against the staging base** — the original was a `git diff` against the dev tree, and
its context carried `NEUTRON_API_TIME()` lines that `neutron-d2d1-layer-clip-dcdirect` already
adds, so hunk 3 FAILED to apply. That hunk was the one *defining* `d2d_effect_image_get_source`,
which the header declares and `device.c` calls ⇒ the build would not have linked, and this fix
would have been silently lost. **Cut patches against the patched tree, never the dev tree.**
✅ Verified with it: the whole D2D half of AE's blit succeeds — `CreateEffect(unpremultiply) hr=0`,
`SetTarget(dxgi-backed) 2734x1174`, `DrawImage(effect->source)`, `EndDraw(bitmap-target,drew,OK)`.
❌ Does NOT by itself make the composition appear — and the "second bug" named here was
**misdiagnosed**. AE's UI-overlay draw does not fail on D2D command lists: it fails because
`cuGraphicsD3D11RegisterResource` returns `CUDA_ERROR_UNKNOWN` (161 failures = 161 latches, 1:1).
Fixed outside Wine, in nvcuda + DXVK — see `external/patches/nvcuda` and `external/patches/dxvk`
([`../external/README.md`](../external/README.md)). ✅ With both, the composition
renders **and** the UI overlay draws (user-confirmed 2026-08-03).

### `neutron-zzzzzzzzzzzzze-d2d1-color-management.mypatch` (2026-10-09) — Lightroom (cloud) startup
Lightroom quit during startup with "CreateD2DDeviceResources failed. HResult: 0x88990028"
(`D2DERR_EFFECT_IS_NOT_REGISTERED`): Wine has no `CLSID_D2D1ColorManagement`. Registers it as a
pass-through stub like Unpremultiply (its six real properties, so the app can set and read them; no
color conversion yet), and implements color contexts, where all five `CreateColorContext*` methods
returned `E_NOTIMPL`. **Off unless `NEUTRON_D2D_COLOR_MANAGEMENT=1`**, which only the Lightroom
launch profile sets: Premiere, After Effects, Media Encoder, Photoshop and Illustrator reference the
effect too, and they keep their own fallback until the effect really converts colors. With the
switch off, d2d1 behaves exactly as before.

### `neutron-zzzzzzzzzzzzzf-winewayland-clickthrough-overlay-not-topmost.mypatch` (2026-10-10) — Lightroom dimming
Lightroom Classic dims its main window behind the Adobe sign-in and What's New with a click-through
layered popup that lacks `WS_EX_NOACTIVATE`, so it missed the click-through-overlay rule and became an
`xdg_popup`, which KWin keeps above everything: the sign-in window and every other application were
dimmed. `WS_EX_NOACTIVATE` is now required only for topmost windows; an owned window that is not
topmost stacks with its owner (a subsurface), as on Windows. Menus and tooltips are topmost.

### `neutron-zzzzzzzzzzzzzg-winewayland-owned-overlay-zorder.mypatch` (2026-10-10) — Lightroom first-run help froze the app
Lightroom Classic's first-run help stacks a help bubble, a highlight box, a dim layer and an opaque,
disabled input blocker over its main window. The bubble ended up underneath and the app waited for a
click nobody could make. The disabled blocker now counts as an overlay (subsurface, not popup); owned
subsurfaces are restacked in Win32 z-order rather than HWND order; and that restack now also runs when
an owned subsurface is shown, hidden, re-z-ordered or recreated, not only on GPU presents. Verified
with a test program that recreates the four windows (same styles, same creation order).

### `neutron-zzzzzzzzzzzzzh-winewayland-dnd-with-data-control.mypatch` (2026-10-10) — drag-and-drop crash on Hyprland
Dragging a file from the file manager onto Photoshop or Premiere on Hyprland closed the app as the
file entered its window. Hyprland also offers `zwlr_data_control_manager_v1` for the clipboard (KDE
does not), and the driver kept either a data-control device or a `wl_data_device` in one union,
deciding an offer's type by whether data-control was bound. Our drag-and-drop patch creates a
`wl_data_device` in every process when `wl_data_device_manager` is announced, which Hyprland does
long before data-control, so drag requests went out on the wrong object and Hyprland disconnected
the app; in the clipboard process the event thread also aborted on an unhandled `primary_selection`,
breaking copy and paste with Linux apps. Both devices now coexist (separate fields), each offer
records which device delivered it, both are created when both managers exist (so drops also arrive
on compositors that announce data-control before the seat, such as sway), and every listener slot
has a handler. Verified on a nested Hyprland 0.56.2 with a drag driven by a virtual pointer.

### `neutron-zzzzzzzzzzzzzi-winewayland-restack-all-client-subsurfaces.mypatch` (2026-10-11) — Lightroom Develop tips covered by the photo
In Lightroom Classic's Develop module, after "Next" on the first help tip, the photo drew over the
tip and the tip could not be closed; Alt put it back until the next "Next". The photo is a GPU child
deep in the main frame's 240+ windows, and the restack's Win32 tree walk stops at 64, so the photo's
subsurface was never placed -- and an unplaced sibling ends up above the chain the restack builds
from the parent up. Every "Next" recreates the highlighter, restacks, and lifted the photo over the
tip. The restack now also takes every client subsurface attached to the toplevel from the driver's
own tree and places the ones the walk missed above the ordered client surfaces and below the owned
windows. Verified with a test program (100 children, a still D3D11 child, the tip stack, a recreated
highlighter) and in Lightroom Classic.

### `neutron-zzzzzzzzzzzzzj-kernel32-unregister-app-recovery-callback.mypatch` (2026-10-11) — crash dialog on Lightroom's relaunch
Lightroom Classic's "Reset all preferences and relaunch" showed Adobe's crash dialog: before
relaunching it calls `UnregisterApplicationRecoveryCallback`, which kernel32 did not export (only
the Register half, as a stub faking success), so the call aborted ("unimplemented function").
Adds the counterpart, faking success the same way.

### `neutron-zzzzzzzzzzzzzk-user32-readable-control-text.mypatch` (2026-10-11) — Lightroom About box labels
Lightroom Classic's About box drew its labels and two buttons as black text on dark boxes: MFC sets
black text on `COLOR_BTNFACE`, which is light on Windows and 43 in Neutron's dark palette, and the
palette cannot be lightened without turning Lightroom's menus light (MFC caches it for both).
`DrawTextExW` now uses the palette's text color when the background is the palette's button face
(or window color), the app's text has under 2:1 contrast against it, and the DC belongs to a
Button/Static window or is a memory DC on the button face (MFC's button buffer). Readable text is
never touched; with Windows' default palette the rule never acts.

### `neutron-zzzzzzzzzzzzzl-d2d1-layer-unwrite-at-push-transform.mypatch` (2026-10-11) — Lightroom Navigator thumbnail cut off
Lightroom Classic's Develop Navigator thumbnail lost a strip on the right and at the bottom a few
seconds after entering Develop. Lightroom translates the thumbnail by (10,31), pushes two layers
masked to its rectangle, then restores its drawing state (identity) BEFORE popping them. The
path-mask stencil wrote each mask under the transform at PushLayer but unwrote it under the
transform at PopLayer, so the unwrite missed by (10,31) and left those strips promoted; the stencil
is not cleared between frames, so the next frame's thumbnail failed the mask test there. The
composed maskTransform x world matrix is now stored at push and used for the unwrite. Verified with
a test program that replays Lightroom's sequence (fails on 104, passes with the stencil off and with
this change).

### `neutron-zzzzzzzzzzzzzm-winewayland-remapped-control-key-vkey.mypatch` (2026-10-11) — remapped Escape/Caps Lock (Hyprland)
With Caps Lock and Escape swapped (xkb `caps:swapescape`), the key that types Escape did not close
Photoshop's menus but did leave a text box. winewayland took a key's character from the keymap
but its VK only from its physical position, so the physical Caps Lock key arrived as VK_CAPITAL
with an Escape character; menus close on VK_ESCAPE. When a key's base keysym is a control key
people remap (Escape, Caps Lock, BackSpace, Tab, Return, Shift, Control, Alt, Super), the keysym
now decides its VK, as in winex11. Character keys keep the layout tables. Verified with a test
program in a nested Hyprland (caps:swapescape, no option, ctrl:nocaps).

### `neutron-zzzzzzzzzzzzzn-winrt-mediasource-mediaplayer.mypatch` (2026-10-12) — Lightroom help videos (WinRT media)
The Assisted Culling help video in Lightroom Classic's Import dialog did not play: its video toolkit
opens clips with `Windows.Media.Core.MediaSource`, which Wine lacked (0x80040154 from
CreateMediaSource; the codec was fine). Adds `MediaSource` (CreateFromUri), the
`AdaptiveMediaSource` statics (Lightroom calls CreateFromUriAsync unchecked; it now completes with
UnsupportedManifestContentType, as on Windows for a plain file, and Lightroom falls back to
MediaSource and plays through IMFMediaEngine), and `MediaPlaybackItem`, `MediaPlaybackSession` and a
real `MediaPlayer` (IMFMediaEngine, frame server) in place of stubs, with the IDL they need. Paired
with `external/patches/dxvk/0002` (d3d11's WinRT interop exports). Verified with a test program that
plays the clip through the MediaPlayer frame server into a D3D11 surface, and in Lightroom Classic.

### `neutron-zzzzzzzzzzzzzo-cep-panel-host-container-shape.mypatch` (2026-10-12) — Audition Learn panel blank
Audition 2026's Learn panel (a CEP extension) stayed white while DevTools showed the page fully
rendered. Two gaps on the cross-process CEP present path. (1) dcomp found a panel's host window only
by PlugPlug class name (`WC_PLUGPLUG_HTMLEXTENSION` in Premiere, `PLUGPLUG_UI_NATIVE` in Animate);
Audition hosts CEP panels in its own DVA window (`{guid} <- DroverLord`), so no host was found and the
frames went to CEF's own window. A structural fallback now picks the window directly above the
`{guid}` container (CefBrowserWindow's parent, in the app's process) -- the position the PlugPlug
hosts occupy too -- only when neither class matches. (2) winewayland's consumer drew through
`GetDC(host)`, which honors `WS_CLIPCHILDREN`; Audition's host has it and its `{guid}` child covers it,
so every blit was clipped to nothing. The consumer no longer clips children. Verified in Audition:
clearing the style by hand made the panel appear, and the patched build renders it.

### `neutron-zzzzzzzzzzzzzp-teb-version-1e00-fiber-flag.mypatch` (2026-10-12) — InDesign crash after the home screen
InDesign 2026 crashed seconds after its home screen appeared (access violation in `PMRuntime.dll`,
RAX=0, from its Font Manager thread). `K2Memory::IsUIThread()` reads `gs:[0x20]` (NT_TIB.Version /
FiberData), returns early on 0x1e00 and otherwise dereferences it. Windows starts every thread at
0x1e00 and tracks fibers with `TEB.HasFiberData`; Wine left the slot NULL. `init_teb` now sets
0x1e00 (both TEBs), and kernelbase's fiber functions use `HasFiberData`, restoring 0x1e00 in
`ConvertFiberToThread`. Verified with `harnesses/teb-fiber-version.c` (107 fails 4 of 18 checks,
the patched build passes all) and in InDesign (new document, typing).

### `neutron-zzzzzzzzzzzzzq-winhttp-async-without-callback-is-sync.mypatch` (2026-10-12) — "Cannot display help." (Neutron#13)
Every Help menu page in Lightroom Classic failed with "Cannot display help." Adobe's Help client
(`ahclient.dll`, also in Premiere, Audition, InDesign, Animate, Media Encoder) checks it is online with a
WinHTTP session opened `WINHTTP_FLAG_ASYNC`, no status callback, and `WinHttpSendRequest` /
`WinHttpReceiveResponse` / `WinHttpQueryHeaders(STATUS_CODE)` back to back. Wine queued them, the status
query failed with `ERROR_WINHTTP_INCORRECT_HANDLE_STATE`, and the client took its offline path (ARH.exe,
not shipped) and gave up. A request with no status callback now runs send, receive, query-data-available,
read and write synchronously; requests with a callback are unchanged. That Windows completes these calls
is inferred from Adobe's Help working there (Microsoft documents only that `WinHttpReceiveResponse` "can
operate either synchronously or asynchronously" in async mode). Verified with
`harnesses/winhttp-async-nocallback.c` (108-pre fails the no-callback status query, the patched build
passes; the with-callback control passes on both) and in Lightroom Classic (Help reaches winebrowser).

### `neutron-zzzzzzzzzzzzzr-winewayland-oversized-popup-as-placed.mypatch` (2026-10-12) — Animate's first launch: black window covering the screen
Animate 2024's first-launch overlay ("New to Animate?") is an owned `WS_POPUP` Animate sizes to its main window's
area times its UI scale: 6714x3557 px at 175%, larger than any monitor (Animate's own arithmetic; every input to it
matches Windows). Two driver faults hid it. (1) The xdg_positioner asked KWin to SLIDE popups on-screen; a popup larger
than every output cannot fit, so KWin slid it until its bottom-right met the screen's, leaving only black backdrop on
screen and the card off it. Slide is now requested only along an axis where the popup fits an output (menus and
dropdowns unchanged). (2) win32u clips a window surface to the desktop, so the buffer was smaller than the window but
the viewport destination was the full window: the buffer was stretched 1.17x by 1.74x and the card was drawn away from
where Animate hit-tests it (buttons dead). A buffer smaller than its window is now presented 1:1, at attach and at
reconfigure (`wayland_surface_viewport_destination`). Not handled: a window extending past the desktop's left or top
(its buffer does not start at the window origin). Verified with `harnesses/popup-oversize.c` +
`popup-oversize-check.py` (108: `big` fails, `edge` passes; patched: both pass) and in Animate (card centered, buttons
work); regression pass in Premiere 2025, Lightroom Classic, Audition, InDesign (operator).

### `neutron-zzzzzzzzzzzzzs-win32u-owner-drawn-menu-readable-text.mypatch` (2026-10-12) — InDesign font menu unreadable
InDesign 2026's Type > Font menu drew the font names and "Sample" previews black on Neutron's dark menu (COLOR_MENU
43). InDesign owner-draws those rows by copying each row into its own bitmap, rasterizing black text there and copying
it back, so the text reaches Wine as pixels and cannot be recolored where it is drawn (as `DrawTextExW` does for
controls, patch `…zzzzzzzzzzzzzk`). After `WM_DRAWITEM`, the row is now corrected when the palette's menu color is dark
and neutral, at least half the row is still exactly that color, and the row holds near-black pixels: each neutral pixel
darker than the menu color is remapped from black-over-menu to menu-text-over-menu with the same coverage. Colored
pixels and anything lighter than the background are untouched; with Windows' default light palette it never acts.
Verified with `preserved-fixes/harnesses/odmenu-text.c` (three rows drawn InDesign's way: black, COLOR_MENUTEXT, red;
dark palette fails on 109 and passes patched, light palette passes both) and in InDesign. The highlighted font row
still draws another row's text over its own (parked, OPEN-ISSUES).

### `neutron-zzzzzzzzzzzzzt-ntdll-actctx-config-private-path.mypatch` (2026-10-12) — After Effects: Mocha AE plug-in failed to load
After Effects 2026 warned at every start that `mochashape4ae_adobe.aex` (Boris FX Mocha AE) failed to load (GitHub
Neutron#14). Its embedded manifest depends on the private assembly `BorisFX.qt.shared-dlls`, which lives in
`Resources\mochaui\bin` and which Windows finds through `mochashape4ae_adobe.aex.2.config`'s
`<probing privatePath=".\Resources\mochaui\bin"/>`; Wine never read application configuration files. An activation
context created from resource N of a module now reads `<module>.N.config` (`<exe>.config` for resource 1) and, after the
usual probing fails, searches each privatePath directory (relative to the module, at most 9, absolute ones ignored); the
file is also reported as the root configuration path. Verified with `preserved-fixes/harnesses/sxs-config-probing/`
(110 fails with and without the .config; patched loads only with it) and in After Effects 2026: no warning, Mocha AE
applies and its interface opens.

### `neutron-zzzzzzzzzzzzzu-winmm-capture-buffer-1s.mypatch` (2026-10-12) — Premiere voice-over recordings full of silent gaps
Premiere 2026's voice-over recordings came back as bursts separated by silence (GitHub Neutron#17). Premiere records through
MME (waveIn, CALLBACK_THREAD) with ~60 ms of small buffers and sometimes hands them back late; `WID_PullData` only reads
while buffers are queued, so the audio waits in the mmdevapi capture buffer — sized like playback, `AC_BUFLEN` = 100 ms —
and everything past it was lost; Premiere padded the missing time with 1024-sample blocks of silence. Capture now asks for
1 s (`AC_CAPTURE_BUFLEN`); no added latency while the app keeps up; playback unchanged. Verified with
`preserved-fixes/harnesses/capture-gaps.c` (ten 6 ms buffers + 250/400 ms stalls: 110 loses 1181/2289 ms, patched 14/22) and
Premiere 2026 recording a steady tone (110: gaps in 2/2 recordings; patched: 0 gaps in 3).

### `neutron-zzzzzzzzzzzzzv-dwrite-glyph-cache-rendering-mode.mypatch` (2026-10-12) — After Effects crashed while scrubbing
After Effects 2026 crashed 10-30 s into scrubbing a reporter's project (GitHub Neutron#14), always inside glyph-run
rendering (`glyphrunanalysis_render`) with a wild pointer. The glyph cache keyed rendered bitmaps by glyph, size and
transform, not by rendering mode: an ALIASED bitmap is 1 bit per pixel and the other modes 8, so a glyph rendered
antialiased and then aliased had the cached 8bpp bitmap copied into a 1bpp-sized buffer, overflowing the heap and
crashing later in varying places. (Our earlier patch that put the transform into the key made this reachable at every
HiDPI scale; upstream skipped the cache for any non-identity transform.) The rendering mode is now part of a bitmap's
key, and a cached bitmap whose size differs from the one requested is rendered again instead of copied. Verified with
`preserved-fixes/harnesses/dwrite-mode-cache.c` (110 corrupts the heap; patched stays valid and the aliased texture
equals a fresh render) and in After Effects 2026 with the reporter's project: crashed 2 of 2 runs scrubbing before,
0 of 2 patched.

### `neutron-zzzzzzzzzzzzzw-d2d1-dwrite-glyph-run-clip-to-target.mypatch` (2026-10-12) — After Effects crashed on its expression-error bar
After Effects 2026 sometimes crashed while the comp panel's expression-error bar was shown (GitHub Neutron#14, second
crash). Some draws of the bar's own text arrive with garbage advances (1e36, NaN) that put the rest of the run up to a
billion pixels away; d2d1 rasterized every run into one bitmap covering the whole run, so a run wider than 16384 px was
not drawn at all and wider ones overflowed the size arithmetic in d2d1 (32-bit, and float in `d2d_size_set`) and in
dwrite (the run bitmap could be far smaller than the glyphs copied into it). Windows draws only what is visible. d2d1 now
clips a run's bitmap to the target; dwrite renders a run whose whole bitmap would exceed 16 MiB straight into the
caller's texture (only the requested part), sizes textures without 32-bit overflow and clamps glyph origins to ±1e9 px.
Runs that fit are unchanged; `NEUTRON_GLYPH_CLIP=0` turns it off; the first 8 oversized runs are logged
(`neutron-glyphclip`). Verified with `preserved-fixes/harnesses/d2d-huge-glyphrun.c` (110 draws nothing for a
3000-glyph line or runs with a glyph 2e7/2e9 DIPs away; patched, the visible part is pixel-identical to a short run, in
grayscale, ClearType and aliased) and in After Effects 2026 with the reporter's project: fix off, 179 failed glyph draws
and a crash in 1 of 2 runs; fix on, 0 failed draws, no crash. ⚠️ Where the garbage advances come from is still open
(OPEN-ISSUES #14).

### `neutron-zzzzzzzzzzzzzx-d2d1-command-list-field-offsets.mypatch` (2026-10-13) — After Effects text garbled in places (expression-error bar)
The garbage glyph advances behind GitHub Neutron#14's second crash (1e36, NaN; 114 stopped them from crashing) came from
d2d1's command lists: `d2d_command_list_draw_glyph_run` copied a run's indices/advances/offsets and its description's
locale/string/cluster map into the command buffer and kept POINTERS to the copies (DrawBitmap, FillOpacityMask and
DrawImage kept their rectangles the same way), and the buffer is realloc'd as later commands are recorded — so a list that
grew afterwards replayed them from freed memory. Upstream Wine bug. The fields now hold offsets from the command;
`d2d_command_list_Stream` resolves them (`d2d_command_field`). A description without a locale name no longer calls
`wcslen(NULL)`. Verified with `preserved-fixes/harnesses/d2d-cmdlist-glyphrun.c` (114: replay after growth draws nothing /
stray glyphs; patched identical to a direct draw; no-growth control passes on both), Wine's d2d1 conformance tests (same 46
failures of 17069 before and after; hand-built, tests are disabled in our configure) and After Effects 2026 with the
reporter's project: 114 logged 8 oversized runs and drew the error text garbled in places; patched 0, no garbling, no crash.

### `neutron-zzzzzzzzzzzzzy-winewayland-primary-monitor-origin.mypatch` (2026-10-13) — Premiere clicks landed above the pointer (multi-monitor GNOME)
GitHub Neutron#16: on a reporter's GNOME desktop (4K @125% placed 443 logical px lower than the 1080p @100% beside it) the bottom
of Premiere's maximized window could not be clicked; clicks landed above the pointer. No output was at logical (0,0), so the
arrangement made the first output primary at (0,443) — Windows always has the primary at (0,0), and Premiere computes its
maximized position as if work-area coordinates were primary-relative, so it maximized 443 px lower, past the bottom of the
virtual screen, where every pointer position was clamped to the screen edge. After overlap resolution the layout is now
translated so the primary sits at the origin (others may be negative, as on Windows); origin-anchored and single-monitor layouts
are unchanged. Kill switch `NEUTRON_PRIMARY_ORIGIN=0`. Verified with `preserved-fixes/harnesses/monitors.c` and Premiere 2026 in
nested mutter 51 with the reporter's layout: before, primary (0,354) and Premiere maximized at (0,882)-(2240,2282) on a monitor
ending at 1843; patched, primary (0,0), Premiere maximized at exactly the monitor and the pointer reached the last row (y=1399).

### `neutron-zzzzzzzzzzzzzz-winepulse-endpoint-names-like-windows.mypatch` (2026-10-13) — Premiere's audio device names cut alike
Premiere's Audio Hardware list (MME only; Premiere has no WASAPI choice) showed every device cut to 31 characters and both
Scarlett Solo inputs as "Microphone (Scarlett Solo (3rd " (operator, while testing Neutron#17). MME's szPname is
MAXPNAMELEN WCHARs and winmm fills it with the endpoint's friendly name cut to fit — Windows cuts too, but its friendly
name is "<endpoint> (<adapter>)", so what tells a card's endpoints apart comes first; mmdevapi named every endpoint
"Microphone (<PulseAudio description>)" / "Speakers (…)", and that description is "<card> <endpoint>". winepulse now splits
the description into card (PipeWire `device.description`, or for PulseAudio the part before `device.profile.description`)
and endpoint and returns them for DEVPKEY_Device_DeviceDesc / DEVPKEY_DeviceInterface_FriendlyName (monitors keep
"Monitor of " on the endpoint part); mmdevapi builds "<endpoint> (<card>)" from them. Unsplittable descriptions (virtual
devices, the default "PulseAudio Input/Output") keep their names; endpoint GUIDs (keyed by node name) do not change. Kill
switch `NEUTRON_ENDPOINT_NAMES=0`. Verified with `preserved-fixes/harnesses/mme-device-names.c` on the operator's devices
(116: 12 of 14 cut, Scarlett inputs collide; patched: "Input 1 Mic (Scarlett Solo (3rd" / "Input 2 Inst/Line (Scarlett
Sol", "Analog Stereo (Built-in Audio)" whole, no collision; kill switch = 116 exactly), a PulseAudio-form null sink ("Line
Out (Neutron Test Card)") and Premiere 2025 in the clean room (new names, no duplicates). Long names are still cut at 31,
as on Windows. The Scarlett's "(Not working)" label in Premiere also appears with the kill switch: not this change.

### `neutron-zzzzzzzzzzzzzzz-dsound-description-wavedeviceid.mypatch` (2026-10-13) — Premiere: every named audio device "(Not working)"
Premiere's Audio Hardware showed "(Not working)" on every named device (Scarlett, Easy Effects, built-in) once selected and fell
back to System Default; a named Default Input kept the voice-over button greyed (operator, testing Neutron#17). Wine's MME was
fine (`harnesses/mme-open-each.c`). Premiere's audio backend ("DirectSoundHelper": Premiere 2025 dvaaudiodevice 25.3, and the
code in Premiere 2026's exe) maps MME devices to endpoints through dsound's CLSID_DirectSoundPrivate IKsPropertySet,
DSPROPERTY_DIRECTSOUNDDEVICE_DESCRIPTION_W (id 6): WaveDeviceId = the MME number, DeviceId = the ID it stores. Wine never set
WaveDeviceId (or DataFlow), so named devices got the fallback ID "<MME name>-out" (seen in Premiere's memory), which matched no
endpoint's PKEY_AudioEndpoint_GUID on selection. DescriptionW now returns the waveOut/waveIn device whose
DRV_QUERYFUNCTIONINSTANCEID is the endpoint's ID, and its DataFlow, as Windows does (ENUMERATE_W already numbered this way).
Kill switch `NEUTRON_DSOUND_WAVE_ID=0`. Verified with `harnesses/dsound-wavedeviceid.c` (116: WaveDeviceId untouched for all 14
devices; patched 14/14; kill switch = 116) and Premiere 2025 in the clean room (Easy Effects output: no label, sound plays;
Scarlett Input 1: voice-over enabled).

### `neutron-zzzzzzzzzzzzzzzz-ntdll-appenv-per-app-environment.mypatch` (2026-10-13) — Dynamic Link: After Effects started by Premiere ran with Premiere's settings
Operator, clean room AE2026 on 117, Premiere 2026 → File → Adobe Dynamic Link → New After Effects Composition with After
Effects closed: *"AE opens, no splash screen, Composition panel is blank and black, UI appears fine."* AfterFX.exe carried
exactly Premiere's environment: a Wine child gets its parent's Windows block from the server (`init_startup_info`) and its
Unix environ through fork() (`spawn_process`), and `neutron launch` sets per-app settings only on the process it starts.
The profiles conflict (Premiere's NEUTRON_D2D_COMPOSEREAD paints AE's canvas white; AE needs NEUTRON_DXVK_EXPORT_TEXTURES
and NEUTRON_WL_ORPHAN_TOPLEVEL), so no single environment serves both. `init_startup_info` now calls
`neutron_apply_app_env`: it reads `<prefix>/neutron-appenv.conf` (written by `neutron launch` on every launch: one
section per installed app exe, named by its Windows image path, `KEY=VALUE` sets / `-KEY` clears, including
`NEUTRON_APP=<profile>`); when the image path names a section (case-insensitive) and the inherited NEUTRON_APP differs,
it applies the section to the Windows block (`set_env_var`) and the Unix environ (`setenv`/`unsetenv`) before any module
reads them, and logs one ERR line `neutron-appenv: <image> started from <app>: applied its own environment (N set, M
cleared)`. A direct launch already carries its own NEUTRON_APP and is left alone, so command-line overrides still win
there. Kill switch `NEUTRON_APPENV=0`. Verified: `preserved-fixes/harnesses/appenv-spawn-test.sh` (stock 117 fails the
apply / case / grandchild cases; patched 6/6: Windows block, getenv via WINEDLLOVERRIDES load order, and a grandchild's
/proc environ); operator on the clean room with the patched ntdll: *"splash shows, comp draws, scrubbing is smooth"*.
⚠️ `/proc/<pid>/environ` is an exec-time snapshot — the rewritten process itself still SHOWS the parent's values there;
check its children or the ERR line.

### `neutron-zzzzzzzzzzzzzzzzz-winewayland-clip-gpu-children-to-ancestors.mypatch` (2026-10-13) — Lightroom Classic What's New videos drawn outside the pop-up
Operator, clean room LrC 15.4.1: *"All of the videos are on screen and not clipping in the pop up like they should."* The
videos are D3D11 swapchains on children of a scrolled ClipView; winewayland shows each GPU child as a wl_subsurface at
its full rect, and a Wayland subsurface is not clipped by its parent (upstream does not clip either; X11 gets it from X
child windows). win32u now records each Vulkan present's buffer size on the client surface and brackets the present
with `client_surface.present_busy` (measured with WAYLAND_DEBUG: NVIDIA's WSI sends every request for the surface —
syncobj acquire/release points, attach, damage, commit — inside vkQueuePresentKHR, FIFO 462/462 and MAILBOX 458/458).
winewayland intersects every ancestor's client area (`neutron_ancestor_clip`): entirely outside → 1x1 placed BELOW the
toplevel (kept mapped: a detached surface wedges present-wait); an edge an ancestor cuts rounds inward with a matching
`wp_viewport_set_source` crop (only with a known buffer size: out_of_buffer is fatal); touching edges keep the outward
rounding (his call — inward measurably thickened LrC Develop's border, Premiere's old black-L mechanism). A crop change
made outside a present is committed at once, synchronized with the parent (set_sync / commit / parent commit /
set_desync), and one made during a present right after it — playing videos had flickered at the clip edge, a STOPPED
video kept a stale 1x1 crop and vanished. OpenGL client surfaces keep the old behavior. Kill switch
`NEUTRON_CLIENT_CLIP=0`. Verified: `preserved-fixes/harnesses/clipped-gpu-child.c` + `-check.py` (every pixel,
native `spectacle -m`): stock 118 fails all 8 checks, patched passes all (render thread, scrolling container, stopped
video, touching edges); 60 s MAILBOX stress scroll, ~61k presents, no protocol error; cost measured (diagnostic build):
ancestor walk ~1-2.5 us per update, 0 busy waits in Premiere, 1 of ~65k in the stress run. Operator, clean room: What's
New *"no flicker, videos stay inside, none disappear"*; LrC Develop pixel-identical to shipped at all four edges;
Premiere unchanged (A/B: same playback jitter on shipped).

### `neutron-zzzzzzzzzzzzzzzzzzzz-dxcore-real-adapter-identity.mypatch` (2026-10-14) — DXCore names the real GPU and answers its queries
Found on GitHub Neutron#18 (AMD; Photoshop "DirectX unavailable"). DXCore took wined3d's identity: with the GL renderer a
guess when the driver can't report PCI IDs or the card isn't in wined3d's table (RTX 5070 -> "GTX 470" 10de:06cd; RX 7900 XT
0x744c -> an older Radeon), while DXGI/D3DKMT/Vulkan name the real card; IsValid/IsAttributeSupported/IsPropertySupported were
FALSE stubs and CreateAdapterList ignored its filter. Users: Photoshop (LibXPUInfo, sniffer), Premiere (GPUSniffer, app), Media
Encoder, onnxruntime. Now: PCI IDs + name from the display device whose DEVPROPKEY_GPU_LUID matches (as Wine's win32u tests
map it); IsValid TRUE; D3D11/D3D12 graphics + D3D12 core compute supported for such a GPU (ML/media not); IsPropertySupported
= what GetProperty implements; CreateAdapterList filters on the modelled attributes only (ML/media filters keep listing every
adapter, so onnxruntime/DirectML see what they did before). Kill switch `NEUTRON_DXCORE_IDENTITY=0`. Verified on the RTX 5070:
`preserved-fixes/harnesses/gpu-report.c` (DXCore = DXGI = D3DKMT = Vulkan: RTX 5070 10de:2f04, IsValid/D3D11/D3D12/compute 1;
kill switch = old output); Photoshop 2026 still finds and uses the GPU (sniffer 2 displays + 1 device, D3D12 in sniffer and
app), adapter-list counts unchanged; Premiere 2026 CUDA initializes. NOT yet shown to fix AMD (waiting on gpu-report data).

### `neutron-zzzzzzzzzzzzzzzzzzz-winmm-keep-capture-remainder.mypatch` (2026-10-13) — mic audio dropped when capture packets are large
Found while chasing Premiere 2026's playback jumps (operator: *"the audio cuts out and jumps with the footage"*). Since
11.10-117 Premiere opens its MME input at startup and keeps it running. With `PULSE_LATENCY_MSEC=90` (set by the CLI
since 08-17) PipeWire gave the Scarlett's Mic 1 a 180 ms capture period; when Premiere's ~10 small waveIn buffers could
not take a whole 8640-frame packet, `WID_PullData` dropped the rest ("losing 7040-7936 frames", 7 in 75 s with Premiere
idle). It now keeps those frames for the next buffers the app queues (new audio waits in the 1 s device buffer);
`waveInReset` discards them, close frees them. The ACM (non-PCM) path still drops a converted packet's rest (unchanged).
Kill switch `NEUTRON_WINMM_KEEP_CAPTURE=0`. Verified: `preserved-fixes/harnesses/capture-gaps.exe mme NeutronToneSrc 20
10 20` + `PULSE_LATENCY_MSEC=180` + `tone-continuity.py WAV 997` — 11.10-119 lost audio in 6/7 runs (31-38 drops), patched
0/5 (0 drops, 0 phase jumps), kill switch 2/3; 10 ms packets identical either way. Premiere 2026 with it: 0 drops in a
33-minute session. ⚠️ It does NOT fix the playback jumps: those come from the 180 ms chunks themselves (operator, run 6
with `PULSE_LATENCY_MSEC` off: *"playback is smooth, no audio dropouts"*).

### `neutron-zzz-ps2026-complete.mypatch` (2026-07-20) — PS 2026 dev-tree delta (16 files) ⚠️ REVERTS FIVE EARLIER FIXES
Made by diffing the hand-edited dev tree against a reference build of the patch set (wiki PS2026-PERFECT.md), so it
carries the dev tree's fixes (dwrite HitTestPoint, welcome-dismiss, dock, the SetWinMonitor wiring) AND undoes every
patch-set change the dev tree never had. Found 2026-10-15 by listing the NEUTRON-commented lines it removes:
1. `server/user.h` `scale_dpi()` signed arithmetic (`neutron-server-scale-dpi-sign`): reverted. A DPI-unaware read of a
   maximized window again returns left = 25565278 (measured: LrC main frame, 168 dpi, `rectprobe`).
2. `dlls/win32u/dce.c` dark fresh-surface fill: reverted. Restored by `…-win32u-fresh-surface-dark` (2026-10-15).
3. `dlls/win32u/dce.c` BeginPaint → `neutron_break_validate()` (`neutron-win32u-wmpaint-circuitbreaker`): reverted. The
   WM_PAINT breaker's per-window count is never reset, so every window loses one legitimate paint per 2000; fires in
   Animate and Premiere logs on 124.
4. `dlls/dwmapi/dwmapi_main.c` P2c caption-button width fallback: reverted (a workaround for 1's garbage rects).
5. `dlls/win32u/window.c` NEUTRON_SHELL_FIX HSHELL_WINDOWREPLACED block: replaced by the newer "Path A" version on
   purpose (not a revert).
1 and 3 restored by `…-restore-ps2026-reverts` (2026-10-15); 4 left out (a workaround for 1).
AUDITED 2026-10-18 for reverts without a NEUTRON comment (`neutron/preserved-fixes/harnesses/revert-audit.py`: every line it
removes that an earlier patch added, every line it adds back that an earlier patch removed, in build order): 7 of 48 hunks.
Five are the items above; the other two keep the earlier code's behavior (winewayland `preferred_scale` set via a variable plus
the per-monitor DPI post; the OWL document match widened to PS 2026's `OWL.Document`). No further reverts. In the 136 source
the scale_dpi sign, breaker reset and dark fill are present; the doc-create geometry trace in this patch is env-gated off.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-dpi-walk.mypatch` (2026-10-15) — child window DPI computed once at the top-level; lock-free session block check
`get_win_monitor_dpi()` recursed up the parent chain and looked up the DPI awareness context (shared object, session
mutex) and the parent at every level, using only the top-level's. It now walks up and computes once (same result:
`harnesses/dpinest.c`, 36 values identical, 3 awareness contexts × 2 monitors). `find_shared_session_block()` checks
the last block lock-free (blocks are never changed or freed once listed). Depth 25: GetDpiForWindow 1144 → 531 ns,
MapWindowPoints 2467 → 1319 ns. LrC Select Subject (GPU on): get_win_monitor_dpi 10.4% → 5.5% of the UI thread,
find_shared_session_block 3.4% → 0.6%. Kill switches `NEUTRON_DPI_WALK=0`, `NEUTRON_SESSION_BLOCK_CACHE=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-copy-visible-bits-only.mypatch` (2026-10-15) — LrC "duplicated text lines": copy only the moved window's visible pixels
Windows copies a moved window's pixels only where it was visible before AND after the move, minus its update region,
and repaints the rest (ReactOS `co_WinPosSetWindowPos`, CopyRgn = VisAfter ∩ VisBefore). The server already invalidates
the rest, but `move_window_bits()` excluded only the window's OWN update region; for a WS_CLIPCHILDREN container the
invalidation lands in its children, so the whole old rectangle was copied, including what a sibling had just been
moved over. LrC's Masks list rows (clip-sibling containers) move down one at a time; the first row's image ran down
the list ("Mask 7" in six rows for >300 ms in frame dumps). `apply_window_pos()` now takes the visible region before
the move (server `get_visible_region`, DCX_WINDOW) and the copy is clipped to it. Harness `rowcascade.c` (Windows: 1):
nested 5 → 1, plain 1 → 1, layered 1 → 1. Kill switch `NEUTRON_COPY_VISIBLE_ONLY=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-copy-before-shape.mypatch` (2026-10-15) — no blank frame when a layered window is resized
A resized window gets a new, empty surface; `update_surface_region()` (whose `window_surface_set_shape()` flushes)
ran before `move_window_bits_surface()` copied the old contents in, so the driver committed the empty surface first.
LrC's Masks panel (layered) showed a whole-panel blank frame on every resize. Now the shape update and flush follow
the copy. Harness `resize-blank.c`: layered 6 blank frames → 0, plain 0 → 0. Kill switch `NEUTRON_COPY_BEFORE_SHAPE=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-user32-window-info-shm.mypatch` (2026-10-15) — user32 answers the basic window queries from shared memory
Windows' user32 answers IsWindow, GetParent, GetWindow, GetWindowLong and GetWindowThreadProcessId from the handle
table and desktop heap mapped into every process; here each was a system call. The server now also publishes each
window's style, ex-style, id, instance, user data and extra bytes in `window_shm_t` (next to window-tree-shm's links);
user32 maps the session section read-only and answers this process's windows from it (handle-table queries and
GetWindow links for any window). Other processes' windows for GetParent/GetWindowLong, GWLP_WNDPROC, GWLP_HWNDPARENT,
DWLP_DLGPROC, GW_ENABLEDPOPUP and every error path still go to win32u. Protocol 946 (wineserver + ntdll + user32 move
together, both arches). Per call 51-85 → 5-10 ns. `NEUTRON_WININFO_VERIFY=1` cross-checks every answer with win32u:
0 mismatches in 22 M harness calls (`harnesses/wininfo-bench.c`, 64/32-bit, cross-thread/-process, 16-bit handles,
dialogs, destroyed windows) and 1.6 M LrC calls. Did NOT shorten LrC's Select Subject repaint delay (4 paired runs):
that is ~160 ms of UI-thread work, ~2/3 LrC's own. Kill switch `NEUTRON_WININFO_SHM=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-capture-tracking.mypatch` (2026-10-15) — no WM_MOUSELEAVE to a captured window
LrC's panel scroll bars (ScrollBar class, tracked by LrC) stopped "the moment the mouse hovers outside of the scrollbar"
while dragging: get_mouse_window() (TrackMouseEvent hover/leave) used the window under the cursor and posted
WM_MOUSELEAVE to the bar that held the capture. Windows/ReactOS track the window that gets the mouse messages — the
capture window, HTCLIENT — so the leave only comes after release. 100-px thumb drag drifting 0/30/90 px sideways: moves
100/100/100 (switch off: 100/22/16); hover highlight still clears after release. Kill switch `NEUTRON_CAPTURE_TRACKING=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-noactivate-click.mypatch` (2026-10-15) — a click does not activate a WS_EX_NOACTIVATE window
"Does not become the foreground window when the user clicks it" (MSDN). process_mouse_message activated it on
MA_ACTIVATE regardless. LrC's Masks panel (NOACTIVATE) took the activation on every click; LrC then released its drag
handle's capture (~90 ms after the press) and re-activated the frame: dragging the panel "only moves a little then is
stuck". Now the panel follows a (−133,+98) drag exactly; switch off: it does not move. Kill switch
`NEUTRON_NOACTIVATE_CLICK=0`. (The existing NOACTIVATE rule covered SetActiveWindow/SetFocus only.)

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-winewayland-popup-topmost-only.mypatch` (2026-10-15) — LrC Masks panel no longer floats over other apps
Only a WS_EX_TOPMOST owned window becomes an xdg_popup (menus, dropdowns, tooltips are all topmost by the time they
show); a normal owned window is a subsurface of its owner, as an owned window stacks on Windows. The panel (ex 08080080,
not topmost) was an xdg_popup that KWin kept above every app. His check: panel stays behind other apps, menus fine.
Kill switch `NEUTRON_POPUP_TOPMOST_ONLY=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-caption-text-and-stale-redraw.mypatch` (2026-10-15) — LrC title bar one module behind
Lightroom retitles its frame with WS_VISIBLE cleared around SetWindowText (SetWindowLong off, SetWindowText, back on);
DefWindowProc(WM_SETTEXT) skipped the caption repaint of an invisible window, so the title bar showed the previous
module until the next switch. On Windows the compositor draws the caption from the text regardless. Now WM_SETTEXT
without WS_VISIBLE marks the caption stale (`WIN_CAPTION_STALE`) and WS_VISIBLE coming back (set_window_long,
set_window_style_bits) redraws it (WM_NCPAINT). The caption text is the window's own text, not a WM_GETTEXT sent to
the app, as on Windows (`harnesses/caption-cache.c`: ALPHA→BRAVO). Kill switch for the text source only:
`NEUTRON_CAPTION_TEXT_SEND=1`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-window-tree-shm.mypatch` (2026-10-15) — GetWindow and friends from shared memory ⚠️ PROTOCOL BUMP
The rest of LrC's Masking-open cost was ~220,000 wineserver requests/s, 165,000 of them get_window_tree: its UI
framework calls GetWindow ~135,000×/s (GW_CHILD/GW_HWNDNEXT) and GetDlgItem ~30,000×/s. Windows reads the tree from the
desktop heap in user mode. `window_shm_t` now carries parent/owner/next/prev/first/last child + has_region +
pixel_format, refreshed by the server on every list change; win32u answers get_window_relative, the
siblings/children NtUserBuildHwndList lists, the no-region get_window_region and the plain surface clip from it, and
apply_window_pos no longer computes an owner hint (a WindowFromPoint request) for child windows. Masking open 0.9 / 0.8 s
(kill switch 2.5 s; 13.5 s before today). `NEUTRON_TREE_VERIFY=1` cross-checks every shared answer with the server
(0 mismatches). Kill switch `NEUTRON_TREE_SHM=0`. **Protocol version bumped — wineserver, ntdll and win32u of BOTH
arches must come from one build.**

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-restore-ps2026-reverts.mypatch` (2026-10-15) — re-apply scale_dpi sign + breaker reset
Re-applies the two fixes `neutron-zzz-ps2026-complete` reverted: `server/user.h` scale_dpi signed arithmetic (unaware
GetWindowRect of LrC's maximized frame: left 25565278 → −3) and BeginPaint → `neutron_break_validate()` (`harnesses/
paint-breaker.c`: 2 of 4500 paints drained → 0). Not restored: dwmapi P2c (only worked around the garbage rects).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-winewayland-zorder-reuse.mypatch` (2026-10-15) — Lightroom Masking lag, part 1
"Significant lag when I click on masking": the first Masking open of a session builds ~90 windows and took 13.5–14.5 s
(nested KWin, clean-room LrC 15.6, runtime 124). The subsurface restack ran ~800×/s and changed nothing; 48% of the UI
thread was its phase-A walk of the Win32 tree (a GetProp by name, a monitor-dpi lookup + GetWindowRect and two
GetWindowRelative per window, each a wineserver round trip). A process-wide `neutron_zorder_generation`, bumped on
every change the mirror follows (z-order move, show/hide, destroy, style, subsurface role, client wl_subsurface), lets
`neutron_zorder_get()` reuse the last walk per toplevel; rects are read only for the opt-in temporal rule, the CEF-host
property only for client-surface windows (re-read on every reuse). Phase B unchanged. 5.1 / 4.5 s. Kill switch
`NEUTRON_ZORDER_REUSE=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-winewayland-roleless-flush.mypatch` (2026-10-15) — idle CPU: role-less windows reflushed forever
The role gate (2026-09-01, xdg-shell: no buffer before the role) refused a role-less window's flush by FAILING it; win32u
keeps the bounds dirty and retries on every message-loop pass, forever for a window never shown. Lightroom's four hidden
"Shadow" windows (layered, per-pixel alpha) were reflushed ~460×/s each and held its UI thread at 45% CPU at idle (90%
in `window_surface_flush`, the alpha-shape pass). The gate fired in 63 of the operator's 65 recent logs. Now the flush
is consumed, `wayland_window_surface_note_roleless()` records the unpublished contents, and the role assignment requests
an expose of the whole surface (same moment, same pixels as the retry). Only never-shown windows are role-less (a hide
keeps the role). LrC idle 45% → 8.6%. `harnesses/roleless-show.c` (per-monitor aware; a DPI-unaware window goes through
win32u's scaled wrapper, whose flush always succeeds, and never retried): never-shown + kill switch 1570 ms CPU / 3 s,
fixed 50 ms; contents correct on show in all four cases. Kill switch `NEUTRON_ROLELESS_CONSUME=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-winewayland-zorder-scan-reuse.mypatch` (2026-10-15) — Lightroom Masking lag, part 2; `NEUTRON_ZORDER_VERIFY`
Phase B's two whole-tree scans (`wayland_client_subsurfaces_of`, `wayland_owned_subsurfaces_of`) were then the largest
restack cost: 34% of LrC's UI thread after "Select Subject". Reused per (kind, parent, generation); every way a window
JOINS a set bumps the generation after the change is in place (the `make_subsurface` bump moved below its field
assignments; `set_client_surface` added). Both lists only propose windows; restack_apply re-validates live, so a stale
extra is dropped. `NEUTRON_ZORDER_VERIFY=1` (test switch, off) recomputes every reused walk and scan and logs
`neutron-zverify: STALE`: 0 through Masking, Select Subject, close/reopen, photo switching, Library↔Develop. Masking open
4.1 / 4.1 s; Select Subject busy period 2.5 → 1.5 s. Off with `NEUTRON_ZORDER_REUSE=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-fresh-surface-dark.mypatch` (2026-10-15) — Lightroom "empty white boxes"; restores a lost fix
The white boxes in the Masks panel during Select Subject are the fresh-surface fill: the flyout grows by a row while the
UI thread is busy, win32u copies the old contents into the larger surface, and the rest stays the fill until the app
paints (a diagnostic magenta fill turned the boxes magenta). The fill is now opaque dark grey (0xff202020; 0x20 bytes
below 32 bpp). This restores "initialise a fresh surface to a dark neutral", which `neutron-zzz-ps2026-complete`
reverted by accident on 2026-07-20 (see its entry above). No kill switch (a fill colour).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzz-opencl-command-queue-with-properties.mypatch` (2026-10-15) — OpenCL 2.0 queue export (GitHub Neutron#18)
Premiere 2026 crashed at startup on AMD with ROCm's OpenCL 2.1: its GPU check (GPUSniffer) created a context and died
with c06d007f (delay-load procedure not found). Wine's OpenCL.dll exported only the 1.0–1.2 API; Windows' (the Khronos
loader) exports every version, and `clCreateCommandQueueWithProperties` is the only OpenCL function Premiere, After
Effects, Media Encoder, Photoshop, Audition or Lightroom Classic import that Wine lacked. `make_opencl` now emits it
(`%extra_newer_functions`, with `cl_properties`/`cl_queue_properties`); regenerated from the pinned registry (the
unmodified generator reproduces the current files exactly). No kill switch: an added export changes nothing for code
that doesn't call it. NVIDIA: `opencl-probe` creates its queue through it and runs a kernel correctly; GPUSniffer and
Photoshop's sniffer unchanged. AMD/ROCm (reporter, RX 6750 XT, 10-15): crash gone; GPUSniffer lists `gfx1030`
(Vendor AMD, 12272 MB) as a GPU-computation device, and Premiere's Renderer reads "Mercury Playback Engine GPU
Acceleration (OpenCL)".

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzz-mixed-dpi-maximize.mypatch` (2026-10-14) — maximize on a non-primary monitor at mixed DPI
Illustrator maximized on a monitor that was not Wine's primary, on a desktop whose monitors differ in DPI, came out
portrait-width with its configure rejected or too tall with its menu bar above the screen (240+ rejections). Three
causes, three kill switches: (1) win32u `monitor_from_rect()` (upstream) compared a per-monitor-aware caller's RAW
rect with monitors at the SYSTEM dpi, so the landscape monitor's origin resolved to the portrait monitor and the
#20 follow-output never moved the window — now raw vs raw (`NEUTRON_MONITOR_RAW_LOOKUP=0`); (2) follow-output
converted the compositor's size at the scale of the monitor being left (823x1463 → 1646x2926) — now at the output's
own scale (`NEUTRON_FOLLOW_SCALE=0`); (3) the maximized work-area measurement was one value for every output — now
per output name, persisted in the prefix file after the legacy first line (`NEUTRON_WORKAREA_PER_OUTPUT=0`).
Nested KWin, #20 layout at 175%/200%: every case clean once the output has a measurement; the first maximize ever on
a panel-less output can still come out misplaced in that session. His desk: the 4K unchanged.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzz-winewayland-kde-primary.mypatch` (2026-10-14) — Wine's primary monitor = the desktop's primary (KDE)
Wine made the output at the layout's origin primary; Windows' primary is the one the user chose. On KDE the desktop
process now reads `kde_output_order_v1` (first output = primary) on a throwaway connection, because KDE marks the
protocol internal and an unknown event would kill the connection it arrives on; any failure keeps the old rule. The
existing translation puts the primary at (0,0), others possibly negative. App processes do not ask KDE: they take the
primary whose arrangement matches win32u's monitors, so a change of primary mid-session (KWin sends clients nothing
for it) cannot split them from the monitor list; it takes effect when the prefix's Wine restarts. Kill switch
`NEUTRON_KDE_PRIMARY=0`. Verified on a nested KWin: #20 layout → DISPLAY1 = KDE's landscape primary and Illustrator
maximizes full size there (=0: the #20 portrait-width window at mixed scales); the operator's desk unchanged.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzz-winewayland-maximized-crop.mypatch` (2026-10-14) — a maximized window's frame on the next monitor
Operator: *"I'm seeing a sliver of app on my right monitor again."* A maximized window's rect overhangs its work area
by the frame (as on Windows); the surface carried the overhang and xdg geometry does not clip, so KWin drew the frame
on the neighboring monitor (5 px from Audition and Lightroom, 3 px leftward from a window maximized on the right-hand
monitor). The frame-spill crop stopped once the maximized configure was acked, so any app that repainted got it back.
Windows (DWM) keeps the rect but does not draw the overhanging border: a maximized toplevel now shows only its
work-area part plus its client area. Owned windows larger than their monitor (Premiere's "DroverLord" main UI, a
subsurface, 4 px) get the same crop. Popups of a cropped window are placed from its surface-local origin (Audition's
File menu was 4 px off its menu-bar item). Kill switch `NEUTRON_MAX_CROP=0`. Verified on a nested KWin laid out like
the operator's desk with clean-room Audition, Lightroom Classic, Premiere, InDesign and harnesses/maxsliver.c.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzz-winewayland-follow-output.mypatch` (2026-10-14) — a maximized window sized for the wrong monitor
Reporter (Neutron#20, portrait screen at the layout origin, KDE primary = the landscape one): *"it takes the 1080x1920
size for the maximized window"*. On Wayland the compositor picks the output; win32u kept its own idea (Wine's primary,
the portrait screen), Illustrator maximized for it, and KWin showed the window on the landscape output at portrait size.
`wl_surface.enter/leave` now track a surface's outputs. A maximized or fullscreen toplevel on exactly one output whose
win32u monitor differs is moved onto that output's monitor (frame overhang kept, or the compositor's size at the work
area origin), with SWP_FRAMECHANGED so an app that computes its own client area recomputes it. Kill switch
`NEUTRON_FOLLOW_OUTPUT=0`. Verified on a nested KWin with clean-room Illustrator: 1440 px wide before, 2560x1440 after.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzz-mountmgr-removable-media-type.mypatch` (2026-10-14) — SD cards and USB sticks are removable drives
udisks flash/thumb (or removable) media came out DEVICE_UNKNOWN, i.e. DRIVE_FIXED; Windows says DRIVE_REMOVABLE.
Lightroom Classic listed a card under Files instead of Devices and did not select it in Import. Now DEVICE_HARDDISK
(DRIVE_REMOVABLE), as the macOS backend maps removable media; a USB hard disk stays fixed. Kill switch
`NEUTRON_MOUNT_REMOVABLE_TYPE=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzz-mountmgr-announce-on-mount.mypatch` (2026-10-14) — Lightroom Classic opened Import before the card was mounted
Reporter (Neutron#15): *"Lightroom pops up the import dialog. However, the card hasn't actually been mounted yet"*. Every
udisks add/PropertiesChanged was broadcast as DBT_DEVICEARRIVAL (6 arrivals for one card in the mock, one on UNMOUNT).
Now arrival when the drive gets a mount point and removal when it loses one. Kill switch `NEUTRON_MOUNT_NOTIFY_MOUNTED=0`,
read on the Unix side (services.exe gives winedevice a registry-built Windows environment). Harness
`preserved-fixes/harnesses/udisks2-mock/`. Operator, real SD card: passed.

### `neutron-zzzzzzzzzzzzzzzzzzzzzz-winewayland-deact-end-menu.mypatch` (2026-10-14) — dropdowns stay open after switching apps
Operator: *"the dropdowns are also persisting on the top of everything when switching between apps"*. The focus-leave
handler's WM_CANCELMODE only ends a menu owned by the foreground window; Lightroom Classic's panel dropdowns are popup
menus owned by a ComboBox child. Now NtUserEndMenu() when focus leaves the process and the thread is in menu mode.
Kill switch `NEUTRON_DEACT_ENDMENU=0`. Operator check (clean-room Lightroom Classic): passed.

### `neutron-zzzzzzzzzzzzzzzzzzzzz-winewayland-output-transform.mypatch` (2026-10-14) — rotated (portrait) monitors reported landscape at the wrong dpi
Reporter (Neutron#20, AMD, KDE): Illustrator 2026's menus are drawn at about half size inside an oversized white pop-up;
their second screen is a 1080x1920 portrait at (0,0). `wl_output.mode` is in the panel's hardware orientation, before the
output transform, and winewayland never read the transform (upstream 11.10 doesn't either): the portrait screen became a
1920x1080 monitor, our per-monitor dpi made it 96 x 1920/1080 = 171 dpi, and its rect pushed the other monitor sideways.
The transform from `wl_output.geometry` is now kept per output and every mode size that reaches win32u goes through
`wayland_output_mode_width/height()` (arrangement, monitor rect, dpi, work-area inset, mode list); modes carry
dmDisplayOrientation DMDO_90/180/270 as winex11 maps RandR rotations. Unrotated outputs are unchanged. Kill switch
`NEUTRON_OUTPUT_TRANSFORM=0`. Verified on a nested KWin with one rotated output
(`preserved-fixes/harnesses/kwin-nested/start.sh`): `monitors.exe pm` went from DISPLAY1 (0,0)-(2560,1440) dpi 171 +
DISPLAY2 at (2560,326) to (0,0)-(1440,2560) dpi 96 + (1440,581) dpi 96 (the compositor's layout); clean-room Illustrator
2026's File and Edit menus went from tiny text in a white box to normal size under the menu bar, at Wine 100% and 150%.

### `neutron-zzzzzzzzzzzzzzzzzz-winewayland-crop-origin.mypatch` (2026-10-13) — Premiere Program Monitor black line; pointer 5 px off in maximized Premiere
Operator: *"the black line is back on the left side of the program monitor"* (present on shipped 117 too). A maximized
Premiere keeps the frame-inflated window rect (-5,51) 3850x2114 (since 11.10-78's maxkeep), so the frame-spill crop
shows it from window x 5 (`neutron-overhang: full=3850x2114 clipped=3840x2109`). Client subsurfaces were positioned
from the window origin: the Program Monitor's layer at logical 965 instead of 962, leaving its first 5 columns
unpainted (screen cols 1684-1688 black) and covering 5 past its right edge. Same math for input: pointer motion landed 5
px left of the pointer. The crop origin applied in `wayland_surface_attach_shm` is now stored (`content_x/y`) and
`wayland_surface_content_origin()` is used by client and owned subsurface positions, pointer motion, confine and warp,
tablet and Wintab positions, and drag-and-drop. xdg_popup anchoring already accounted for it (maxgeom fix #2) and is
unchanged. Kill switch `NEUTRON_CROP_ORIGIN=0`. Verified: `preserved-fixes/harnesses/ptrcheck.c 180 overhang0`
(sized like maximized Premiere, crop on) with pointer screenshots — pointer tip minus crosshair dx 8 → 3 (exactly the
5-px crop; the rest is the arrow sprite); `clipped-gpu-child.c overhang` phase 6 spill past the container 6 px → within
the touching allowance. Operator, clean room Premiere 2026: *"black line is gone, clicks and tooltips line up.
playback is the same"*.

### `neutron-zzzz-winewayland-orphan-toplevel.mypatch` (2026-08-03) — After Effects splash screen
A `wl_subsurface` only displays when its PARENT surface is mapped. An owned window whose owner has
no `xdg_surface` yet became a subsurface of something not on screen, so it was never displayed at
all. AE shows its splash (an owned `#32770`, 1301x877) ~22,000 log lines before the main window
that owns it is mapped (`SHOW @ line 940` vs `configure_window hwnd=0x20064 @ line 22771`).
Promotes such a window to its own toplevel — but **only the outermost orphan**: the owner must be a
genuine root with no owner of its own. Without that test, a 503x764 dialog owned by the splash was
promoted too and appeared as a **ghost window behind it** (the failure the surrounding code's own
comment warns about). Ownership *depth* separates them; owner *visibility* does not, because both
are seen while their owner is still unmapped. Opt-in and off by default: `NEUTRON_WL_ORPHAN_TOPLEVEL=1`
turns it on, and only the After Effects launch profile sets it (on for every app, it ghosted Premiere's
splash).
⚠️ Named `zzzz-` deliberately: it must collate AFTER the four other patches touching
`dlls/winewayland.drv/window.c`, or both hunks fail.

## Diagnostic (`patches/diagnostic/`) — built only with `INCLUDE_DIAGNOSTIC=1`

### `neutron-present-timing.mypatch`
Present-cadence + blit-duration timing probe behind `NEUTRON_PRESENT_DEBUG`. Used to measure judder /
A-B pacing strategies.

### `neutron-uxp-present-probe.mypatch`
Reads UXP surface pixels before the present blit (diagnostic for the home-screen render investigation).

### `neutron-winewayland-dl-instrument.mypatch`
Temporary `ERR("NEUTRON-DL …")` markers in `winewayland.drv` (`window.c`, `wayland_surface.c`) tracing
`WindowPosChanging`/`WindowPosChanged` for the Photoshop `win_data_mutex` deadlock investigation.
Self-labeled **NOT for production** — re-apply only to re-instrument.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-winewayland-xrgb-opaque.mypatch` (2026-10-16) — every Wine window see-through where GDI drew, after Plasma 6.8
A plain (non-layered, unshaped) window's SHM buffer is XRGB8888, whose top byte is undefined; GDI leaves it 0 in
everything it paints (fills, text, blits), and winewayland copied it through unchanged. After the 2026-10-15 upgrade
to KDE Plasma 6.8.0 (KWin 6.8.0) that byte is composited as alpha: Lightroom Classic showed black panels, hollow
outlined text and no menu bar; Notepad, Photoshop and a bare GDI test window did not appear at all on the nested
desk. Every runtime back to 11.10-104 showed it, so not a code regression of ours; FreeType 2.15 (same upgrade) was
ruled out by running 2.14.3. The plain path now ORs 0xff000000 into every copied pixel, as the shaped path already
did. A/B on the same build, LrC on the nested KWin 6.8 desk: fixed (menu bar, identity plate, gray panels, solid
text) vs `NEUTRON_XRGB_OPAQUE=0` (all three symptoms back). Kill switch `NEUTRON_XRGB_OPAQUE=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-client-surface-subtree.mypatch` (2026-10-16) — LrC Masks panel boxes: update only the moved window's client surfaces
After every SetWindowPos win32u's `update_client_surfaces(toplevel)` updated EVERY client surface of the toplevel, and
winewayland's update walks each surface's ancestors (`neutron_ancestor_clip`, map_window_points per level). LrC's Masks
panel moves its rows one SetWindowPos at a time, so each row move redid every row's GPU thumbnail surface; during
Select Subject that kept the panel's grown area unpainted ~100-290 ms. A move that keeps z-order and visibility
(`SWP_NOZORDER`, no SHOW/HIDE) can only change `hwnd`'s own subtree, as on Windows, so only those surfaces are updated
now (z-order/visibility changes and the toplevel itself still update all). Nested KWin 6.8, clean-room LrC, GPU on,
4 Select Subject runs per arm from an empty panel: long resize->first-paint gaps 769 -> 531 ms total, UI-thread CPU
~1830 -> ~1510 ms per run; `wayland_client_surface_update` 50% -> 0.8% of Wine's samples in the gaps. Panel renders
correctly. Kill switch `NEUTRON_CLIENT_SURFACE_SUBTREE=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-resize-hold.mypatch` (2026-10-16) — LrC Masks panel boxes: a grown window waits until it has painted
When a visible top-level window grows onto a new surface, the old pixels are copied in but the new area is empty
until the app paints, and publishing at once showed it as a box: LrC's Masks panel grows during Select Subject and
lays its rows out for ~100-200 ms before painting. Windows' compositor keeps showing a resized window's previous
frame until it redraws (INFERRED); now `window_surface_flush` holds such a surface (bounds stay dirty) until the
server reports nothing in the window's tree needs painting (`get_update_region` UPDATE_PAINT|UPDATE_ALLCHILDREN),
at most 250 ms. Frame dumps, 2 Select Subject runs per arm: hold off = grown frames with an unpainted area reached
the compositor; hold on = 4 holds released "painted" after 134-249 ms, first published frame fully painted. His
check on the clean-room LrC: *"The box is gone now"*. Not covered: a window's first show; frames while rows move.
Kill switch `NEUTRON_RESIZE_HOLD=0`; `NEUTRON_RESIZE_HOLD_TRACE=1` logs each hold.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-wic-seed-skip-stale-busy-generation.mypatch` (2026-10-16) — Premiere ruler numbers pile up after zooming (Display Format = Frames)
His report (10-13): the timeline ruler *"numbers pile up ... It happens after zooming the timeline"* with the sequence's
Display Format = Frames. Each zoom step left the previous step's numbers on the ruler, fading under the new ones, and
the ruler got lighter. Cause, ours: windowscodecs `BitmapImpl_Create` mallocs the bitmap and never set the v3 counters
(`write_gen`, `write_locks_held`), so a bitmap could start with a garbage nonzero lock count and answer ~0 ("write lock
outstanding") for its whole life; d2d1's seed skip (`…zzzzzzzzzze`) compared that ~0 with the ~0 it recorded last time,
took it for "untouched", and published its stale texture over the content Premiere had written through its own lock.
Fix: windowscodecs sets both counters at creation and draws generations from one process-wide counter (a freed
bitmap's reused address can no longer match a recorded generation); the write-lock bookkeeping runs only once the
lock is granted (a refused lock used to count as held forever); d2d1 never compares or records ~0.
MEASURED, clean-room Premiere 2026, Hideout_1 copy, 8 zoom-ins then 9 zoom-outs, ruler captured each step:
131 = pile-up 2/2 runs; `NEUTRON_WIC_SEED_SKIP=0` = clean; fix with the skip on = clean (3 runs). Log on 131: the
ruler's 1775x102 bitmap answered ~0 from its first acquisition with no lock ever refused; 209 of 210 acquisitions
skipped. Disproved on the way: primitive blend (Premiere never calls SetPrimitiveBlend with a non-default mode).
⚠️ Cost: the skip now fires 0% in Premiere (131: 62.8% in the same zoom test, all on the false ~0 match) because
Premiere write-locks these bitmaps between our draws, so the upload is genuinely needed. The 2026-08-24 same-session
A/B credited the skip with 22 -> 24 fps while scrolling; that gain came from this bug. Kill switch for the skip is
unchanged (`NEUTRON_WIC_SEED_SKIP=0`). His check: pending.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-advapi32-transacted-registry.mypatch` (2026-10-17) — Adobe CoreSync helper crash during updates
During his Photoshop 27.8 → 27.11 update, Wine's crash dialog appeared for `CoreSyncCustomHook.exe`. Adobe's installer runs the
OLD CoreSync 7.8 helper with `--uninstall=… --mode=update`; it calls `RegOpenKeyTransactedW` at once, which Wine did not export
at all ("Call from 7BF91BD8 to unimplemented function ADVAPI32.dll.RegOpenKeyTransactedW, aborting"). The new 7.10 helper's
install pass also failed every `RegCreateKeyTransactedW` with error 120 (a stub). Wine has no transaction manager:
`NtCreateTransaction` hands out a placeholder handle and `NtCommitTransaction` succeeds, i.e. transactions already behave as
"commit immediately". Now `RegCreate/Open/DeleteKeyTransacted{A,W}` do the same: the plain operation (+ winreg.h prototypes).
Known difference: changes apply at once, not at commit; a rollback cannot undo them (NtRollbackTransaction is unimplemented).
MEASURED (lab, copy of the pre-update prefix, scratch runtime = 132 + this advapi32, test desktop): the 7.8 CoreSync and
CoreSyncExtension uninstall passes went from `EXCEPTION_WINE_STUB`, exit 1, to exit 0 with no stub exception; the helper went on
to move and mark its DLLs as Adobe intends. NOT BUILT yet (his call: hold until the sign-in test finishes).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-shell32-imagefactory-thumbnailonly.mypatch` (2026-10-17) — LrC Import: blank thumbnails for a card under Devices (Neutron#26)
Reporter: a card under **Devices** "shows the expected number of files but all the thumbnails are blank"; the same drive
under **Files** shows them. For a device source Lightroom Classic asks the shell for each photo's thumbnail with
`IShellItemImageFactory::GetImage({240,240}, SIIGBF_BIGGERSIZEOK|SIIGBF_THUMBNAILONLY)` (8 calls for 8 photos). Wine's
GetImage was a stub that returned S_OK with a blank 1x1 DIB, so Lightroom took the blank as the thumbnail. Windows fails a
thumbnail-only request when no handler produces a thumbnail; Wine has no thumbnail handlers, so it now returns
`WTS_E_FAILEDEXTRACTION` and no bitmap, and Lightroom falls back to reading the photo itself. Other flags unchanged (still
the blank DIB; an icon fallback would be the next step). Kill switch `NEUTRON_SHELL_THUMBONLY_FAIL=0` (PE-side getenv).
MEASURED (lab prefix on runtime 130 + this shell32 only, udisks2 mock card with 8 a6700 ARWs, test desktop): Devices
source shows real thumbnails; `=0` in the same setup brings back the white squares. His real-card check: PASSED (fix on: thumbnails; `=0`: white squares). SHIPPED in 11.10-134.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-ntdll-hang-report.mypatch` (2026-10-17) — hang report on the first critical-section timeout (Neutron#27, #19) — v2 (once per section/owner pair, Neutron#57) IN TEST 11.10-225
A timed-out critical section wait logged THAT a process was stuck ("blocked by 01b8"), never WHERE. Now, on the first
timeout in a process (5 s), `RtlpWaitForCriticalSection` also logs one `neutron-hang:` line per thread: thread name, where
it executes, and return addresses on its stack as `module+offset`, OWNER and WAITER marked. Per thread: NtOpenThread →
NtSuspendThread → NtGetContextThread + TEB StackBase → NtReadVirtualMemory (32 KB from SP) → NtResumeThread; analysis after
the resume. Frames = stack scan (value inside an executable MEM_IMAGE region AND preceded by a call instruction), module
names via MemoryMappedFilenameInformation, ranges cached (256). No heap / loader / PEB lock while a thread is suspended;
the gate read skips the PEB lock if that is the contended section. Once per process (InterlockedCompareExchange). Kill switch
`NEUTRON_HANG_REPORT=0`.
MEASURED (lab runtime = 134 + this ntdll, x86_64 + i386): `deadlock.exe` (`/var/tmp/neutron-hang/`) — OWNER line
`deadlock-x86_64.exe+0x1596` (holder_waits_forever) `+0x160e` (holder), WAITER `+0x15ad` (main_waits_for_section) `+0x16e1`
(main); i386 likewise (+0x1579/+0x1609, +0x1590/+0x1707). 202 threads reported in 89 ms; second timeout at 60 s → no second
report; `=0` → no report. Lightroom Classic normal session on it: 0 report lines, runs normally. SHIPPED in 11.10-135.
v2 (hangrearm, 11-22; replaces v1 in place, same file name; Neutron#57): v1 reported once per PROCESS, and After Effects 26.5
spends that report at startup on a harmless wait (a worker on the static AfterFXLib.dll lock at RVA 0x20F98A0, which the main
thread holds from startup; the wait retries every 60 s while AE works), so a real AE freeze could never be reported. v2 keys the
report on the (section, owner thread) pair, owner read once: the same pair's 60 s retries print nothing new; a new section, or the
same section with a new owner, reports (main thread stuck on another lock = new pair; a thread blocked on another lock the main
thread holds = new pair). At most 4 full reports per process (NEUTRON_HANG_MAX_REPORTS); the next 12 new pairs get one line each
("not reported, 4 reports already in this process"), then nothing (fixed 16-entry table NEUTRON_HANG_MAX_PAIRS, no allocation).
One reporter at a time (neutron_hang_busy): waiters that time out together queue with 50 ms NtDelayExecution, give up after 60 s
and retry at their next timeout. The range cache is emptied per report (v1 relied on running once). Line formats, MAX_FRAMES 14,
SCAN_BYTES 32 KB, gate and kill switch unchanged. Not covered: a 2nd waiter on the SAME pair (no new report), non-critical-section
stalls (as v1). Lab: test exe hangt.c on 11.10-224hr (n=2 each, 64 + 32-bit): one stuck pair 1 report over 135 s; 4 distinct pairs
-> 4 reports, same-pair 2nd waiter none (224: 1 report); 20 and 64 pairs -> 4 reports + 12 lines in the first wave, nothing at the
retries; contention < 5 s 0; switch off 0. After Effects 26.5 on 224hr: startup report once (AfterFXLib base + 0x20F98A0, owner =
main thread), its 60 s retries add no report. Kill switch `NEUTRON_HANG_REPORT=0`.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-winewayland-owner-hint-strict.mypatch` (2026-10-18) — PS main window drawn inside its own Open dialog (Neutron#28)
Reporter (Photoshop 2025 26.10, KDE Wayland, AMD, 11.10-135, launched from Collider): "The open file dialog isn't opened
correctly". Screenshot: the dialog's title bar, and under it the whole Photoshop window starting at the dialog's client origin
and running off the screen. The owned-subsurface rule (`zzzzzzzzzzm`) falls back to win32u's `owner_hint` when a managed window
has no GW_OWNER. For an unowned window win32u computes that hint as `NtUserWindowFromPoint(left - 1, top - 1)`, so a modal
dialog covering the main window's top-left corner became the main window's subsurface parent. Now the hint is used only for
windows the Windows taskbar would not list (`WS_EX_TOOLWINDOW` without `WS_EX_APPWINDOW`; the Button Editor the rule was written
for is NOACTIVATE|TOOLWINDOW|TOPMOST), and never when the window owns the hinted window. Logs `neutron-ownerhint:` when it
refuses. Kill switch `NEUTRON_OWNER_HINT_STRICT=0`.
MEASURED (`neutron/preserved-fixes/harnesses/ownerhint-dialog.c`, lab prefix `/var/tmp/neutron-i28/pfx`, nested KWin 1920x1080):
on 135 the main window logs `neutron-ownedsub ... SUBSURFACE of owner=<dialog>`, shows inside the dialog and is gone after it
closes (3/3, incl. `=0` on the fix); on 135 + this winewayland.so it stays in place and returns after the dialog (2/2, one
with a forced SetWindowPos). `tool` control (unowned Button Editor-style popup): still `neutron-ownedsub ... owner=<main>` on
both. With `NEUTRON_OWNED_SUBSURFACE=0` on 135 the main window also stays in place. Reporter check: pending. SHIPPED in 11.10-136
(packaged winewayland.so == the lab-tested build).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-owner-drawn-menu-readable-selected.mypatch` (2026-10-18) — InDesign: hovered font row's text black
Operator, on InDesign run as Windows 10 (CLI c888fdd, so its font menu fills the hovered row with COLOR_MENUHILIGHT): "Why does
the highlighted text become black?" The readable-text rule (`zzzzzzzzzzzzzs`) only acts when half the row is exactly COLOR_MENU,
so the hovered row kept InDesign's black text on 64 gray. The selected item may now instead be mostly COLOR_MENUHILIGHT, mapped
to COLOR_HIGHLIGHTTEXT, under the same three conditions; rows that are mostly COLOR_MENU are unchanged; Windows' light palette
(blue highlight) never triggers it.
MEASURED: `odmenu-text.c` row 4 (selected, COLOR_MENUHILIGHT fill, black text): dark palette 136 FAIL (darkest 0), patched PASS
(64..255), rows 1-3 unchanged; light palette passes both. InDesign (lab LrcI19, Windows 10 mode, 175%): hovered row background
64, text to 255, nothing darker than 64. Lab-tested as a win32u.so swap on 136 (`/var/tmp/neutron-i19/rt136hl2`). SHIPPED in 11.10-137 (packaged x86_64 win32u.so
code == the lab-tested module).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-menu-arrow-glyph.mypatch` (2026-10-18) — submenu arrow drawn in a blue box
Seen on the same hovered InDesign row: the submenu arrow sat in a box of COLOR_HIGHLIGHT (48,150,250), because `draw_popup_arrow`
SRCCOPYs the monochrome arrow with the DC's preset background. Now blitted as a mask (PSDPxax, brush = DC text color), so only
the glyph is drawn, as on Windows.
MEASURED: `odmenu-text.c` row 4 with a submenu: dark palette 136 FAIL (52 COLOR_HIGHLIGHT pixels around the glyph), patched PASS
(0); light palette passes both. InDesign: no blue around the hovered row's arrow; the Type menu (Wine-drawn items) is
pixel-identical to 136 apart from the submenu's edge. SHIPPED in 11.10-137.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-adapter-memory-cap.mypatch` (2026-10-19) — InDesign GPU Performance "not detected", 185MB
Found in the InDesign smoke test (10-18): Preferences > GPU Performance greyed out, "Compatible GPU and Monitor not detected",
Total Memory 185MB on a 12 GB card. `add_gpu` wrote `HardwareInformation.MemorySize` as `(ULONG)min(size, ULONG_MAX)`; in host
code ULONG_MAX is 2^64-1, so the cast truncated (12 GB -> 185 MB; multiples of 4 GB -> 0). WMI AdapterRAM reads it; Adobe's
AISniffer reads AdapterRAM; InDesign requires > 1000 MB (Layout UI GPU status check, decompiled). Capped at MAXDWORD.
MEASURED: `wmi-adapterram.c` 137 FAIL (185 MB), patched PASS (4095 MB). InDesign on the patched win32u.so: GPU detected, GPU
Preview renders like CPU (zoom levels, placed PNG), clean quit. Illustrator 2026 unchanged (still blocked: dxdiagn DirectX 9.0).
Lab-tested as a win32u.so swap on 137 (`/var/tmp/neutron-i19/rt137gpu`). SHIPPED in 11.10-138 (harness PASS on the package; FAIL on 137).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-comdlg32-itemdlg-wrapped-label-height.mypatch` (2026-10-19) — InDesign Save As / Export labels clipped
InDesign Save As: "Always Save Preview Images with Documents" cut onto two clipped lines; Export: only "Name as the Output" of
"Use InDesign Document Name as the Output Filename" visible. IFileDialogCustomize controls have a fixed width; `ctrl_resize`
sized the height from '\n' count only (upstream FIXME). Now measures the wrapped label (DT_WORDBREAK, in the button's text room).
MEASURED: `fd-checkbox.c` 137 FAIL (needs 46, has 31), patched PASS (54; short label stays 31). InDesign: Save As 2 lines, Export
3 lines, Place unchanged. Lab-tested as a comdlg32.dll swap (`/var/tmp/neutron-i19/rt138pre`). SHIPPED in 11.10-138 (harness PASS on the package; FAIL on 137).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-second-screen-dpi.mypatch` (2026-10-20) — Photoshop on a 100% screen next to a 175% one
Operator, Photoshop 2026 on his Cintiq 22HD (100%) beside a 4K at 175%: menus drew their items at 57% of their box ("render too
small within a box"), tool icons never highlighted on hover, and an open menu did not follow the cursor along the menu bar;
all fine on the 175% screen. Two Wine bugs for per-monitor-aware windows on a second screen with another scale:
(1) `create_window_surface` took `get_dpi_for_window()`, which reads the monitor of the window's CURRENT rect; a menu created on
the primary and shown on the other screen in one SetWindowPos got a 168->96 `scaled_surface`. `get_window_surface` now passes
the dpi of the rect being applied for monitor-aware top-levels (kill switch `NEUTRON_SURFACE_TARGET_DPI=0`).
(2) `window_from_point` sent the server the desktop's (primary's) dpi with a per-monitor caller's raw point; the server rescaled
it and WindowFromPoint(GetCursorPos) returned the desktop. win32u now sends dpi 0 for that case and the server
(`all_windows_from_point`) tests each top-level at its own monitor's dpi, as `shallow_window_from_point` does for input
(kill switch `NEUTRON_POINT_MONITOR_DPI=0`). Touches server/window.c: wineserver changes too.
MEASURED (nested KWin, 175% + 100%): `menupm.c` items fill 56% of the box on 138, 98% patched; `mousepos.c`
WindowFromPoint wrong 27/27 on 138, 0/27 patched. Operator, lab copy on his Cintiq (with NEUTRON_DPI_34=1): "menus are readable
now", then "all three work now, menus and drags still good". Lab-tested as win32u.so x2 + wineserver swapped into 138
(`/var/tmp/neutron-i19/rt138std`). SHIPPED in 11.10-139 (package: menupm 98% vs 56% on 138; mousepos 0 mismatches vs all on 138).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-dpichanged-on-by-default.mypatch` (2026-10-20) — WM_DPICHANGED on a cross-monitor move, by default
The sender (`NEUTRON_DPI_34`, in `neutron-zzz-ps2026-complete`) was off since the 124 work, where it had destabilized Photoshop's
floating windows. Without it Photoshop on a 100% screen next to a 175% one kept the 175% layout of its floating options bar at
the bottom of the screen (947x56 instead of 541x32). Windows sends WM_DPICHANGED here; his call: on for every app. Kill switch
`NEUTRON_DPI_34=0`.
MEASURED: operator, lab copy on his Cintiq with the sender on: bar normal size, drags between the screens floating and maximized
clean. Nested desk with no env set: the bar ("Start Bar" state) got WM_DPICHANGED 168->96 and is 459x32 (32 = 100% height).
SHIPPED in 11.10-139.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-imapi2-disc-master.mypatch` (2026-10-20) — Lightroom Classic crash on Export To: CD/DVD (Neutron#30)
Reporter: *"Crash on export creating user preset"* (log: `class {2735412e-…} not registered`, then a NULL read). Lightroom's
DiscBurning.dll creates MsftDiscMaster2 and uses it unchecked; Wine had no imapi2. New `dlls/imapi2` (new DLL: the build's
`tools/make_makefiles` + `autoreconf` pick it up; wineboot registers the class from `imapi2_classes.idl`): MsftDiscMaster2 =
supported environment, 0 recorders, empty enumeration. Recording is not implemented.
MEASURED: `imapi2-master.c` 139 FAIL (0x80040154), patched PASS. Lightroom Classic 15.6 lab: CD/DVD export shows its own "cannot
locate a drive that supports burning" message instead of Adobe's error report. Lab-tested as imapi2.dll (x86_64) added to 139
(`/var/tmp/neutron-i19/rt139imapi`) + `wineboot -u`. SHIPPED in 11.10-140 (package: imapi2-master PASS after `wineboot -u`).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-create-on-second-screen.mypatch` (2026-10-20) — windows created on a 100% screen beside a 175% one
Found reproducing #30: Lightroom Classic's Export dialog was invisible on a 100% second screen, placed at (15626,2462), past the
desktop's right edge. NtUserCreateWindowEx took get_dpi_for_window() of a window with no rect yet (= the primary's dpi); the
requested rect was scaled 96->168 and read back at 168 (x 3.0625). Now the dpi of the requested rect's monitor
(`NEUTRON_CREATE_TARGET_DPI=0`). Also: no WM_DPICHANGED for a never-sized window's first placement (`NEUTRON_DPICHG_SKIP_UNPLACED=0`).
MEASURED: `createpos.c` 139 6/6 FAIL, patched 6/6 PASS, kill switch FAIL; primary-monitor windows 6/6 PASS both. Lightroom: the
dialog appears (nested desk; his Cintiq). NOT fixed by it: Lightroom's UI at 175% on the 100% screen (also on 139) and a stale copy
of the Export dialog's settings panel. Lab runtime `/var/tmp/neutron-i19/rt140pre`. SHIPPED in 11.10-140 (package: createpos 6/6 on both screens).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-winewayland-mixed-dpi-screens.mypatch` (2026-10-21) — windows on, and moved between, screens of different scale
His words: *"The UI scale is totally messed up and it's cutting off the export dialog"* (Lightroom Classic on the 100% Cintiq),
*"It launched on my main monitor at 100% scale instead of the 175% it should be"*, *"every other fucking app has no problem
with scaling between the two screens"*. Lightroom reads its scale once at launch and ignores WM_DPICHANGED (Fable trace,
`~/neutron/preserved-fixes/lrc-scale-investigation-2026-10-21.md`); Windows handles it with DPI virtualization (the "System"
high-DPI override). Five fixes, each with its own kill switch:
- `NEUTRON_SURFACE_CROP_DPI` (win32u get_surface_rect): crop against the virtual screen in the thread's coordinates. A
  system-aware window on the 96-dpi screen was drawn into 640x1280 of 3840x2160.
- `NEUTRON_RAW_WINDOW_MONITOR` (win32u set_raw_window_pos -> new map_window_rect_raw_to_virt): map through the monitor the
  window is mostly on, not its top-left (a maximized frame overhangs onto the neighbor). A system-aware or dpi-unaware window
  maximized on the second screen never appeared (driver resize came back 1254x687, nothing committed).
- `NEUTRON_NORMAL_FOLLOWS_MONITOR` (win32u): a maximized per-monitor-aware window moved by the driver keeps its restore rect
  on the new monitor (from 10-20; Windows behavior).
- `NEUTRON_ATTACH_DEST` (winewayland attach_shm): viewport destination = window size when the new buffer covers it; a window
  moved back to the 175% screen showed at 1317x731 of 2194x1202 until it repainted (all awarenesses, incl. per-monitor).
- `NEUTRON_WORKAREA_GUARD` (winewayland follow_output): record a maximized height only for the output the configure belongs
  to; a move stored the 175% screen's 1202 for the 100% screen in `<prefix>/.neutron-maximized-inset`.
MEASURED (nested desk, 175% + 100%): `sysmax.c` + `/var/tmp/neutron-pen-lab/run-sysmax.sh` (KWin's presented buffer vs frame,
saved heights), system/pm/unaware x start on either screen: 140 FAIL 6/6 (unaware and system started on the second screen never
appear), patched PASS 6/6; each kill switch alone brings back its failure. Regression: menupm 98% (= 140), mousepos 27 moves 0
mismatched, createpos 6/6 both screens. Lightroom with `AppCompatFlags\Layers lightroom.exe="~ HIGHDPIAWARE"` (lab prefix):
right size opened on either screen, after both moves, Export dialog on the 100% screen whole; GetDpiForMonitor(100% screen) = 168.
Lab runtime `/var/tmp/neutron-i19/rt142lab`. SHIPPED in 11.10-141 (package: sysmax 6/6, menupm 98%, mousepos 0 mismatched, createpos 6/6 both screens, imapi2 PASS; Lightroom via CLI beta.21 right on both screens). The Lightroom Layers value: CLI beta.21 (his call, C83).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-winewayland-pen-side-buttons.mypatch` (2026-10-21) — the pen's side buttons (GitHub neutron-wine#2)
Reporter (Cintiq 16, KDE 6.8 Wayland): *"Pen buttons currently do not work as intended on a Cintiq 16. No context menu is displayed
for quick switching when pressing the buttons on the pro pen."* `wayland_wintab_button` was an empty stub; KWin delivers the side
buttons as tablet tool buttons (measured on his Cintiq 22HD: BTN_STYLUS 0x14b lower, BTN_STYLUS2 0x14c upper, hovering and in
contact) and they were dropped. Now as a Wacom driver on Windows: pkButtons bit (tip 0, lower 1, upper 2, third 3) + the system
button map's click at the pen (lower = right click, upper = middle click), serial-tagged; BTN_LEFT/RIGHT/MIDDLE tool buttons (a
compositor remap) pass through. Tip sets/clears bit 0 only; its LEFTDOWN/UP no longer overwrites a pending side click. Pen/eraser
declare 4 buttons, SYSBTNMAP L/R/M. `NEUTRON_PEN_BUTTONS=0`.
MEASURED (his Cintiq, `penbtn.c`): 141 FAIL (no side message, pkButtons 0/1); patched: lower -> WM_RBUTTONDOWN/UP + WM_CONTEXTMENU,
0x2 (0x3 in contact); upper -> WM_MBUTTONDOWN/UP, 0x4 (0x5). Photoshop 2026 (lab pfx): his *"it worked. Brush picker appeared"*.
Second report item (pen lost after the mouse visits another screen) NOT reproduced: test window and Photoshop kept the pen with
pressure (his check). Lab runtime `/var/tmp/neutron-i19/rt142pen`. SHIPPED in 11.10-142 (package winewayland.so = the lab-tested build: same build ID).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-winewayland-smooth-scroll.mypatch` (2026-10-21) — touchpad and TrackPoint scrolling (GitHub Neutron#31)
Reporter (ThinkPad, Fedora 44, KDE 6.7): *"Scrolling on the timeline doesn't work on trackpad using two-finger gesture, also will not
zoom when holding alt. Same goes for using the trackpoint scrolling button on ThinkPad laptops. Using a mouse works fine."*
`pointer_handle_axis` was empty (upstream 11.10 too): only wheel clicks (axis_value120/discrete) became WM_MOUSEWHEEL; a touchpad's or
TrackPoint's smooth axis events (no clicks) were dropped. Now per frame: smooth movement without a click -> WM_MOUSEWHEEL/HWHEEL of
value*120/15 (15 units per wheel click, as the compositor reports a click and as winex11 converts smooth scrolling), fraction carried,
reset at axis_stop; a frame with a click keeps the click path. NEUTRON_WHEEL_NOTCH (Premiere) still snaps to whole notches.
`NEUTRON_SMOOTH_SCROLL=0`.
MEASURED (`scrolltest.c` + `fakeptr scroll`, KWin fake input = smooth axis, no clicks, nested desk): 142 FAIL (36 axis events, 0 wheel
messages); patched: down -24 x10, up +24 x10, right +24 x10, Alt held -24 x6 with Alt in the key state; NOTCH=1 -> -120/+120 notches.
Real mouse wheel on his MX Master (his screen): 893 value120 events -> 892 WM_MOUSEWHEEL, identical deltas, none doubled. NOT tested: a
real touchpad, or Premiere/Photoshop themselves (no touchpad here). Lab runtime `/var/tmp/neutron-i19/rt143scroll`. SHIPPED in 11.10-143 (package winewayland.so = the lab build, same build ID; package scroll test 36/36 events).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-msxml3-embedded-xml-declarations.mypatch` (2026-10-22) — an `<?xml?>` declaration past the start of the document (GitHub Neutron Discussion #34)
No user report: found while comparing PhialsBasement/wine-adobe-installers with our tree. Known-good = Microsoft's msxml3 8.110.26100.8328
(Neutron's `runtime/dlls/system32` bundle) in a scratch prefix, with a version-only `msxml3r.dll` beside it (`harnesses/msxml3r-standin/`;
without it DllMain throws E_FAIL). Microsoft:
- `Microsoft.XMLDOM` {2933BF90}/{2933BF91} keep a valid declaration anywhere as an "xml" PI with version/encoding/standalone attributes,
  and fail an invalid one as a declaration (UNEXPECTED_ATTRIBUTE).
- `Msxml2.DOMDocument` {F6D90F11}, `Msxml2.FreeThreadedDOMDocument` {F6D90F12}, DOMDocument30 and both SAX readers reject it:
  XML_E_BAD_XMLDECL 0xC00CE557.
- In every class, a non-lowercase target is BADXMLCASE and a bare `<?xml?>` is XMLDECLSYNTAX.

Wine rejected every case with PIDECLSYNTAX. The SAX reader now applies those rules. A Wine-private property
(`http://winehq.org/sax/properties/embedded-xml-declarations`), set by the DOM loader for MSXML_DEFAULT documents, keeps them; the DOM
stores them as attributes. factory.c: {F6D90F12} MSXML_DEFAULT -> MSXML2, which also fixes leading white space before a declaration.
MEASURED (`harnesses/msxml3-embedded-xmldecl.c`, 16 inputs x 6 DOM classes + 2 SAX readers): 143 matched Microsoft in 37/105 cases;
patched, 105/105. Wine's own msxml3 domdoc+saxreader tests (cross-built): the same 25 domdoc failures as 143, none new. Gate
`NEUTRON_MSXML_EMBEDDED_XMLDECL=0`: output byte-identical to 143. ⚠️ wine-staging's mshtml-adobe tests expect loadXML to succeed on
Msxml2.DOMDocument, which Microsoft rejects (still failing, correctly). DOMDocument26 is unmeasured (Windows 11 no longer creates it). No
Neutron symptom known. Lab runtime `/var/tmp/neutron-i19/rt143xml`. SHIPPED in 11.10-144 (package: 105/105 vs Microsoft; Wine msxml3 tests same 25 failures as 143).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-winegstreamer-big-endian-pcm.mypatch` (2026-10-22) — clips with big-endian PCM audio failed to open (GitHub Neutron Discussion #34)
QuickTime/MP4 uncompressed audio is big-endian: 'twos' (Sony XAVC S), 'in24', 'in32', 'fl32', 'fl64'. GStreamer gives S16BE/S24BE/...
These have no wg_format, so `mf_media_type_from_wg_format_audio` failed ("Unknown audio format 0") and the WHOLE media source failed: the
source reader returned MF_E_UNEXPECTED and WinRT MediaPlayer raised MediaFailed, video included. Windows' MPEG-4 source maps 'twos' to PCM
and converts to little-endian (Microsoft Learn, "MPEG-4 File Source"). wg_parser now reports such a stream as its little-endian twin
(`stream_format_from_caps`, current and codec format only); the audioconvert in front of our sink converts once that format is requested.
wg_format_from_caps and ACCEPT_CAPS are untouched, so big-endian buffers are never accepted as little-endian. The 24/32/float codes are
converted too, a superset of Windows (its MPEG-4 source leaves them to a decoder it does not ship).
MEASURED (`harnesses/mf-audio-endian.c` source reader + 440 Hz sine check; `harnesses/winrt-mediaplayer-clip.c` muted MediaPlayer, the
path LrC help videos use; clips `/var/tmp/phials-inspect/media`):
- 143: all 6 big-endian clips failed.
- Patched: all decode as the sine and play.
- 'sowt'/AAC controls unchanged. Gate `NEUTRON_BIG_ENDIAN_PCM=0` restores the failure.

Who reads files through MF: `PlatformAudioCodecs.dll` and Premiere 2026's exe. He shoots Sony and has never had camera-audio problems
in Premiere, so Premiere does not route LPCM through MF. LrC library video is DLMS ImporterMPEG. So this is Windows parity; no known
Neutron symptom. winedmo (Proton's fix lives there) is not used by default and still gets the 'twos' subtype with no decoder. Lab runtime
`/var/tmp/neutron-i19/rt143xml`. SHIPPED in 11.10-144 (package winegstreamer.so x86_64 = the lab build, same build ID; package clips 7/7 decode, 6/6 play).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-caption-settext.mypatch` (2026-10-22) — Premiere's title bar flashed blank on in/out points
His words (10-20): *"the title bar flickers when setting in and out points on clips in premiere"*. Premiere 2025 retitles its main
window with UNCHANGED text on every in/out point (+win: one `set_window_text` per I/O key, 5-15 ms later).
DefWindowProc(WM_SETTEXT) repainted the WHOLE non-client area. Our flat border (`neutron-frame-border-palette`) starts that by
filling all of it with the border colour, caption band included, and other threads of the process flush the window surface. So a
flush in between presented a blank caption. KWin ScreenShot2 capture at ~700 fps on the nested desk: blank caption (no icon, no
title) for ~10 ms after 16 of 110 in/out points on 11.10-144.
Windows' DefWindowProc(WM_SETTEXT) repaints only the caption (ReactOS: UserPaintCaption DC_TEXT; DWM draws it). `paint_caption()`
does that, in nc_paint's caption rectangle (same frame insets). `draw_nc_caption_buffered()` composes the caption in a memory DC
and copies it with one BitBlt (also used inside nc_paint).
MEASURED (lab Premiere 2025, LrcRelease prefix, test project FlickerTest with generated clips):
- 0 flashes in 80 in/out points (4 runs, each with a title set per press).
- Premiere's steady caption is pixel-identical to 144.
- `harnesses/caption-settext.c`: SetWindowText caption == full frame repaint for 6 frame styles, active and inactive.
- Tool windows lose a 1-px overdraw of the close button below the caption.
- `NEUTRON_CAPTION_BUFFERED=0` restores the old behaviour.

Lab runtime `/var/tmp/neutron-i19/rt144cap`. SHIPPED in 11.10-145 (package win32u.so x86_64 = the lab build, same build ID; caption-settext PASS on the package with the gate on and off).
**REGRESSION (found 10-23 on 146):** `paint_caption` drew through a whole-window DC without leaving out the client area, so an
app whose client covers the caption band got the title painted over its own title bar: Photoshop 2026's menu bar was hidden
under the document title after every retitle (new document, each zoom step). Fixed by patch 70 (`win32u-caption-clip`).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-copybits-skip-client-surface.mypatch` (2026-10-22) — Premiere media bin: a thumbnail flickered at the wrong place on hover
His words (07-30, still live 10-20): *"the image of another thumbnail would flicker over the place of another thumbnail for a
split second"*. On each hover change Premiere 2025 creates a "SubWindow" (WS_CHILD, D3D swapchain) and shows it over the hovered tile
for ~10 ms. It then moves the window, still visible and without SWP_NOCOPYBITS, to a parking spot (30,119) and hides it.
`move_window_bits` copied the window's bits inside the main window's surface. Under an on-screen client surface (Wayland
subsurface) those bits are the parent's thumbnail, not the window's content. The copy was flushed at once; the parent repainted the
spot only after the hide. All 35 rogue frames of the first capture are within ±7 ms of such a copy.
Windows: the swapchain is not in the window's bits either, but Premiere's UI is DirectComposition content above them, so a copy there
is never seen. Our dcomp bridge draws that content into the window surface.
`get_client_surfaces_region()` returns the client visible region of every on-screen client surface in the moved subtree (server
`get_visible_region`, which is empty when hidden), and `move_window_bits` leaves it out of the copy. Offscreen client surfaces are
copied into the window surface on every present, so their pixels still move. Imperfect: a GDI parent on Windows would show the copied
pixels until it repaints; here it keeps its own. Kill switch `NEUTRON_COPY_SKIP_GPU=0`.
MEASURED (lab Premiere 2025, LrcRelease on 145, FlickerTest with the k1-k8 clips, nested desk, KWin ScreenShot2 ~110 captures/s,
`kwin-nested/hover-run3.sh` + `rogue-detect.py`, two 25 s sweeps per arm, same layout):
- stock 145: 34 rogue frames for 136 parking moves (22 + 12).
- patched: 5 for 133. The 5 left are the preview's own first frame shown at the parking spot by its subsurface, in the ~0.4 ms
  between Premiere's move and hide (the parent commit per SetWindowPos). They are not a copy: no surface flush follows it.
- `harnesses/copybits-gpu-child.c`: a D3D11 child moved over another colour and hidden leaves the parent's pixels (stock: copied
  there, FAIL; gate off: FAIL). A GDI child's bits are still copied (PASS in every arm).
Lab runtime `/var/tmp/neutron-i19/rt145cb`. SHIPPED in 11.10-146 (package win32u.so x86_64 = the lab build, same build ID; package: copybits PASS / gate off FAIL, rowcascade 1/1, caption PASS, What's New clip 9/9 phases; lab Premiere on the package, 2 sessions each with only win32u.so differing: 10 rogue frames in 4 sweeps vs 46 on stock 145, input kept in all 8 sweeps).

### ~~`neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-winewayland-client-geometry-with-flush.mypatch`~~ (REMOVED 2026-10-23, never shipped — Windows does not do this; history `aaf309f`) — the rest of Premiere's media-bin hover flash
After patch 66 (11.10-146) a rarer flash was left. Premiere moves its hover preview, still visible, to a parking spot and hides it
~0.5 ms later. The driver committed every window-management change of a client subsurface at once (one parent commit per
SetWindowPos), so the compositor showed the preview's first frame at the parking spot until the hide. Lab experiment, commit left
out: 0 rogue frames in 4 sweeps (272 parking moves), against 10 on 146.
Wine already publishes GDI content in batches at idle (flush_window_surfaces). A client subsurface's position and crop from window
management now go out with that same commit, as DWM composes a window's surface and its child visuals in one frame:
- winewayland: attach_rect leaves window-management changes pending (`geom_pending`) when the toplevel publishes window surface
  contents; a present still commits at once. `set_window_surface_contents` commits pending crops synchronized with the toplevel's
  commit (What's New rule: a paused video must not keep a stale crop).
- win32u: `publish_client_geometry` queues the toplevel's window surface (`window_surface_publish_geometry`, dce.c). It is marked
  dirty only when `flush_window_surfaces` really flushes (idle, or 50 ms without idle). Marking it at once let a mid-sequence
  flush publish the move (7 rogue frames in 4 sweeps with that version).
Kill switch `NEUTRON_CLIENT_GEOM_BATCH=0` (both modules).
MEASURED (lab Premiere 2025 on the 146 package + both modules, nested desk, ~110 captures/s, two 25 s sweeps per session; input
kept in every sweep):
- patched: 0 rogue frames in 6 sweeps (408 parking moves). 146: 10 in 4. Switch off: 4 in 2.
- `clipped-gpu-child` (LrC What's New): 9/9 phases, switch on and off. The leave-it-out experiment FAILS 4, so the check
  discriminates.
- copybits, rowcascade, caption-settext: unchanged.
- Premiere Source monitor playing during a 200 px divider drag and back: same as 146 (0 off-aspect/torn/missing frames; 62 vs 60
  moving frames, largest step 13 vs 18 px).
App checks (10-23, lab, 146 vs patched, same steps, KWin ScreenShot2):
- After Effects 2026 viewer maximize x4: same as 146 (settled 2 layouts, 5 vs 4 transient frames; maximized screenshot
  pixel-identical).
- Lightroom Classic Develop Tab x4: same kinds and rates of transient frames (146 9/65, 8/48; patched 11/92, 11/93).
- **Photoshop 2026, new document, Tab x4: REGRESSION.** A new transient on every run (14, 15, 17 frames at ~350
  captures/s, ~30 ms per toggle; 0 in 3 runs on 146). White covers the document and the area where the panels were.
  The canvas child's new size waits for Photoshop's next present or idle flush (~30 ms of relayout), and meanwhile the
  window background under it shows. DWM applies a child's new geometry at its next frame (what 146 does).
Lab runtime `/var/tmp/neutron-i19/rt146batch`. **HELD, NOT SHIPPED (10-23): regresses Photoshop.** The Premiere residual it
removes is a move-then-hide ~0.5 ms apart. Under DWM's per-frame model Windows would show it at about the same rate
(INFERRED). Release or drop is his call.
**Windows measurement (10-23, his Windows 11 machine, build 26200, `harnesses/dwm-movehide.exe`: every DWM-composed frame read back
with DXGI Desktop Duplication, 100 cycles per test):**
- Grow a GPU child, present its new frame 30 ms later: the new area showed the OLD frame stretched in all 96 composed frames of
  the gap, the parent background in 0. Windows applies a child's new geometry at once, as 146 does. Holding it back (this patch)
  is what showed Photoshop's white.
- Show, present, move while visible, hide at once (Premiere's pattern): the moved child reached the screen in 1 of 100 cycles
  (child seen at its first spot in 93 frames). Windows shows this flash too, rarely. The 146 residual is the same per-frame
  behavior.
REMOVED: not Windows behavior, and it regresses Photoshop.

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-alt-repeat.mypatch` (2026-10-23) — a held Alt's key repeats toggled the menu bar (GitHub Neutron#35)
Reporter (Premiere 2026): *"on Premiere it doesn't get triggered when you hold Alt to zoom with the scroll wheel. However it does
happen if you hold it for a short moment, even if you scrolled."* DefWindowProc toggled `menu_sys_key` ("Alt pressed alone") on every
WM_SYSKEYDOWN of Alt, repeats included, so whether the release opened the menu depended on the repeat count (0, 2, 8: opened; 1, 3:
not). A repeat (KEYDATA_PREVSTATE) is not a new press and now leaves the state alone (ReactOS too). Alt+F4 still acts on repeats.
MEASURED on Windows 11 build 26200 (`harnesses/alt-repeat-menu.c`, DefWindowProc and SendInput): Alt released after 0/1/2/3/8 repeats
opens the menu once every time, after nothing, a wheel notch or a mouse move; a click cancels. Wine with this patch: the same table.
Alone it makes a held Alt+wheel in Premiere open the menu every time (the toggling had kept it shut); patch 69 keeps it shut, as on
Windows. Ships together with 69. Kill switch `NEUTRON_ALT_REPEAT=0`. Lab runtimes `/var/tmp/neutron-i19/rt146alt`, `rt146cap`. SHIPPED in 11.10-147 (package: alt-repeat-menu PASS, 146 FAIL).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-capture-keymenu.mypatch` (2026-10-23) — Premiere: Alt+wheel zoom opened the menu bar (GitHub Neutron#35)
Premiere's timeline takes the mouse capture on every Alt+wheel zoom and still holds it at the Alt release; on a tap it holds none.
Same on Windows 11 and here (`harnesses/premiere-alt-zoom.c` v2, GetGUIThreadInfo before the release). Windows Premiere: tap 4/4,
Alt+wheel 0/4, held 0/4 menus. Windows rule, measured on build 26200:
- `harnesses/capture-alt-menu.c`: SC_KEYMENU still arrives, but while a child holds the capture no menu loop starts (no
  WM_ENTERMENULOOP) and the capture stays. Taken and released before the release: the menu opens.
- `harnesses/capture-menu-scope.c`: the same for Alt+letter, F10, Alt+Space and a program-sent SC_KEYMENU; TrackPopupMenu still
  opens.
Before this, Wine opened every one of them. Ruled out on the way, each measured on Windows: key injection by Premiere (lab diag in
NtUserSendInput: none), the key-message route (`syskey-route.c`: identical), wheel routing (`wheel-route.c`: identical).
`track_keyboard_menu_bar` returns at once when `get_capture()` is set. Both harnesses give the Windows table; gate off and 146: all open.
MEASURED (lab Premiere 2025, LrcRelease, nested desk, 146 + 68 + 69):
- compositor input (`kwin-nested/lab-alt-cases.sh`, `PAT=trace:menu:init_tracking`, +menu): tap 3/3, quick Alt+scroll 0/4, held 0/6.
  The check refused exactly those 10.
- SendInput (`premiere-alt-zoom.exe`): tap 4/4, quick 0/4, held 0/4 = Windows.
- known-bad, same build, `NEUTRON_CAPTURE_KEYMENU=0`: tap 3/3, quick 4/4, held 6/6.
- Photoshop 2026: Alt tap still shows its own menu bar (OWL, not a Win32 menu loop; nothing refused).
Kill switch `NEUTRON_CAPTURE_KEYMENU=0`. Lab runtime `/var/tmp/neutron-i19/rt146cap`. SHIPPED in 11.10-147 (package: capture-alt-menu / capture-menu-scope = the Windows tables; lab Premiere on the package: tap 3/3 + 4/4, quick 0/4 + 0/4, held 0/6 + 0/4).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-caption-clip.mypatch` (2026-10-23) — Photoshop 2026's menu bar hidden under the document title (regression from patch 65)
Found in the lab on 146 while checking patch 69: Photoshop's menu bar showed only while Alt was down; the document title
("Untitled-1 @ 100% (RGB/8)") sat in its place. Photoshop keeps WS_CAPTION but its client area covers the caption band
(WM_NCCALCSIZE) and it draws its own title bar there. Patch 65's `paint_caption` drew the caption through a whole-window DC without
leaving out the client area; nc_paint (WM_SETTEXT's path before 65) excludes the client rect (`DCX_EXCLUDERGN`). Now `paint_caption`
does too. Every 145/146 user with Photoshop 2026 sees it after each retitle (new document, each zoom step).
MEASURED:
- `harnesses/caption-client-overlap.c` (client from the window's top edge, magenta, 3 SetWindowText): 0 caption pixels on the client
  with the patch; 15392 on 146 and with `NEUTRON_CAPTION_CLIP=0`.
- `caption-settext.c` (patch 65's check): PASS. `caption-cache.c`: caption shows BRAVO.
- lab Photoshop 2026 (AE2026 prefix): menu bar visible after a new document and after zooming to 50%; without the patch the title
  covered it; with `NEUTRON_CAPTION_BUFFERED=0` it showed too.
Kill switch `NEUTRON_CAPTION_CLIP=0`. Lab runtime `/var/tmp/neutron-i19/rt146clip` (146 + 68 + 69 + 70). SHIPPED in 11.10-147 (package win32u.so x86_64 = the lab build, same build ID; caption-client-overlap PASS / clip off FAIL, caption-settext PASS; lab Photoshop menu bar visible after a new document and a zoom to 50%).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-win32u-hwheel-coords.mypatch` (2026-10-23) — touchpad sideways scrolling in Premiere slow and janky (GitHub Neutron#31)
Reporter (ThinkPad, Premiere 2026, after 143's smooth-scroll fix): *"horizontal scrolling events trigger really slow and generates a lot of
jankyness while vertical scrolling works quite well."* Their video (his OK to download; 60 fps, clip edge tracked per frame): the timeline
moves only in whole 34 px steps and, during sideways swipes, steps forward and back every 1-3 frames.
`process_mouse_message` exempted only WM_MOUSEWHEEL from the client-coordinate / non-client conversion. WM_MOUSEHWHEEL got CLIENT coordinates
over the client area and, over the frame, became message 0xae with the hit-test code in wParam. Both wheel messages carry SCREEN coordinates
and there is no non-client wheel message (MSDN). Premiere ignored the misplaced message, so only the swipe's small up/down part (which flips
sign) moved the timeline.
MEASURED:
- `harnesses/hwheel-coords.c`: PASS with the patch; 147 and `NEUTRON_HWHEEL_COORDS=0`: HWHEEL at 150,120 for screen 355,320, 0xae over the caption.
- Windows 11 build 26200, Premiere 2025 (`harnesses/premiere-hwheel.c` v3, Desktop Duplication): HWHEEL +120 x3 = sideways 202 px, -120 x3
  back, exactly as Shift+wheel x3. (v1 GDI capture was blind to Premiere's timeline; v2 measured sideways only.)
- Lab Premiere 2026 (AE2026 prefix, `kwin-nested/scroll-measure.sh` + `ruler-shift.py`): 147 horizontal 0 px both ways (2 sessions); with the
  patch horizontal 120 units = 8 steps of 34 px each way, same as vertical, no steps back.
Kill switch `NEUTRON_HWHEEL_COORDS=0`. Lab runtime `/var/tmp/neutron-i19/rt147hw` (147 + 71). SHIPPED in 11.10-148 (package win32u.so x86_64 = the lab build, same build ID; package: hwheel-coords PASS / gate off FAIL; lab Premiere 2026 on the package 8 steps each way, horizontal and vertical; Photoshop sideways scrolling identical to 147).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-server-hwheel-merge.mypatch` (2026-10-23) — fast sideways touchpad swipes queued up in Premiere (GitHub Neutron#31, after 148)
Reporter on 148: *"it's still way too easy to overwhelm the scrolling if you move too fast, and this gets even worse if you're running on
power saving mode. It feels like if the inputs are processed so slowly that they queue up to the point that you're left waiting for it to
settle."* The wine server merged a queued wheel message into the previous one (same window and pointer position) only for WM_MOUSEWHEEL;
Premiere scrolls one step per message, so when it fell behind, every queued WM_MOUSEHWHEEL became a step of its own after the swipe.
MEASURED on Windows 11 build 26200 (his machine): `harnesses/wheel-merge.c` (10 events while the app does not read its queue): vertical AND
horizontal arrive as ONE message (+-1200; small steps +-150). `harnesses/touchpad-wheel.c` with a real trackpad: a slow app gets merged
messages on both axes (up to +14880). Wine 148: horizontal 10 messages; with the patch the Windows table; gate off as 148.
Lab Premiere 2026 (`kwin-nested/stall-measure.sh`: Premiere's process paused while 30 sideways events arrive): 148 played back 30 steps
(1800 px); patched one move, the view lands about a screen further (0-20 s -> 20-40 s), as vertical already did. Ordinary sideways scrolling
unchanged (8 x 34 px per 120 units). Kill switch `NEUTRON_HWHEEL_MERGE=0` (wineserver). Lab runtime `/var/tmp/neutron-i19/rt148mw`
(148 + this wineserver). SHIPPED in 11.10-149 (package wineserver = the lab build, same build ID; package: wheel-merge = the Windows table, gate off
as 148; lab Premiere 2026 on the package: stalled sideways swipe one move, ordinary scrolling unchanged).

### `neutron-zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-d2d1-flush-hold.mypatch` (2026-10-23) — black strip under the tab row of a maximized After Effects panel
Seen in lab After Effects 2026 (146 to 149): Composition panel maximized (backtick) -> a full-width black strip where the restored panel shows
its "Comp 1" button, until something else repaints the panel. After Effects paints the panel in one BeginDraw..EndDraw and calls
ID2D1DeviceContext::Flush twice in the middle; the navigator row is drawn after the first Flush. Flush calls the present hook (as upstream
Wine does); under DC-direct that present blitted back and RELEASED the frame DC taken at BeginDraw, so the second Flush and EndDraw blitted
nothing. Content drawn after a first Flush arrived only on the next paint, from the retained bitmap; after a resize the bitmap is new, so
the row stayed black. Measured with a lab-only op trace (temporary d2d1 build, never emitted): the row's draws are identical in the first
frame after the resize and in a forced repaint (`harnesses/redraw.c`); only their delivery differed.
Fix: a Flush does not present a DC-direct HwndRenderTarget; EndDraw blits the region drawn since BeginDraw (the union already accumulates
from BeginDraw) and releases the DC. D2D API: Flush executes pending commands, an HwndRenderTarget presents in EndDraw (documented, not
measured on Windows). `harnesses/d2d-flush-present.c` (child window, BeginDraw / top red / Flush / bottom blue / Flush / EndDraw,
NEUTRON_D2D_DCDIRECT=1): 149 bottom half black FAIL; patched PASS; kill switch off FAIL; no Flush or no DC-direct PASS either way.
Lab After Effects 2026 on 149 + this d2d1: row shown (band mean 30,30,30, "Comp 1" button) 2 of 2 maximizes; 149 black (0,0,0) every time.
Lab Premiere 2026 makes NO Flush calls (0 with every d2d FIXME logged): unchanged; four maximized panels render normally.
Lab Media Encoder 2026 DOES call Flush (140 at startup): patched vs kill switch off pixel-identical in two matched states (Queue maximized,
presets expanded). Audition (also DC-direct) not installed in the lab: untested.
Kill switch `NEUTRON_D2D_FLUSH_HOLD=0`. Lab runtime `/var/tmp/neutron-i19/rt149fh` (149 + this d2d1, x86_64 and i386). SHIPPED in 11.10-150
(package d2d1.dll .text == the lab build, both arches; package: d2d-flush-present PASS, gate off FAIL, every other harness as 149;
lab After Effects 2026 on the package: the row shown 2 of 2 maximizes).

### external: vkd3d-proton `0003-neutron-closed-list-keeps-allocator` (Neutron#36, Illustrator Image Trace crash)
GitHub Neutron#36: Illustrator 2026 Image Trace (Enhanced Presets on) ends in an MSVC "Assertion failed!" dialog from
`winevulkan.dll`, `loader_thunks.c` line 7124, `!status && "vkQueueSubmit2"` (reporter on AMD/Mesa; lab NVIDIA, 5 of 5).
`+seh`: a page fault inside the vkQueueSubmit2 unix call, in win32u `queue_submit`, reading a client command buffer whose
`unix_handle` is NULL (freed). The faulting thread is a `vkd3d_queue` submission thread. Lab-only logging builds of
winevulkan/win32u and d3d12core (never emitted) showed the app sequence on one worker thread: `list->Reset(A)`, `Close()`,
`A->Release()` (last reference: vkd3d-proton destroyed A's VkCommandPool and so its command buffers), then ~0.7 s later
`ExecuteCommandLists(list)`. A closed vkd3d-proton list keeps only a raw `submit_allocator` pointer. Microsoft's spec says
command-list APIs hold no references, but Windows runs this list (Adobe ships the feature).
Fix: Close() takes an internal reference on the allocator, dropped when the list is reset or destroyed; those references are
counted in `list_refcount` so `ID3D12CommandAllocator::Reset()` still waits only for executions, and the "pending command
lists" message only counts executions. Lab (150 + this d3d12core): Image Trace 2 of 2 fresh runs plus a second trace
(16 Colors), no assertion; lab Premiere 2026 playback on D3D12: 0 faults, 0 vkd3d errors. Kill switch
`NEUTRON_VKD3D_LIST_KEEPS_ALLOCATOR=0`; build marker added to `build-external.sh`. SHIPPED in 11.10-151 (release-151;
package: real differences vs 150 = the x86_64 d3d12core.dll only; lab Illustrator Image Trace on the package 2 of 2 no assertion,
kill switch off: the assertion returns; lab Premiere 2026 playback on the package: 0 faults, 0 vkd3d errors).

### patch 74 — `…z×74-wineboot-hide-dialog` (Wine's "configuration is being updated" window during installs)
Seen 10-24 in the lab during a Mud Hut update from Collider; measured 10-25: every `neutron prefix provision` runs
`wineboot -u` (forced update), which always shows Wine's "The Wine configuration in <prefix> is being updated, please
wait..." window (screenshot at ~2 s into a provision of an existing prefix); creating a prefix shows it too. Mud Hut
provisions at the end of every install and update, and `neutron update` provisions every prefix, so users saw a
Wine-branded window during each. Fix: wineboot skips the window when `WINEBOOT_HIDE_DIALOG` is set and not "0" (Proton's
variable); the CLI and Mud Hut set it for their own Wine runs. Unset = upstream behavior, so the variable is its own
switch. Lab (runtime 150 + this wineboot.exe, nested desk, screenshot every 2 s): provision of an existing prefix — unset:
window at 2 s; set: no window over the whole 18 s provision, 2 of 2, provision ok; new prefix (`wineboot --init`) — unset:
window; set: no window, prefix created. SHIPPED in 11.10-152 (package: wineboot.exe x86_64 + i386 the only real
difference vs 151; E2E with the release files: Mud Hut 0.3.7 Animate install into a new prefix + CLI beta.26 = 0 windows in 101
captures; published beta.25 provision on 152 = window at 2 s).

### patch 75 — `…z×75-winewayland-image-clipboard` (copying images between Windows and Linux applications)
His ask 10-26 (research §2 #7: "Image copy/paste (CF_DIB <-> image/png) missing in winewayland — untested, untracked").
MEASURED on 153 in the lab (nested KWin 6.8, Qt stand-ins for Linux apps, `cliptool.exe`, signed-in Photoshop 2026 copy):
a KDE-style image copy reached Windows apps as PNG/JFIF/TIFF but no CF_DIB; a CF_DIB copied in a Windows app reached Linux
as Wine's tag only; Photoshop's Copy offers CF_DIB/CF_BITMAP (+ its private formats, no PNG), so a Photoshop copy reached no
Linux application. (Linux -> Photoshop already worked: Photoshop reads "PNG".) winex11 maps CF_DIB <-> image/bmp; upstream
winewayland (master, 10-26) maps neither. Fix: CF_DIB is offered as image/bmp and image/png, image/bmp is imported as CF_DIB;
both directions through Wine's GDI (any DIB/BMP layout), PNG = opaque RGB with stored deflate blocks (no zlib). The table
lookups now skip export-only entries for imports, export picks the entry whose format the clipboard holds (an app's own "PNG"
wins), and an update offers every mime type once. NOT changed: a PNG-only offer (Chromium, Electron) still arrives as "PNG"
only, and an app that copies while it is NOT focused (on deactivation) still cannot set the Wayland selection — that needs
ext-data-control (KWin 6.8 offers only `ext_data_control_manager_v1`; winewayland knows only the wlr one).
Lab (153 + this winewayland.so in a reflink runtime copy): KDE-style copy -> Windows sees PNG, CF_DIB, CF_BITMAP, CF_DIBV5,
CF_DIB pixel-exact; CF_DIB copy -> Linux sees image/bmp + image/png, both decoded pixel-exact at 63x47, 1x1 and 1366x768;
Photoshop: Linux image -> New Document "Clipboard 80 x 60" -> paste -> Copy -> Linux image/png and image/bmp 80x60,
pixel-exact; 153 control in the same session unchanged; GTK 3 both ways and Firefox (throwaway profile) paste exact on the fix, nothing on
153. SHIPPED in 11.10-154 (release-154 = 153 + `0f2b3ab` + `e00ba29`; package: real differences vs 153 = winewayland.so x86_64 +
i386 only, x86_64 .text == lab build; package in the lab: same 4 cases; Photoshop 96x72 round trip -> Firefox image/png and Qt
PNG + BMP exact; fresh HOME `setup --runtime-version 11.10-154` rc 0, tree == tarball; promoted Latest, fresh HOME at Latest = 154).

### patch 76 — `…z×76-win32u-scaled-surface-flush-retry` (an idle installer's dialog never appeared)
Found 10-26 starting #2 (plugins). A DPI-unaware window that paints before its first xdg configure and then waits in
GetMessage never appears at a scaled desktop: win32u draws it through `scaled_surface` (the only surface it registers),
whose flush always returned TRUE even when the target (winewayland) surface refused with FALSE ("not configured yet",
bounds kept dirty). Nothing ever flushed the target again. Upstream win32u has the same wrapper; upstream winewayland
also returns FALSE before the configure. MEASURED (nested KWin, 175%, runtime 154): `acttool.exe getmessage` DPI-unaware
never shown 4/4, per-monitor aware shown 2/2, PeekMessage loop shown; `NEUTRON_ROLELESS_CONSUME=0` changes nothing; a
stand-in installer (MessageBox OK/Cancel) run through `neutron plugins install` never showed its box 2/2, so the
install waited forever. Fix: the wrapper returns FALSE while the target still holds dirty bounds, so the next pass
re-stretches and flushes, as for a window without a wrapper. Lab (154 + this win32u.so): DPI-unaware idle window shown
2/2, aware and PeekMessage unchanged, idle CPU unchanged (2-4 ticks / 5 s); the stand-in installer's box shows, OK
installs, the CLI waits for its hand-off child and exits 0. The real aescripts WiX installer showed on 154 already (2/2).
SHIPPED in 11.10-155 (release-155 = 154 + `5657db3` + `029dd61` + `b14660a`; package real diffs vs 154 = win32u.so, rtworkq.dll, dwrite.dll x86_64 + i386; lab on the package; fresh HOME `setup --runtime-version 11.10-155` rc 0, tree == tarball; Latest).

### patch 77 — `…z×77-rtworkq-queue-shutdown` (Media Foundation queue shutdown deadlock / use-after-free) — by le-birnes
From le-birnes/AdobeWine 0033 + 0041 (LGPL-2.1), offered in Discussions #37/#38; his call 10-26 "Add both".
Two bugs in rtworkq: unlock_user_queue() and shutdown_system_queues() shut queues down (which waits for running callbacks)
while holding `queues_section`, which a callback that unlocks a user queue needs (deadlock); and a serial queue unlocked
while one of its items runs was shut down, zeroed and freed before that item's finalization callback took its lock.
Fix: shutdown outside `queues_section`; user queues refcounted by each item dispatched with a finalization callback.
MEASURED (his reproducer `serialexit.c`, scratch prefix): 154 fails 6/6 (EXCEPTION_INVALID_HANDLE in a pool thread 3x,
hang 1x, crash 2x), patched 3/3 PASS (~240 ms). Photoshop 27.11, repaired lab prefix, Home -> New file -> 5 min -> quit:
154 2/2 and patched 2/2 clean (no symptom in Photoshop either way; the lasting `queues_section` waits seen earlier were
all in sessions with the CC "damaged" dialog). Upstream master has the old code. Built in the lab as rtworkq.dll only
(strings == 154). Files: `~/neutron-review/research/adobewine-candidates/`.
SHIPPED in 11.10-155 (release-155 = 154 + `5657db3` + `029dd61` + `b14660a`; package real diffs vs 154 = win32u.so, rtworkq.dll, dwrite.dll x86_64 + i386; lab on the package; fresh HOME `setup --runtime-version 11.10-155` rc 0, tree == tarball; Latest).

### patch 78 — `…z×78-win32u-font-cache-shared` (fonts another process adds are not found by name) — by le-birnes
From le-birnes/AdobeWine 0040 + 0043 + 0078 (LGPL-2.1), offered in Discussions #37/#38; his call 10-26 "Add both".
A non-private AddFontResourceEx is session-wide on Windows; Wine shares it through the volatile `Fonts\Cache` key.
`load_font_list_from_cache()` named every cache family from the reused query buffer (garbage), so no other process found
these fonts (0040). Enumeration now also loads families written since this process last looked (0043; removal by
another process is not tracked). A cache family the process already has is reused, not created twice (0078: a duplicate
could not enter the name tree and its release removed a node that was not there, so every later process failed).
MEASURED (`fonttests.sh`, scratch prefix, 64-bit): T1 later process finds it -- 154 no, patched yes; T2 two fonts -- 154
none, patched both; T3 running process after re-listing (fontlive) -- 154 FAIL, patched PASS; T4 after an add+remove of a
new style of an installed family, later processes start -- 154 and patched yes; 0040+0043 WITHOUT 0078: every later process
exits 1 (known-bad; ship all three). NOT covered: selecting the new font by name without listing first (fontsel FAIL on
both); a cache check on every SelectObject costs 15-25x (fontbench 0.4 -> 6-10 us), so not done. Today our lab prefix's
cache holds only Wine's bitmap system fonts; Adobe Fonts (CoreSync, running in repaired prefixes) may use it -- not verified.
SHIPPED in 11.10-155 (release-155 = 154 + `5657db3` + `029dd61` + `b14660a`; package real diffs vs 154 = win32u.so, rtworkq.dll, dwrite.dll x86_64 + i386; lab on the package; fresh HOME `setup --runtime-version 11.10-155` rc 0, tree == tarball; Latest).

### patch 79 — `…z×79-dwrite-last-resort-collection` (Photoshop crashed opening a UXP plugin's panel)
Found 10-26 testing UXP plugins (his "What's stopping you from testing UXP plugins" / "find a free one online").
`layout_run_get_last_resort_font()` passed `range->collection` to `create_matching_font()` as is; a range keeps NULL
for "the system collection" (`layout_map_run_characters()` already substitutes `layout->system_collection`), so a run
that found no font through fallback called FindFamilyName on NULL. Adobe's crash report: EXCEPTION_ACCESS_VIOLATION,
DWrite.dll `create_matching_font+0x17` <- `layout_run_get_last_resort_font` <- `layout_compute` <-
`dwritetextlayout_GetMetrics`, called from UXP's renderer (dynamic-torqnative.dll). Upstream master has the same code.
MEASURED (lab, signed-in Photoshop 27.11, UXP plugin Auto-Photoshop-StableDiffusion 1.4.1 (MIT, GitHub release .ccx)
in UXP\Plugins\External, Plugins > Auto Photoshop Stable Diffusion Plugin > Auto-Photoshop-SD): 155 crashed 3/3
(Adobe's "Error Report" dialog), with the fix 0/4 and the panel draws (tabs, prompts, sliders), also when installed by
`neutron plugins install` (CLI `2ff3ec8`).
SHIPPED in 11.10-155 (release-155 = 154 + `5657db3` + `029dd61` + `b14660a`; package real diffs vs 154 = win32u.so, rtworkq.dll, dwrite.dll x86_64 + i386; lab on the package; fresh HOME `setup --runtime-version 11.10-155` rc 0, tree == tarball; Latest).

### patch 181 — `…z×181-cxx-processing-throw-register` (std::uncaught_exceptions() going to -1 with Microsoft's vcruntime140 + Wine's vcruntime140_1: __CxxRegisterExceptionObject decrements as Windows does and the catch blocks no longer do; Lightroom plug-in dialogs with a named font (Negative Lab Pro, Neutron#50)) — his C241/C242 (11-11, the 187 update) — SHIPPED in 11.10-187 (Latest, 11-11)
Kill switch: NEUTRON_CXX_THROW_COUNT=0. Lab: nlp50b; font probe 16/16 vs kill 3/16; NLP main dialog 2/2 vs 0/2; integ187 Adobe 8 of 9 no difference, 0 crash lines in 34 arms. Lab candidate 11.10-187rc (team integ187): 6 patches + nvcuda 0003 apply clean, each fix 2/2 vs its kill switch, Adobe 8 of 9 apps vs 186 no difference (InDesign toast: patch 180, see there).
### patch 180 — `…z×180-noactivate-keepfg` (Illustrator's Ctrl+Q lost after a panel click: a hidden WS_EX_NOACTIVATE top-level that another thread SetWindowPos'es is activated for its own thread only and never takes the foreground, as Windows does (Windows rounds 17 + 18: fgsteal a/c/d/f, idsvc h/n/s/z all match); also fixes set_active_window's uninitialized return) — his C241/C246 (11-11) — SHIPPED in 11.10-187 (Latest, 11-11)
Kill switch: NEUTRON_NOACTIVATE_SWP_KEEPFG=0. Lab: fg187 fgsteal = Windows 2/2 vs kill 2/2; fg187b idsvc under 187rc = his Windows run in all 4 arms. InDesign's in-app toast now appears when the user switches back to InDesign instead of at startup (186's startup toast came from Wine giving its hidden service window the foreground; Windows does not). Lab candidate 11.10-187rc (team integ187): Adobe 9 apps vs 186, the toast timing the only difference.
### patch 179 — `…z×179-ime-setcontext-xproc` (WM_IME_SETCONTEXT sent to a focus window in another process, as Windows does (Windows xmodal probe); Windows parity) — his C241/C242 (11-11, the 187 update) — SHIPPED in 11.10-187 (Latest, 11-11)
Kill switch: NEUTRON_IME_SETCONTEXT_XPROC=0. Lab: cep187; xmodal = Windows 2/2 vs kill = 186 2/2; imm32/user32 tests unchanged. Lab candidate 11.10-187rc (team integ187): 6 patches + nvcuda 0003 apply clean, each fix 2/2 vs its kill switch, Adobe 8 of 9 apps vs 186 no difference (InDesign toast: patch 180, see there).
### patch 178 — `…z×178-tooltip-deltool-hide` (Photoshop's "Restore" tooltip staying on screen: deleting the tool a tracking tip shows hides it (Windows round 12)) — his C241/C242 (11-11, the 187 update) — SHIPPED in 11.10-187 (Latest, 11-11)
Kill switch: NEUTRON_TOOLTIP_DELTOOL_HIDE=0. Lab: tri186; ttprobe = Windows 2/2 vs kill visible 2/2; Photoshop tip gone 3/3 vs kill stuck 2/2. Lab candidate 11.10-187rc (team integ187): 6 patches + nvcuda 0003 apply clean, each fix 2/2 vs its kill switch, Adobe 8 of 9 apps vs 186 no difference (InDesign toast: patch 180, see there).
### patch 177 — `…z×177-combo-handover` (Dropdowns closing on one click and picking an item (Photoshop RGB working space): the press that drops the list never picks (Windows rounds 13-16), the hand-over sends list coordinates, Escape and CB_SHOWDROPDOWN(FALSE) restore the original item, CBF_INROLLUP keeps a pick) — his C241/C242 (11-11, the 187 update) — SHIPPED in 11.10-187 (Latest, 11-11)
Kill switch: NEUTRON_COMBO_HANDOVER=0, NEUTRON_COMBO_ESCAPE_RESTORE=0. Lab: cbx187 rev 4 + guard; probes 3/4/5/v1 = Windows; 187rc Photoshop one click open, Escape keeps the profile, item click picks 2/2 vs kill 2/2. Lab candidate 11.10-187rc (team integ187): 6 patches + nvcuda 0003 apply clean, each fix 2/2 vs its kill switch, Adobe 8 of 9 apps vs 186 no difference (InDesign toast: patch 180, see there).
### patch 176 — `…z×176-popup-input-anchor` (Long dropdown lists highlighting items far above the cursor (Photoshop Color Settings / Convert to Profile): an ownerless dropdown is anchored to the window being used, and Wine adopts the compositor's slide) — his C241/C242 (11-11, the 187 update) — SHIPPED in 11.10-187 (Latest, 11-11)
Kill switch: NEUTRON_POPUP_INPUT_ANCHOR=0. Lab: pop186; 186pp highlight at the cursor 2/2 vs kill 133 px off 2/2; with 177 on, 187rc's remaining effect is the list position (21 px). Lab candidate 11.10-187rc (team integ187): 6 patches + nvcuda 0003 apply clean, each fix 2/2 vs its kill switch, Adobe 8 of 9 apps vs 186 no difference (InDesign toast: patch 180, see there).
### external: nvcuda `0003-neutron-d3d11-adapter-luid.patch` — cuD3D11GetDevice answers NO_DEVICE for a non-NVIDIA adapter and keeps the device LUID; cuD3D11GetDevices implemented (Windows parity) — his C241/C242 (11-11, the 187 update) — SHIPPED in 11.10-187 (Latest, 11-11)
Kill switch: NEUTRON_CUDA_D3D_ANY_ADAPTER=1. Lab: fx49 under an emulated hybrid; 187rc GetDevice(AMD) -> 100, LUID kept 2/2 vs kill -> 0 2/2; Premiere CUDA renderer unchanged.
### patch 175 — `…z×175-dcomp-diag-on-change` (dcomp neutron-gate/neutron-reg diagnostics printed every 2 s at ERR level for the whole session (Neutron#49's report = 150 lines of them); now only on change) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_DCOMP_DIAG_PERIODIC=1. Lab: integ186; 186rc 2 gate / 3 reg lines per 123 s 5/5 vs switch 116/116 (= 185). Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 174 — `…z×174-user32-endtask-lindobe-0100` (user32 EndTask (Acrobat installer). Adopted from LinDobe patch 0100, credited in its header (his C215/C216); win.c hunk placed by hand) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: no switch. Lab: acrobat-adopt (185ad); 186rc Acrobat 26.002 installs rc 0. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 173 — REPLACED in 11.10-260 by patch 181 mspatcha-pa19-cleanroom (external PR #8, lab r260); entry kept for history — `…z×173-mspatcha-pa19-lindobe-0097` (Acrobat update MSP: mspatcha PA19 PE-transform deltas (Setup Interrupted before). Adopted from LinDobe patch 0097, credited; PROVENANCE: its own header says its spec came from a study that decompiled Windows' mspatcha and that it is not a clean-room process (his C216: ship it credited, provenance stated). Supersedes our black-box acrobat-msp work (3526/3544)) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: no switch. Lab: acrobat-adopt (185ad); 186rc Acrobat 26.002 installs rc 0. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 172 — `…z×172-msi-patch-media-lindobe-0098` (Acrobat update MSP: patch media/cabinet handling. Adopted from LinDobe patch 0098, credited in its header (his C215/C216)) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: no switch. Lab: acrobat-adopt (185ad); 186rc Acrobat 26.002 installs rc 0. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 171 — `…z×171-msi-patchfiles-skip-current-lindobe-0096` (Acrobat update MSP: PatchFiles skips files already at the patched version. Adopted from LinDobe (le-birnes/LinDobe, LGPL-2.1+) patch 0096, credited in its header (his C215/C216)) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: no switch. Lab: acrobat-adopt (185ad); 186rc Acrobat 26.002 installs rc 0. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 170 — `…z×170-msi-rollback` (A failed MSI install's rollback deleted files that existed before the install) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_MSI_NO_ROLLBACK_RECORD=1. Lab: msi-rollback; 186rc msi tests 0 failures 2/2 both arches vs switch 24. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 169 — `…z×169-unsecapp-wmi-sink-host` (WMI async sinks had no unsecapp.exe local server (Adobe AGMService); adds programs/unsecapp + wine.inf lines (NEW wine.inf stamp)) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_UNSECAPP=0. Lab: unsecapp (185us); 186rc wbemprox/unsecapp == 185us; AGMService path not exercised in 186rc's Acrobat (not installed). Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 168 — `…z×168-riched20-readable-autocolor` (Acrobat comment text unreadable on the dark theme (rich-edit auto color ignores the background)) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_RICHED_AUTOCOLOR=0. Lab: acrobat-theme; 186rc pop-up note 15.1:1 contrast 2/2 vs switch 1.3:1. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 167 — `…z×167-riched20-textpara-getters` (Acrobat crashes opening a PDF: ITextPara getters were stubs (infinite recursion)) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_RICHED_TEXTPARA=0. Lab: acrobat-open; 186rc Acrobat opens a PDF 4/4, 0 stack overflows. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 166 — `…z×166-ttc-member-size` (GetFontData(table 0) size for a TrueType-collection member = file size minus the member offset, as Windows (Windows ttcprobe); Neutron#48 groundwork) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_GDI_TTC_SIZE=0. Lab: cjk48b; 186rc ttcprobe = Windows' pattern 2/2 vs switch stock. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 165 — `…z×165-menu-tab-textoffset` (Bridge menu shortcut column overlapping the item text (menu tab-offset measurement)) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_MENU_TAB_TEXTOFFSET=0. Lab: bridge-fix; 186rc no overlap 2/2 vs switch overlap. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 164 — `…z×164-fontlink-replacement` (Bridge's Label menu stars drawn as boxes: font links matched by file name never used the Replacement) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_FONTLINK_REPLACEMENT=0. Lab: bridge-fix; 186rc stars 2/2 vs switch boxes. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 163 — `…z×163-ldr-exit-lock-order` (CapCut loader deadlock (ABBA): thread exit takes no PEB lock, as on Windows (Windows lockorder probe); v2) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_LDR_EXIT_NESTED=1. Lab: capcut-locks; 186rc lockorder probe T5 completes 2/2 (= Windows) vs switch deadlock 2/2. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 162 — `…z×162-dcomp-blit-unlocked` (CapCut stalls after its window opens: the dcomp blit thread held presentations_cs (now its own blit_cs); variant made on top of 161) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_DCOMP_BLIT_UNLOCKED=0. Lab: capcut-locks (185ckl); 186rc CapCut dcomp stall 0/5 vs 185 2/5 (INFERRED, small n). Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 161 — `…z×161-dcomp-children-over-chain` (Lightroom (cloud) library flat gray: DXVK HWND chain under a WS_CLIPCHILDREN container, LWA_ALPHA on non-layered surfaces) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_DCOMP_CHILDREN_COPY=0, NEUTRON_WINDOW_ALPHA=0. Lab: lrcc-dcomp; 186rc library + translucent backdrop drawn 2/2 (frames pixel-identical) vs switches flat gray. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 160 — `…z×160-winewayland-ownedsub-log-once` (Owned-subsurface diagnostics printed every frame (Photoshop log 114 lines -> 3)) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: no switch (logging). Lab: cjk48; 186rc Photoshop 114 -> 3 lines. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### patch 159 — `…z×159-winewayland-drag-out` (Dragging a file OUT of a Wine window onto a Linux app (wl_data_device start_drag; neither winex11 nor winewayland had a drag source)) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_DRAG_OUT=0. Lab: wl-dragout; 186rc file dropped on the Linux target 2/2 vs switch no drop. Lab candidate 11.10-186rc (team integ186): 17 patches apply clean, each fix 2/2 vs its kill switch, Adobe 9 apps vs 185rc no regression (LrC panel-edge strip = pre-existing startup race on 185rc and 186rc, team lrstrip).
### external: vkd3d-proton `0004-neutron-btw-idle-wait.patch` — the BTW poller waits for the next present instead of blitting every 33 ms (Bridge idle CPU) — his C221 (11-09, 186 instead of 185) — SHIPPED in 11.10-187 (via 186, never published)
Kill switch: NEUTRON_VKD3D_BTW_IDLE_WAIT (build-external.sh's d3d12core marker gate learns it). Lab: bridge-fix; 186rc d3d12core == bridge-fix's build except a 3-byte stamp (idle CPU not re-measured on 186rc).
### patch 158 — `…z×158-wininet-receive-timeout` (receive timeouts as Windows 11: 12002, connection dropped, one 4 s clock per process, 30 s defaults (replaces the earlier 12002 draft)) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_WININET_RECEIVE_TIMEOUT=0. Lab: wininet3 rtmatrix 75/78 n=2 + rtphase 3/3 n=2 vs Windows; 185rc headtest 2/2; Adobe apps unchanged. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 157 — `…z×157-wcs-profiles` (Affinity color-profile errors: WCS calls answer as Windows 11 does (2 Windows probes), GetStandardColorSpaceProfileW/GetColorDirectoryW size queries) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_DISABLE_WCS_PROFILES=1. Lab: affcolor2 every wcsprobe/wcsprobe2 line == Windows except installed files; mscms tests 212/0; Affinity 0 errors vs 8; 185rc Photoshop/Illustrator/LrC color dialogs == 182. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 156 — `…z×156-cl-d3d10-sharing` (Affinity's raster engine never uses the GPU (cl_khr_d3d10_sharing)) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_DISABLE_CL_D3D10_SHARING=1. Lab: team affcolor; 185rc OpenCL ON 4/4, conformance 109/0 x2 (183rc 82/3). Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 155 — `…z×155-neutron-icons-font` (Topaz caption buttons show wrong glyphs (Segoe MDL2 Assets missing) -> Neutron Icons font; the .ttf ships in build/overlay/fonts; the CLI maps the family (CLI c3449b2)) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: no switch (font). Lab: fonts2 6/6 + 185rc 8/8. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 154 — `…z×154-ms-sans-serif-strikes` (Windows Installer dialog text clipped at high DPI (MS Sans Serif strikes Windows has); the .ttf ships in build/overlay/fonts) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_MSSANS_STRIKES=0. Lab: fonts2 n=2 per cell; 185rc 168 dpi 25/29 2/2, 216 dpi 36/36 (= the Windows test machine). Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 153 — `…z×153-winrt-netinfo-cost-adapter` (Topaz logs 2 "Not implemented" network warnings per start) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_WINRT_NETINFO=0. Lab: smallgaps 2/2 vs 2/2; 185rc 0 warnings 8/8. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 152 — `…z×152-wv2-overlay` (Ableton Learn View flat gray (WebView2 under the app's own swap chain)) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_WV2_OVERLAY=0. Lab: prog183b fix 5/5, switch 4/4 gray; 185rc 2/2. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 151 — `…z×151-capcut-menu-dwm-alpha-copy` (CapCut settings menu turned the screen gray with 150) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_DCOMP_DWM_ALPHA_COPY=0. Lab: capcut183 fix 2/2 vs switch 2/2 gray; 185rc menu visible 2/2 (== 182 pixels). Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 150 — `…z×150-dcomp-hwnd-chain-direct` (Topaz / Live idle CPU (bridge copied the app's own swap chain)) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_DCOMP_HWND_CHAIN_COPY=1. Lab: team dcomplog; Topaz 54% vs 76%. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 149 — `…z×149-dcomp-flip-discard-buffer0` (Topaz "Invalid buffer ID" log storm) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_DCOMP_FLIP_DISCARD_BUF0=0. Lab: team dcomplog. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 148 — `…z×148-transact-pending` (Ableton installer helper "wrong size" (pending transacted file)) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_TRANSACT_PENDING=0. Lab: smoke183 2/2. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 147 — `…z×147-uah-menu-measure` (Ableton Live opens with no title bar and no menu bar) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_UAH_MENU=0. Lab: smoke183 2/2, 185rc 2/2. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.

> **Naming from patch 227 on (11-16/17):** a name of 227 z's leaves 11 characters before the 255-byte limit, so later patches share the
> 227-z level and sort by a two-digit step: `…z×227-aNN-short`. MANIFEST calls them 227aNN. A future level 228 is not possible; keep adding aNN
> (then bNN) at level 227. check-patch-order.py verifies the order under every collation.

> (release-245 note: the 227c25..227c35 entries live on main, where each c-patch is folded after its release; this branch adds only c36 and c37.)

> (release-246 note: 246 = released 245 (v11.10-245, edac848) + c38 only.)

> (r260 note: 260 = published pre-release 259 (v11.10-259, 583403e) + external dxvk-dxgi 0008 / dxvk-stock 0005 singleton-retry (lab i78, GitHub Neutron#78) + c69 winhttp-gzip-strip-content-encoding, c70 taskschd triggers/principal, c71 advapi32 label-info (external PR #9) + c72 opencl rusticl-intel (external PR #7 cl1) + c73 mshtml file-script-onload (external PR #9 c70-msh, updated version) + mspatcha pa19-cleanroom (external PR #8, replaces lindobe-0097) + c74 clang-pe-compat (external PR #11) + c75 a16 WoW64 check (GitHub neutron-wine#10), lab r260. External patches by Randy Northrup (RandyNorthrup). LOCAL test build, unpublished. Supersedes i78's local 260.)

> (i78 note, superseded by the r260 note above: i78's local 260 = 259 (v11.10-259, 583403e, lab r259) + external dxvk-dxgi 0008 / dxvk-stock 0005 singleton-retry (DXVK util_singleton.h), lab i78. GitHub Neutron#78 (Premiere 2025 crashes at launch on an Intel + Quadro RTX 3000 laptop). LOCAL test build, unpublished.)

> (r259 note: 259 = published pre-release 258 (v11.10-258, 8297d73) + c67 vpbuf (win32u + winewayland, external PR #6 by Randy Northrup, present-failure part reworked) + c68 winhttp-gzip-partial-read (winhttp, hunks 1 and 3 of external PR #9's c66-wh by Randy Northrup), lab r259. LOCAL test build, unpublished. This commit also moves the i77-258 note out of the winepulse entry, where 258's commit had inserted it mid-sentence.)

> (i77-258 note: 258 = 257 (v11.10-257, 625a24b) + c66 xproc-dpi-awareness (server + win32u, lab i77). GitHub Neutron#77 (Photoshop 2027 CEP panel, clicks land up-left of the arrow at 105% with Neutron at 100%). LOCAL test build, unpublished.)

> (c2tip-257 note: 257 = 256 (release-256, 69fc919) + c62 x11-decor-client (winex11, lab cinn, the patch file used as delivered, sha256 644e585d..., with the house header lines added on top) + c63 il-overlay-alpha (comctl32 imagelist) + c64 lv-smallcol (comctl32 listview, returns FALSE since the c2tip2 rebuild) + c65 lv-group-newitem (comctl32 listview, lab c2tip2), c63/c64 lab c2tip. Construct 2 tester feedback 12-13. LOCAL test build, unpublished.)

> (release-256 note: 256 = 255 (release-255, 133c593) + c59 follow-own-place (winewayland) + c61 pointer-monitor-virt / grab-output-unmapped (winewayland + win32u), both from lab prpanel, the patch files used as delivered (sha256-checked). c60 (dpichg-hold) is NOT included: Premiere 2026 never gets WM_DPICHANGED. LOCAL test build, unpublished.)

> (release-255 note: 255 = 254 (release-254, feaa8ba) + c58 only (winewayland, from lab prnarrow; the patch file used as delivered, sha256-checked, and 254 + c58 is byte-identical to prnarrow's final sources). The release CANDIDATE that replaces Latest 247 (carries c42-c58). LOCAL only, unpublished; folds into main after the owner approves publishing.)

> (release-254 note: 254 = 253 (release-253, 885d12a) + c57 only (winewayland, from lab prjump; the patch file used as delivered, sha256-checked, and 253 + c57 is byte-identical to prjump's final sources). LOCAL test build, unpublished.)

> (release-253 note: 253 = 252 (release-252, 3143fec) + c55 + c56 (both winewayland, from lab prleft; the two patch files used as delivered, sha256-checked, and 252 + c55 + c56 is byte-identical to prleft's final sources). LOCAL test build, unpublished.)

> (release-252 note: 252 = 251 (release-251, 09bc05b) + c50 + c51 + c52 + c53 + c54 (all winewayland, one ordered series from labs prfix (c50, c51) and prfix2 (c52, c53, c54; c50 ORDERING line fixed there); the five patch files used as delivered, sha256-checked, and 251 + c50..c54 is byte-identical to prfix2's 251p3 sources). LOCAL test build, unpublished.)

> (release-251 note: 251 = 250 (release-250, acf0d2c, = published pre-release v11.10-250) + c49 only (winewayland, lab prrest; refolded by lab r251 as a diff -u of 250's winewayland files, round trip identical). LOCAL test build, unpublished.)

> (release-250 note: 250 = 249 (release-249, 2ae01b1, = published pre-release v11.10-249) + c48 only (winewayland, lab i75; refolded by lab r250 as a diff -u of 249's three files). LOCAL test build, unpublished.)

> (release-249 note: 249 = 248 (release-248, 1f0e6e7: 247 + c42 + c43 + c44) + c45 + c46 + c47 (all dlls/opencl, one ordered series refolded by lab r249 from team d73d's d73a/d73b and team rusticl's a74). LOCAL test build, unpublished; replaces 248 for the owner, who had not installed 248.)

> (release-248 note: 248 = 247 (v11.10-247, 175bcc2) + c42 + c43 + c44. LOCAL test build, unpublished; rebuilt 12-11 with c43, again with c44 after Windows round 93 (the owner had not installed any 248).)

> (release-247 note: 247 = 246 (release-246, 417e311) + c39 + c40 + c41. LOCAL test build, unpublished; rebuilt 12-10 after Windows round 89, again after round 90 (c39 only), and again with c41 (wheel clicks in whole notches; the owner had installed the round-90 build).)

### patch 228c69 — `…z×228-c69-whce.mypatch` — winhttp: Content-Encoding goes too when winhttp decodes the body itself — external PR #9 c66-wh hunk 2 + its test (Randy Northrup, GitHub RandyNorthrup), labs prrev2 + r260 (12-17) — IN 11.10-260 (r260, LOCAL test build, unpublished)
dlls/winhttp/request.c (init_gzip_stream, inside the NEUTRON_WINHTTP_GZIP_HEADERS block: every Content-Encoding header removed from the parsed array and from raw_headers, as Content-Length already is), tests/winhttp.c (test_gzip_decompression_local + /gzip_multi server path). Windows: Microsoft's .NET WinHttpHandler states WinHTTP drops Content-Length and Content-Encoding when it decompresses (WinHttpResponseParser.cs); not measured on Windows (INFERRED). Kill switch NEUTRON_WINHTTP_GZIP_HEADERS=0 (shared; with NEUTRON_WINHTTP_GZIP_FILL=0 too = pre-c68 exactly). Lab r260 (gzc3, n=2): body fnv 0ce51619 unchanged vs 259, CE gone from query and raw headers; HEADERS=0 and both switches 0 identical to 259 with the same switches. The PR's NEUTRON_WINHTTP_GZIP_DECOMPRESS is not taken (hunks 1+3 = our c68).

### patch 228c70 — `…z×228-c70-tsk.mypatch` — taskschd: ITimeTrigger, IBootTrigger, IPrincipal properties and XML — external PR #9 c67-tsk (Randy Northrup, GitHub RandyNorthrup), labs prrev2 + r260 — IN 11.10-260 (r260, LOCAL test build, unpublished)
Their report: Adobe Genuine Service (AdobeGCClient) task registration fails on TASK_TRIGGER_TIME / IPrincipal::put_GroupId stubs. Kill switch NEUTRON_TASKSCHD_PRINCIPAL=0. Lab r260: Wine taskschd tests 259 575/0, 260 610/0, switch 0 575/0 (= 259). No AGS run in the lab.

### patch 228c71 — `…z×228-c71-adv.mypatch` — advapi32: LABEL_SECURITY_INFORMATION in Set/Get[Named]SecurityInfo — external PR #9 c68-adv (Randy Northrup, GitHub RandyNorthrup), labs prrev2 + r260 — IN 11.10-260 (r260, LOCAL test build, unpublished)
Their report: AGS installer's SetNamedSecurityInfoW(LABEL_SECURITY_INFORMATION) on AdobeGCInfo fails with access denied. Kill switch NEUTRON_ADVAPI32_LABEL_INFO=0. Lab r260: Wine advapi32 security 259 18 failures, 260 16 (the two new label tests pass), switch 0 18 with the same lines as 259.

### patch 228c72 — `…z×228-c72-cl1.mypatch` — opencl: Mesa Rusticl on Intel GPUs presented as Intel OpenCL — external PR #7 c63-cl1 (Randy Northrup, GitHub RandyNorthrup), labs prrev + prrev2 + r260 — IN 11.10-260 (r260, LOCAL test build, unpublished)
dlls/opencl/pe_wrappers.c. Their report: Premiere Pro 2027 GPUSniffer rejects Rusticl on Intel UHD 617 (Gen9.5, no Intel NEO driver for it). Acts only on a Rusticl device with PCI vendor 0x8086 when the host has no Intel platform. Kill switch NEUTRON_CL_PRESENT_INTEL=0; lab test switch NEUTRON_CL_PRESENT_INTEL_TEST=1 (off unless set). The contributor's Mesa fixes are their own Mesa patches awaiting upstream review (not part of Neutron); their cl2/cl3 parts are not taken. Lab r260: NVIDIA OpenCL device list identical to 259 (n=2); Rusticl llvmpipe: default unchanged, TEST=1 presents Intel UHD 617 / 0x8086 / 24 CU. No Intel hardware in the lab.

### patch 181 — `…z×181-mspatcha-pa19-cleanroom.mypatch` — mspatcha: clean-room PA19 PE32 normalization, rifts, NormalizeFileForPatchSignature — external PR #8 (Randy Northrup, GitHub RandyNorthrup), labs prrev + prrev2 + r260 — REPLACES patch 173 lindobe-0097 — IN 11.10-260 (r260, LOCAL test build, unpublished)
Written from public sources (stock Wine, PatchAPI docs, PE/COFF spec, MIT-licensed jlevere/msdelta with its notice kept in pa19.c); their header states 0097 was not inspected. Kill switch NEUTRON_MSPATCHA_PA19=0 (= stock Wine). Lab r260: our Windows ground-truth probe 7 (his Windows run 11-08) -- every case equal to Windows and the whole report byte-identical to 0097's (n=2 each; the two cases that differed in prrev2 now match: NO_REBASE transform, FAIL_IF_EXACT 0xc00e4105). Wine mspatcha tests 2165/0 (0097: 7 of the PR's new Normalize tests fail), switch 0 2145/0. Not re-checked: Acrobat MSP deltas (none in the lab).

### patch 229c76 — `…z×229-c76-rpshr.mypatch` — winewayland: a resize step that SHRANK the window paints its pending update region before the next step (Photoshop 2027 shrink drag: right dock cut off + vertical trail lines between canvas and dock) — kill switch NEUTRON_RESIZE_PAINT_SHRINK=0 — lab pstrail — IN 11.10-261 (LOCAL test build, unpublished)
### patch 228c73 — `…z×228-c73-msh.mypatch` — mshtml: script onload fires for synchronous file:// bindings — external PR #9 c70-msh, updated head 50274f3 (Randy Northrup, GitHub RandyNorthrup), labs prrev2 + r260 — IN 11.10-260 (r260, LOCAL test build, unpublished)
dlls/mshtml/script.c + htmlscript.h; every change gated on scripts bound with URL_SCHEME_FILE. Their report: Adobe Unified Installer / CC Desktop local HTML bootstrapper stalls (script.onload for a file:// script never fires in IE11/Edge mode). Kill switch NEUTRON_MSHTML_FILE_SCRIPT_ONLOAD=0. Lab r260: their repro in Wine iexplore: 259 "pending" x2, 260 "onload:true" x2, switch 0 "pending" x2; Wine mshtml tests, all 10, n=2 per arm + switch-0 arm: failure lines identical to 259 in every test, asyncscriptload.js passes (the earlier version failed :95 every run, prrev2). events/htmldoc hit the 300 s cap in every arm including 259 (tails not covered). Adobe's installer not run.

### patch 228c74 — `…z×228-c74-clpe.mypatch` — d2d1, ntdll: two Clang PE compile fixes — external PR #11 (Randy Northrup, GitHub RandyNorthrup), lab r260 — IN 11.10-260 (r260, LOCAL test build, unpublished)
d2d1 device.c: d2d_device_context_push_layer_stencil takes the geometric mask + mask transform instead of a D2D1_LAYER_PARAMETERS pointer (PushLayer passed a D2D1_LAYER_PARAMETERS1 *; GCC 16.2 warned, Clang errors). ntdll sync.c: DECLSPEC_ALIGN(16) before the type. No behavior change intended, no kill switch. Lab r260 (MinGW GCC 16.2, release CFLAGS): sync.o byte-identical, ntdll.dll .text identical; Wine d2d1 tests identical before/after (17129 tests, same lines). No Clang toolchain in the lab.

### patch 228c75 — `…z×228-c75-a16w.mypatch` — winewayland: the a16 reader shortcut is skipped under new-style WoW64 — GitHub neutron-wine#10 (reported by Randy Northrup, GitHub RandyNorthrup), lab r260 — IN 11.10-260 (r260, LOCAL test build, unpublished)
dlls/winewayland.drv/dllmain.c. On a pure-WoW64 build, THREAD_CREATE_FLAGS_SKIP_LOADER_INIT skips Wow64LdrpInitialize and a 32-bit reader thread runs i386 code in 64-bit mode. A 32-bit winewayland.drv now checks for a 64-bit loader in its process (64-bit PEB LdrData, reached through TEB WowTebOffset) and then uses CreateThread, with one ERR line; old-style biarch (ours), plain 32-bit and 64-bit processes keep the a16 shortcut. Kill switch NEUTRON_WAYLAND_READER_WOW64CHECK=0 (= 259). Not run on a new-style WoW64 build (none in the lab).

### external: dxvk-dxgi `0008-neutron-singleton-retry.patch` + dxvk-stock `0005-neutron-singleton-retry.patch` — a DXVK instance that failed to start is not counted, so a later CreateDXGIFactory / Direct3DCreate9 does not get a null instance — GitHub Neutron#78, lab i78 (12-16) — IN 11.10-260 (i78 local build, then r260, LOCAL test build, unpublished)
src/util/util_singleton.h (x64 + x86 dxgi.dll, x64 + x86 d3d9.dll). Reporter: "Premiere crashes on launch" / "definitely crashing :)" (Adobe crash reporter over the Premiere 2025 splash; Intel UHD 630 + Quadro RTX 3000 laptop, niri). Mechanism (SOLID: their minidump symbolized against the unstripped build of the same dxgi.dll, their log, and the lab probe): the launch's hybrid device filter "NVIDIA" matched no device (Vulkan name "Quadro RTX 3000"; CLI fix on branch i78-nvidia-filter-name), new DxvkInstance threw "Failed to initialize DXVK.", CreateDxgiFactory returned E_FAIL -- but Singleton::acquire had already counted the user (`if (!(m_useCount++)) m_object = new T()`), so the next CreateDXGIFactory (Premiere's dvamachinelearning.dll) got a null instance: AV reading 0x20 at dxgi.dll+0x14d3a8 = dxvk::Config::getOptionValue (this 0x8, "dxgi.customVendorId"). Windows: a failed factory creation leaves nothing behind. Fix: count a user only once the object exists. Kill switch NEUTRON_DXVK_SINGLETON_RETRY=0 (listed in dxgi_switches and as a marker of the four DLLs in build-external.sh). Lab (probe dxgitwice.exe, filter matching no device): 256 crash at dxgi.dll+0x14d3a8 2/2; patched E_FAIL x3 + D3D11CreateDevice E_FAIL, exit 0, 2/2; kill switch crash 2/2; no filter / "NVIDIA" unchanged. Premiere 2025 A/B: see lab i78 NOTES. Not covered: why the filter matched nothing (CLI), DxgiFactory constructors that throw after acquire() (count kept, object alive, harmless).

### patch 228c67 — `…z×228-c67-vpbuf.mypatch` — win32u, winewayland: every wp_viewport source stays inside the buffer it applies to — external PR #6 (Randy Northrup, GitHub RandyNorthrup), labs pr6 + r259 (12-16) — IN 11.10-259 (r259, LOCAL test build, unpublished)
dlls/win32u/vulkan.c (win32u_vkQueuePresentKHR), dlls/winewayland.drv/wayland_surface.c (px overlay source from the attached buffer's size; client crop endpoints clamped in wl_fixed_t; set_source refuses a source past the buffer; detach / no-toplevel / early returns unset or clamp it). Their report: Premiere Pro 2027 Export workspace / panel resizes at scale 2 ended the client with "wp_viewport: error 2 (out_of_buffer)". Changed vs the PR: a size-changing present keeps setting the new buffer size BEFORE the present (the PR's transient 0 let the resize-client-sync late-child check skip the child and moved every crop one commit late); a FAILED present restores the old size and re-runs client_surface_update() before client_surface_present commits. KWin 6.8.4 and mutter 51 never raise out_of_buffer (lab probe). Kill switch NEUTRON_VPBUF=0 (= 258 in all three places). Lab: team/pr6 + team/r259 NOTES.md.

### patch 228c68 — `…z×228-c68-whgzfl.mypatch` — winhttp: a gzip/deflate refill appends after unread bytes; each encoding decoded only when its flag is set — external PR #9 c66-wh hunks 1 + 3 (Randy Northrup, GitHub RandyNorthrup), labs prrev + r259 (12-16) — IN 11.10-259 (r259, LOCAL test build, unpublished)
dlls/winhttp/request.c (gzip_fill_buffer offset = buf->size; per-flag WINHTTP_DECOMPRESSION_FLAG_GZIP / _DEFLATE check). Mechanism (SOLID, lab gzip probe): read_data_stream() refills while unread decompressed bytes remain and inflate wrote over them from offset 0 -- right length, wrong content (300000-byte body read 100 B then 64 KiB: checksum ffdd205d on 256/258, 0ce51619 expected). NOT taken: the PR's hunk 2 (deleting Content-Encoding), which also changed what "Zj winhttp-gzip-stale-content-length" and NEUTRON_WINHTTP_GZIP_HEADERS=0 report. Kill switch NEUTRON_WINHTTP_GZIP_FILL=0. Lab: team/prrev + team/r259 NOTES.md.

### patch 228c66 — `…z×228-c66-xdpiaw.mypatch` — server, win32u: GetProcessDpiAwareness answers for another process — GitHub #77 Coolorus CEP panel in Photoshop 2027, lab i77 (12-16) — IN 11.10-258 (i77-258, LOCAL test build, unpublished)
server/protocol.def + process.[ch] (set_process_dpi_context / get_process_dpi_context; the build's make_requests regenerates the protocol headers), dlls/win32u/sysparams.c. Reporter: "[Adobe Photoshop] Extensions (legacy) works but cursor point incorrecly". Mechanism (SOLID): CEPHtmlEngine goes per-monitor aware only when GetProcessDpiAwarenessInternal(host process) says per-monitor; Wine answered unaware for any other process, so CEF ran system aware inside Photoshop 2027's per-monitor panel and its windows came out 1.05x the panel wherever monitor dpi != system dpi. Windows: the awareness of the process the handle names. Kill switch NEUTRON_XPROC_DPI_AWARE=0. Lab: team/i77 NOTES.md.

### patch 228c62 — `…z×228-c62-x11dc.mypatch` — winex11: no window-manager title bar over a maximized window that draws its own caption — Construct 2 on Cinnamon/X11, lab cinn (12-15) — IN 11.10-257 (c2tip-257, LOCAL test build, unpublished)
dlls/winex11.drv/window.c only. X11 driver only (Wayland processes do not load winex11.so). Kill switch NEUTRON_X11_DECOR_CLIENT=0. Details and A/B: the patch message and team/cinn NOTES.md.

### patch 228c63 — `…z×228-c63-lvovl.mypatch` — comctl32: an image list draws the overlay over an image with an alpha channel too — Construct 2 Add event, lab c2tip (12-15) — IN 11.10-257 (c2tip-257, LOCAL test build, unpublished)
dlls/comctl32/imagelist.c (il_alpha_blend_overlay on both alpha paths of ImageList_DrawIndirect). Tester: "the green icon showcasing their unique status doesn't display in the Add event window". Mechanism (SOLID): items with LVIS_OVERLAYMASK 0x100/0x200 over 32-bit icons; the alpha path returned before the overlay step. Windows: the overlay is drawn over any image (ILD_OVERLAYMASK). Kill switch NEUTRON_IL_OVERLAY_ALPHA=0. Reference read, not copied: Stained Glass OS 6254 (LGPL-2.1+). Lab: team/c2tip NOTES.md.

### patch 228c64 — `…z×228-c64-lvcolw.mypatch` — comctl32: in small icon view the program's column width is the cell width — Construct 2 Add event, labs c2tip + c2tip2 (12-15) — IN 11.10-257 (c2tip2-257 rebuild, LOCAL test build, unpublished)
dlls/comctl32/listview.c (LISTVIEW_SetColumnWidth stores cx in small icon view and returns FALSE; LISTVIEW_CalculateItemWidth uses it). Needs c24. Tester: "the events there are placed with variable distance between each other, not like on Windows with fixed one". Mechanism (SOLID): Construct 2 sends LVM_SETCOLUMNWIDTH(0, 200 DIP) after LVM_SETVIEW(SMALLICON) + group view; Wine refused it, cells stayed font-sized (156 px at 168 dpi) and long names spanned 2-3 cells. Windows (SOLID, lvprobe6 on the owner's box, 216 dpi): returns 0, LVM_GETCOLUMNWIDTH stays 0, small spacing 192x33 -> 450x33. Rebuild 12-15: return FALSE (was TRUE in 52cfbfb). Kill switch NEUTRON_LV_SMALLCOL=0. Lab: team/c2tip + team/c2tip2 NOTES.md.

### patch 228c65 — `…z×228-c65-lvgnew.mypatch` — comctl32: an item inserted in icon-like group view goes under its group header — Construct 2 Add event, lab c2tip2 (12-15) — IN 11.10-257 (c2tip2-257 rebuild, LOCAL test build, unpublished)
dlls/comctl32/listview.c (set_main_item: no immediate group layout for an item being inserted into an icon-like view; LISTVIEW_InsertItemT lays the groups out after the new item's position slot exists). Needs c24. Mechanism (SOLID, +listview trace + code): the layout ran inside set_main_item before hdpaPosX/Y had the new slot, the slot insert shifted every later position one index, the new item kept its plain-grid spot (lvprobe6: last appended item at y 27, above the 31 px header) and the layout counted as current. Windows (SOLID, lvprobe6, 216 dpi): all items under the 43 px header. Kill switch NEUTRON_LV_GROUP_NEWITEM=0. Lab: team/c2tip2 NOTES.md.

### patch 228c61 — `…z×228-c61-ptrmon.mypatch` — winewayland + win32u: a Premiere panel dragged by its TAB to the other monitor lands under the pointer — Premiere floating window series, lab prpanel + r256 (12-14/12-15) — IN 11.10-256 (release-256, LOCAL test build, unpublished)
dlls/winewayland.drv/wayland_surface.c (grab-output-unmapped: the implicit grab on a toplevel whose xdg_toplevel is gone (hidden while the button is held) or a role-less surface is converted by the output the point is on, from its last Win32 place); dlls/win32u/message.c + sysparams.c + win32u_private.h (pointer-monitor-virt: point_phys_to_win_virt maps a mouse/keyboard/pointer message point OUTSIDE a non-per-monitor-aware window like GetCursorPos does, through the monitor under it). The owner on 255: "the panel docking regressed. I couldn't move the panel to the other monitor when I undocked it." Mechanism (SOLID, lab prpanel relay + diag builds): Premiere 2026 is system-aware 168; a tab drag hides the floating panel and re-hosts it in a new framed toplevel; the grab stayed on the hidden surface and was scaled by its own 1.75 (raw 5076,875 for a pointer at raw 4545,602), and win32u mapped the message point through the WINDOW's monitor (in the hole between the two 168-virtual monitor rects), so Premiere's drop SetWindowPos landed on the 175% monitor. Windows: MSG.pt / GetMessagePos and GetCursorPos are the same point in the caller's space. Kill switches NEUTRON_GRAB_OUTPUT_UNMAPPED=0, NEUTRON_POINTER_MONITOR_VIRT=0. Needs c59 for KWin to show the panel where Win32 has it. Lab (real Premiere 2026, his workspace, his layout): tab drop at logical 2900,532 -> 255 KWin 1652,300 on the 175% monitor 14/14; 255 + c59 + c61 2891,501 on the 100% monitor 3/3 and a further tab move 3291,701 3/3; kills == 255 3/3; each part alone fails (n=1 each); without c59 the frame is teleported 6/6. Not covered: a system-aware window spanning two monitors keeps one transform for points over it; monitors above/below only by the same code; other compositors without kwin-place. Lab: team/prpanel + team/r256 NOTES.md.

### patch 228c59 — `…z×228-c59-ownp.mypatch` — winewayland: an output change that kwin-place's own placement causes is not followed (follow-own-place) — Premiere floating window series, lab prpanel + r256 (12-14/12-15) — IN 11.10-256 (release-256, LOCAL test build, unpublished)
dlls/winewayland.drv/window.c (neutron_kp_center_output; follow-output-normal skips an output change caused by our own placement; kwin-place sends the application's step when the frame is shown on the centre's output, and during a button drag onto the other output; app-move leaves such a window to kwin-place). The owner on 255: "the panel docking regressed. I couldn't move the panel to the other monitor when I undocked it." Mechanism (SOLID, his 255 + 252 logs, lab probe): KWin puts a frame on the output under its centre (logical), win32u on the monitor with the larger part; in the band between, kwin-place's own placement changed the compositor's output and follow-output-normal teleported the panel to the far edge of the other monitor and blocked the application's moves for 2 s (since 252, c50). Windows: a window the application moves is where the application put it. Kill switch NEUTRON_FOLLOW_OWN_PLACE=0 (255 behavior). Probe A/B: 255/254/253 and the kill arm 3/3 each teleported; with c59 3/3 0 follows. Not covered: Wine title-bar drags keep the c53 path; other compositors unchanged; inside the band Win32 and KWin name different monitors. Lab: team/prpanel + team/r256 NOTES.md.

### patch 228c58 — `…z×228-c58-edge.mypatch` — winewayland: a move that changes only the frame-spill crop's SIZE (not its origin) commits it at once; Premiere's un-maximized main window (larger than its monitor) kept its old frame width after a drop near the monitor edge until the next paint, so its own minimize/restore changed the width by 7 logical px (narrower after a drop back to the edge) — Premiere floating window series, lab prnarrow + r255 (12-13/12-14) — IN 11.10-255 (release-255, LOCAL release candidate, unpublished)
dlls/winewayland.drv/window.c + wayland_surface.c + waylanddrv.h (wayland_surface_attach_shm records the applied crop size neutron_ce_w/h; neutron_crop_edge_stale next to c57's neutron_crop_origin_stale; WAYLAND_WindowPosChanged exposes at once on a MOVE whose crop size changes). Follow-up of c57; the owner on 253: "I would move the window and it would jump to the side after a little while"; on 254: "tested 254, no more jumps". Mechanism (SOLID, lab prnarrow): both crops start at the same origin (12,12), so c57's origin check did not fire and KWin kept the old frame size until the next paint (any paint: a focus flip did the same); pre-existing since c51 (253 shows the same stale size). Windows: a restored window comes back at exactly its normal placement. Move-only (a resize's own buffer commit applies the crop; an f1 build without that check flushed the old buffer at the new size once while Photoshop maximized itself). Kill switch NEUTRON_CROP_EDGE=0 (254 behavior); also off with NEUTRON_CROP_PLACE=0. A/B (prnarrow, 254 + c58, 6 sessions default / 4 kill): default main 12/12 drops at the new size at once + 12/12 own minimize/restores keep the width, Home 12/12; kill main 6/6 stale + 6/6 restores change the width, Home 3/3 stale. Not covered: compositors without kwin-place keep the deferred crop until the next paint; interactive resize with a right/bottom crop (c57, unchanged); Plasma only. Lab: team/prnarrow + team/r255 NOTES.md.

### patch 228c57 — `…z×228-c57-crop.mypatch` — winewayland: kwin-place counts the frame-spill crop origin (KWin's frame origin = Win32 window.left/top + crop origin) and a commit that changes the crop origin moves the frame with it in the same commit; Premiere's main and Home windows (larger than the monitor) shifted 12 device px sideways at the next repaint after a move across the monitor's left edge — Premiere floating window series, lab prjump + r254 (12-13) — IN 11.10-254 (release-254, LOCAL test build, unpublished)
dlls/winewayland.drv/window.c + wayland_surface.c + waylanddrv.h (neutron_kp_target, neutron_kp_place, neutron_kp_readback_ex, set_window_surface_contents, WAYLAND_WindowPosChanged). The owner (12-13, testing 253): "tested 253, docking works now. Noticed a few resizing jumps in premiere when a floating window is around full screen size. Happened on the main window and the overlay welcome window. I would move the window and it would jump to the side after a little while". Mechanism (SOLID, his log + lab prjump): a normal window larger than its monitor is cropped to its frame-spill crop (c51), and the xdg geometry KWin places is the cropped surface, so KWin's frame origin is window.left + the crop origin; kwin-place ignored the crop (first map at logical -7 instead of 0; read-backs 12 device px off while cropped), and the crop was recomputed only at the next window-surface commit, where KWin kept the frame origin, so the window shifted by (old crop - new crop) "after a little while". KWin's edge snapping of the 2201-px frame on the 2194-px monitor toggles the crop at every move near the left edge (c51 made it repeat, c50 gave the Home its own moves). Windows: a window the user moved stays where it was dropped. Kill switch NEUTRON_CROP_PLACE=0 (253 behavior). A/B (prjump, 253 + c57, 3 sessions per arm): default main 12/12 + Home 12/12 no later shift; kill main 12/12 + Home 12/12 shifted 12 px at the repaint. Not covered: whole-logical-px positions (within 1 device px); an interactive resize's size does not count a right/bottom crop (read-back corrects it, unchanged); Plasma only. Lab: team/prjump + team/r254 NOTES.md.

### patch 228c56 — `…z×228-c56-grab.mypatch` — winewayland: pointer and pen positions outside the pressed window, on an output of another scale, use that output's scale (implicit grab / drag); a Premiere panel dragged from the 175% monitor onto the 100% monitor landed ~405 px right of the release point — Premiere floating window series, lab prleft + r253 (12-13) — IN 11.10-253 (release-253, LOCAL test build, unpublished)
dlls/winewayland.drv/wayland_surface.c (wayland_surface_mixed_scale_point). The owner (12-13, testing 252): "it's better. I did notice the issue of the panel targeting wrong after trying to bring a panel back from the other monitor and trying to dock it". Mechanism (SOLID, lab prleft dock flow): during the implicit grab the compositor reports motion relative to the pressed surface also on another output; Wine converted it with the pressed window's own scale (1.75), so the cursor ran (1.75 - 1) x the distance into the 100% monitor ahead of the pointer and Premiere dropped its tab-drag ghost there (release logical 2747,532 = Win32 4392,602; panel at Win32 4797,821). Windows: the cursor is where the pointer is on the virtual screen, whichever window has the capture. Kill switch NEUTRON_GRAB_OUTPUT_SCALE=0 (252 behavior). Not covered: without kwin-place the surface origin's compositor position is taken from Win32's; pen not exercised (same function); residual up to 3 logical px. Lab: team/prleft + team/r253 NOTES.md.

### patch 228c55 — `…z×228-c55-sdkeep.mypatch` — winewayland: snap-drag's read during the user's move never clears the move's mark; when the compositor's un-maximize is not committed yet the read runs at its commit (both Premiere windows jumped ~+143,-38 at the restore after a drag off maximized) — Premiere floating window series, lab prleft + r253 (12-13) — IN 11.10-253 (release-253, LOCAL test build, unpublished)
dlls/winewayland.drv/window.c + wayland_surface.c + waylanddrv.h (neutron_kp_readback_ex, WM_WAYLAND_KWIN_READBACK wp 5, neutron_frame_fit_committed). The owner (12-12): "in Pr floating the window is broken on the welcome screen"; leftover after c50-c54. Mechanism (SOLID, lab prleft b1/b2): the in-move read found the window still MAXIMIZED (configure acked, commit a moment later) and cleared surface->neutron_kp_drag; frame-fit "restored from maximized" then made kwin-place place the window during KWin's interactive move and measured the placement-area origin off the pointer (143,-6 instead of 0,32), shifting both windows at the next restore. Base rate 5 of 9 drag-off-maximized runs on 251p2..252. Windows: a window dragged off its maximized state is where the drag puts it. Kill switch NEUTRON_SNAP_DRAG_KEEP=0 (252 behavior). A/B: default 5 of 5 no jump (race hit 3), kill 3 of 3 wrong origin. Not covered: compositor-started moves (Meta+drag) have no mark; Plasma only. Lab: team/prleft + team/r253 NOTES.md.

### patch 228c54 — `…z×228-c54-kpdrag.mypatch` — winewayland: kwin-place sends but does not count the application's placements while the left mouse button is down (the 10-in-10 s guard stopped Premiere's floating panel mid-drag when it became a toplevel) — Premiere floating window series, lab prfix2 + r252 (12-13) — IN 11.10-252 (release-252, LOCAL test build, unpublished)
dlls/winewayland.drv/window.c (neutron_kp_place). The owner (12-12, Premiere 2026, KDE Wayland, 175% + 100%): "in Pr floating the window is broken on the welcome screen". Mechanism (SOLID, lab prfix2 dM log + hold shots): during a tab drag Premiere makes the floating panel layered and moves it under the pointer with one SetWindowPos per step; as a toplevel (c50/c52) each step is a kwin-place placement and the guard logged "placed 10 times in 10 s: left where it is from now on" (3x per docking run), leaving the ghost mid-drag and the dragged-out panel 574 logical px off its Win32 place. Windows: nothing limits an application moving its window during a drag. Kill switch NEUTRON_KP_BUTTON_DRAG=0. Not covered: an application fighting the compositor while the button is held is not stopped until the release; Plasma only. Lab: team/prfix2 + team/r252 NOTES.md.

### patch 228c53 — `…z×228-c53-dkeep.mypatch` — winewayland: the output follow during the user's own drag (neutron_kp_move_running) moves the window to the new monitor without cutting it to that monitor's work area — Premiere floating window series, lab prfix2 + r252 (12-13) — IN 11.10-252 (release-252, LOCAL test build, unpublished)
dlls/winewayland.drv/window.c (neutron_follow_output_normal). The owner (12-12): "in Pr floating the window is broken on the welcome screen". Mechanism (SOLID, lab prfix2 wide.exe w2/w3): with c51 a window wider than its monitor reaches the follow path; neutron_follow_constrain() cut a 4000x1200 window dragged onto the 100% monitor to (3840,164)-(5760,1244), which put most of it back over the first monitor and a second follow left it 1097x617 logical. Windows: the size after a cross-dpi drag is the application's WM_DPICHANGED answer; nothing cuts it to the monitor. Kill switch NEUTRON_DRAG_FOLLOW_KEEPSIZE=0. Not covered: compositor-started moves (Alt+drag, Meta+Shift+Arrow) are still cut; after the follow the release read-back re-places the window at 168 dpi (not where it was dropped, at 96 dpi); Plasma only; default arm n=1. Lab: team/prfix2 + team/r252 NOTES.md.

### patch 228c52 — `…z×228-c52-oftmax.mypatch` — winewayland: a framed owned window is its own toplevel also when its owner is WS_MAXIMIZE (owned-framed-toplevel no longer returns early for a maximized owner) — Premiere Pro 2027 Home window (opens maximized), Premiere floating window series, lab prfix2 + r252 (12-13) — IN 11.10-252 (release-252, LOCAL test build, unpublished)
dlls/winewayland.drv/window.c (neutron_owner_on_other_monitor). The owner (12-12): "in Pr floating the window is broken on the welcome screen". Mechanism (SOLID, lab prfix2 v1/v2 vs vk1): the WS_MAXIMIZE early return (ownedsub same-monitor rule 11-16, a position-only argument) kept the Home window of a maximized Premiere a subsurface, carried along by the first drag that un-maximized the main window. Windows: an owned window is a top-level window in every state of its owner (his Windows box, round 94). Kill switch NEUTRON_OFT_MAXIMIZED_OWNER=0 (c50 behavior). Not covered: a caption-less monitor-sized (fullscreen) owner keeps subsurfaces; a live subsurface is not re-roled; DLGMODALFRAME dialogs unchanged; Plasma only. Lab: team/prfix2 + team/r252 NOTES.md.

### patch 228c51 — `…z×228-c51-spill.mypatch` — winewayland: the frame-spill crop cuts each edge by at most its frame width and only where the window passes the monitor edge (was: the whole intersection with the monitor, content included) — Premiere 2026 main window wider than his 3840 px monitor cropped on every drag, Premiere floating window series, lab prfix + r252 (12-13) — IN 11.10-252 (release-252, LOCAL test build, unpublished)
dlls/winewayland.drv/wayland_surface.c (wayland_surface_get_frame_spill_rect). The owner (12-12): "in Pr floating the window is broken on the welcome screen". Mechanism (SOLID, lab prfix wide.exe w1/w2 + Premiere s1): any normal toplevel bigger than its monitor was cropped to its intersection with the monitor; dragged 300 logical px past the left edge the content shifted 525 px (crop origin) and the crop-origin change re-placed owned subsurfaces (Home screen snapped away). Windows: a window dragged partly off a monitor or across monitors keeps its content at its rect. Self-maximized windows (frame off every edge) are cropped as before. Kill switch NEUTRON_SPILL_FRAME_ONLY=0. Not covered: the few-px sizing border on the side that passes its own monitor is still cropped; maximized and owned crops unchanged; a window dragged mostly onto the next monitor now reaches the follow path (c53). Lab: team/prfix + team/r252 NOTES.md.

### patch 228c50 — `…z×228-c50-oftop.mypatch` — winewayland: on Plasma, an owned window with a caption or sizing border (not a child, not modal-framed) whose owner is a normal window is its own xdg_toplevel with the owner as xdg parent, placed by kwin-place at its Win32 rect; it no longer rides along with its owner as a subsurface — Premiere Pro 2026 Home ("Welcome") window, lab prfix + prfix2 + r252 (12-13) — IN 11.10-252 (release-252, LOCAL test build, unpublished)
dlls/winewayland.drv/window.c + waylanddrv.h (neutron_is_framed_owned, neutron_oft_owner; joins owned-frame in neutron_owner_on_other_monitor). The owner (12-12, Premiere 2026, KDE Wayland, 3840x2160 at 175% + 1920x1080 at 100%): "in Pr floating the window is broken on the welcome screen". Mechanism (SOLID, lab prfix f1/f2 vs k1/k2, prfix2 h1/h2 vs hk1 in his own workspace): Premiere's Home window is an owned WS_POPUP|WS_CAPTION|WS_THICKFRAME tool window ("DroverLord - Window Class", 96cc0000/00000180); as a subsurface the compositor moved it with every drag of the main window while its Win32 rect stayed put, and any re-place from Win32 (crop resync, owned-restore) then threw it off the window. Windows (his Windows box, Premiere 2025, round 94): the Home window is not over the main window, does not move when the main window moves, and moves/resizes on its own. Undocked Premiere panels are the same class and are toplevels too; docking works (prfix2 dU/dM, n=1 per arm). Kill switch NEUTRON_OWNED_FRAMED_TOPLEVEL=0 (251). Not covered: Plasma only (other compositors keep subsurfaces); the Home window is wider than the monitor, so its sizing borders are the cropped spill frame; the main client the Home window no longer covers is black (Premiere's own unpainted area; Windows not measured); a pre-existing kwin-place snap-drag calibration ("placement area origin 136,-6", 2 of 5 runs) can shift both windows at the next restore. Lab: team/prfix + team/prfix2 + team/r252 NOTES.md.

### patch 227c49 — `…z×227-c49-ownrst.mypatch` — winewayland: when a toplevel is restored from minimized (first buffer attached away from the -32000,-32000 parking position), its owned subsurfaces are placed again against the restored window rect — Premiere Pro 2026/2027 Home screen BLACK after its own minimize button + restore when the window is not maximized, lab prrest + r251 (12-12) — IN 11.10-251 (release-251, LOCAL test build, unpublished)
dlls/winewayland.drv/wayland_surface.c + waylanddrv.h. Lab finding (r250, nested KWin, pre-existing back to 245); the owner on his desktop (12-12, Pr 2026, 249, maximized): "Couldn't replicate the black screen on Pr 2026 but the title bar did come up invisible after I restored the window the first time. It came back after a few seconds". Mechanism (SOLID, lab prrest probe + A/B): Premiere's Home screen is an OWNED POPUP ("DroverLord - Window Class") made a wl_subsurface of the main window and placed only when the owned window changes; SC_RESTORE runs ShowOwnedPopups(TRUE) before ShowWindow(SW_RESTORE) (as Windows), so the popup is placed while its owner still sits at (-32000,-32000) -> +32000,+32053 off-screen, and nothing places it again; a SetWindowPos of the popup to its same rect brings the Home screen back. A maximized owner escapes by accident (frame-spill crop-origin resync re-places owned subsurfaces). Windows: an owned window keeps its screen position while its owner is minimized and restored. Kill switch NEUTRON_OWNED_RESTORE_REPLACE=0 (no re-place, as before). Not covered: an owned window kept visible while its owner is minimized via ShowWindow(SW_MINIMIZE) disappears with the owner surface; owned subsurfaces still follow a compositor (interactive) move of the owner; the owner's "title bar invisible for a few seconds" (maximized, 175% + 100%) is not explained by this patch and was not reproduced in the lab. Lab: team/prrest + team/r251 NOTES.md.

### patch 227c48 — `…z×227-c48-minonce.mypatch` — winewayland: set_minimized is sent ONCE per Win32 minimize (per xdg_toplevel, `neutron_min_sent`), not at every later update while the window has WS_MINIMIZE — GitHub Neutron#75 (Photoshop 2027, KDE Plasma 6.8.4 Wayland), lab i75 + r250 (12-12) — IN 11.10-250 (release-250, LOCAL test build, unpublished)
dlls/winewayland.drv/window.c (update_state_toplevel) + waylanddrv.h + wayland_surface.c (reset when the toplevel is destroyed). Reporter's words: "If I minimize photoshop I cannot un-minimize it". Mechanism (SOLID, lab i75 WAYLAND_DEBUG + GDI probe minre.exe): a taskbar click / Alt+Tab un-minimizes and activates the toplevel (configure [ACTIVATED]); Photoshop answers the activation of its still-iconic window with an exstyle change + SetWindowPos, Wine re-sent set_minimized at that update, KWin minimized it again and the configure Wine processed carried no ACTIVATED -> a30's ack-only path; Win32 stayed iconic. A race (base 244/247/249: stuck 9/12). Windows: an already-minimized window is not minimized again by SetWindowPos or a style change. Kill switch NEUTRON_MINIMIZE_ONCE=0 (every update, as before). Not covered: a compositor un-minimize without activation leaves Win32 iconic until the next activation; Alt+Tab stayed minimized 1/5 with the fix in lab i75 (cause not found); GNOME/Mutter, Hyprland and the real plasmashell task manager not run. Lab: team/i75 + team/r250 NOTES.md.

### patch 227c47 — `…z×227-c47-rclamd.mypatch` — opencl: Mesa's Rusticl on an AMD GPU is presented the way AMD's OpenCL presents it (platform/vendor, chip codename, board name, GFXIP, topology, cl_amd_device_attribute_query) when no AMD platform (ROCm) exists, and a Rusticl program's source gets a `#pragma clang diagnostic warning "-Wincompatible-pointer-types"` + `#line 1` first line so Premiere's Transfer\Memory.cl builds — GitHub Neutron#74 (RX 570 Polaris, no ROCm), lab polaris + rusticl + rusticl2 + r249 (12-11) — IN 11.10-249 (release-249, LOCAL test build, unpublished)
dlls/opencl/pe_wrappers.c (presenter) + unix_wrappers.c (wrap_clCreateProgramWithSource) + make_opencl/unix_thunks.c/unix_private.h (clCreateProgramWithSource moved to the hand-written unix wrappers; generated files = make_opencl output). Reporter's words: "No graphics processor suitable for GPU-accelerated render". Mechanism (SOLID, lab): Premiere's GPUSniffer accepts an OpenCL platform only by an AMD/NVIDIA/Intel vendor name ("CL_PLATFORM_VENDOR check failed! Vendor Name found: Mesa/X.org", result 14) and reads an AMD device's family only through cl_amd_device_attribute_query; Rusticl's clang then fails Memory.cl with -D GF_OPENCL_SUPPORTS_16F (incompatible-pointer-types, the #44 program) and rejects every -W build option. Windows: AMD's own runtime ("AMD Accelerated Parallel Processing", "Advanced Micro Devices, Inc.", 0x1002, codename device name, GFXIP). Kill switch NEUTRON_CL_PRESENT_AMD=0 (both parts). LAB ONLY NEUTRON_CL_PRESENT_AMD_TEST=1 (any Rusticl device presented as an RX 570); never for users. Not covered: no AMD GPU in the lab (nothing ran on radeonsi; compute-unit minimum, rendering correctness and memory limits there unchecked); mixed AMD + non-AMD Rusticl platform presented as AMD's; CL_PROGRAM_SOURCE returns the prefixed source. Lab: team/rusticl, team/rusticl2, team/r249 NOTES.md.

### patch 227c46 — `…z×227-c46-clnfy.mypatch` — opencl: the application's clCreateContext/clCreateContextFromType pfn_notify reaches the driver (was dropped, FIXME); host messages are queued and delivered on a PE thread ("wine_opencl_notify", unix call notify_wait), as Windows drivers keep and call it — Discussion #73 (Strix Halo gfx1151, ROCm), lab d73d + r249 (12-11) — IN 11.10-249 (release-249, LOCAL test build, unpublished)
dlls/opencl/unix_wrappers.c + pe_wrappers.c + make_opencl/unix_thunks.c/unixlib.h/unix_private.h. Reporter's words: "Mercury stayed 'Software Only' even though the GPU is visible." Parity and a diagnostic channel, NOT the #73 fix by itself: ROCm (clr) never stores or calls the callback; NVIDIA 615 and Rusticl did not call it for the lab's error cases. Kill switch NEUTRON_CL_NOTIFY=0 (old FIXME behavior). Not covered: clBuildProgram's pfn_notify still dropped; a 16-byte record per context with a callback lives for the context's life. Lab: team/d73d NOTES.md (+ team/r249 for 249).

### patch 227c45 — `…z×227-c45-cltr.mypatch` — opencl: every generated thunk (and clGetPlatformInfo, clGetDeviceInfo, clCreateContext/FromType) traces its result under +opencl ("returning %d" / "returning %p, errcode %d") — Discussion #73 (the reporter's +opencl trace could not show which call failed), lab d73c + d73d + r249 (12-11) — IN 11.10-249 (release-249, LOCAL test build, unpublished)
dlls/opencl/make_opencl + pe_thunks.c (make_opencl output from the pinned cl-514965312a65... XML, byte-identical to the patch's file, lab r249) + pe_wrappers.c + pe_d3d11.c. Diagnostics only (TRACE), no kill switch. Not covered: clReleaseContext, clReleaseMemObject and the D3D11 sharing entry points still trace arguments only. Lab: team/d73d NOTES.md.

### patch 227c44 — `…z×227-c44-dwpwhl.mypatch` — win32u: DefWindowProc passes a child's WM_MOUSEWHEEL / WM_MOUSEHWHEEL to the parent and returns 0 (was the parent's answer), as Windows does — LrC left sidebar: one notch over a list row moved the panel 5-7 steps on 248-c43 where a header moves 1, GitHub #69 follow-up, lab lvwalk + dwpret (12-11) — IN 11.10-248 (release-248, LOCAL test build, unpublished; rebuilt 12-11 with c44)
dlls/win32u/defwnd.c (default_window_proc) + dlls/user32/tests/win.c (test_defwindowproc_wheel_return). His words (reporter, LrC 16.0.1): "whole Presets and Collections boxes eat the scroll still but some boxes let me scroll the left sidebar". Owner's Windows LrC (12-11, by hand): one notch over a preset row moves the left column the same distance as one notch over the Presets header. Mechanism (lvwalk, SOLID: hook trace on 248-c43, n=2): LrC's router (ui rva 77080) offers the wheel to the list, then each parent, stopping at the first 0; six AfxWnd parents end in DefWindowProcW, which forwards up to the panel's scroll view (returns 1); Wine returned the parent's 1 at each, so the scroll view was reached 7 times per notch. Windows (owner, 10.0.26200, round 93 dwpwheel.exe): child DefWindowProcW/A, WM_MOUSEWHEEL and WM_MOUSEHWHEEL, parent answers 0/1/2/7/-1, also 3 nested: parent gets it once, child returns 0; top-level 0; LrC-style list leaf v5/v6: offers "1:1 2:0", scroll view reached once. Fix: forwarding unchanged, result 0. Kill switch NEUTRON_DEFWND_WHEEL_RET=0. Not covered: DefDlgProc/DefMDIChildProc/DefFrameProc not measured on Windows (they fall back to DefWindowProc, so they return 0 too); controls with their own wheel handlers untouched. Lab: team/dwpret/NOTES.md + READY.md.

### patch 227c43 — `…z×227-c43-lvwheel.mypatch` — comctl32: a list view that takes WM_MOUSEWHEEL itself returns 1 (was 0), as Windows' 5.82 and 6.16 do — LrC left sidebar "whole Presets and Collections boxes eat the scroll", GitHub #69 follow-up, lab i69b + lvret (12-11) — IN 11.10-248 (release-248, LOCAL test build, unpublished; rebuilt 12-11 with c43)
dlls/comctl32/listview.c (LISTVIEW_MouseWheel; comctl32.dll and comctl32_v6.dll) + tests/listview.c (test_mouse_wheel_return, v5 + v6). His words (reporter, LrC 16.0.1, 247): "I see though that for example whole Presets and Collections boxes eat the scroll still but some boxes let me scroll the left sidebar." Mechanism (i69b, SOLID: static RE of ui.dll + lrhook trace + +listview trace): LrC's left-panel lists are SysListView32 (report + LVS_NOSCROLL + owner data + owner draw, 5600740d, sized to all rows); AgViewWinListCtrl (ui rva 85ab0) sends the wheel to the main window and returns FALSE -> MFC calls comctl32's list view -> Wine returned 0; LrC's router (rva 77080) offers the wheel to the window under the pointer then each parent and stops at the first 0 -> the panel never scrolled. Windows (owner, 10.0.26200, round 92 lvwheel.exe): 13 cases x 2 versions, without Ctrl the list view returns 1 every time and the parent never gets the wheel (it scrolls itself only when it can: 40-row report top 0 -> 1 with lines 1); Ctrl: 0 + parent gets it (= Wine). Fix: return 1 from LISTVIEW_MouseWheel. Kill switch NEUTRON_LISTVIEW_WHEEL_RET=0. Not covered: Shift + wheel and WM_MOUSEHWHEEL (not measured, unchanged); icon view that fits shows a vertical scroll bar on Windows, not on Wine (not touched). Lab: team/lvret/NOTES.md + READY.md.

### patch 227c42 — `…z×227-c42-psshape.mypatch` — powershell: run the PowerShell real callers send, with PowerShell's semantics (if/exit, pipelines, Where/ForEach, Win32_Process .Path, Start-Process -Verb RunAs, ...); a command outside the subset runs nothing and exits 1 (was 0) — Native Access 2 installer "Native Access is running" loop, lab p2fna (12-03) + nafix (12-10) — IN 11.10-248 (release-248, LOCAL test build, unpublished)
programs/powershell/main.c + Makefile.in (IMPORTS + shell32 user32 advapi32). Owner: "yes start those three" (12-10; Native Access = Discussion #42 part 2). Cause (p2fna, SOLID): electron-builder's NSIS check `powershell -C if ((Get-CimInstance -ClassName Win32_Process | ? {$_.Path -and $_.Path.StartsWith('<install dir>', 'CurrentCultureIgnoreCase')}).Count -gt 0) { exit 0 } else { exit 1 }` was UNSUPPORTED -> no output, exit 0 = "running" -> "Native Access is running. Click OK to close it." forever. Fix: a PowerShell language subset evaluated with PowerShell's semantics (statements, if/elseif/else, exit N, assignments, Get-CimInstance/Get-WmiObject, Where-Object, ForEach-Object, Select-Object, Format-*/Out-String/Out-Null, Stop-Process, Start-Process via ShellExecuteEx (RunAs = shell32's admin token), Write-Output/Host, Add-Type -AssemblyName, Get-PSDrive, Get-ItemProperty (registry), native programs as whole statements; members with types.ps1xml alias properties; string methods; comparison/logical operators; a few .NET statics); -Command takes the rest of the line; first non-parameter argument starts the command (sudo-prompt); -EncodedCommand; -File; stdin. Exit code as PowerShell -Command. Whole script checked before anything runs; unsupported -> nothing run, ERR "neutron-ps: UNSUPPORTED command", one stderr line, exit 1. Old served shapes still go through try_run_pipeline() (same bytes; -Namespace now honored). Census of lab callers in the patch header (Captioneer, SoundFlow, Native Access systeminformation, electron-builder). Kill switch NEUTRON_PS_LEGACY=1. Not covered: Get-ChildItem/Get-Date/Remove-Item, hashtables, functions/loops/try, native programs inside pipelines, PowerShell's table views. Lab: team/nafix/NOTES.md + READY.md.

### patch 227c41 — `…z×227-c41-whlntch.mypatch` — winewayland: a wheel's clicks reach Windows apps in whole notches (WHEEL_DELTA), every app, by default; smooth scrolling (touchpad, TrackPoint) unchanged — LrC "you can not scroll while hovering over a slider after clicking a slider", lab lrsl + notch (12-10) — IN 11.10-247 (release-247, LOCAL test build, unpublished; rebuilt 12-10 with c41)
dlls/winewayland.drv/wayland_pointer.c. Owner: "yes" (12-10). His words (LrC 15.4.1, Adobe2026, 247, KDE Wayland, MX Master 2S): "you can not scroll while hovering over a slider after clicking a slider" / "Nothing happens"; Windows (ordinary mouse): "clicking on a slider makes that slider adjustable by scrolling. Hovering off of it restores control to the panel". Mechanism (lrsl, SOLID at the message level): a clicked LrC slider holds focus + capture until the pointer leaves it; its focused OnMouseWheel adds trunc(delta/120) per WM_MOUSEWHEEL and returns TRUE; his hi-res wheel arrives as axis_value120 fragments (15/30/60/75), one WM_MOUSEWHEEL each, each truncates to 0. Fix: pointer_send_wheel takes a `click` flag; clicks (axis_value120 / axis_discrete) go through neutron_wheel_accumulate by default (one +-120 per whole notch); the smooth path (wl_pointer.axis without clicks, Neutron#31) is untouched; NEUTRON_WHEEL_NOTCH=1 still snaps both paths as before. Carry/reset = the accumulator's: remainder per axis per process kept across messages, frames, pauses and windows; a direction change drops it; axis_stop does not touch it. Kill switch NEUTRON_WHEEL_CLICK_NOTCH=0. Not covered: a lost/bounced fragment shifts the notch boundary until the next direction change; free-spin = one notch per 120 units; apps wanting hi-res fractions now get whole notches (as from a standard wheel on Windows). Lab + injection method: team/notch/READY.md.

### patch 227c40 — `…z×227-c40-edwheel.mypatch` — user32 + comctl32_v6 edit: a single-line edit passes the wheel to its parent; a multi-line edit keeps it and scrolls only with WS_VSCROLL; 6.16 shares one remainder across edits (Windows 11 26200, probes wheelctl r87, tbwheel r88, tbwheel2 r89) — GitHub Neutron#69 follow-up, lab whl2 (12-10) — IN 11.10-247 (release-247, LOCAL test build, unpublished; rebuilt 12-10 after r89)
dlls/user32/edit.c (classic / 5.82 edit), dlls/comctl32_v6/edit.c (6.16) + tests user32/tests/edit.c, comctl32/tests/edit.c. Owner: "yes" (12-10). Wine's edit kept every WM_MOUSEWHEEL; a single-line field in a scrolling panel stopped the panel. Windows: single-line -> DefWindowProc (parent gets it, ret 0); multi-line keeps it (ret 1) and scrolls iff WS_VSCROLL (ES_AUTOVSCROLL irrelevant); 6.16: one remainder for all edits, edits without WS_VSCROLL add to it (-60, -120 no-vscroll, -120 vscroll = 2 lines); user32: per control (1 line). Fix: both window procedures follow these rules. Kill switch NEUTRON_EDIT_WHEEL=0. Not covered: direction-change reset kept from Wine (unmeasured), focus changes do not reset the 6.16 remainder (unmeasured), combo box edit now hands the wheel to the combo (unmeasured). LrC Metadata/Keyword Tags fields (multi-line, no WS_VSCROLL): keep the wheel (= Windows), no longer scroll their own text; LrC Keyword List "Filter Keywords" (single-line) now lets the panel scroll. Lab + tests: team/whl2/READY.md.

### patch 227c39 — `…z×227-c39-tbwheel.mypatch` — comctl32 trackbar: the trackbar under the wheel moves its own thumb (5.82: 1 per notch; 6.16: (max-min)/50, at least 1), one WM_xSCROLL TB_THUMBPOSITION, parent gets nothing; one unused-notch remainder shared by all trackbars, 6.16 a second one for HWHEEL (Windows 11 26200, probes wheelctl r87, tbwheel r88, tbwheel2 r89, tbwheel3 r90) — GitHub Neutron#69 follow-up, lab whl2 + whl4 (12-10) — IN 11.10-247 (release-247, LOCAL test build, unpublished; rebuilt 12-10 after r89 and again after r90)
dlls/comctl32/trackbar.c (+ tests/trackbar.c test_mouse_wheel v5 + v6). Wine's trackbar had no wheel handling. Windows: returns 1, parent nothing, ONE WM_HSCROLL/WM_VSCROLL TB_THUMBPOSITION + new pos; notch down -> toward the maximum; n notches in one message = n steps; range end: no move, no message, notch used up. 5.82: step 1; DOWNISLEFT/REVERSED no effect; WM_MOUSEHWHEEL passed on. 6.16: step max(1, (max-min)/50) integer; WM_MOUSEWHEEL on horizontal TBS_DOWNISLEFT reversed; WM_MOUSEHWHEEL right = +step always. Ctrl/Shift -> DefWindowProc; 6.16 remainder untouched, 5.82 adds a Ctrl/Shift WM_MOUSEWHEEL delta and keeps it % 120 (r90). Remainder: one per comctl32 version for ALL trackbars, not reset by a direction change or a lines-to-scroll change (r90); 5.82 HWHEEL (passed on) leaves it alone; 6.16 HWHEEL has its own remainder, handling either axis clears the other (r90, INFERRED model, fits r88-r90). Kill switch NEUTRON_TRACKBAR_WHEEL=0. Not covered: per-thread vs per-process scope (one-thread probe; per process here, INFERRED), how 6.16 stores the two axes (model INFERRED), 5.82 Ctrl/Shift HWHEEL (unmeasured), tooltip/buddy not updated. LrC sliders never reach this code (own OnMouseWheel, ui.dll rva c9250). Lab + tests: team/whl2/READY.md, team/whl4/READY.md (r90 rebuild).

### patch 227c38 — `…z×227-c38-whlrout.mypatch` — wine.inf: a new prefix says "scroll inactive windows when I hover over them" (HKCU\Control Panel\Desktop MouseWheelRouting = 2, the Windows 10/11 default) — GitHub Neutron#69, lab i69 (12-09) — IN 11.10-246 (release-246, LOCAL test build, unpublished)
loader/wine.inf.in. What the reporter saw (#69, LrC 16.0.1, KDE 6.8.4 Wayland, 96 dpi, runtime 241): "Hovering over the body of a side panel and scrolling does nothing. ... Hovering the cursor directly over the narrow scrollbar track/thumb itself allows normal, smooth scrolling." Mechanism (SOLID, static RE of ui.dll + hook trace): Lightroom's sliders (AgViewWinSlider, MFC-subclassed trackbars) pass an unfocused wheel to their parent only when HKCU\Control Panel\Desktop\MouseWheelRouting == 2 (read once at startup); a Wine prefix has no such value, so every slider under the pointer swallows the wheel. Windows 10/11 ship the value 2. Fix: wine.inf AddReg 0x10003 (DWORD, no-clobber), so a value a user set is kept; existing prefixes get it at the next wineboot -u (runtime update / provision). Kill switch: per prefix, MouseWheelRouting = 0. Lab i69: 241/244 stock 0 px n=2 (96 dpi) + n=2 (175%); value 2 or 244 + this line: scrolls n=2 at 96 dpi and n=2 at 175%, slider value unchanged. Of the lab Adobe apps only LrC's ui.dll reads the value; Wine never reads it. Not covered: SPI_GETMOUSEWHEELROUTING (unimplemented in Wine); multi-line EDIT fields in LrC's Library panels keep the wheel with or without the value (Windows probe wheelctl.exe open).

### patch 227c37 — `…z×227-c37-nafdrag.mypatch` — win32u + winewayland: type into a floating Photoshop panel's field AND drag the panel afterwards — lab nafoc + nafoc2 (12-09) — IN 11.10-245 (release-245, LOCAL test build, unpublished); default ON
dlls/win32u/input.c, dlls/winewayland.drv/window.c. What he saw (lab-found, panel2/nafoc 12-09; owner: "Yes" to fixing it, "Go ahead" for this round): typing into a field on a FLOATING Photoshop 2027 panel does not work on any desktop -- the keys go to Photoshop's tools. nafoc's SetFocus rule fixed the typing, but then dragging that panel by its tab did not move it (KDE and Hyprland). Windows lets you type AND drag. Part 1 -- win32u input.c (nafoc's nafocus, unchanged): SetFocus no longer refuses a WS_EX_NOACTIVATE top-level. The floating panel is OWL.Dock (WS_POPUP, ex 08080000 = WS_EX_NOACTIVATE | WS_EX_LAYERED) owned by its OWL.ShadowView frame (ex 08080000, owned by the main frame). A click into its field makes PS call SetFocus(<field>); the 09-22 noactivate-honored gate refused it, so the focus stayed on the frame. SetFocus "also activates either the window that receives the focus or the parent" (MSDN); now the panel is activated and the field takes the keys. The SetActiveWindow refusal (Premiere's click-back fix, his 09-22 A-arm log: 4 refusals, all SetActiveWindow) is kept. Kill switch NEUTRON_NOACTIVATE_SETFOCUS_REFUSE=1. Part 2 -- winewayland window.c (nafoc2, new): an ACTIVE WS_EX_NOACTIVATE window keeps its Wayland role. Mechanism (SOLID): with the panel now the active window, winewayland's is_window_managed() clause "activated windows are managed" (hwnd == get_active_window()) made PS's drag SetWindowPos calls (swp 0a15/1813/3c13, all WITH SWP_NOACTIVATE) return managed. An owned managed window stays a subsurface while its owner is visible, but PS HIDES OWL.ShadowView (the Dock's owner) at the tab press -> the Dock became an xdg_toplevel mid-drag: the surface under the held button was destroyed ("neutron-ptrrel: buttons 0x1 were held on a destroyed surface"), KWin listed a new focused toplevel "[]" 234x293 [...] (full text: the patch header)

### patch 227c36 — `…z×227-c36-optile.mypatch` — winewayland: panels of a toplevel tiled on all four edges are non-grabbing xdg_popups (NEUTRON_OWNED_POPUP_ON_TILE) — lab panel1 + panel2 (12-09; lab form default OFF, tested with =1) — IN 11.10-245 (release-245, LOCAL test build, unpublished); DEFAULT ON from 245, kill switch NEUTRON_OWNED_POPUP_ON_TILE=0; 245 rebuild (lab optile2, 12-09): NOT on a maximized owner -- Mutter sends all four TILED edges with MAXIMIZED for a maximize and never clips; the owner counts as tiled only when its configure is not a maximize after tiled-not-max (Hyprland's MAXIMIZED never is)
dlls/winewayland.drv/wayland_surface.c, dlls/winewayland.drv/waylanddrv.h, dlls/winewayland.drv/window.c. What he saw (1.0 bar, Hyprland): a floating Photoshop panel or an undocked Premiere panel dragged across the main window's tile edge is cut off at the tile edge. Owned panels are wl_subsurfaces of the owner and Hyprland clips a tiled window's subsurfaces to the tile. Mechanism / rule: while the owner's toplevel carries xdg TILED_LEFT|RIGHT|TOP|BOTTOM (Hyprland 0xf; KWin/Mutter 0 in every run), a panel that would be a subsurface of it becomes a NON-GRABBING xdg_popup of that toplevel: unmanaged NOACTIVATE|LAYERED owned windows (PS OWL.ShadowView + OWL.Dock) and managed captioned owned windows (Premiere DroverLord 96cc0000/00000180, from the first show, including its own see-through drag outline). Wine states the position through the positioner (no constraint adjustment, reposition on every move), the popup keeps its role while mapped, and: - Win32 z-order among these popups is kept: a compositor stacks one parent's popups newest-on-top, PS maps the dock BEFORE the shadow frame that owns it, the frame covered the tab and took the press (wineserver gives a mouse message to the window of the surface under the pointer), so PS's own drag never started (panel1 blocker 1, panel2 d5 trace). Popups Win32 has above a newly mapped one are mapped again, lowest first. - NEUTRON hidden-grab also keeps an on-tile panel popup mapped (transparent) while the press that hid it is held. Keyboard: wineserver queues keys to the Win32 focus window whichever surface has wl_keyboard focus; Premiere's floating Search panel took typed text as popup and as subsurface alike (panel1 blocker 2 is not a blocker). Windows: an owned window is a top-level window above its owner, never clipped by it, placed where the application puts it. Not covered: owners the user floated on Hyprland (not tiled -> [...] (full text: the patch header)

### patch 227c35 — `…z×227-c35-maxdwm.mypatch` — winewayland: a maximized window shows only its work-area part, also with Windows 11's DWM title bar (Photoshop) (NEUTRON_MAX_CROP_DWM) — lab r244kde (12-08) — IN 11.10-244 (release-244 8473211, LOCAL); tested as r244kde lab 11.10-244mc = 244 (4132d97) + this winewayland; owner on his KDE desktop 12-08: "Looked good to me"
dlls/winewayland.drv/wayland_surface.c. WHAT HE SAW (Photoshop 2027, KDE Plasma Wayland, 11.10-243 and 11.10-244, his Windows 11 PC = known-good): "the borders are running off the monitor again. The right edge of the window goes into my other monitor and the dropdown dialogs at the top open down and to the right of where they should be." "The problem happens when maximized regardless". With NEUTRON_DWM_CAPTION=0: "yep. That fixed it. Definitely the windows 11 title bar". MECHANISM: Photoshop's Windows 11 title bar (AdobeOwl's DWM chrome, c03) makes the client area the whole window but the bottom frame when maximized, so the client covers the frame overhang on the left, top and right. The 124 maximized crop (neutron_maximized_crop_rect) took the work-area part of the window and then grew it to cover the client area, which put the whole overhang back: the crop cut only the bottom, the content origin stayed at the window's corner (0 "neutron-crop-resync" lines in every DWM-caption log; his NEUTRON_DWM_CAPTION=0 log has "crop origin 0,0 -> 12,12"), the 12 px right overhang (7 logical px at 175%) was drawn on the next monitor, and the xdg geometry started 6,5 logical px into the surface. Popups are placed from the content origin against that geometry, so the File menu opened 12.9 logical px right of and 10.6 below its item. WINDOWS: DWM shows a maximized window clipped to its monitor; the overhang is never visible, whoever draws into it (an app that extends its frame into the client area insets its own content by the frame for that reason). FIX: a maximized toplevel shows the work-area part only, whatever its client area covers. A window whose client area lies inside its work area (every classic frame: Audition, Lightroom Classic, Photoshop with NEUTRON_DWM_CAPTION=0) gets the same rect as before. Owned windows [...] (full text: the patch header)

### patch 227c34 — `…z×227-c34-csmuttr.mypatch` — winewayland: keep a resizing window's D3D/Vulkan child surfaces desync on Mutter (cs-sync-mutter NEUTRON_CS_SYNC_MUTTER_OFF) — lab wmpass (gnome1/hypr1 findings, wmfix 12-08) — IN 11.10-244 (release-244 4132d97, LOCAL); tested as wmpass lab 11.10-243wm2 = 243.1 + this winewayland
dlls/winewayland.drv/wayland.c, dlls/winewayland.drv/wayland_surface.c, dlls/winewayland.drv/waylanddrv.h. WHAT HE SAW / LAB (wmpass 12-07, wmfix 12-08): on GNOME, Photoshop 2027 was KILLED by Mutter during an interactive corner resize: "wp_commit_timer_v1#N: error 1: Commit already has timestamp" (protocol error, client disconnected). Base rate on released 11.10-243.1 (nested GNOME Shell / Mutter 51.1, NVIDIA 620.85.02, runs of 12 corner drags): 6 of 7 runs died (grt1, grb1-4, grt2; grb5 survived); also 243wm (gpw4, gp2). MECHANISM: the Vulkan WSI that presents Photoshop's canvas (vkd3d-proton -> winevulkan -> the NVIDIA ICD, the only one installed) uses wp_fifo_v1 + wp_commit_timer_v1: per present ONE set_timestamp, attach, set_barrier, wait_barrier, commit, wait_barrier, commit (WAYLAND_DEBUG, client side). It never sends two timestamps for one commit: the failing set_timestamp is the FIRST request of a new swap chain's timer (grt1, grt2). Every failure happened while resize-client-sync (NEUTRON_RESIZE_CLIENT_SYNC) had the child subsurface in SYNC mode: its timestamped content updates wait for the toplevel's commit, and Mutter 51 rejects a timestamp on that surface while an earlier timestamped update is still cached (INFERRED from the traces; the protocol keeps timestamps per content update, so Mutter is stricter than the protocol). NEUTRON_RESIZE_CLIENT_SYNC=0 on 243.1: 0 errors, 5 of 5 runs survived all 12 drags (grs1-5). WINDOWS: a flip swap chain is composed by DWM with its window; resizing never ends the process. FIX: on Mutter (it offers gtk_shell1; no other compositor does) the client subsurfaces stay desync during a resize, the 241 behavior there; KWin and Hyprland keep resize-client-sync (and its atomic child + toplevel commits). NOT COVERED: on GNOME the canvas may show a stretched frame during a resize drag again (what resize-client-sync removed on KWin); the [...] (full text: the patch header)

### patch 227c33 — `…z×227-c33-dlgprot.mypatch` — winewayland: tell the compositor what GTK and Qt tell it about a dialog: parent before the first commit, xdg_dialog_v1 modal, fixed size (dialog-proto NEUTRON_XDG_DIALOG / NEUTRON_FIXED_SIZE_HINT / NEUTRON_PARENT_FIRST) — lab wmpass (gnome1/hypr1 findings, wmfix 12-08) — IN 11.10-244 (release-244 4132d97, LOCAL); tested as wmpass lab 11.10-243wm2 = 243.1 + this winewayland
dlls/winewayland.drv/Makefile.in, dlls/winewayland.drv/wayland.c, dlls/winewayland.drv/wayland_surface.c, dlls/winewayland.drv/waylanddrv.h, dlls/winewayland.drv/window.c, dlls/winewayland.drv/xdg-dialog-v1.xml. WHAT HE ASKED (12-07, "Yes": "Neutron windows behave like native Wayland apps on Hyprland": "dialogs ... float in the right spot, attached to their window"; focus like a native app's). Lab (hypr1 h1-h5, a1-a2): on Hyprland a click on the main window behind a modal Wine dialog activated the main window (GTK 4 / Qt 6 modal dialogs keep the focus), and regedit's Find dialog opened as a 620x760 box with its controls in the top-left corner and the rest blank. MECHANISM: Wine sent only xdg_toplevel.set_parent, and only after the toplevel's first commit. Hyprland decides at the first commit whether a window tiles: Find got a tile size first (620x760) and Wine obeyed it before Hyprland floated it. No xdg_wm_dialog_v1 modal state and no size limits were sent, so Hyprland treated the dialog as an ordinary window. WINDOWS: a modal dialog's owner is disabled (DialogBox, MessageBox: EnableWindow(owner, FALSE)) and cannot be activated; a window without a sizing frame keeps its size; an owned window is above its owner from the moment it appears. FIX: mirror those Win32 facts with the protocols natives use. modal = the owner is disabled while the owned toplevel is shown: xdg_wm_dialog_v1.get_xdg_dialog + set_modal (unset_modal when the owner is enabled again, from SetWindowStyle); fixed size = an owned (or WS_EX_DLGMODALFRAME) toplevel without WS_THICKFRAME and WS_MAXIMIZEBOX: min size = max size = its window geometry, updated with its size, dropped for good when the application starts a frame resize on it; the owner is the xdg parent before the first commit (the same owner rules as before). xdg-dialog-v1.xml (wayland-protocols staging) added; the global is optional. NOT COVERED: an application-modal window whose owner stays enabled (a custom modal loop) is not modal for the [...] (full text: the patch header)

### patch 227c32 — `…z×227-c32-tilnmax.mypatch` — winewayland: a compositor's MAXIMIZED state is a Win32 maximize only when the configured size is the output's maximize area (tiled-not-max NEUTRON_TILED_NOT_MAX) — lab wmpass (gnome1/hypr1 findings, wmfix 12-08) — IN 11.10-244 (release-244 4132d97, LOCAL); tested as wmpass lab 11.10-243wm2 = 243.1 + this winewayland
dlls/winewayland.drv/wayland_surface.c, dlls/winewayland.drv/waylanddrv.h, dlls/winewayland.drv/window.c. WHAT HE ASKED (12-07, "Yes": Hyprland in the 1.0 bar as "Neutron windows behave like native Wayland apps on Hyprland": "maximize, fullscreen and focus act like a native app's", nothing "ends up off screen"). Lab (hypr1 h1-h5, a1-a2; hypr2): on default Hyprland 0.56.2 every Wine main window that tiles was Win32-MAXIMIZED with a rect bigger than its tile (caption min/max/close drawn past the tile's right edge), a floating dialog became IsZoomed with the whole monitor as its rect, a floated Photoshop opened at full-output size, an application's move onto the other monitor left Win32 on that monitor at 96 dpi, and rcWork got a 77 px band at the top (no bar exists). MECHANISM: Hyprland sends xdg state MAXIMIZED (+ TILED_*) to EVERY toplevel, tiled or floating, with the tile's or the float's own size. Wine took MAXIMIZED for SW_MAXIMIZE (snap-changing), measured the work area from it, and with the window Win32-maximized place-readback and the output follow (c27/c28) never ran for it. WINDOWS: a window Snap or a tiling shell sizes stays NORMAL (IsZoomed FALSE) with the snapped rect; only a maximize fills the work area; a window without a maximize box or sizing frame is never maximized. xdg-shell: the configure size is obeyed, MAXIMIZED is a hint for the decorations (GTK 4 and Qt 6 on the same desk simply use the configured size). FIX: MAXIMIZED is a Win32 maximize only when the configured size equals the output's maximize area, i.e. the area the compositor constrains popups to, as place-readback's probe measures it (Mutter: exactly the maximize size, 2304x1264 and 1920x1080, gnome2/hypr2; Hyprland: 1271x791 of a 1280x800 output, never a tile size). The area is kept per output name, logical size and desktop, also in the prefix (.neutron-popup-area) for the next process. [...] (full text: the patch header)

### patch 227c31 — `…z×227-c31-sesname.mypatch` — winewayland: name a resizable window in the compositor session without its size or maximized state where kwin-place does not run (session-name-nosize NEUTRON_SESSION_NAME_SIZE) — lab wmpass (gnome1/hypr1 findings, wmfix 12-08) — IN 11.10-244 (release-244 4132d97, LOCAL); tested as wmpass lab 11.10-243wm2 = 243.1 + this winewayland
dlls/winewayland.drv/waylanddrv.h, dlls/winewayland.drv/window.c. WHAT HE ASKED (V1-READINESS item 2): the window fixes must work on GNOME. Lab (gnome1 finding 5): Photoshop is never session-restored on GNOME: un-maximize, move, close, relaunch -> it reopens maximized (2027) or GNOME-centered (2026). MECHANISM (SOLID, from the logs): the session name was "<class>/<style>/<size>/<ordinal>" with "max" for a window created maximized. Photoshop creates its main window maximized in one run ("Photoshop/01cf0000/max/0") and at its saved normal size in the next ("Photoshop/00cf0000/3457x1897/0"), so GNOME never found what it had stored. On GNOME the session is the ONLY way a window gets the user's place back (no placement protocol). WINDOWS: the application restores its own GetWindowPlacement; the window reopens where the user left it. FIX: a window the user can resize (WS_THICKFRAME) is named "<class>/<style without WS_MAXIMIZE>/<ordinal>": its size and maximized state are what the session STORES, not what tells it apart. Ordinals are creation order in the process (wayland.c), so Media Composer's case that brought the size into the name (a lowest-free ordinal) does not come back. Fixed-size windows keep the size. Only where kwin-place does not run: on KDE an application-placed window goes to its own place and is not in the session, and KDE users' stored session names stay exactly as they are (no migration needed there). NOT COVERED: on GNOME a resizable window's place stored under an 11.10-243 name is not found ONCE (it opens where GNOME puts new windows, then is stored under the new name). No rename-based migration: Mutter 51 aborts on xdg_toplevel_session_v1.rename ("listener function for opcode 1 of xdg_toplevel_session_v1 is NULL"; the lab compositor dumped core in the first try of this patch). A window the user leaves partly below the [...] (full text: the patch header)

### patch 227c30 — `…z×227-c30-tpparnt.mypatch` — winewayland: keep a WS_EX_TOPMOST window above its application's windows where KWin's keep-above cannot be reached (topmost-parent NEUTRON_TOPMOST_PARENT) — lab wmpass (gnome1/hypr1 findings, wmfix 12-08) — IN 11.10-244 (release-244 4132d97, LOCAL); tested as wmpass lab 11.10-243wm2 = 243.1 + this winewayland
dlls/winewayland.drv/window.c. WHAT HE ASKED (V1-READINESS item 2): the window fixes must work on GNOME. Lab (gnome1 finding 6): a topmost box (unowned WS_EX_TOPMOST captioned popup, main window disabled) falls UNDER the main window when the user clicks the main window. MECHANISM: topmost-keepabove is a KWin script (keepAbove), KDE only; GNOME and wlroots desktops give no client keep-above (GNOME's "Always on Top" is a user-only menu action; GTK 4 / Qt 6 cannot set it either). WINDOWS: a WS_EX_TOPMOST window stays above every non-topmost window, whichever one is clicked or activated. FIX: the one stacking rule a Wayland client has is the xdg parent: the compositor keeps a transient above its parent whenever the parent is raised. An unowned mapped WS_EX_TOPMOST top-level gets as xdg parent the most recently activated visible non-topmost window of its process, re-pointed when another one is activated, cleared on HWND_NOTOPMOST; the parent survives the window's later updates (create_surface no longer resets it to "no owner"). A parent owned (at any depth) by the topmost window is refused. Never xdg_dialog_v1.set_modal (GNOME attaches modal dialogs to the parent's title bar). Owned topmost windows keep their owner as parent (unchanged). KDE: keep-above as before. NOT COVERED: above this application's own windows only, not above other programs' (no client can do that on GNOME); a transient has no separate overview/Alt-Tab entry and minimizes with its parent (Windows: its own taskbar button); the disabled main window can still be activated by a click (Windows refuses it), the topmost box stays above it. LAB EVIDENCE (gnome2 rig, wp.exe "top", then the compositor activates WP-Main): this build WP-Top stays above WP-Main (transient of WP-Main) 5/5; same build NEUTRON_TOPMOST_PARENT=0 WP-Top under WP-Main [...] (full text: the patch header)

### patch 227c29 — `…z×227-c29-acknow.mypatch` — winewayland: ack a configure that needs no repaint at once (configure-ack-now NEUTRON_CONFIGURE_ACK_NOW) — lab wmpass (gnome1/hypr1 findings, wmfix 12-08) — IN 11.10-244 (release-244 4132d97, LOCAL); tested as wmpass lab 11.10-243wm2 = 243.1 + this winewayland
dlls/winewayland.drv/window.c. WHAT HE ASKED (V1-READINESS item 2): the window fixes must work on GNOME. Lab (gnome1 finding 7, also on 238): a window the application maximizes and restores (or that GNOME un-maximizes) comes back at 0,0 of the monitor, its title bar UNDER GNOME's top bar; a native client comes back to its place. MECHANISM (SOLID): the activation configure that follows a toplevel's first map (same size, same state) was acked only with the next window-surface flush; a GDI window with nothing to repaint never flushed, so the next configure (the maximize) replaced it unacked. Mutter then un-maximizes such a window to 0,0. Reproduced with a native xdg-shell client (g2/probe/maxprobe.c) that redraws at every configure: skipping that one ack -> back at 0,0 3/3 (mp5x); acking every configure -> back at its place 5/5 (mp1, mp2, mp3, mp6, viewport and xdg_wm_base v3 variants). Session restore, the viewport, child popups and the probe's own 400 ms sleep were ruled out one by one (Wine runs with each removed: still 0,0). WINDOWS: ShowWindow SW_RESTORE puts the window back at rcNormalPosition. FIX: after the window thread processes a configure, one whose state equals the current one and that the window's content already fits (wayland_surface_reconfigure's compatibility check) is acked at once with a commit of the current buffer, as every native toolkit acks each configure at its next commit. Size and state changes keep their path (acked with content drawn for them: the resize stack). NOT COVERED: where GNOME puts a window the application restores is still GNOME's choice (its saved rect); place-readback (c27) makes Win32 agree with it. LAB EVIDENCE (gnome2 rig, wp.exe max/restore): this build back at its place 5/5 (732,394 / 1632,756 / 1932,756 on monitor 2, compositor's own un-maximize too), [...] (full text: the patch header)

### patch 227c28 — `…z×227-c28-amremap.mypatch` — winewayland: no unmap/map for an application's move to another monitor where the compositor does not take our placement (app-move-remap-kde NEUTRON_APP_MOVE_REMAP_KDE_ONLY) — lab wmpass (gnome1/hypr1 findings, wmfix 12-08) — IN 11.10-244 (release-244 4132d97, LOCAL); tested as wmpass lab 11.10-243wm2 = 243.1 + this winewayland
dlls/winewayland.drv/window.c. WHAT HE ASKED (V1-READINESS item 2, 12-07 "Continue with the gnome window fixes"): the window fixes must work on GNOME. Lab (gnome1 finding 1): an application that moves its own window onto the other monitor while one of its owned dropdowns is open is KILLED on GNOME. MECHANISM: app-move's fallback (no KWin script off KDE) unmapped the xdg_toplevel and mapped it again so the compositor would place it inside a work area. Destroying a toplevel while its owned xdg_popup is still mapped is a protocol error ("xdg_wm_base error 2: destroyed popup not top most popup"); Mutter disconnects the client and the process ends. On Mutter the re-map could never put the window where the application asked anyway (no placement protocol: it is re-centered). WINDOWS: SetWindowPos onto another monitor moves the window there; the process never dies. FIX: the unmap/map runs only where kwin-place runs (a compositor that takes our placement). Elsewhere Win32 follows the output the compositor shows the window on (follow-output-normal, as before) and place-readback (c27) gives Win32 the real place. NOT COVERED: GNOME cannot move a mapped toplevel for the application at all (no protocol; GTK 4 / Qt 6 cannot either): the window stays where it is and Win32 agrees with that. The re-map on KDE still destroys a toplevel with live child popups (KWin tolerates it; not changed here). KDE's "app-move onto another monitor does nothing" (gnome1 finding 3) is unchanged. LAB EVIDENCE (gnome2, nested GNOME Shell/Mutter 51.1 headless, 3840x2160 at 166.7% + 1920x1080 at 100%, LogPixels 160; probe wp.exe "move2" with its owned topmost popup WP-Drop open): this build 6/6 alive, Win32 back on the shown output at the compositor's place (e.g. Mutter 1632,756 logical -> Win32 2720,1207); same build [...] (full text: the patch header)

### patch 227c27 — `…z×227-c27-placerb.mypatch` — winewayland: read the compositor's place of a toplevel back into Win32 on every compositor (place-readback NEUTRON_PLACE_READBACK) — lab wmpass (gnome1/hypr1 findings, wmfix 12-08) — IN 11.10-244 (release-244 4132d97, LOCAL); tested as wmpass lab 11.10-243wm2 = 243.1 + this winewayland
dlls/winewayland.drv/wayland_pointer.c, dlls/winewayland.drv/wayland_surface.c, dlls/winewayland.drv/waylanddrv.h, dlls/winewayland.drv/window.c. WHAT HE ASKED (V1-READINESS item 2: "The window fixes work on GNOME, not only KDE Plasma ... a design that mirrors Windows' behavior on Mutter (no per-app heuristics)"; his standing goal "Just like on Windows and just like any other native app on Linux"). Lab (gnome1 a1-a3, b2, e1, f2): on GNOME Win32 never learns where a window really is: an application's window opens GNOME-centered while GetWindowRect keeps the application's rect, a CW_USEDEFAULT window says 0,0, an owned dialog GNOME centers on its owner keeps the application's place, an un-maximized window keeps the old rect. MECHANISM: kwin-place's read-back (unmapped xdg_popup probes) only ran with kwin-place, i.e. on KDE with plasma_shell. Mutter offers no way to set or read a toplevel's position, so Win32 kept whatever the application or 0,0 said. WINDOWS: GetWindowRect always says where a window is. FIX: everywhere kwin-place and frame-fit do not run, the read-back half runs alone, with plain xdg-shell: the probe pair gives the toplevel's window-geometry origin inside the work area the compositor constrains popups to, and its size; the output whose logical size holds that area (an output the surface entered first) is the reference, and Win32's origin is that monitor's rcWork corner plus the offset times the output's scale (workarea-origin puts the Win32 work area at the monitor's corner, so no calibration move is needed). When: first shown, a size change, an un-maximize, the end of a move or resize the user started on Wine's title bar or frame, an activation, entering an output, after app-move's fallback. Windows drawn as subsurfaces or xdg_popups of the toplevel (owned panels, dropdowns) move with it in Win32 by the same offset: on screen they never moved. A driver move: never sent back. At most 10 changes [...] (full text: the patch header)

### patch 227c26 — `…z×227-c26-mfstrd.mypatch` — winegstreamer: the video processor reads a contiguous input buffer at the media type's MF_MT_DEFAULT_STRIDE (Neutron#67, NEUTRON_MF_DEFAULT_STRIDE) — lab i67 (12-07) — IN 11.10-243.1 (pre-release, release-243.1 53178ea) and IN 11.10-244 (release-244 4132d97, LOCAL)
dlls/winegstreamer/gst_private.h, dlls/winegstreamer/video_processor.c, dlls/winegstreamer/wg_sample.c. WHAT HE SAW (Neutron#67, doxxx, Lightroom Classic 16.0, runtime 11.10-243): "the first two videos played but the third does not". With the AV1 decode fix (av1-high-bit-video) the third card (Vectorscope) plays, but the picture is SHEARED diagonally. MECHANISM: LrC plays the What's New cards with IMFMediaEngine. The topology puts winegstreamer's video processor between the media source and the engine's B8G8R8A8 frame sink, and the processor takes the source's NV12 type (it accepts no P010). Our media source hands out GStreamer's raw frames: for NV12 the rows are ROUND_UP_4(width) bytes (3512 for the 3510-wide Vectorscope clip, 1004 for a 1002-wide clip) and the source says so in MF_MT_DEFAULT_STRIDE; the buffers are plain memory buffers (no IMF2DBuffer). The processor's wg_transform took the stride of such a buffer from its own rule instead (align_video_info_planes: NV12 with width % 4 = 1 or 2 -> ROUND_UP_2(width), "Windows expects 2"); MFVIDEOFORMAT has no stride field, so the type's MF_MT_DEFAULT_STRIDE never reached it. Every row was read 2 bytes short = 2 pixels of drift per row (the shear). Not AV1-specific: any NV12 video whose width is 1 or 2 more than a multiple of 4 (8-bit H.264 too). WINDOWS: "Image Stride" (Media Foundation docs): the stride of a buffer that does not expose IMF2DBuffer is the media type's MF_MT_DEFAULT_STRIDE; only when that attribute is missing is it the packed stride (MFGetStrideForBitmapInfoHeader). FIX: video_processor ProcessInput passes the input type's |MF_MT_DEFAULT_STRIDE| to the new wg_transform_push_mf_stride when it differs from the packed stride and the buffer holds a whole image at that stride (MFCalculateImageSize scaled by stride/packed); a buffer without a 2D pitch then uses it as its pitch (the path 2D buffers already take: [...] (full text: the patch header)

### patch 227c25 — `…z×227-c25-hibitv.mypatch` — winegstreamer: describe raw video in formats wg_format cannot name as NV12 / P010 / BGRA; P010 default stride (Neutron#67, NEUTRON_HIGH_BIT_VIDEO) — lab i67 (12-07) — IN 11.10-243.1 (pre-release, release-243.1 53178ea) and IN 11.10-244 (release-244 4132d97, LOCAL)
dlls/winegstreamer/main.c, dlls/winegstreamer/wg_parser.c. WHAT HE SAW (Neutron#67, doxxx, Lightroom Classic 16.0, runtime 11.10-243): "the first two videos played but the third does not"; the third What's New card (Vectorscope) shows "Unable to play this video / It requires a component that isn't available for this computer". MECHANISM: LrC plays the cards with Media Foundation's IMFMediaEngine. The Vectorscope clip is AV1 Main 10-bit 3510x1976 (the other cards are 8-bit H.264). winegstreamer's media source decodes inside the source (decodebin), and the stream format is whatever reaches our sink through videoconvert ! deinterlace ! videoflip ! videoconvert with nothing requested yet: Y444_16LE (NVDEC nvav1dec) or I420_10LE (aom av1dec / dav1d). wg_format has no name for either -> WG_VIDEO_FORMAT_UNKNOWN -> stream_descriptor_create returns MF_E_INVALIDMEDIATYPE and the WHOLE source fails (audio too) -> the engine's load fails (MF_MEDIA_ENGINE_ERR_SRC_NOT_SUPPORTED) -> LrC shows its codec error. Also: wg_format_get_stride had no P010 case, so a P010 type carried MF_MT_DEFAULT_STRIDE 0. WINDOWS: Windows' AV1 decoder (AV1 Video Extension) hands 10-bit AV1 out as P010 and 8-bit as NV12 (INFERRED, not probed on his box). FIX: like the big-endian PCM describe already in stream_format_from_caps, describe such a stream as P010 (YUV deeper than 8 bits), NV12 (8-bit YUV) or BGRA (RGB); the videoconvert in front of our sink produces it once the format is requested (wg_parser_stream_enable sets the desired caps + reconfigure). P010's default stride = GStreamer's P010_10LE row (ALIGN(width * 2, 4)). The media session then takes the source's NV12 type for the video processor (no P010 input there). NOT COVERED: hosts with NO AV1 decoder plugin (no nvav1dec / av1dec / dav1ddec: the stream stays video/x-av1, still unknown -> same error; needs [...] (full text: the patch header)

### external: dxvk-stock `0004-neutron-d3d9-transform-range.patch` — d3d9 transform state values that name no matrix behave as on Windows, no out-of-bounds index (tester's Construct Classic r2, 12-06/07: "It crashed when I made a new game", File > New Direct-X game, libstdc++ std::array<dxvk::Matrix4,266> assertion) — lab cc1/cc2 (12-07) — IN 11.10-243 (release-243 966fd2b, LOCAL)
src/d3d9/d3d9_device.cpp, src/d3d9/d3d9_util.h (x86_64 + i386 d3d9.dll; d3d8 forwards to it). Mechanism. D3D9State::transforms has 266 slots: VIEW, PROJECTION, TEXTURE0-7 and WORLDMATRIX(0-255). GetTransformIndex maps any other D3DTRANSFORMSTATETYPE to 10 + (State - 256), far outside the array (State 0 -> 0xfffffe0a), and SetTransform, GetTransform, MultiplyTransform (and the state-block recorder behind SetTransform) index with it unchecked. Our mingw build keeps libstdc++'s bounds assertion, so the first such call aborts the process; a build without it reads or writes 64 bytes at that offset. Construct Classic's new-layout path calls GetTransform for states 0, 1, 4, 5, 6, 7, 8, 9, ... (lab, first 8 logged), i.e. it walks the whole range, including values that name no matrix. Windows (measured, round 82, d3d9 on the owner's Windows 11 box, probe tsprobe.c / tsprobe.exe in lab cc1/probe): valid states (2, 3, 16-23, 256-511) are stored, Get/Set/Multiply return D3D_OK, Get before any Set is the identity. Every other value tried (0, 1, 4, 15, 24, 100, 255, 512, 513, 1000, 0x10000, 0xffffffff): SetTransform returns D3D_OK and stores nothing; GetTransform returns D3DERR_INVALIDCALL and does not write the matrix; MultiplyTransform returns D3DERR_INVALIDCALL. A Set(1) recorded in a state block records with D3D_OK and Apply succeeds; Get(1) afterwards is D3DERR_INVALIDCALL. Fix (Windows' behavior). IsSupportedTransformState() names the 266 states that have a slot. For any other value: SetTransform returns D3D_OK before the state-block recorder or the state array is touched (a recorded block holds nothing for it); GetTransform returns D3DERR_INVALIDCALL and leaves *pMatrix as it was (pMatrix NULL stays D3DERR_INVALIDCALL as before); MultiplyTransform returns D3DERR_INVALIDCALL. Valid states are unchanged. One warning each for the first 8 such calls: "<method>: transform state <n> [...] (full text: the patch header)
build-external.sh: d3d9.dll marker gate (both arches) += neutron-d3d9-transform-range. Lab: tsprobe.exe under Wine byte-identical to the Windows output (22/22 lines, x2); Construct Classic File > New Direct-X game: stock 242 3/3 the assertion, with 0004 2/2 the layout editor, sprite + Picture Editor drawing, event sheet, New condition wizard.

### patch 227c24 — `…z×227-c24-lvgrp2.mypatch` — comctl32: list view group headers, hidden items and icon labels as Windows has them; uxtheme: SetWindowTheme "" = no style ; small icon cell and default tile from the font, long labels span cells, list column width -- NEUTRON_LV_GROUPS, NEUTRON_LV_METRICS — lab lvgrp (lvgrp3..lvgrp6, 12-07) — IN 11.10-243 (release-243 966fd2b, LOCAL); tested as lvgrp lab 11.10-242lv = 242 + this comctl32/uxtheme/aero.msstyles
dlls/aero.msstyles/aero.rc, dlls/comctl32/listview.c, dlls/comctl32/tests/listview.c, dlls/uxtheme/system.c. What he saw (tester GameSoul7Eugene, Discussion #42): Construct Classic / Construct 2 "still miss some features not implemented yet in Wine" and asked to "fix whichever differences in behavior there might be between the two environments." c22-lvgrp (11.10-242) added groups and the tile view; the owner's Windows 11 probes (rounds 81 and 83, 216 dpi per-monitor and a 96 dpi DPI-unaware window, list fonts 100% and 200%; team/lvgrp/his/probe81-win.txt, probe83-win.txt, probe source team/lvgrp/probe3/lvprobe3.c) showed where 242 still differs. Windows' font is Segoe UI (height 37 at 216 dpi), Wine's Tahoma (30): the numbers below are compared as formulas. Windows behavior and the change: * No visual style (classic list view; every Neutron prefix has ThemeActive=0; on Windows SetWindowTheme(lv, "", "")): the label is a BOLD copy of the list font in the window text colour (LVM_SETTEXTCOLOR does not change it); the header is the list font height + 14 at every font size and dpi (51/86 at 216 dpi for heights 37/72, 29/46 at 96 dpi for 15/32); 5 px under the label a 1 px line fades from x 0 to x 300 (Windows' middle pixel dbe7f4 = halfway from b9d1ea, the default COLOR_GRADIENTACTIVECAPTION, to white). LVM_GETGROUPRECT(LVGGR_LABEL) answers the regular-font rectangle at 10,2, one font height tall. 242 drew the hot-tracking blue, a rule, and the themed height. Now: bold label in COLOR_WINDOWTEXT, header = top 2 + font height + 5 + 1 + 6, the line from the scheme's gradient caption colour to the list background over 300 px (pixels, not scaled, like every other header constant Windows uses at 96 and 216 dpi). * Visual style (default and Explorer): the label is drawn in the STYLE's font, not the list's: with a list font twice as large the header stays 43 px (2 + 37 + 3 + 1; 21 at 96 [...] (full text: the patch header)

### patch 227c23 — `…z×227-c23-kipdrag.mypatch` — win32u, winewayland: keep a resized window's old image at its old screen place only during the user's size drag (keep-in-place-drag NEUTRON_KEEP_IN_PLACE_DRAG_ONLY) — lab rsz8 (gnome1 probe wp.exe, 12-07) — IN 11.10-243 (release-243 966fd2b, LOCAL); tested as rsz8 lab build = 242 + this win32u/winewayland
dlls/win32u/window.c, dlls/winewayland.drv/window.c. WHAT HE SAW (Registry Editor, 11.10-242, KDE Plasma Wayland, 168 dpi): maximize, then restore with the title bar button: "It comes back shifted with but it looked normal aside from being moved" (Registry Editor repaints at once, so its content looked right). Lab (gnome1, probe wp.exe, KDE and GNOME): ShowWindow SW_MAXIMIZE then SW_RESTORE of a plain GDI window that does not repaint all of its frame at once shows the OLD image offset by the window's old screen origin, with black around it. MECHANISM: c19 keep-in-place copied the old image at its old screen place on EVERY resize whose left / top edge moved out. A maximize moves the origin out to the work area's corner, so the maximized window held its old image at the old place with the rest black (exposed-black); what the application did not repaint stayed, and the restore then copied the window's top-left part back. 242 trace: the maximize is SWP_STATECHANGED (flags 0x8020) and kept the image in place. WINDOWS: DWM keeps a window's old image at its old screen place while the USER drags its left or top edge (rounds 76-78); a state change (maximize / restore / minimize), a program's SetWindowPos or a snap copies the valid client bits relative to the window's client origin (SetWindowPos without SWP_NOCOPYBITS), as Wine always did. FIX: keep-in-place needs an interactive size drag of this window and no SWP_STATECHANGED: win32u's own move-size loop (GetGUIThreadInfo GUI_INMOVESIZE with hwndMoveSize == the window) or the compositor's interactive resize, which the Wayland driver marks with the window property __wine_neutron_sizing from the configure that starts it (xdg_toplevel RESIZING, where it sends WM_ENTERSIZEMOVE) to the one that ends it (WM_EXITSIZEMOVE). Everything else takes the old image at the window's origin [...] (full text: the patch header)

### patch 227c22 — `…z×227-c22-lvgrp.mypatch` — comctl32: list view groups (every view but list) and the tile view -- NEUTRON_LV_GROUPS, NEUTRON_LV_TILE — lab lvgrp (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lvgrp lab 11.10-241lv = 241hk + this comctl32)
dlls/aero.msstyles/aero.rc, dlls/comctl32/listview.c, dlls/comctl32/tests/listview.c, dlls/uxtheme/stylemap.c. What he saw (tester GameSoul7Eugene, Discussion #42, 12-06; WineHQ bug 59435): Construct 2 and Construct Classic "still miss some features not implemented yet in Wine": list view groups/categories and the tile view. Construct 2's Insert New Object dialog and its Add event condition lists show one flat list instead of categories. Mechanism: 11.10-238's comctl32 list view had no group view (LVM_ENABLEGROUPVIEW, LVM_INSERTGROUP, LVM_REMOVEALLGROUPS, LVM_SETGROUPMETRICS: "unknown msg", seen in Construct 2's log) and refused LV_VIEW_TILE. Port (both LGPL Wine merge requests, open upstream): * MR 11513 (Ivan Lyugaev, 4 commits, head 33697881e5cc): group data, management, details-view layout, navigation. * MR 10191 (Huw Campbell, head 1169372fdeb2): tile view, LVIF_COLUMNS, LVM_SET/GETTILEINFO, LVM_SET/GETTILEVIEWINFO. Merged with git merge-file (3 conflicts, both sides kept) over Neutron's own listview changes. Neutron additions (Windows behavior; Windows 11 comctl32 6.16 probe at 216 dpi, team/lvgrp/his/probe80-win.txt): * Group layout in icon, small icon and tile view (MR 11513 lays groups out only in details view; Construct's dialogs are icon and small-icon views): header, the group's items in rows across the list, the next group right after. Items in no group are not shown (iterator, area rect, item rect, nearest-item search skip them); LVM_GETITEMPOSITION still answers TRUE for them (0,0 in the icon-like views), LVM_GETITEMRECT fails (as Windows). * Header geometry, every view (details included; MR 11513 used two item heights): the label sits at the visual style's ListView GroupHeader content margins (left 10, top 2) and is one font height tall; a 1 px rule along the header's bottom edge; header = 2 + font height + 3 + 1 (Windows: 43 at font height 37); a group ends 3 [...] (full text: the patch header)

### patch 227c21 — `…z×227-c21-wpaint.mypatch` — win32u, winewayland: a grown top-level is shown at its new size only once it has painted it (resize-wait-paint, NEUTRON_RESIZE_WAIT_PAINT) — lab rsz5 (rsz7) (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/win32u/dce.c, dlls/win32u/win32u_private.h, dlls/win32u/window.c, dlls/winewayland.drv/window.c. WHAT HE SAW (Photoshop 2027, KDE Plasma Wayland, 168 dpi, 11.10-241bd = c01..c20): asked "Is the black on fast outward drags the main thing still bothering you", he answered "yes". Standing goal (12-03): "research how we get windows to resize PERFECTLY. Just like on Windows and just like any other native app on Linux". His 241bd screencast (bottom-right drags): black gained area on the right in 168 frames (longest 283 ms, up to 73 px wide), at the bottom in 192 frames (longest 500 ms); single big grows left up to 45% of the window black; inside the black, a staircase of 2 px 2b2b2b columns (Wine's non-client right strip painted at each intermediate width, up to 14). MECHANISM: a resize step (wayland_configure_window -> SetRawWindowPos) is published with its configure ack by the next window-surface flush, 8-20 ms after the step (NEUTRON_RESIZE_TRACE: "commit ... ack=N(new)"), while Photoshop paints a step ~60-140 ms later. The area the window gained is filled black (c19 exposed-black) and was shown until that paint. win32u's resize hold (dce.c, 2026-10-16) only covers a top-level that grew onto a NEW surface with valid rects; Photoshop's steps mostly grow into the spare room of the surface they have (c19 same_surface_grow) or come with SWP_NOCOPYBITS, so nothing held them. NATIVE LINUX BEHAVIOR: a Wayland client never shows unpainted area; the compositor keeps showing its last committed buffer and the window's new size appears with the first buffer painted at that size (GTK / Qt windows trail the pointer a little under KWin). FIX: - win32u (dce.c, window.c): when a visible, non-layered, not maximized/minimized top-level grows (any surface path; not a show/hide or state change), its window surface is not published (flush_surface returns early, the damage stays dirty) [...] (full text: the patch header)

### patch 227c20 — `…z×227-c20-dwmbrd.mypatch` — win32u: DWM's window border at the window's current edges (dwm-border, NEUTRON_DWM_BORDER) — lab rsz5 (rsz6b) (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/win32u/dce.c, dlls/win32u/defwnd.c, dlls/win32u/ntuser_private.h, dlls/win32u/window.c. WHAT HE SAW (Photoshop 2027, KDE Plasma Wayland, 168 dpi, test runtime 11.10-241bf): "The title bar buttons don't disappear now, but the edge still has issues as you'll see". His screencast (17.5 s, 1050 frames, right and bottom drags): on outward drags Owl's light band stays at the OLD edge with the black gained area beyond it (right 143, bottom 222 frames); on inward drags the window ends in the cropped old image with no edge line at all (right 108, bottom 137 frames, runs up to 1.1 s), until Photoshop repaints. MECHANISM: Wine had no DWM window border. The only line at a window edge was the application's own (Owl's 2 px outline and band), which is laid out for the size of the app's last paint, so between a size step and the repaint the current edge showed whatever pixels were there: black gained area (c19) or the cropped old image. WINDOWS (his PC, build 26200, 216 dpi, probe shrinkedge.exe, round 79): DWM draws its own 2 px border OVER the window's pixels at the window's current edge on every composed frame: at rest (bottom 323232 323232, right 343434 333333, outer to inner, then the app's band; the bottom border covers the outer 2 px of the app's band) and right after a shrink the app never repainted (+60 and +500 ms: border, then the cropped old image). A grown window's gained area is black (round 78). Windows draws no border on a maximized window. FIX: the DWM caption layer (c03) also carries the window rect in surface pixels, the border width (2 px at 216 dpi, scaled by dpi/216, at least 1; 2 px at 168) and dwm-round's corner radius. Every publish composes the border over the left, right and bottom edges of the CURRENT window rect (whole edge strips, so any older wayland buffer a driver copies from these bits gets it too), following dwm-round's corner arcs [...] (full text: the patch header)

### patch 227c19 — `…z×227-c19-keepblk.mypatch` — win32u: a resized top-level keeps its old image in place and shows the area it gained black until it paints (keep-in-place NEUTRON_KEEP_IN_PLACE, exposed-black NEUTRON_EXPOSED_BLACK) — lab rsz5 (rsz6) (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/win32u/dce.c, dlls/win32u/win32u_private.h, dlls/win32u/window.c. WHAT HE SAW (Photoshop 2027, KDE Plasma Wayland, 168 dpi): 241pc "The edge seems to flicker a darker grey when resizing sometimes"; 241hk "There are still edge artifacts". His 241hk screencast: on a right-edge grow the gained area shows the title band and panel lines running on past the window's old edge, no right border. MECHANISM (same lab setup, outer 4+28 px bands of every composited frame vs the window's rest profile): 1. Left / top / top-left / bottom-left drags: Photoshop resizes with SWP_NOCOPYBITS. The kept old image (toplevel-keep-bits on a new surface; on the surface it keeps, the bits simply stay where they were) was placed at the window's NEW origin, so it jumped by every step and the FIXED edge on the far side showed panel content (1e) where the 5 px light band and outline are: 167 fixed-side frames in one 20-drag session. 2. The area a window gained showed the fresh-surface fill (0x202020) on a new surface, or the surface's stale spare room (an older, larger layout) when win32u kept the surface. WINDOWS (his PC, probe rounds 76-78): during a drag DWM keeps the window's old image in place on screen and shows the area the window gained as pure black (000000) until the application paints it. FIX (non-layered visible top-levels on a resize; the update region and the application's repaint are unchanged): - keep-in-place: when the window's left (top) edge moved OUT, toplevel-keep-image / toplevel-keep-bits copy the old image at its old screen place along that axis; on a kept surface whose left/top edge moved out under SWP_NOCOPYBITS the bits are moved back to their old screen place (move_window_bits_same_surface copies the bits first: one buffer). An edge moving IN keeps the image at the window's origin as before: the title bar and left band stay at the new [...] (full text: the patch header)

### patch 227c18 — `…z×227-c18-dwmbtn.mypatch` — win32u: DWM's caption buttons stay at the window's current edge while it is resized (dwm-buttons-over, NEUTRON_DWM_BUTTONS_OVER) — lab rsz5 (rsz6) (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/win32u/dce.c, dlls/win32u/defwnd.c, dlls/win32u/ntuser_private.h. WHAT HE SAW (Photoshop 2027, KDE Plasma Wayland, 168 dpi, test runtime 11.10-241hk): "It's better, but it's still not there yet. There are still edge artifacts and the title bar buttons sometimes flicker out then back in when resizing". His screencast of 241hk (right-edge drags in and out, 60 fps): the three caption buttons are on screen nowhere in 350 of the 1179 frames of the drags, in runs of 1-25 frames on every shrink and grow. MECHANISM (lab KDE desk at his layout, 168 dpi, Photoshop 2027 home screen, every composited frame captured during scripted drags, the caption-button block cut at the window's current right edge per frame): c03 composes DWM's frame layer (caption color, buttons) into the band only where the application left black. Owl leaves black exactly where DWM's buttons are at the window's current size. Between a size step and Photoshop's repaint of its title bar the window shows pixels laid out for the OLD size: the old image cropped on a shrink (Owl's black button box is at the old right edge, the new button place holds Owl's grey title bar), the old image moved or stale spare room on a grow. The buttons then disappeared one by one from the left as the edge moved in (minimize first, close last: SEEN frame by frame) and came back with the repaint. WINDOWS: DWM draws the caption buttons at the window's current layout on every frame it composes; what the application has in its surface never decides where they are. FIX: the layer carries the caption-button rect (the three buttons' union, from the same layout as DWMWA_CAPTION_BUTTON_BOUNDS); flush_surface composes the layer there whatever the app's pixels are, and elsewhere in the band only under black, as before. At rest Owl's pixels there are black, so a settled window is pixel-identical. NOT COVERED: [...] (full text: the patch header)

### patch 227c17 — `…z×227-c17-x11dwm.mypatch` — win32u, winex11: Photoshop 2027's Windows 11 DWM title bar on X11 (caption buttons drawn, maximize shows the whole window) (x11dwm) — lab x11cap (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/win32u/dce.c, dlls/win32u/window.c, dlls/winex11.drv/bitblt.c, include/wine/gdi_driver.h. WHAT HE ASKED (12-06, his "Yes" to: make Photoshop's Windows 11 DWM title bar work on X11 so X11 users also get the top-edge resize). Background, #64 (LunoLux, Linux Mint 22.3 Cinnamon on X11, Photoshop 2027): "Photoshop 2027's menu bar is missing on X11 with the Windows 11 DWM caption. NEUTRON_DWM_CAPTION=0 (win10 caption) brings it back." c15 (decor-client-frame) brought the menu bar back; CLI beta.46 keeps Photoshop on its Windows 10 title bar in X11 sessions because the DWM caption buttons stayed a black box there. This patch needs c03 (dwmcap), c08 (dwm-round) and c15. MECHANISM (lab X11 rig: rootful Xwayland on a nested KWin desk, small EWMH WM, 96 dpi, Photoshop 2027 home screen): 1. Black caption buttons. c03 composes DWM's frame and buttons into the window surface's bits under Owl's black band pixels for the driver flush and puts Owl's pixels back right after. winex11's surface bits ARE the XShm segment (zero-copy): XShmPutImage + XFlush only queue the request, and the X server reads the segment when it runs it, after win32u has restored the black. Same build, NEUTRON_X11_DWM_SYNC=0: the button box is black in every state. 2. After restore -> maximize (button or caption double-click) only the old restored rectangle was shown, the rest black. The X window kept a bounding SHAPE (the restored surface's dwm-round region, 2304x1296 with rounded corners): the maximized window has no region, its new surface starts without a shape bitmap, so win32u reports "shape unchanged" and winex11 never cleared the X window's shape (the shape is state of the X window, win32u tracks it per surface). 3. Maximized, c15 makes the visible rect the whole window rect including the frame overhang (window rect = work area + 8 px at 96 dpi). The window manager maximizes the undecorated X [...] (full text: the patch header)

### patch 227c16 — `…z×227-c16-offpw.mypatch` — win32u: wait for an offscreen Vulkan present to be shown before copying it (offscreen-present-wait) — lab x11fix (12-04..12-06) — SHIPPED in pre-release 11.10-241.1 (release-241.1 478be8b, 12-06)
dlls/win32u/vulkan.c. WHAT HE SAW (#64, LunoLux, Linux Mint 22.3 Cinnamon on X11 (native Xorg), RTX 4090, NVIDIA 595.99.02, Photoshop 2027, 11.10-241): "With Use Graphics Processor on, the Photoshop canvas is always one update behind" -- an eye toggle shows the previous state, a dragged-in image stays empty until a later redraw, zoom/pan catches up; GPU off fixes it; NEUTRON_PRESENT_PACE=0 changes nothing; log: "GPU3 failed (previous) sanity test". MECHANISM (code, SEEN; the race itself INFERRED, see LAB): Photoshop's canvas is a vkd3d-proton swap chain on a CHILD window (PSViewC). winex11 renders a child's Vulkan surface offscreen (needs_offscreen_rendering) and shows it by copying the offscreen drawable into the toplevel in client_surface_present, which win32u_vkQueuePresentKHR calls right after the host vkQueuePresentKHR returns. The host present is asynchronous (X11 Present: applied at the target vblank and after the GPU finished), so the copy can read the image of the PREVIOUS present. Photoshop presents once per change, so the window then shows the state before the last change until something presents again -- exactly "one update behind". NEUTRON_PRESENT_PACE only delays that same copy. Wayland is not affected: winewayland never renders offscreen (child surfaces are subsurfaces; client->offscreen stays 0). WINDOWS: what a present shows is the presented image; there is no second copy that can run ahead of it. FIX: when the app tagged the present with a present id (VkPresentIdKHR / VkPresentId2KHR -- vkd3d-proton and DXVK do when the device has present wait) and its device enabled presentWait / presentWait2 with the extension (recorded at vkCreateDevice), win32u waits for that present (vkWaitForPresentKHR / vkWaitForPresent2KHR, 100 ms cap) before the offscreen copy, outside the [...] (full text: the patch header)

### patch 227c15 — `…z×227-c15-decorc.mypatch` — win32u: no window-manager frame over a client area that covers it (decor-client-frame) — lab x11fix (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/win32u/window.c. WHAT HE SAW (#64, LunoLux, Linux Mint 22.3 Cinnamon on X11, Photoshop 2027, 11.10-241): "Photoshop 2027's menu bar is missing on X11 with the Windows 11 DWM caption. NEUTRON_DWM_CAPTION=0 (win10 caption) brings it back." MECHANISM: in decorated mode (winex11; winewayland only with WAYLANDDRV_SSD=1) the host window manager draws the caption and borders of a WS_CAPTION / WS_THICKFRAME window, and get_visible_rect cuts the window's surface to the window rect minus that frame (AdjustWindowRect of the style bits the driver says it manages). Only a window whose client rect EQUALS its window rect was left undecorated. Photoshop 2027 with the DWM caption (Owl's Win32DwmWindowChromeHandler, c03) keeps WS_CAPTION | WS_THICKFRAME and answers WM_NCCALCSIZE with client = whole window minus 2 px on the right (maximized: minus the bottom frame), then draws its application bar with the menu bar at the top of that client area. The cut removed that band (caption + frame high), so the application bar with File..Help was never on screen; the X11 window manager's title bar takes its place. In the lab the cut also made clicks miss Photoshop's panels (a3, e2, e3: no tab or eye click took). WINDOWS: there is no external frame; the frame lives in the non-client area, and a client area that reaches into it is drawn by the app (DWM extended-frame apps, Chromium-style custom title bars). Nothing is ever drawn over a client area. FIX: a window whose client area reaches into any side of the frame the window manager would draw is undecorated (visible rect = window rect), as a window whose client area is the whole window already was; its own hit test then does caption moves and edge resizes (winex11 hands HTCAPTION / HTxxx to _NET_WM_MOVERESIZE). Empty client rects keep the old rule. Kill switch [...] (full text: the patch header)

### patch 227c14 — `…z×227-c14-txncli.mypatch` — winewayland: show a client image held during a resize step at the step's end (resize-txn-client) — lab comb2 (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/winewayland.drv/waylanddrv.h, dlls/winewayland.drv/window.c. What he saw (Photoshop 2027 on KDE Plasma Wayland, 241pc + c12): "It doesn't resize smoothly like Windows does"; in the lab a top-edge outward drag with a document open froze for 2.04 s now and then. Mechanism (SEEN in 4 of 4 lab stalls, Photoshop 2027 doc, top drags outward): the canvas swap chain's present thread presented while the window thread was applying a resize step (resize-txn): the image is held (the toplevel is not committed mid-step) and waits for the toplevel's next commit. When the step's ack had already been committed inside the step, the step's end had nothing to flush, so no commit came; the window thread entered the next step, Photoshop's resize there waited for its canvas present thread, and that thread polled for the held image (a sync subsurface's image is only shown by its parent's commit). The window thread came back only when vkd3d-proton's 2 s wait gave up ("vkd3d_native_sync_handle_release: Failed to set event"). Present on 241pc too. Windows: DWM shows a flip swap chain's new image at its next composition, whatever the window's size loop is doing; a present never waits for the window's resize step. Fix: neutron_txn_flush_held marks a client present it holds for a step (neutron_txn_client_held); any toplevel commit clears the mark (neutron_surface_commit); at the end of the step, after neutron_step_flush, a mark still set makes the same toplevel commit the present makes outside a step (ensure_window_surface_contents, paced to one per display frame). Kill switch NEUTRON_RESIZE_TXN_CLIENT=0. Not covered: a step that waits for its present thread while an image presented in that SAME step is held (shown when the step ends, as before). Not seen in 4 stalls. Lab evidence (241pc + c01..c13 build, Photoshop 2027, lab KDE desk at his layout, 168 dpi, [...] (full text: the patch header)

### patch 227c13 — `…z×227-c13-hkshm.mypatch` — server, win32u: publish the only hook of each type in the thread's queue shared memory; call it, and answer — lab hooks (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/win32u/hook.c, dlls/win32u/ntuser_private.h, dlls/win32u/sysparams.c, include/wine/server_protocol.h, server/hook.c, server/protocol.def, server/queue.c, server/request_handlers.h, server/request_trace.h, server/user.h. CallNextHookEx after it, without a server round trip The owner on Photoshop 2027: "It doesn't resize smoothly like Windows does." Photoshop.exe installs a WH_CALLWNDPROC thread hook, so every message it sends ran start_hook_chain + get_hook_info (its CallNextHookEx) + finish_hook_chain: 1,560 of the ~3,000 server requests its UI thread made per left-edge resize step with a document open (psprof +server trace), ~430 per step in the home screen. His PC (rtbench, round 77): SendMessage with a WH_CALLWNDPROC hook 2.45 us; Wine 8.9-9.5 us. On Windows the hook chains live in the desktop heap, mapped into every process: user32 sees from client-side state that a hook is set and walks to the next hook (CallNextHookEx) in the calling thread; there is no extra kernel request per link of the chain. Here: - protocol.def queue_shm_t gains hook_single[NB_HOOKS] (handle), hook_single_proc[NB_HOOKS] and hook_single_global (bits): for each hook type, the hook start_hook_chain would return when it is the ONLY one that runs in this thread, else 0. server/hook.c update_queue_hook_single() recomputes it after every change of that set: add_hook, remove_hook (after the hook stopped counting), add_desktop_hook_count (thread joins/leaves a desktop, queue creation). set_queue_hook_single (queue.c) writes compare-before-write and publishes 0 unless hooks_count agrees (== 1). Low-level hooks (they run in the owner thread) and WH_WINEVENT (event ranges, out-of-context posts while walking) are never published. - win32u call_message_hooks reads count + hook in one seqlock read (count 0: skip, as is_hooked did). With count 1 and a per-thread cache entry for that handle + proc (module name and unicode flag, fixed for a hook's lifetime, taken from the last start_hook_chain reply for that type) it calls [...] (full text: the patch header)

### patch 227c12 — `…z×227-c12-edgefl.mypatch` — win32u: a top-level window keeps its last image across a resize onto a new surface, the invalid area too (NEUTRON_TOPLEVEL_KEEP_IMAGE) — lab edgefl (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/win32u/window.c. WHAT HE SAW (Photoshop 2027, KDE Plasma Wayland, test runtime 11.10-241pc = 241 + c01..c11; his Windows 11 PC = known-good): "feels a bit smoother, corners look right. The edge seems to flicker a darker grey when resizing sometimes". MECHANISM (lab KDE desk at his layout, 168 dpi, grid.png open, every composited frame of 20 drags per session, outer 28 px of each side sampled): during right, bottom and corner drags Photoshop's own frame band (its 2 px outline and 5 px light 535353 band around the docks, the title row's top rows) turned uniform 0x202020 for most of the drag, on the edges that did not move too, back ~33 ms after the release. 0x202020 is win32u's fill for a fresh window surface (window_surface_create): with that fill changed to 402000 in a lab build, the band pixels were exactly 402000. A resize that passes the surface's spare room gets a NEW surface (every ~4 steps here); move_window_bits_surface() copied the valid rects (the whole client) MINUS the window's update region, and Photoshop invalidates its own band on every step and paints it only after the drag (its docks, child windows, repaint during the drag). So the new surface showed the fill there until the release. Left/top drags were not affected: Photoshop adds SWP_NOCOPYBITS there and toplevel-keep-bits copies the old image. WINDOWS: the DWM redirection surface follows the window; a resize keeps the window's last image at its origin, the valid rects move within it, and invalid pixels show the old image until the application paints (as toplevel-keep-bits and layered-keep- bits already model). His recording: no darker frame at a window edge while resizing. FIX: a visible top-level that gets a new surface on a resize (valid rects, no SWP_NOCOPYBITS/NOREDRAW/SHOWWINDOW/HIDEWINDOW) first gets its whole [...] (full text: the patch header)

### patch 227c11 — `…z×227-c11-bufpl.mypatch` — winewayland, win32u: a window-sized shm buffer's and DIB section's pages are reused across resize steps instead of faulted in fresh (NEUTRON_BUFPOOL, NEUTRON_DIBPOOL) — lab rsz (lead) (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/win32u/dib.c, dlls/winewayland.drv/wayland_surface.c, dlls/winewayland.drv/waylanddrv.h, dlls/winewayland.drv/window.c, dlls/winewayland.drv/window_surface.c. What he saw (Photoshop 2027, KDE Plasma Wayland): 12-03 "It doesn't resize smoothly like Windows does"; 12-04 "I'm seeing what's painted in the window resizing choppily ... resizing still leaves a trail of artifacts". On his Windows PC every 30 fps frame of a drag shows Photoshop laid out (< ~33 ms per step); here 74-126 ms per left/top step. Needs c10 (cpace) only for its trace counters. Mechanism (SEEN, perf page-fault callchains with data addresses and data mmaps, Photoshop's UI thread, 241fx, home screen, 8 drags): ~19k minor faults per left-edge step (~75 MB of fresh pages), the kernel ~21 ms of the step (psprof). - win32u: a DIB section's bits are a fresh NtAllocateVirtualMemory view (an mmap), released on DeleteObject (a munmap). Photoshop's UI draws through strip DIB sections it creates and deletes one after another: ~460 per left-edge step (WINEDEBUG=+virtual,+bitmap: 8265 NtGdiCreateDIBSection of 3837x4, 3408x4, 2510x6 ... at 32 bpp, ~60 KB each, in one 18-step drag), plus win32u's own window surface for every new surface size. Each new view came back at the same address with its pages discarded: the faults land in copy_rect_32 < dibdrv_PutImage < nulldrv_StretchBlt (the blit into the new strip), in the same 60 KB regions every step. - winewayland: every new window surface got a new buffer queue and every buffer a new section ("memfd:wine-mapping", 21-25 MB each); the first copy into it (wayland_window_surface_flush) faulted its pages in. Windows: a window's redirection surface is not reallocated per pixel step; freed pages come from the zeroed page list. Fix: - win32u: the bits of a deleted DIB section of 32 KB or more go to a per-process cache (8 views, 192 MB, released after 2 s unused at the next create/delete); a new DIB section that fits (up to twice [...] (full text: the patch header)

### patch 227c10 — `…z×227-c10-cpace.mypatch` — winewayland: a window surface is committed at most once per frame callback; damage between frames coalesces in win32u (NEUTRON_SURFACE_PACE) — lab rsz (lead) (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/winewayland.drv/wayland_surface.c, dlls/winewayland.drv/waylanddrv.h, dlls/winewayland.drv/window.c, dlls/winewayland.drv/window_surface.c. What he saw (Photoshop 2027, KDE Plasma Wayland): 12-03 "It doesn't resize smoothly like Windows does"; 12-04 "I'm seeing what's painted in the window resizing choppily ... resizing still leaves a trail of artifacts". On his Windows PC every 30 fps frame of a left-edge and a bottom-right drag shows Photoshop laid out: it repaints a step in under ~33 ms. Here a step cost 74-126 ms (left/top) and 34-50 ms (right/bottom) (psprof profile, 12-05). Needs c06 (rszpace). Mechanism (SEEN, psprof + this lab, NEUTRON_RESIZE_TRACE): win32u publishes a window surface from every empty PeekMessage and message wait (flush_window_surfaces(TRUE): every dirty surface of the process, unthrottled), from EndPaint (50 ms throttle), from the dib driver's mid-draw flush and from NeutronFlushSurface. Every publish copied the damage into a shm buffer and committed the toplevel. Photoshop with a document open made ~20 toplevel commits per resize step (~200 a second, 400+ per 2 s drag), each a copy, while the compositor shows at most one per frame. Windows: GDI draws into the window's redirection surface and never presents; DWM samples the surface once per vblank. Fix: a window-surface commit asks for a frame callback of its own. While it is pending (up to 100 ms, for a window the compositor does not draw), wayland_window_surface_flush returns FALSE before copying: win32u keeps the damage dirty and it coalesces. The callback posts WM_WAYLAND_SURFACE_FLUSH to the window, whose handler publishes it (NeutronFlushSurface). Client images keep c06's pacing on the callbacks of their own commits: a window-surface commit never holds one back. Never deferred: a flush whose commit carries a configure ack (the resize step, c04..c07's rules unchanged), the first commit, a surface with no callback pending [...] (full text: the patch header)

### patch 227c09 — `…z×227-c09-padbrd.mypatch` — win32u: SM_CXPADDEDBORDER = Windows' padded border (Photoshop's frame was 2 px narrower on the sides than at the bottom) (NEUTRON_PADDED_BORDER) — lab padbrd (lead) (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/win32u/sysparams.c. WHAT HE SAW (Photoshop 2027, KDE Plasma Wayland, test runtime 11.10-241fx = 241 + c04..c08; his Windows 11 PC = known-good): "Corneres look better, but there is still some mismatched edge thickness around the corners and the bottom bar going inward too if you can see that." MECHANISM (lab KDE desk at his layout, 168 dpi, Photoshop 2027 home screen, floating; his 4K screencast frame f13 shows the same pixels): Photoshop's window (AdobeOwl, Windows 11 DWM title bar) has its frame drawn by Owl: a 2 px outline and a 5 px light (535353) band; its docks (OWL.Dock) sit at a fixed 7 px from the window's left and right edges. Owl paints its content background inset by SM_CXSIZEFRAME + SM_CXPADDEDBORDER. Wine never implemented SM_CXPADDEDBORDER (0, and every prefix carries Wine's "PaddedBorderWidth"="0"), so the background started at 5 px: a dark 2 px strip between the light band and each dock, from 12 px below the title bar to 27 px above the bottom. The light band was 3 px on the sides but 5 px at the bottom and in the last 19 rows above it, where it stepped inward ("the bottom bar going inward"). The same on 241 (before c04..c08): not caused by c08's rounding. - Same build, only the metric changed (lab diag: PaddedBorderWidth -60 in the copy's registry, GetSystemMetricsForDpi(92, 168) = 7 checked by a probe): strip gone, light band 5 px on all sampled rows, docks unchanged. - A full RedrawWindow of the window changed nothing (not stale pixels). WINDOWS: SM_CXPADDEDBORDER and NONCLIENTMETRICS.iPaddedBorderWidth are the "PaddedBorderWidth" value, default -60 twips = 4 px at 96 dpi. His Windows 11 (build 26200, 216 dpi, probe dwmcap2, round 75): AdjustWindowRectExForDpi frame 14 = SM_CXSIZEFRAME 5 + SM_CXPADDEDBORDER 9. His Photoshop 2025 screenshot: one uniform light band on [...] (full text: the patch header)

### patch 227c08 — `…z×227-c08-dwmrnd.mypatch` — win32u, dwmapi: Windows 11's rounded corners for a window that took DWM's caption; a shape rect inside one byte set the wrong pixels (NEUTRON_DWM_ROUND) — lab dwmrnd (lead) (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/dwmapi/dwmapi_main.c, dlls/win32u/dce.c, dlls/win32u/defwnd.c, dlls/win32u/ntuser_private.h, dlls/win32u/window.c, include/ntuser.h. What he saw (Photoshop 2027, KDE Plasma Wayland, 11.10-241sm): "There are artifacts at the corners of a floating window's title bar". Needs c03 (dwmcap). Mechanism (SEEN, lab captures at his layout, 168 dpi, every composited frame of 4 full-resolution corner crops): 1. Photoshop (AdobeOwl, DWM title bar) sets DWMWA_WINDOW_CORNER_PREFERENCE = DWMWCP_DEFAULT, draws its border with rounded top corners (a radius-8 px arc at 168 dpi) and leaves the pixels outside the arc black for DWM to round off. c03 shows DWM's caption color (535353) where the band is black, so each top corner was a square notch of caption color outside the arc; the bottom corners were square. Same-build A/B (NEUTRON_DWM_CAPTION=0, artif): the notch is c03's layer under Owl's black. 2. With the window rounded by a surface shape (below), the left corners came out exact but the right ones did not, and after any focus change the right 8 px of the window became transparent from top to bottom except for the corner pixels that should have been cut. win32u's set_surface_shape_rect (upstream, 07b801f2299): a rect that starts and ends inside one byte of a row set l_mask & r_mask = the pixels from its RIGHT edge on, and one ending on a byte boundary set nothing. Wine's non-client paint of Photoshop's 2 px right frame strip flushes an 8 px wide dirty area, so that band of the shape was built from such rects and came out inverted. Not damage tracking: NEUTRON_PM_FULLCOPY=1 (whole surface copied and damaged every flush) gave the same corners. Windows: "the system automatically rounds top-level window corners" (WS_THICKFRAME + WS_CAPTION), not when maximized or snapped, not with a window region or per-pixel alpha layering; DWMWCP_DONOTROUND turns it off, DWMWCP_ROUNDSMALL asks for a small radius (Microsoft Learn, [...] (full text: the patch header)

### patch 227c07 — `…z×227-c07-rszvp.mypatch` — winewayland: a client surface's new size lands with its toplevel's commit during a resize drag; no waiting on a client that does not redraw during the drag ; a growing step is shown after the deadline (resize step 4 follow-up, NEUTRON_RESIZE_CLIENT_VP, NEUTRON_RESIZE_DEADLINE_ADAPT, NEUTRON_RESIZE_STEP_FLUSH) — lab rsz (lead) (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/winewayland.drv/wayland_surface.c, dlls/winewayland.drv/waylanddrv.h, dlls/winewayland.drv/window.c. What he saw (Photoshop 2027, KDE Plasma Wayland): 12-03 "there are minor graphical errors when resizing that go away quickly. It doesn't resize smoothly like Windows does"; 12-04 on 11.10-241st "I can't tell if it feels any smoother. It's still not really what I'd call smooth. I also still see visual errors". Needs c05 (rszsync) and c06 (rszpace). Mechanism (SEEN: every composited frame of the nested KWin captured during scripted drags at his layout, 168 dpi, plus NEUTRON_RESIZE_TRACE; Photoshop 2027 with a 2400x1600 grid image open): 1. Black strip along the bottom on bottom-right drags inward (c05 regression, 17-23 frames per drag). In sync mode wayland_client_surface_attach_rect sets a child's new viewport (its size) and leaves it to the toplevel's next commit, but a viewport is CLIENT-surface state: it reaches that commit only if the child surface was committed after it was set, and only the application's next present did that. Photoshop's canvas (vkd3d-proton swap chain on a child window) keeps ONE image size for the whole bottom-right drag (2664x1688 in every trace line; its new size comes after the button is released), so every held ack ran into the 50 ms deadline and went out with the canvas still at its old viewport size: the window shrank around it and the canvas hung out below it (trace: 219 toplevel commits with the canvas viewport "left pending", the frames' window bottom fixed at the old extent). 2. Bottom-right drags made 6-11 sizes instead of 13-16: every step waited the full 50 ms for a canvas that never redraws during the drag. 3. Left / top-left drags: Photoshop lays the canvas out again after the ack; a window-surface flush then showed its new size with the old image before the image followed (~60 ms later). Fix (only while the toplevel is resizing [...] (full text: the patch header)

### patch 227c06 — `…z×227-c06-rszpace.mypatch` — winewayland: at most one toplevel commit per display frame for client images during a resize drag (resize design step 5, NEUTRON_RESIZE_PACE) — lab rsz (lead) (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/winewayland.drv/wayland_surface.c, dlls/winewayland.drv/waylanddrv.h, dlls/winewayland.drv/window.c. What he saw (Photoshop 2027, KDE Plasma Wayland): 12-03 "there are minor graphical errors when resizing that go away quickly. It doesn't resize smoothly like Windows does"; 12-04 on 11.10-241st "I can't tell if it feels any smoother. It's still not really what I'd call smooth. I also still see visual errors". Plan: docs/wiki/WINDOW-RESIZE-DESIGN.md, step 5 (frame-callback pacing). Needs the c05 patch (rszsync). Mechanism (SEEN, lab desk at his layout, 168 dpi, NEUTRON_RESIZE_TRACE): with c05 a client surface (DXVK/vkd3d swap chain) is in sync mode during a resize drag, so each of its images shows only with a toplevel commit, and the present path made one per present. The D3D11 probe presents uncapped: 5752 toplevel commits in one 1.6 s drag (one per present), every one a full transaction for KWin. Fix: a toplevel commit made for a client image (the present path, nothing else pending) asks for a wl_surface.frame callback; until it is done (or 100 ms, for a window the compositor does not draw) a newer image waits, and the callback commits it. Acks, window-surface flushes and everything outside a resize drag are not paced. Windows: DWM composes once per display refresh; a swap chain presenting faster replaces its queued image. Lab evidence: D3D11 probe, bottom-right drag, 40 steps: 5752 -> 106 toplevel commits per drag, 0 bad frames of 128, 61 sizes/s (= 241st). NEUTRON_RESIZE_PACE=0 on the same build: see the c05 numbers (kill-switch runs in /var/tmp/neutron-lab/team/smooth4/logs/kp-*). Not covered: configures are not paced (KWin sends one per pointer step and win32u applies each; the application's own paint time sets the rate, Photoshop ~85 ms per step); the frame callback of a hidden window never comes (100 ms cap). Kill switch: NEUTRON_RESIZE_PACE=0.

### patch 227c05 — `…z×227-c05-rszsync.mypatch` — winewayland: client surfaces in sync mode during a resize drag, ack gated on their new-size image (resize design step 4, NEUTRON_RESIZE_CLIENT_SYNC) — lab rsz (lead) (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/winewayland.drv/wayland_surface.c, dlls/winewayland.drv/waylanddrv.h, dlls/winewayland.drv/window.c. What he saw (Photoshop 2027, KDE Plasma Wayland): 12-03 "there are minor graphical errors when resizing that go away quickly. It doesn't resize smoothly like Windows does"; 12-04 on 11.10-241st (241 + c04) "I can't tell if it feels any smoother. It's still not really what I'd call smooth. I also still see visual errors". Plan: docs/wiki/WINDOW-RESIZE-DESIGN.md, step 4. Applies on top of c01..c04. Mechanism (SEEN: every composited frame of the nested KWin captured during scripted drags at his layout, 168 dpi, plus NEUTRON_RESIZE_TRACE; Photoshop 2027 with a document open = a 2400x1600 grid image, 2 px lines every 50 px): Photoshop's canvas is a vkd3d-proton swap chain on a child window = a client subsurface, desync. On every resize step the child's new place and size (viewport destination) were committed on their own (wayland_client_surface_attach_rect commits the toplevel when the child window moves), while the child still held the image drawn for the old size: the canvas was shown STRETCHED (grid spacing 24.7-25.4 px instead of 25.0) in 6-34 of 50-74 frames per drag on 241st (12 drags, 2 sessions). The docked UI (GDI window surface) is not part of this patch. Fix, only while the toplevel is resizing (RESIZING state): - its client subsurfaces are switched to sync mode (back to desync after the drag), so a child image shows only with a toplevel commit and KWin applies window and children as one transaction; - a child's new place and size are not committed on their own: they land with the toplevel's next commit; - a toplevel commit carrying a new ack waits while a client surface that is presenting (a present in the last 250 ms) shows an image of another size than its window; a window-surface flush held for it stays dirty and its thread is woken when the images are there, [...] (full text: the patch header)

### patch 227c04 — `…z×227-c04-rsztxn.mypatch` — winewayland: one size-changing commit per acknowledged resize step (resize design step 3, NEUTRON_RESIZE_TXN) — lab rsz (lead) (12-04..12-06) — IN 11.10-242 (release-242 7937c8a, LOCAL; tested as lab 11.10-241wp)
dlls/winewayland.drv/wayland_surface.c, dlls/winewayland.drv/waylanddrv.h, dlls/winewayland.drv/window.c, dlls/winewayland.drv/window_surface.c. What he saw (Photoshop 2027, KDE Plasma Wayland, 12-03): "there are minor graphical errors when resizing that go away quickly. It doesn't resize smoothly like Windows does". 12-04: "start the smoother resize steps". Plan: docs/wiki/WINDOW-RESIZE-DESIGN.md, step 3 ("hold + single commit for GDI windows; one size-changing commit per ack"). Includes the dwmflash finding of 12-04 (one frame after a restore/resize showing the window surface's spare room). Mechanism (SEEN: compositor frame capture of every composited frame + WAYLAND_DEBUG + NEUTRON_RESIZE_TRACE, lab desk at his layout, 168 dpi): 1. A window that changes size past its surface's spare room gets a NEW window surface from win32u, which copies the old bits in and flushes it (update_surface_region) BEFORE it calls WindowPosChanged. That flush paired the new, smaller buffer with the OLD window rect: wayland_surface_viewport_destination saw "buffer smaller than window" and set the viewport destination to the buffer (1902 of a 1907 logical window), with no ack. KWin positions a surface that changes size without an ack by its top-left, not by the edge being dragged: Photoshop showed one frame with the far edge one resize step in (inward left / top-left drags, 4/4 runs), and the same commit is the dwmflash spare-room frame after a restore (viewport source = the whole new 2432x1408 buffer of a 2400x1300 window). 2. The same step's earlier flush INSIDE SetWindowPos (surface kept, bits already moved for the new origin, geometry still the old one) was followed by the step's ack commit, and KWin showed that ack commit one frame at the old left edge: Illustrator 2027, every step of a left / top-left drag (trace and capture aligned: each ack commit -> one frame with the far edge in, ~13 ms later the next frame correct). 3. [...] (full text: the patch header)

### patch 227c03 — `…z×227-c03-dwmcap.mypatch` — dwm-caption: Windows 11's DWM caption buttons over a frame extended into the client area (Photoshop's title bar) — lab dwmcap (12-04..12-06) — SHIPPED in 11.10-241 (release-241 d7810ca, Latest 12-04)
dlls/dwmapi/dwmapi_main.c, dlls/user32/nonclient.c, dlls/user32/user_main.c, dlls/win32u/dce.c, dlls/win32u/defwnd.c, dlls/win32u/ntuser_private.h, dlls/win32u/window.c, include/ntuser.h, include/winuser.h. WHAT HE SAW (Photoshop 2027, KDE Plasma Wayland, his Windows 11 PC = known-good): "the top edge is not grabbable". MECHANISM: AdobeOwl (Photoshop's UI library) picks its title bar by OS build. On build >= 22000 it uses its DWM chrome (Win32DwmWindowChromeHandler): client area = the whole window (restored: minus 2 px right; maximized: minus the bottom frame), DwmExtendFrameIntoClientArea top margin = caption + frame (restored 0,0,49,0 / maximized 5,5,50,0 at 168 dpi), DWMWA_USE_IMMERSIVE_DARK_MODE 1, DWMWA_CAPTION_COLOR = its title-bar color (0x535353), DwmDefWindowProc first for every message, the top band filled black and DWMWA_CAPTION_BUTTON_BOUNDS left for DWM's minimize/maximize/close. Its own hit test gives the top rows HTTOP. Wine's dwmapi had none of it (DwmDefWindowProc FALSE, no frame, classic bounds), so the buttons were a black dead box, and the CLI told Photoshop it runs on Windows 10 (AppDefaults Version=win10), where Owl draws its own buttons and answers HTCAPTION on the top rows: no top resize. FIX: dwmapi passes the top margin, caption color and dark mode to win32u (NtUserCallHwndParam_DwmCaption) and answers WM_NCHITTEST over the buttons from win32u's layout; DWMWA_CAPTION_BUTTON_BOUNDS from the same layout. win32u: per-window DWM state in WND; after each WM_PAINT (NtUserEndPaint) user32 draws DWM's frame + buttons UNDER the app's pixels (only where the app left black in the extended top band, as DWM composes); DefWindowProc tracks the press (no classic button painting for such windows, pressed state from the DWM layout's hit test) and sends WM_SYSCOMMAND; hover from WM_NCMOUSEMOVE/WM_NCMOUSELEAVE (DwmDefWindowProc and DefWindowProc), the app repaints the area on each state change. Glyphs: Segoe MDL2 caption glyphs from our "Neutron Icons" font (patch [...] (full text: the patch header)


### patch 227c02 — `…z×227-c02-snaprs.mypatch` (his words 12-03: "making the window float after snapping it to an edge makes it float at the maximized size"; also in 238; then on the test build: "Dragging it off of the side snap has a visual error where the window is at the right size, but inside is still painted as though it were still snapped until you release the cursor") — labs snaprest, snaprest2, snapdrag (12-03) — SHIPPED in 11.10-240 (release-240 c4b2473, Latest 12-03)
dlls/winewayland.drv window.c / wayland_surface.c / waylanddrv.h (on top of 227c01). Mechanism (SOLID, source + WAYLAND_DEBUG + +win/+msg traces + AdobeOwl disassembly): a KWin-started maximize only flipped WS_MAXIMIZE (no saved normal placement, no WM_WINDOWPOSCHANGING, rect = exactly the work area where Windows puts the frame outside it); an un-maximize/un-tile configure (state 0) had its size ignored and SetWindowPos NOSIZE kept the max/tile rect, which then became the normal rect; a new tile was a size-only change at the old origin; kwin-place's "size change" pushed the old origin out of a tile. Photoshop's AdobeOwl WM_WINDOWPOSCHANGING (0x180085918) calls a rect touching >=2 monitor-area edges "snapped" (0x1801b78c0) and keeps its stored size; it lays its children out only on a CHANGED that moves the window. Fix: save the normal placement at the first maximize/tile and restore it when KWin un-snaps (NEUTRON_SNAP_RESTORE=0); kwin-place reads a tiled window's place back instead of moving it (NEUTRON_SNAP_TILE_PLACE=0); a KWin maximize of the foreground window = win32u SW_MAXIMIZE, a new tile = one SetWindowPos place+size, re-apply KWin's size if the app edits a maximized rect (NEUTRON_SNAP_CHANGING=0); after an un-snap during the user's title-bar move, read KWin's place back at once so the app relays out mid-drag (NEUTRON_SNAP_DRAG=0). Lab: GDI rtest2 5-7 snap paths 238 fail / fix OK n=2; Photoshop 2027 KWin max/unmax 5/5 and tile + drag-off 4/4 (switch off 2/2 fail); drag-off frame dump: stale until release+120 ms -> laid out ~130 ms after the restore with the button down (3/3). His desktop on 239sr/239sd: "they all come back at the smaller size", "looks good". Not covered: maximize of a non-foreground window; Meta+Left on a maximized window.

### patch 227c01 — `…z×227-c01-tlresz.mypatch` (238 regression: his words 12-03, asked to drag the top-left corner and let go: "it jumps back"; then on the first fix: "the window flickers during the resize") — labs p2fna, tlresize, tlresize2 (12-03) — SHIPPED in 11.10-239 (release-239 06fb4c6, Latest 12-03; first as pre-release 11.10-238.1, superseded)
dlls/winewayland.drv window.c / wayland_surface.c / waylanddrv.h + dlls/win32u window.c. Mechanism (SOLID, per-commit logs + frame dumps): during a KWin resize every configure sized the window in place (SWP_NOMOVE), so Win32 kept the pre-resize origin while KWin moved the top-left; a mid-resize kwin-place read-back cleared the drag mark silently; the first commit after the resize ran the "size change" placement and pushed the stale origin back to KWin. With the origin moving per step, Photoshop adds SWP_NOCOPYBITS and a step that crossed the surface's spare room got a new, empty window surface (50-100 ms dark frame). Fix: a left/top-edge drag moves the Win32 origin with the edge and keeps the opposite edge (Windows), anchoring independent of kwin-place, re-anchor after the app's min/max clamp, WM_EXITSIZEMOVE after the final position (NEUTRON_RESIZE_ANCHOR=0; NEUTRON_KWIN_PLACE_RESIZE=0 too); a visible top-level resized with NOCOPYBITS keeps its old bits until the app paints, as Windows (NEUTRON_TOPLEVEL_KEEP_BITS=0); per-commit trace NEUTRON_RESIZE_TRACE=1. Lab: 238 jumps back 12/12, fix stays 10/10 (+ 100% output 4/4); Photoshop left-drag empty frames c01-only 7/55 -> 0/61, 0/62. His desktop on 238tl2: "it stays put and no flicker now". Design of record for further resize work: neutron docs/wiki WINDOW-RESIZE-DESIGN.md (internal).

### external: vkd3d-proton `0006-neutron-hidden-window-present-nowait.patch` — a present to a window that is not visible never waits on the compositor (his words 12-02: "liquify hangs on my desktop too. MY 2026 copy is currently hung"; Photoshop 2026 Filter > Liquify froze Photoshop) — lab liquify (12-02) — IN TEST 11.10-238
libs/vkd3d/swapchain.c (x64 d3d12core.dll; the i386 d3d12core is the unmodified v3.0.1 build and does not change). Mechanism (SOLID, log count + code + thread sample): Photoshop renders Liquify's first frames into Liquify_D3D12Window (child, 56000000) before it shows the PSFilter dialog that holds it (04c40000, not WS_VISIBLE); winewayland keeps the hidden window's surface unmapped, so the first FIFO present's present ID never completes, vkd3d's vkd3d-swapchain-sync worker polls vkWaitForPresentKHR forever and never releases the internal frame-latency semaphore (count 2): Present #3 blocks Photoshop's main thread. Windows: DWM retires a present to a window that is not visible; the frame-latency waitable keeps being signaled (INFERRED, not probed). Fix: while IsWindowVisible(target) is false the present uses the swap chain's unlocked mode (IMMEDIATE/MAILBOX via VK_EXT_swapchain_maintenance1's per-present mode, as vkd3d already does for sync interval 0), no present ID / present-wait; FIFO + present-wait again on the first present after the window is shown. Same rule as winewayland patch 90 for GL. Kill switch NEUTRON_D3D12_HIDDEN_NOWAIT=0. Log "neutron-gate: NEUTRON_D3D12_HIDDEN_NOWAIT = 1" once, "neutron-hidden-present:" per transition (cap 32). Lab (238lq = 238 + this d3d12core, same binary both arms): ON 3/3 Liquify opens (11-14 presents in 30 s), f2/f3 warp drawn + OK applies it + ctrl+q quits in 6 s; OFF 2/2 stalled (1 present) = 238 lq1. Unchanged: Camera Raw filter, Premiere 2026 playback (no hidden presents), Illustrator GPU preview + Image Trace (doc view's first 2 presents now IMMEDIATE, no visible difference). Not covered: swap chains without a compatible unlocked mode ('switchable 0') keep FIFO; DXVK D3D11/DXGI presents to hidden windows; hidden presents are unpaced.
build-external.sh: x64 d3d12core.dll marker gate += NEUTRON_D3D12_HIDDEN_NOWAIT.

### external: dxvk `0016-neutron-complete-frame.patch` + dxvk-dxgi `0009-neutron-complete-frame.patch` — a WebView2 page turns black, or shows an older picture of itself, except where it just changed — lab wvblk (12-25) — for runtime 273
src/d3d11/d3d11_swapchain.cpp/.h, src/dxgi/dxgi_swapchain.cpp/.h, dxgi_interfaces.h (x64 d3d11 + dxgi; both files belong together). Regression of 227b12 (11.10-238).
Mechanism (SOLID, both buffers read at every Present): Chromium's software output draws only its damage into buffer 0 of a 2-buffer FLIP_SEQUENTIAL composition
chain and calls Present1 with that rect. dxvk 0005 completes the buffer from the previous frame inside d3d11's Present, but dxgi's PresentBase calls the dcomp bridge
first, and since 227b12 the bridge copies buffer 0 in that call. Of 10 partial presents the bridge's copy was wrong 7 times, the presented buffer never.
Windows: the frame is completed when it is presented, so the compositor only sees whole frames. Fix: dxgi has d3d11 complete the frame before it calls the bridge
(private interface INeutronFrameComplete; an older DLL on either side = as before). The same copy, only earlier; whole-frame presents still copy nothing. Also: the scroll
rect of DXGI_PRESENT_PARAMETERS; DXGI_PRESENT_TEST no longer puts a half-drawn buffer into the window; areas drawn while a window is minimized are not lost.
Kill switch NEUTRON_DXVK_COMPLETE_FRAME=0. Log "neutron-gateresolved: NEUTRON_DXVK_COMPLETE_FRAME".
Lab, software Vulkan, small WebView2 program, 22 steps (resize, maximize, drag, hover, popup, minimize, scroll, video, canvas), 2 runs per cell, steps with a wrong picture:
WebView2 154: 237 0, 0 | 256 11, 11 | 271 11, 7 | 272 + fix, switch off 10, 11 | fix 0, 0. WebView2 140: switch off 4, 10 | fix 0, 0. Worst: maximize, then one line of the page
changes = black page (256 and 271, 1 of 2 each); an opened popup did not show, a closed one brought the page of two presents ago back. Heals at the next full redraw or after the areas were drawn twice.
Test program build/tests/dxgi-dirty-rects: 272 fails 7 of 11 cases, fixed 0, switch off = 272 line by line.
Cost: none measured. Whole frames 1920x1080 through the bridge 0.40 ms before and after; WebView2 animation, scroll, video, canvas + WebGL 60 fps, CPU not higher (animation 41, 41 against 42, 43 % of a core; 2 runs each).
Not covered: D3D12 swap chains (dirty rects still ignored), the 32-bit DLLs (stock DXVK, no bridge hook, no copy-forward). Not tested: a real graphics card, any Adobe app, CapCut, Ableton Live.

### external: dxvk `0015-neutron-gdi-surface-dc.patch` + dxvk-stock `0006-neutron-gdi-surface-dc.patch` — the helper DC of a D3D11 GDI surface is deleted (owner, 12-23: Lightroom Classic 2026 ran out of GDI handles and crashed after 3 h 18 min) — lab gdi1 (12-23) — IN TEST 11.10-270
src/d3d11/d3d11_gdi.cpp (x64 d3d11 from dxvk, x86 d3d11 from dxvk-stock). D3D11GDISurface passed D3DKMTCreateDCFromMemory a DC from CreateCompatibleDC(nullptr) and never deleted it: one GDI handle per IDXGISurface1::GetDC surface, for the life of the process (65,536 at most). Eight slider drags in Lightroom: 74 -> 1021 memory DCs on 268, 84 -> 1015 on 256, 4 -> 4 with the fix (3/3). No kill switch.

### external: dxvk `0014-neutron-present-incomplete.patch` — retry the surface format query on VK_INCOMPLETE; present only an image that was acquired (238 regression pass, 12-01/12-02: Wine's d2d1 conformance test died now and then with an access violation reading 0x44 at d3d11.dll+0x4e485 on the presenting thread) — lab dcblit2 (12-02) — IN TEST 11.10-238
src/dxvk/dxvk_presenter.cpp/.h, src/d3d11/d3d11_swapchain.cpp (x64 d3d11/dxgi build). Mechanism (SOLID, code + log adjacency): +0x4e485 = D3D11SwapChain::PresentImage reading backBuffer->info() after Presenter::acquireNextImage; every crash follows "Presenter: Failed to query surface formats: VK_INCOMPLETE": the NVIDIA format count grew between the two-call query, DXVK treated the success code VK_INCOMPLETE as a failure, recreateSwapChain/softError passed it up, acquire returned it with no image and PresentImage (which rejects only < 0 and VK_NOT_READY) went on with a null back buffer. Windows: DXGI never presents an image it did not acquire; the Vulkan two-call pattern repeats the query while it returns VK_INCOMPLETE. Fix: getSupportedFormats repeats count + fill on VK_INCOMPLETE (up to 16 times, keeps the valid list) and trims to the filled count; PresentImage presents only on VK_SUCCESS / VK_SUBOPTIMAL_KHR with an image, anything else is a skipped frame (DXGI_STATUS_OCCLUDED). Kill switch NEUTRON_DXVK_PRESENT_INCOMPLETE=0. Log "NEUTRON_DXVK_PRESENT_INCOMPLETE = 1" once per process, retry/skip lines (1st-10th, every 1000th). Lab: the AV in 3 d2d1_test runs (dgm1, b4, b9); VK_INCOMPLETE 16-57 times per run in every arm; with 0014 4/4 to the end (retries logged, 0 VK_INCOMPLETE errors), kill 3/3 to the end (33-46 VK_INCOMPLETE each); GT Designer pixel-identical to 238 with the gate active; Photoshop/Premiere never reach this Presenter. Not covered: d3d9 (dxvk-stock) and dxvk-dxgi presenter copies; the driver-side count change.
build-external.sh: d3d11.dll marker gate += NEUTRON_DXVK_PRESENT_INCOMPLETE.

### patch 227b14 — `…z×227-b14-dwsysc.mypatch` (238 regression pass, 12-01: Wine's d2d1 conformance test died with an access violation reading address 0 inside dwrite.dll) — lab dcblit2 (12-02) — IN TEST 11.10-238
dlls/dwrite main.c, font.c, dwrite_private.h. UPSTREAM code (identical at the 11.10 tag; none of our dwrite patches touch it). Mechanism (SOLID, disassembly of shipped 238 + crash addresses): factory_get_system_collection reloads factory->system_collections[] after its compare-exchange (dwrite.dll+0x2a200) and calls QueryInterface through it (+0x2a20f); the slot is WEAK (the collection's last Release clears it), so when two threads build the collection at once the loser's QI can read NULL (crash) or a collection being freed; the unlocked fast path has the same window. Windows: GetSystemFontCollection hands out a reference the caller owns. Fix (same structure as our gdiinterop-lock / fontface_addref_if_alive): lookup and store under factory->cs, take a reference only on a collection still alive (fontcollection_addref_if_alive), QI on this thread's own reference, detach clears the slots under the same lock. Kill switch NEUTRON_DWRITE_SYSCOLL_LOCK=0 (upstream behavior). Log "neutron-gateresolved: NEUTRON_DWRITE_SYSCOLL_LOCK". Lab: the AV at +0x2a20f in 3 d2d1_test runs on 12-01 (fm3, fm5 with 227b13, am1 without); 12-02 fix 16/16 to the end, kill switch 0/12 deaths (the race did not reproduce that day: the fix rests on the mechanism). Not covered: the EUDC collection's CAS-winner path returns the factory's reference without an AddRef (upstream refcount bug, not seen in the lab).

### patch 227b13 — `…z×227-b13-d2dbrw.mypatch` (238 regression pass reg238b, 12-01: Wine's d2d1 conformance test died at ~17-30 s on 238, "Failed to create render target" then the glibc FUTEX_OWNER_DIED abort) — lab dcblit2 (12-01/12-02) — IN TEST 11.10-238
dlls/d2d1 device.c (on top of our d2d1 shader-cache patches). Mechanism (SOLID for the memory, INFERRED for the refcount): our d2d1 process shader cache compiles the shape shaders once and every ID2D1Device did AddRef/Release on the SAME ID3D10Blob objects from whatever thread created or released it; with Microsoft's d3dcompiler_47 (which `neutron prefix provision` installs natively) a cached blob's buffer was freed while still cached (lab blob diagnostic: shape_vs 0 bytes +0x960..+0x963 became a Wine heap free-list pointer), then DXVK "Shader hash validation failed" and every later render target failed. Wine's builtin d3dcompiler never showed it. Windows: d2d1's shaders are bytecode inside d2d1.dll's image, never reference counted per device or thread. Fix (same structure): the cache keeps the one reference it took at compile time; devices only borrow the blobs (the effect-shader cache already did). Kill switch NEUTRON_D2D_SHADER_BORROW=0 (238's per-device AddRef/Release). Log "neutron-gateresolved: NEUTRON_D2D_SHADER_BORROW". Lab (d2d1_test.exe, BAR cap + guard, one run at a time, prefix with Microsoft's d3dcompiler_47 native,builtin): before the fix 5/12 runs died (3 shader-hash), builtin-compiler prefix 5/5 to the end; with the fix + dwrite 227b14: 16/16 to the end, kill switch on the same build 4/13 died (2 shader-hash). i386 test 17124/67 == 238. Photoshop, Illustrator, GT Designer pixel-identical to 238; Premiere playback timing equal. Not covered: other d3dcompiler blob users outside this cache.

### patch 227b12 — `…z×227-b12-dcown` (fold238 smoke on 11.10-238, 12-01: CapCut 9.7 crashed on a second start, about 1 in 37 starts: access violation reading 0x8 in d3d11.dll D3D11CommonContext::CopyImage on the dcomp bridge's blit worker) — lab dcblit (12-01, from cc238's dump analysis) — IN TEST 11.10-238
dlls/dcomp device.c (on top of our dcomp bridge patches). Mechanism (SOLID, dump + source; timing INFERRED): blit_swapchain_to_hwnd read a chain back through the APP's device: SetMultithreadProtected(TRUE) on the app's device from the worker, then CopyResource + Map on the app's immediate context; an app call begun while the device was unprotected kept running unlocked while the worker emitted into the same context (two threads in EmitCs, null CS chunk). Windows: DWM composes from the chain's surface on its OWN device and never touches the app's context or protection. Fix (same structure): inside the app's Present the back buffer is copied on the GPU into one of 3 bridge-owned shared NT-handle textures + an ID3D11Fence Signal (no Map on the app's thread); the blit worker opens them on a bridge-owned D3D11 device per adapter and does the staging copy + Map there once the fence is done; never waits either way; patch-150 direct chains are copied while their window has child windows (Lightroom); D3D12 chains unchanged. Kill switch NEUTRON_DCOMP_OWN_DEVICE=0 (238's readback through the app's context). Logs "neutron-gateresolved: NEUTRON_DCOMP_OWN_DEVICE", "neutron-own-device: ...". Lab (11.10-238dc2): mtrace probe GetMultithreadProtected 0 -> 0 in 100/100 rounds and every chain read (kill switch 0 -> 1 in 100/100), app frames 2349/2342 vs 1981/1896 (kill); CapCut second starts 10/10 clean (238 rate 1/37: the fix rests on mechanism + probe); Photoshop, Premiere, Lightroom Classic, Illustrator screens identical to 238; Premiere 20 s playback 30.0 fps both arms (its D3D12 playback chain is not copied). Not covered: a direct chain whose window gets its first child and goes below without presenting again shows from its next Present; 3 shared textures + 1 staging per copied chain, one extra D3D11 device per copying process.

### patch 227b11 — `…z×227-b11-stktop` (lab barfix, 11-30: CapCut 9.7's second start fails in about a third of starts: the CapCut.exe exits within a second, no window, exit code 0) — lab ccstart (11-30) — IN TEST 11.10-238
ntdll unix virtual.c (upstream code, not a Neutron patch; on top of 227b04). Mechanism (SOLID, +relay trace + probes): CapCut's VESafeGuard.dll runs one time-seeded anti-debug check per start; one of them puts PAGE_GUARD on the page at its thread's StackBase and expects STATUS_GUARD_PAGE_VIOLATION, and "no exception" means "debugger found" -> NtTerminateProcess(-1). virtual_handle_fault tested is_inside_thread_stack() with `ptr <= end` (right for a stack pointer) so the first page ABOVE the stack counted as a stack page: Wine grew the stack into it and raised nothing. Windows raises the guard-page exception there. Fix: a page at or above StackBase is never a stack page for the guard-page decision. Kill NEUTRON_STACK_TOP_GUARD=0. Lab (11.10-236cs): guardtop.exe deterministic: fix raised at StackBase and +64 KiB, kill and 236bar "NO exception" at StackBase; sgload.exe (CapCut's own VESafeGuard.dll) killed 0/65 vs kill-arm 2/65 vs 236bar 7/65; CapCut second starts 6/6 clean (the kill arm was also 6/6 in that window: the CapCut-level A/B did not discriminate). Windows run of guardtop.exe not made yet.

### external: dxvk `0013-neutron-bar-budget.patch` — a bounded per-process share of mapped video memory when Resizable BAR is off (the owner, 11-30 5:13 PM: the whole screen froze and he had to hit reset; BAR1 is 256 MiB without ReBAR and the NVIDIA driver livelocks when it runs out) — lab barfix (11-30, on hang-1130's cause) — IN TEST 11.10-238
dxvk_memory.cpp / .h (x64 d3d11/dxgi build). Mechanism (SOLID, source + logs): without ReBAR the HOST_VISIBLE|DEVICE_LOCAL type is a 246 MiB heap that is not the largest device-local heap; DXVK puts per device a dedicated 8 MiB descriptor heap, constant/dynamic buffers and doubling 4..35 MiB chunks there, all persistently mapped; CapCut (~12 devices) took ~165 MiB, Premiere ~105, GT ~87, and several apps together exhausted it. Fix: small BAR detected as vkd3d-proton does; process share max(heap/16, 16 MiB) counted over every allocation of that type, plain allocations past it go to system memory (DXVK's existing fallback for a full heap), BAR pool chunks capped at 4 MiB. Log: one config line ("BAR_BUDGET: small BAR ..."), refusals (1st + every 1000th), per-device-release peak. Kill NEUTRON_DXVK_BAR_BUDGET=0; =<MiB> overrides the share. Lab (11.10-236bar, each run alone under gpu.lock + guard, 0 hits): CapCut BAR1 plateau 117 / 95 after project (kill 215-222), playback timing and CPU identical; Premiere share 55-56 (kill 105-110), D3D12 monitor timing identical; GT share 17 (kill 87); Wine d2d1 tests ran to the end, BAR1 45 after. CapCut early start deaths seen in both arms = a separate cause (227b11). Not covered: vkd3d-proton descriptor heaps, x86 dxvk-stock DLLs.
build-external.sh: d3d11.dll marker gate += NEUTRON_DXVK_BAR_BUDGET.

### external: dxvk `0012-neutron-shared-clear-flush.patch` — a clear on a shared image is submitted with the flush and before a keyed-mutex release (the owner's Windows shr9c step C1: a cleared-only shared texture reads as the clear color on another device; Neutron read zeros) — lab dxclr (11-30, on gtshare's finding) — IN TEST 11.10-238
DxvkContext::clearRenderTarget defers clears; prepareSharedImages flushed deferred clears only for images in m_nonDefaultLayoutImages, and a shared image lives in GENERAL (its default layout), so its clear stayed pending past the submit; ReleaseSync saw an idle image and did not flush. Fix: every pending clear on a shared image (info().shared) is flushed at submit; ReleaseSync submits pending work first. Kill NEUTRON_D3D11_SHARED_CLEAR_FLUSH=0. Lab (11.10-236dc, probe dxc.exe n=2 per arm): 2nd D3D11 device, D3D9Ex, keyed mutex, NT handle all the clear color (kill/236: 00000000); shr9c C1 = Windows; vMix GT title = 236gs; Premiere playback + NVENC export = 236. Not covered: x86 d3d11 (dxvk-stock, same upstream code). The lab's own regression pass was incomplete (11.10-238's regression pass covers it).
build-external.sh: d3d11.dll marker gate += NEUTRON_D3D11_SHARED_CLEAR_FLUSH.

### external: vkd3d-proton `0007-neutron-compute-only-feature-levels.patch` — D3D12CreateDevice accepts D3D_FEATURE_LEVEL_1_0_CORE / 1_0_GENERIC (neutron-wine#14, reporter's words: "In Photoshop, AI selection (the on-device tools such as Select Subject / Remove Background) does nothing: you click, and nothing happens.") — lab i14 (12-19) — IN 11.10-265 (r265, LOCAL test build, unpublished)
libs/vkd3d/vkd3d_main.c (x64 d3d12core.dll; the i386 d3d12core is the unmodified v3.0.1 build). Mechanism (SOLID, log counts + probe): Photoshop 2027's Sensei on-device engine (ONNX Runtime + DirectML EP, "Using backend - DML GPU") calls D3D12CreateDevice with MinimumFeatureLevel 1_0_CORE (0x1000); vkd3d_create_device() rejected every minimum below 11_0 with E_INVALIDARG ("Invalid feature level 0x1000"), Sensei logged "Failed to create D3D12 device" and Select Subject / Remove Background failed, on NVIDIA as well as AMD (Sensei uses DML on NVIDIA too). Windows: 1_0_CORE and 1_0_GENERIC are valid minimum levels and a GPU meets them. Fix: both pass the argument check (d3d12_device_create still compares against the device's maximum); other levels unchanged. Not changed (Windows parity, WARN only): E_NOINTERFACE for ID3D12InfoQueue on the device (debug layer only on Windows), ID3D12Heap/ID3D12Resource on pipeline states, ID3D11Texture2D on a resource. Kill switch NEUTRON_VKD3D_FL_1_0_CORE=0 (build-external.sh d3d12core marker). Lab (264 + this d3d12core, PS 2027, RTX 5070, JSX on a generated image): fix 4/4 Select Subject 238187 px (truth 237376), Remove Background mask 238187 px, 0/0 errors; kill switch 2/2 + stock 1/1: no selection, "Couldn't find background to remove.", 6+6 errors each. Credit: reported by the neutron-wine#14 reporter, Willian Zanella (willzmkv), whose PR #15 carried a 1_0_CORE-only version of the check change (no kill switch).

### external: vkd3d-proton `0008-neutron-present-log-opt-in.patch` — the per-present `vkd3d-presentlog` line is opt-in (GitHub Neutron#82, reporter's words: "For some reason video playback is too wacky and audio is lagging a lot"; their log is one QUEUEPRESENT line per frame) — lab i82 (12-20) — IN 11.10-267 (r267, LOCAL test build, unpublished)
libs/vkd3d/swapchain.c (x64 d3d12core.dll). 0001 shipped a debugging ERR right after vkQueuePresentKHR, ungated and inside the vkd3d queue lock: Premiere 2026's DirectX Program monitor presents at the display rate, so every Premiere 2026 log grew ~61 lines/s (97% of its lines during playback). Now off unless NEUTRON_VKD3D_PRESENT_LOG=1, and written after vkd3d_queue_release(). Lab A/B (Premiere 2026, 1/4 + Full, 25 s, position sampled every 100 ms): real time in every completed arm with and without the line (file, --console pipe, /dev/null, 24 and 4 CPUs); Premiere CPU 0.51-0.57 vs 0.53-0.57 cores: no measurable playback cost, removed as a debug line. One gated session of 4 froze 6.6 s into playback (0 of 14 other sessions), unexplained. Not covered: a CPU-starved machine (the reporter's), i386 d3d12core (unmodified v3.0.1).
build-external.sh: d3d12core.dll marker gate += NEUTRON_VKD3D_PRESENT_LOG.

### external: dxvk-stock `0003-neutron-d3d9-shared-open.patch` — D3D9 opens D3D11 shared textures, keeps an opened texture's contents, refuses non-RT GetRenderTargetData sources (lab, vMix 29: every GT title input is black in Preview and Program) — lab gtshare (11-30) — IN TEST 11.10-238
vMix opens GT's D3D11 shared texture in D3D9Ex (the documented DXGI <-> D3D9Ex sharing). DXVK's d3d9 ValidateSharedTexture accepted only the D3D9 descriptor (our d3d11 writes the D3D11 one: "Invalid size: 104 or version: 4" -> E_INVALIDARG), and an accepted open was cleared to zero by InitTexture (also blanked D3D9 -> D3D9 opens). Windows (shr9/shr9c on the owner's box): opens as A8R8G8B8 RT / usage 0 / CreateRenderTarget with the D3D11 pixels; X8R8G8B8, other size, keyed mutex -> E_INVALIDARG; opening never changes contents; GetRenderTargetData of a non-RT DEFAULT-pool source -> D3DERR_INVALIDCALL. Fix: the D3D11 descriptor accepted under exactly those rules; imported images not initialized; GetRenderTargetData source check. Kill switches NEUTRON_D3D9_SHARED_OPEN=0 (parts 1-2), NEUTRON_D3D9_RTD_SOURCE_CHECK=0 (part 3). Lab (11.10-236gs, x64 + x86 d3d9): shr9 fix n=2 identical / kill n=2 identical; vMix GT title input on Program (kill: black + the old log line). Named differences from Windows: A8B8G8R8 format support (driver caps); a cleared-only texture (fixed by dxvk 0012).
build-external.sh: both d3d9.dll marker gates += NEUTRON_D3D9_SHARED_OPEN, NEUTRON_D3D9_RTD_SOURCE_CHECK.

### patches 227b07..b10 — `…z×227-b07-blurwn`, `…-b08-affint`, `…-b09-blurgd`, `…-b10-fltint` (vMix GT titles: blur / shadow edges and extents vs the owner's Windows probe runs d2dblur2 / d2dblurpx / probe70) — lab d2dblur (11-30) — IN TEST 11.10-238
d2d1 device.c / d2d1_private.h (on top of 227b05 + b06; the four apply in this order, -F0, and reproduce lab d2dblur's built tree). b07 (d2d1-blur-windows): Gaussian Blur + Shadow use Windows' measured kernel window per sigma and optimization mode (and GetImageLocalBounds the same span) instead of ceil(3 sigma); kill NEUTRON_D2D_BLUR_WINDOWS=0 (whole model off = 227b05's rule). b08 (d2d1-affine-exact-translate): a 2D affine transform that moves the image by whole pixels keeps its bounds exact (no +0.5 px sampling footprint; fractional moves keep it), per d2dblurpx3; kill NEUTRON_D2D_AFFINE_EXACT_TRANSLATE=0. b09 (d2d1-blur-grid): Gaussian Blur / Shadow downscale grid as Windows lays it out (phase k/4, rect mapping, k <= 20; before, right/bottom edges and translated inputs were off by 1-7 px for fractional k), per probe70; kill NEUTRON_D2D_BLUR_GRID=0. b10 (d2d1-float-intermediates): effect intermediates in the precision Windows picks (effect PRECISION, else context, else the highest input format: 32f / 16f / 16unorm / 8-bit), Set/GetRenderingControls store and return (default "unknown, 1024x1024" = Windows); kill NEUTRON_D2D_FLOAT_INTERMEDIATES=0. Lab (11.10-236bl3, probes n=2 identical, every kill arm byte-identical to the build before it): d2dblur2 510/510 rows == Windows (227b05: 128), d2dbounds 0 lines differ, probe70 bounds 1038/1038, dot extents 0/95 -> 77/95; GT Double Down pixel-identical across runs; Premiere / Illustrator pixel-identical to the previous build; BAR1 48 MiB before and after on all 15 guarded runs. Imperfect (named): in the 8-bit regime Windows' last pass writes straight into a float target (ours draws the 8-bit intermediate); sigma 20 speed / sigma 50 extents of a 1 px dot (Windows' downscale tap misses it); mixed-precision inputs follow the docs, not a probe.

### patch 227b06 — `…z×227-b06-gtlive` (lab gttd, 11-30: in GT Title Designer a template's text shows only its outline; "DESCRIPTION" (fill only) is missing, unlike the template's own Windows-made thumbnail) — lab gtfill (11-30) — IN TEST 11.10-238
d2d1 geometry.c / d2d1_private.h (on top of 227b05). Mechanism (SOLID, trace + probe tfill): GT creates the transformed geometry while its source path is still OPEN and closes the sink afterwards; d2d_transformed_geometry_init copied the source's fill + outline by value at creation, the fill of an open path is empty, so the fill stayed empty forever (the outline, built per EndFigure, was complete). Windows: a transformed geometry references its source. Fix: a transformed geometry over a not-yet-closed path stays bound to it; at draw time its outline is re-copied and, once the source is closed, its fill resolved; sources closed first take the old path unchanged. Kill NEUTRON_D2D_TRANSFORMED_FILL=0. Lab (11.10-236gf): probe tfill 8 cases all filled 2/2 (236gt: 5 empty), kill 2/2 = 236gt; GT "The Classic Blue" text filled like the thumbnail 2/2, kill 1/1 outline only; d2d1 tests 0 new failures; Premiere / Illustrator / Cavalry start = 236 (n=1).

### patch 227b05 — `…z×227-b05-gteff` (lab laa2, 11-30: vMix 29's GT Title Designer stops at start with "Object reference not set to an instance of an object. Source: Splash") — lab gttd (11-30) — IN TEST 11.10-238
d2d1 device.c / effect.c / brush.c / d2d1_private.h. Mechanism (SOLID, stack harness): GT's start builds effect thumbnails; ID2D1DeviceContext::GetImageLocalBounds knew only bitmaps (E_NOTIMPL, rect untouched for an effect image) -> GT created no surface -> NullReferenceException; behind it CreateGradientStopCollection (1.1) was an E_NOTIMPL stub and CLSID_D2D13DTransform was not registered (D2DERR_EFFECT_IS_NOT_REGISTERED). Fix, each with a kill switch: GetImageLocalBounds for effect graphs (blur/shadow growth, affine/3D bounding box on the pixel grid aligned to the owner's Windows d2dbounds run, crop on whole pixels, composite = union, no-input effect -> D2DERR_INVALID_GRAPH_CONFIGURATION) NEUTRON_D2D_EFFECT_BOUNDS=0; Shadow + Composite rendered NEUTRON_D2D_SHADOW_COMPOSITE=0; CreateGradientStopCollection 1.1 on ID2D1GradientStopCollection1 NEUTRON_D2D_GRADIENT1=0; 3D Transform registered + rendered NEUTRON_D2D_3DTRANSFORM=0. Lab (11.10-236gt): GT main window 3/3 (236ff/236: Splash NullRef 4/4 + 1/1); each kill switch brings its own failure back; Wine d2d1 tests 17153, 0 real failures (todo_wine crop/affine bounds now pass); d2dbounds 54/84 lines == Windows (the soft-border blur rows are 227b07-b09's).

### external: nvcuda `0006-neutron-d3d11-interop-twin-mips.patch` — D3D11 interop shared twin for mipmapped textures (CapCut 9.7 export = solid green video), and unregister frees what registration made — lab ccgreen (11-30, on capexp's finding) + fold238 (leak, 12-01) — IN TEST 11.10-238
CapCut's exporter registers its frame planes (1920x1080 R8_UNORM + 960x540 R8G8_UNORM, SRV|RT, GENERATE_MIPS, full mip chain, not shared) with cuGraphicsD3D11RegisterResource; 0005's twin refused mip chains, registration failed every frame (1510 per export) and every frame encoded as Y=U=V=0. Windows: CUDA takes any Texture2D of the device, mipmapped ones included. Fix: the twin carries the whole mip chain, CUDA imports it as a mipmapped array of the texture's level count; cuGraphicsResourceGetMappedMipmappedArray answers for our resources. Lab ccgreen (11.10-236cc): CapCut H.264 + HEVC export real picture 2/2 (PSNR 33.6 dB all frames vs green 4.1, 42 registrations, 0 failures), kill 1/1 green = 236; Premiere NVENC export / AE start / Resolve H.265 = 236. Fold 238 (the leak hang-1130/CAUSE.md named, SOLID): unregister never destroyed the mipmapped array mapped from the external memory (CUDA requires cuMipmappedArrayDestroy) and registration never closed the NT handle CreateSharedHandle returned, so every register/unregister cycle kept the twin's memory: probe cuileak.exe (team/fold238/probe), 120 cycles, each run alone under gpu.lock + BAR1 guard: 237 nvcuda and the kill arm -496 MiB (4 MiB/cycle, one-level plane), fix +2 MiB / +0 MiB (one-level / mip chain = flat); the array destroy alone made no measurable difference (the handle held the memory). Kill switch NEUTRON_CUDA_D3D11_TWIN_MIPS=0 (mip chains refused again, both leaks back = 237). build-external.sh: nvcuda marker gate += NEUTRON_CUDA_D3D11_TWIN_MIPS.

### patch 227b04 — `…z×227-b04-wowva` (lab vffm, 11-30: vMix 29's FFMPEG recording page fails at 4K with x264 / ProRes, "Failed to allocate packet"; vMix runs those codecs in its 32-bit Large-Address-Aware ffmpeg2.exe) — labs laa + laa2 + laa3 (11-30) — IN TEST 11.10-238
ntdll unix virtual.c / thread.c / loader.c / unix_private.h + loader/preloader.c (i386 code paths only; 64-bit processes untouched except part 1's retry). Mechanism (SOLID, maps + probes): our old-style WoW64 runs a 32-bit program in a 32-bit Linux process, so Wine's own host mappings share its 4 GB: per thread a 1 MB "64-bit stack" that on i386 only holds the ~0.7 KB WoW64 CPU area, glibc's per-thread malloc arenas (1 MB each, up to 2 x CPUs), and the host libs at the kernel's top-down mmap_base, which cuts the high 2 GB in two and leaves a 124 MB block only Windows allocations reach; VirtualQuery reads everything outside Wine's reserved areas as MEM_RESERVE (Windows: FREE); map_view's "clearing native views" retry searched (nil)-(nil) and failed at once. Windows (owner's laprobe runs): largest free 2045 MB at 7ffe5000, 4071 MB reservable, 29 x 135 MB blocks with 24 threads; 236: 1653 MB, 4060 MB, 27. Fix, five parts, each with its kill switch: NEUTRON_VIRTUAL_RETRY_FIX=0 (retry over the first pass's range, no-upper-limit case only), NEUTRON_WOW64_CPU_STACK=0 (the i386 WoW64 CPU stack reserved at the asked 256 KB = Windows' size, not 1 MB), NEUTRON_WOW64_UNIX_ARENAS=0 (32-bit host processes cap glibc arenas at 8 unless MALLOC_ARENA_MAX is set), NEUTRON_WOW64_HIGH_FREE=0 (VirtualQuery: space no host mapping covers reads MEM_FREE; PROCMAP_QUERY ioctl, maps-read fallback), NEUTRON_WOW64_LAYOUT=0 (the i386 preloader is exec'd with ADDR_COMPAT_LAYOUT so host libs pack low and the high block is whole; the preloader moves vvar/vdso out of Wine's low area and clears the flag, children do not inherit). Lab (runtime 11.10-236lc): probes vs Windows: largest free 2041-2043 MB at 80000000, 4064-4065 reservable, 28 + 2 x 33 MB blocks (n=2); QPC 68 ns / syscall 427 ns = 236; VirtualQuery high 0.52 us (236 0.27); ffmpeg2 4K ProRes 24 threads + auto 2/2 (236 0/2, LAYOUT=0 0/2), x264 27 threads 2/2 (236 0/2); vMix FFMPEG page 4K ProRes in a signed-in copy: 300 frames, decode clean (236: failed after 21 frames); every kill switch reverts its part; Wine ntdll/kernel32 virtual + wow64 tests: no new failure lines; Premiere / Photoshop / After Effects / Illustrator / vMix MP4+AVI+FFMPEG / Resolve H.264 / VEGAS start / Mud Hut LrC install / fresh provision = 236 (n=1 per arm). Imperfect (named): x264 at 28+ threads and the 29th 135 MB block need more than a 32-bit host process has (host kernel stacks, PE area): only new-style WoW64 (a 64-bit host process) closes that, not before beta 2; a 24-CPU box's x264 4K auto (36 threads) still fails, INFERRED on Windows too (needs > 4071 MB).

### patch 227b03 — `…z×227-b03-trkbar` (lab vmix3, 11-30: vMix 29's "Codec Quality" dialog shows the trackbar's channel and ticks but no thumb (1.18:1 against the dialog); the owner: "It should be filled light like windows" / "Looks good") — lab trkbar (11-30) — IN TEST 11.10-237
comctl32 trackbar.c. Mechanism: under the Neutron theme (ThemeActive=0, dark classic palette: face 43, edges 16..60) every trackbar takes the classic path and this Wine's DrawEdge is flat: the thumb is a BTNFACE face in a BTNSHADOW ring on the parent's dark brush, best thumb pixel 1.18:1 (not a regression: 225 / 231 / 236 pixel-identical). Windows (owner's Windows 11 26200, trkprobe): classic thumb f0f0f0 with white/gray edges (16.67:1 on a dark brush), themed thumb accent 0078d7; a trackbar is always readable. Fix (the 2026-11-03 user32 check-box rule applied to the trackbar): only when the palette's 3D edges are all < 3:1 against its face AND neither face nor any edge reaches 3:1 against the background read back from the DC: channel + ticks one mid color (between WINDOW and WINDOWTEXT; GrayText disabled), thumb LIGHT like Windows' (f0f0f0 face, a0a0a0 ring; cccccc disabled or dragged). Shapes, sizes, positions unchanged; themed trackbars and readable palettes draw exactly as before. Kill NEUTRON_TRACKBAR_READABLE=0. Imperfect (named): flat, not Windows' bevel; not the themed accent blue; v5 vs v6 and DPI geometry deltas vs Windows measured but not changed; 1-px outline does not scale with DPI.
Lab (runtime 11.10-236tb = 236 + comctl32.dll / comctl32_v6.dll x 64/32; 236tbv = 236v3 + the same): trkprobe in a copy of the owner's signed-in vMix prefix, x64 + x86, 168 + 96 dpi, fix vs kill n=2 each: fix thumb f0f0f0, 14.63:1 dark brush / 12.42 face brush / 10.38 disabled; kill 1.18 (== stock 236); Windows' default palette fix == kill pixel-identical n=2; vMix Codec Quality fix 12.42 vs kill 1.28 n=1 each; Wine trackbar tests 1158, 0 failures on 236, fix and kill.

### patch 227b02 — `…z×227-b02-wmwrite` (vmixrec, 11-30: vMix 29 Recording Setup -> FFMPEG (any format) -> Record: "vMix Error: The method or operation is not implemented", no file; the owner: "Yes build it now") — labs vffm + vffm2 (11-30) — IN TEST 11.10-237
wmvcore Makefile.in / wmvcore_main.c / wmvcore_private.h / writer.c / NEW profile.c (+ tests) (on top of 227a93). Mechanism (trace + vMix64.exe IL): vMix builds an EMPTY Windows Media profile (IWMProfileManager::CreateEmptyProfile = E_NOTIMPL in Wine), adds one uncompressed video + one PCM stream, gives the writer its own IWMWriterSink, pushes samples with WriteStreamSample and pipes the ASF data units into its bundled ffmpeg (which encodes); it never calls EndWriting (releases the writer). Fix: IWMProfile3 + IWMStreamConfig / IWMMediaProps objects; writer INSSBuffer, SetProfile, inputs, sinks, BeginWriting, AllocateSample, WriteStreamSample / WriteSample (uncompressed only), Flush, EndWriting, end of writing on the last Release; ASF header + packets to the sinks. Windows (wmffprobe v2 on the owner's Windows 11 26200; the same probe under Wine: every HRESULT, default type, stream number and count identical): default types (video 320x240 RGB24 15 fps, audio PCM 44100 stereo 16-bit), stream numbers 1, 2, AddStream copies, AllocateSample before BeginWriting NS_E_INVALID_REQUEST, 64000-byte packets, 5006-byte header with Windows' object set, header at BeginWriting and twice at the end, also on Release without EndWriting, then OnEndWriting. Kill NEUTRON_WM_WRITER=0 (old E_NOTIMPL). Not mirrored (named): Windows' time-ordered interleaving hold-back, PCM cut into 3104-byte objects, header bitrate overheads, GetWriterTime; encoders / codec lists / profile XML / file + network sinks / qasf WM ASF Writer not covered (WMV page). Not fixed here: 4K MP4 x264 and ProRes fail inside vMix's 32-bit ffmpeg2.exe (address space; same without this patch; open).
Lab (runtime 11.10-236ff = 236v3 + wmvcore.dll x 64/32; copies of the owner's signed-in vMix, no CPU pin): MPEG-2 .ts 4K 10 s n=2 (one on the build before the Windows alignment) + 60 s n=1 (1798 frames + mp2), MP4 x264 1080p n=2, VC-3 MOV 1080p n=1: ffprobe + full decode rc 0 each; kill n=1 = the old error, no file; MP4 page + AVI page still record n=1 each. Wine tests wmvcore 37527, 0 failures (base: only the 2 new CreateEmptyProfile checks fail).

### patch 227b01 — `…z×227-b01-avicodl` (lab vavi2/vmix3, 11-30: the settings (gear) button next to "Codec" on vMix 29's AVI recording page does nothing; the owner on vMix recording: "Fix it") — lab vmix3 (11-30) — IN TEST 11.10-237
include/axextend.idl + qcap avico.c (+ tests) (on top of 227a99). Mechanism: vMix asks the AVI Compressor for IAMVfwCompressDialogs; Wine only forward-declared it -> E_NOINTERFACE, vMix gives up silently. Windows (documented): the AVI Compressor implements it: ShowDialog -> ICM_CONFIGURE / ICM_ABOUT (or the query forms), Get/SetState -> ICM_GETSTATE / ICM_SETSTATE, SendDriverMessage -> ICSendMessage. Fix: the interface declared and implemented on the filter's lifetime driver handle (a setting made through it is what the next run compresses with); Config / SetState VFW_E_NOT_STOPPED while paused or running. Kill NEUTRON_AVICO_DIALOGS=0. Imperfect (named): the vMix Video Codec itself has NO settings dialog (driver answers ICERR_UNSUPPORTED -> E_FAIL, button still shows nothing for that codec, INFERRED the same on Windows); IAMVideoCompression still missing; HRESULTs from the documented contract, no Windows probe. Lab (runtime 11.10-236v3 = 236va + qcap.dll; stand-in VfW codec registered as vidc.VMX1 in a copy of his vMix): fix 2/2 dialog opens owned by Recording Setup, setting persists into the next take (300/301 frames at the new level); kill n=1 no dialog, old level. Wine qcap tests: avico 286 0 failures (21 new checks), others = base.

### patches 227a97 — `…z×227-a97-avimux`, 227a98 — `…z×227-a98-fwistrm`, 227a99 — `…z×227-a99-avicobg` (vmixrec, 11-29: vMix 29 AVI recording (its default "vMix Video Codec") -> "Attempted to read or write protected memory" in ConnectDirect, no file; the owner: "Fix it") — labs vavi + vavi2 (11-30) — IN TEST 11.10-237
a97 qcap avimux.c (+ tests): the AVI Mux reconnects its own inputs; strmbase's disconnect released the pin's allocator, which the mux made only at pin creation -> IMemAllocator_AddRef(NULL) (c0000005 in ConnectDirect); PCM audio input E_NOTIMPL (0x80040217); SetOutputCompatibilityIndex / SetMasterStream stubs (0x80004001) and only INTERLEAVE_FULL started; two streams wrote unserialized; 32-bit offsets in one RIFF chunk; state not reset between takes. Windows: the owner's report (AVI records there) + Wine's own test (the mux pauses/runs in its default mode, 8 todo_wine marks now passing). Fix: allocator made when missing (as the base input pin), a new input pin only when none is free (kill NEUTRON_AVIMUX_RECONNECT=0); 'auds' audio streams (kill NEUTRON_AVIMUX_AUDIO=0); NONE / CAPTURE / NONE_BUFFERED write in arrival order under one lock, compatibility index + master stream kept, per-run reset (kill NEUTRON_AVIMUX_MODES=0); 64-bit offsets + OpenDML 'RIFF AVIX' chunks before 1 GB with super indexes (kill NEUTRON_AVIMUX_OPENDML=0). Imperfect: OpenDML/audio header values from the spec, not a Windows byte compare; master-stream rate adjustment absent; INTERLEAVE_FULL with audio not run; super index 2000 entries (~9 h at 16 MB/s).
a98 qcap filewriter.c (+ tests): the mux writes through IStream of the pin it feeds; Wine's File Writer pin had none -> Pause E_NOINTERFACE, 0-byte file, vMix would not close. Windows: the File Writer input pin exposes IStream (documented). Fix: IStream on the pin (Write/Seek/SetSize/Stat/Commit; Read refused); file kept open while a stream reference is held. Kill NEUTRON_FILEWRITER_ISTREAM=0.
a99 qcap avico.c: ICM_COMPRESS without ICM_COMPRESS_BEGIN -> the vMix codec returned 5-byte frames (2 MB unplayable file). Windows: the VfW contract (FRAMES_INFO + BEGIN before ICCompress). Fix: init_stream sends FRAMES_INFO + BEGIN with the driver's default quality; chunk-id pointer passed. Kill NEUTRON_AVICO_BEGIN=0.
Lab (runtime 11.10-236va = 236vx + qcap.dll; copies of the owner's signed-in vMix 29, AVI page, vMix Video Codec, API start/stop): fix 4/4 10 s takes 163-166 MB (vmix 3840x2160 301-306 frames + pcm_s16le, full decode rc 0) + one 85 s take 1.39 GB across RIFF AVI + AVIX, decode + seek clean; kill arms n=1 each = the old failure (RECONNECT access violation, AUDIO 0x80040217, MODES 0x80004001, ISTREAM 0-byte + hang, BEGIN 5-byte frames); OPENDML=0 not run. Wine qcap tests 64-bit: avimux 266 / filewriter 216 / avico 263, 0 failures; others = base.

### patch 227a96 — `…z×227-a96-mfpar` (Windows parity, found by vcol2; the owner's standing rule "Windows parity is reason enough") — lab mfpar (11-30) — IN TEST 11.10-237
winegstreamer video_encoder.c / nvenc_encoder.c / wg_transform.c / unixlib.h (on top of 227a95; struct wg_transform_attrs grows by one UINT32: PE and unix side from the same build). 1) H.264 profile, both H.264 encoder MFTs. Windows (owner's box, profprobe sweep of MF_MT_MPEG2_PROFILE on the output type + colprobe/colprobe2): unset -> Main (77, constraint 0x40); 66 -> 66 0xc0; 77; 100 -> 100 0x00; 256 -> 66 0xc0; 257 -> 100 0x0c; 110 -> NVIDIA High, Microsoft MF_E_INVALIDTYPE; 88 / 244 refused (NVIDIA MF_E_UNSUPPORTED_D3D_TYPE, Microsoft MF_E_INVALIDTYPE). Ours: High always (software never saw the profile), no refusals. Fix: the refusals in SetOutputType; NVENC mapping (unset -> Main, 256 -> Baseline, 110 -> High, 257 -> Constrained High); software MFT passes the profile in wg_transform_attrs.enc_h264_profile to the element caps, 257 = High + B-frames off + constraint_set4/5 ORed into the SPS. Kill NEUTRON_MF_NVENC_H264_PROFILE=0 (NVIDIA + NVENC fallback) and NEUTRON_MF_H264_SW_PROFILE=0 (software). 2) HEVCVideoExtensionEncoder (software) reports NO MF_MT_MPEG_SEQUENCE_HEADER on Windows (MF_E_ATTRIBUTENOTFOUND, probe57); ours probed a throwaway encode for it -> now none (parameter sets inline in the first sample, as before). Kill NEUTRON_MF_HEVC_SEQHDR_PARITY=0 (NEUTRON_MF_HEVC_PARITY=0 also keeps it). Each switch prints one winediag line. Imperfect: unswept profile values = encoder's choice; Constrained High conformance INFERRED; nvh264enc fallback (NEUTRON_MF_NVENC=0) ignores the profile.
Lab (runtime 11.10-236mp = 236vc + winegstreamer.dll/.so x 64/32): profprobe vs Windows 18/18 n=2 (236vc 5/18); colprobe 20/20, colprobe2 227/227 n=2; both kills == 236vc, each alone reverts only its MFT n=1; hvencw seqhdr absent; Wine tests: transform = base list, others 0 (one mf.c:7013 SAR flake in 1 of 3 runs under load, reruns 0); Resolve H.264 Deliver Main 38.0 dB (n=1 final + n=2 earlier build), H.265 software MFT x265enc/nvh265enc n=2 each; vMix MP4 HW on/off Main/Main n=1, kill mk1 High/Main.

### patch 227a95 — `…z×227-a95-encvui` (vmixrec, 11-29: vMix MP4s from the NVIDIA H.264 MFT carry no colour description, from the software MFT BT.709 limited; same pixels, players show red 232 instead of 253; the owner: "Fix it") — lab vcol (11-30) — IN TEST 11.10-237
winegstreamer gst_private.h / nvenc_encoder.c / video_encoder.c (on top of 227a89 mfenc + 227a94). Mechanism: the four MF video encoder MFTs wrote their backend's default video_signal_type and ignored the types' colour attributes. Windows (owner's box, colprobe 20 cases + colprobe2 227 cases): NVIDIA H.264 MFT reads the OUTPUT type, signal type when MF_MT_VIDEO_NOMINAL_RANGE is set (vf 5, full = 0-255), colour description mapped (none when all map to 0); NVIDIA HEVC MFT: from either type, vf 0, full 0, BT.2020 PQ 9/16/9, HLG 9/0/9; Microsoft H264 Encoder MFT: only for 0-255 (vf 5, full 1, no colour description); HEVCVideoExtensionEncoder: 0-255 -> vf 5 full 1 + colour description when primaries/transfer given (matrix 2); type checks (range mismatch MF_E_INVALIDMEDIATYPE, 48-208 / 64-127 refused). Fix: video_encoder_get_vui() = those rules; NVENC VUI parameters; on the GStreamer path (x264enc/x265enc cannot omit the signal type) the SPS video_signal_type is rewritten PE-side (sequence header + each sample up to its first slice, emulation prevention redone; an SPS not understood stays). Kill NEUTRON_MF_ENC_VUI=0. Imperfect: Windows configures, we edit the SPS for software MFTs; conflicting-type and out-of-table values unmeasured; AMD/Intel MFTs untouched.
Lab (runtime 11.10-236vc = 236vx + winegstreamer.dll x 64/32): colprobe 4/20 -> 20/20, colprobe2 27/227 -> 227/227, n=2 each; kill arm == 236vx n=1; SPS rewriter natively under ASan/UBSan 102 rewrites, only the signal type changed, decoded frames identical; Wine tests mf transform 26 failures = base list, mf/topology/mfplat/mfreadwrite 0; vMix MP4 HW on/off n=1 clean (no signal type, as Windows for untagged types); Resolve H.264 + H.265 Deliver n=1 each, clean, 38.0 dB.

### patches 227a92 — `…z×227-a92-mfstart`, 227a93 — `…z×227-a93-wmcodec`, 227a94 — `…z×227-a94-sinkwr` (reg236c / the owner, 11-29: vMix 29 cannot record, MP4 "vMix Error: Exception from HRESULT: 0xC00D36E3", Recording gear "Unable to cast COM object ... IWMCodecInfo3"; the owner: "Fix it") — lab vmixrec (11-29) — IN TEST 11.10-237
a92 mfplat main.c (+ tests): vMix64.exe calls MFStartup(0x2, 0) first; Wine accepted only 0x10070 / 0x20070 and returned MF_E_BAD_STARTUP_VERSION. Windows (owner's Windows 11 26200, probe vmixrec/probe/wmprobe.exe): S_OK for every version whose HIGH word is 0..2, any low word, any flags; 0xC00D36E3 above. Fix: compare the high word against 2. Kill NEUTRON_MF_STARTUP_VERSION=0.
a93 wmvcore wmvcore_main.c (+ tests): vMix's Recording Setup casts the profile manager to IWMCodecInfo3 while loading; E_NOINTERFACE threw in the form's Load handler, the form stayed half filled. Windows (same probe): the profile manager answers IWMCodecInfo / 2 / 3 (7 video, 4 audio codecs; past-the-end E_INVALIDARG; unknown setting NS_E_UNSUPPORTED_PROPERTY). Fix: the three interfaces with EMPTY lists (Wine has no WM encoders) and Windows' HRESULTs for every index. Kill NEUTRON_WM_CODECINFO3=0. Imperfect: no WMV/WMA encoders, vMix's WMV pages cannot record.
a94 mfreadwrite writer.c + winegstreamer media_sink.c / mfplat.c / wg_muxer.c + mfplat main.c (+ tests): the sink writer never called its encoder ("FIXME: call the encoder"), Finalize was E_NOTIMPL, asynchronous (hardware) MFTs stayed locked; the MPEG-4 media sink never sent MEStreamSinkRequestSample, PlaceMarker E_NOTIMPL, leaked the finalize result; AAC without MF_MT_USER_DATA became MPEG-1 audio; the HEAACWAVEINFO tail was dropped (empty audio track); mp4mux blocked the single pushing thread (deadlock with 2 streams); file IMFByteStream::Close was a stub. Fix mirrors Windows' sink writer (documented contract; vMix's report is the known-good): converter -> encoder -> stream queue, sync + async MFTs (unlock, NeedInput/HaveOutput/DrainComplete), WriteSample throttles on an async backlog (4), Finalize drains, waits, places markers, Begin/EndFinalize, OnFinalize; every wait capped at 30 s. Kill NEUTRON_MF_SINK_WRITER=0 (all five files). Imperfect: Finalize with a callback runs on the caller's thread; MF_SINK_WRITER_DISABLE_THROTTLING not read; converter in front of an ASYNC encoder not run in the lab.
Lab (runtime 11.10-236vx = 236 + mfplat, wmvcore, mfreadwrite, winegstreamer x 64/32; copies of the owner's signed-in vMix 29): MP4 10 s takes, hardware encoder on and off, fix 4/4 each (ffprobe h264 High 3840x2160 + aac LC, full decode rc 0); kill arms n=1 each = the old failure of that part (k1 0 B / "Please Wait", k2 0xC00D36E3, k3 IWMCodecInfo3 error + 0xC00D5212). Lab tool t/sinkw.exe (vMix's MF calls): software 5/5, NVENC async 6/6. Wine tests 64-bit: mfplat = base's 2 failures, wmvcore 0/37005, mfreadwrite 0/2897 with 3 todo_wine marks removed. Resolve H.264 Deliver + CapCut start n=1 each, clean.

### patch 227a91 — `…z×227-a91-topmost` (lab rsdlg, 11-29: DaVinci Resolve 21.2's "Change Project Frame Rate?" box goes behind the main window when the main window is clicked; the owner on folding: "Yeah fold it in and run the regression pass") — lab topmost (11-29) — IN TEST 11.10-236
winewayland window.c / waylanddrv.h / wayland_surface.c. Mechanism: the box is an UNOWNED WS_POPUP with WS_EX_TOPMOST (Resolve disables its main window under it); winewayland gave WS_EX_TOPMOST meaning only for owned popups and tray menus, so an xdg_toplevel (owned or not) had no stacking hint and KWin raised the clicked main window over it. Windows rule (documented z-order): a WS_EX_TOPMOST window stays above every non-topmost window, whichever is clicked; HWND_TOPMOST / HWND_NOTOPMOST move it in / out of the band. Fix (topmost-keepabove): on Plasma, an xdg_toplevel whose window is WS_EX_TOPMOST gets KWin's keepAbove through a one-shot KWin script on the app-move path, after a commit with a buffer (2 retries 60 / 120 ms) and on every WS_EX_TOPMOST change of a mapped toplevel; window found by pid + title (+ size); per-toplevel state; at most 6 failed scripts per toplevel and state; left alone: #32768 menus, *tooltip* classes, xdg_popups / subsurfaces / layer surfaces, compositor-fullscreen windows. Also (kwin-script-retry, pre-existing, affects 227a08/a09 app-move too): when the next script id names a script still loaded (227a73's workarea-edges keeps one), load another copy (id + 1 per load) instead of giving up. Kill switches NEUTRON_TOPMOST_KEEPABOVE=0 (= 11.10-235) and NEUTRON_KWIN_SCRIPT_RETRY=0. Log "neutron-topmost:" / "neutron-kwin-move: ...: N script id(s) were taken". Lab (runtime 11.10-235tm = 235 + winewayland.so x2; nested KWin 6.8.3, 175 % + 100 %, 32 px top panel): Resolve box stays above RF1-RF3 3/3, kill RK1 RK2 under 2/2 (= the bug); probe tm.exe unowned topmost box over a disabled window fix 3/3 vs kill under; captioned topmost window fix above 3/3 vs kill under 2/2; NOTOPMOST off 5/5, TOPMOST again on 3/3 vs kill 0/2; tooltips / popup menu unchanged 5/5; script-id retry: without it 6/6 failed (F2), with it every taken id ran the next copy; Photoshop / Premiere / Illustrator 2026 paths: 0 neutron-topmost lines (code path never ran), n=1 per app. Imperfect (named): GNOME / wlroots unchanged (no client keep-above); an owned topmost window made a SUBSURFACE of its owner still goes under with its owner; a captionless unowned topmost popup re-roled to xdg_popup / subsurface by the existing role logic; a click on a DISABLED window still activates it; KWin orders keep-above windows by its own raise order; keepAbove arrives one posted message after the commit; a window whose pid + title + size is not unique is left alone (logged).

### patch 227a89 — `…z×227-a89-mfenc` (the owner, 11-29: "I'd also like to make h.265 work in resolve." / "If the paid version has h.265 with hardware encoding, we need to be able to support that too though. Just because we use the free version for testing, doesn't mean that people using Neutron won't be using the paid version" / "Make Intel work too, don't leave Intel users out") — labs hevc + hwmft + mftnv + mftav (11-29; mftav's final patch replaces the three earlier ones) — IN TEST 11.10-236
configure.ac + loader/wine.inf.in + dlls/mfh265enc (NEW) + winegstreamer (gst_private.h, main.c, Makefile.in, mfplat.c, unixlib.h, video_encoder.c, wg_media_type.c, wg_transform.c, winegstreamer_classes.idl, NEW nvenc_encoder.c + NVIDIA's MIT nvEncodeAPI.h n13.0.19.1, amf_encoder.c, vpl_encoder.c) + mfplat main.c. Mechanism (Resolve.exe 21.2, code + traces): per codec / bit depth Resolve asks MFTEnum2 for software (0x53) and hardware (0x4 + MFT_ENUM_ADAPTER_LUID) encoders and renders through MFTEnum2(0x57 + LUID) for H.265; Wine had no HEVC encoder MFT, no hardware MFTs and ignored the attributes. Adds: (1) mfh265enc, the software HEVC MFT "HEVCVideoExtensionEncoder" (CLSID f2f84074-...), on the same winegstreamer video_encoder as H.264; (2) its Windows parity (ICodecAPI table, defaults, BPictureCount != 0 E_INVALIDARG, PTS = DTS); (3) hardware encoder MFTs as measured (NVIDIA HEVC / H.264 {362a74cd-...} / {60f44560-...}, AMD AMDh265Encoder / AMDh264Encoder, Intel names INFERRED): async front (NeedInput / HaveOutput / DrainComplete in Windows' order), MF_SA_D3D11_AWARE, registered with MFT_ENUM_FLAG_HARDWARE; (4) NVIDIA backend on NVENC through our bridge (nvencodeapi64 + nvcuda; no GStreamer plugin needed); (5) one NVENC client per process (software MFTs take a non-NVENC element; external nvenc 0003); (6) mfplat MFTEnum2 / MFTEnumEx adapter rules as measured (LUID = only that adapter's hardware MFTs, no HARDWARE flag + LUID = E_INVALIDARG, unknown LUID = DXGI_ERROR_NOT_FOUND, hardware first, friendly names / vendor id / merit); (7) AMD backend on amfrt64 (AMF public API); (8) Intel backend on libmfx64-gen through DriverStorePathForVPL (227a90); (9) NVENC client API version negotiated with the driver (13.0, 12.1, 12.0, 11.1, 11.0; below 13.0 listed only after a test picture) -> NVIDIA drivers 455+ instead of 570+. Windows evidence: the owner's Windows 11 26200 + RTX 5070, probe rounds 57 (team/hevc/probe/probe57-win-output.txt) and 58 (team/hwmft/probe/probe58-win-output.txt). Kill switches: NEUTRON_MF_HEVC_ENCODER=0 (1), NEUTRON_MF_HEVC_PARITY=0 (2), NEUTRON_MF_HW_ENCODERS=0 (3-8: no hardware MFT, attributes ignored), NEUTRON_MF_NVENC=0 (GStreamer nv*enc backend), NEUTRON_MF_AMF=0, NEUTRON_MF_VPL=0 (GStreamer va / qsv backends); NEUTRON_MF_NVENC_API=<major>.<minor> testing only. Lab (RTX 5070, driver 620.73; runtimes 11.10-235mf and 11.10-235av; fresh prefix copy per run): Resolve 21.2 free Deliver H.265 F1 F2 2/2 through "NVIDIA HEVC Encoder MFT" (150 frames, Y-PSNR 38.0, bit rate identical to mftnv's F runs), H.264 G1 G2 2/2 (software MFT, x264enc); mftnv F1-F3, X1-X3 (nvcodec hidden), S1 S2, kill K1 K2 / Y1 / J1 / B1 (known-bad: no MFT, "Failed to create encoder"); probes hvenc3 / hvencw / hvenc2 vs Windows (LUID sections line for line); forced NVENC API 12.1 / 12.0 / 11.1 / 11.0 16/16 byte-identical streams, 10.0 no MFT; faked AMD / Intel adapters with stub runtimes 6/6 + 6/6 + 6/6 + 6/6 + 4/4, real amfrt64 Vulkan Video through the AMD MFT 4/4 + 4/4; kill switches behind the fakes = software MFT 30/30; Wine tests mf transform 29 / mf 0 / mfplat 2 failures = plain 235's sets. Imperfect (named): NO run on real AMD or Intel hardware; AMD / Intel input is system memory, QualityVsSpeed unmapped there, AMD's transform behavior is NVIDIA's measured one; Intel names / CLSIDs / types inferred; NVIDIA drivers < 570 not run (12.x / 11.x structure numbers partly inferred), API 10 and older no MFT; first CUDA device only; D3D11 samples read through Lock; NVIDIA inputs 420O / RGB32 / A2R10G10B10 / A16B16G16R16F / Y410 not listed; no Microsoft DX12 encoder MFTs; no 32-bit hardware MFTs; software MFTs on an NVIDIA host now encode on the CPU (as Windows'), x265enc holds ~20 frames before its first output.

### external: amfrt64 — AMF's documented property storage for the encoder components: validation, defaults, ExtraData, constant QP (the owner, 11-29: "If the paid version has h.265 with hardware encoding, we need to be able to support that too though..." / "Make Intel work too, don't leave Intel users out", AMD users likewise) — lab amf (11-29) — IN TEST 11.10-236
amfrt64 (written against Adobe's call set) stored any property unchecked, never published ExtraData ("IOAMF Encode retrieve extradata failed"), encoded constant QP as VBR and refused P010 frames with pitch == width. Resolve 21.2 (IOAMFCodec, static + one traced start) uses AMF as AMD's SDK documents it: every SetProperty result fatal, ExtraData / HevcExtraData read after Init, constant QP, host-memory surfaces. Now: a property table per encoder (75 H.264 / 66 HEVC entries, checked line by line against AMD's public AMF headers v1.5.3, GPUOpen 57ee0cfb, MIT): unknown name AMF_NOT_FOUND, type conversion or AMF_INVALID_ARG, AMF_OUT_OF_RANGE, read-only ExtraData AMF_ACCESS_DENIED, unset properties answer their default; BPicturesPattern 0..0; CONSTANT_QP -> VA-API constant QP (Vulkan Video has none; Init fails with the reason where VA-API cannot encode); ExtraData / HevcExtraData from vkenc_sequence_header(); more GetCaps answers; P010 pitch between width and 2 x width read as 16-bit samples (INFERRED). Found and named: Resolve 21.2 (free) probes AMF only for AV1 (decoders {AV1 8/10}, encoders {AV1}): "avc1_amd" / "hvc1_*_amd" can never be listed by that binary, on Windows either; AV1 through AMF is not implemented. Kill switch NEUTRON_AMF_RESOLVE=0 (previous behavior); build-external.sh marker gate += NEUTRON_AMF_RESOLVE. Lab (RTX 5070 only, no AMD GPU; probe amfreplay.exe replays Resolve's sequence, final build): test backend fix S1h S2h 5/5 cases each, kill K1h K2h 0/5 = unpatched B1h B2h 0/5 (kill == old); real Vulkan backend on this card R1h R2h H.264 / HEVC / HEVC Main10 48/48 frames, decode clean, identical bytes; Adobe's call set 4 cases byte-identical new / old / kill (RA, RO, RK, AN, AO, AK); no AMD GPU N1h: DLL does not load; Resolve start Z3 Z4 normal, 0 IOAMF lines. NOT PROVEN: any VA-API / RADV encode on a real AMD GPU through the new code.

### patch 227a90 — `…z×227-a90-vplpath` + external `libmfx64-gen` (new) — Intel Quick Sync (oneVPL) for applications that ship Intel's dispatcher (the owner, 11-29: "Make Intel work too, don't leave Intel users out") — lab vpl (11-29) — IN TEST 11.10-236
win32u sysparams.c: for a GPU with PCI vendor 0x8086, REG_SZ "DriverStorePathForVPL" = C:\windows\System32\DriverStore\FileRepository\iigd_dch.inf_amd64 in the adapter's class key (next to ProviderName, 227a47). Mechanism (Resolve 21.2's libvpl.dll 2.13, imports + strings, = open-source libvpl's Windows loader): DXGI Intel adapter -> cfgmgr32 device id VEN_8086/DEV_xxxx -> CM_Open_DevNode_Key(software) -> DriverStorePathForVPL -> <folder>\libmfx64-gen.dll; Wine had every call but not the value or the DLL, so no Quick Sync on an Intel GPU. Windows: Intel's driver INF writes the value (INFERRED from the dispatcher's lookup; probe vpl/probe/vplprobe.exe prints it on an Intel Windows PC, not run yet). external/libmfx64-gen (new, winelib like amfrt64): Neutron's oneVPL runtime, staged by natives.json into system32/DriverStore/FileRepository/iigd_dch.inf_amd64 (libmfx64-gen=native); describes one HARDWARE/D3D11 implementation with H.264 + HEVC (Main10 when the driver has it) encoders only where the host VA-API driver encodes, otherwise none (= Windows without Quick Sync, no error); encoder = amfrt64's vaenc.c built with -DVAENC_VENDOR_ID=0x8086 (one source). vaenc.c additions (amfrt64 behavior unchanged, parameter sets byte-identical before/after): vendor id, NEUTRON_VPL_ANY_GPU dev override, ICQ / CQP rate control, vaenc_sequence_header(). New build dependency: the oneVPL API headers (Arch libvpl; check-build-deps.sh now lists libvpl and libva, whose headers amfrt64 already needed). License: licenses/libmfx64-gen/README (LGPL-2.1-or-later, built against Intel's MIT API headers, none of Intel's code included) + a licenses/README row. Kill switch NEUTRON_INTEL_VPL=0 (no registry value written, and the runtime describes no implementation). Lab (runtime 11.10-235vpl; NO Intel GPU on the lab machine): NVIDIA as is N1 N2 no value, -9; Resolve free start A1 A2 / kill B1 B2 812 lines each, no Intel line, DLL never loaded; FAKED Intel adapter (lab-only win32u hunk, never shipped) F1 F2 dispatcher loads OUR dll; kill K1 K2 T1 T2 not loaded; value without dll M1 M2 -9; test-stub backend S1-S3 8/8 frames H.264 ICQ/CBR/CQP + HEVC ICQ/Main10 VBR; real backend F1 F2 / V1 V2 no implementation (no Intel / decode-only VA-API), exit 0. NOT PROVEN: any real VA-API encode on Intel's iHD/i965, Resolve Studio's Quick Sync. Imperfect: no B frames / one reference / one slice, one QP per stream under CQP, no AV1, no decode, no D3D11 surfaces, no DriverStorePathForMediaSDK (legacy libmfxhw64).

### external: nvenc `0002-neutron-async.patch` + `0003-neutron-client-version.patch` — NVENC asynchronous mode as a Windows driver runs it, and each client's API version given to the driver before its session open (the owner, 11-29: "If the paid version has h.265 with hardware encoding, we need to be able to support that too though. Just because we use the free version for testing, doesn't mean that people using Neutron won't be using the paid version") — labs nvasync (0002) + mftnv (0003) (11-29) — IN TEST 11.10-236
0002 (nvasync): the bridge answered NV_ENC_CAPS_ASYNC_ENCODE_SUPPORT 0 for CUDA sessions and its async emulation set the completion event when nvEncEncodePicture returned, also on NV_ENC_ERR_NEED_MORE_INPUT, i.e. before the picture existed: with B-frames the application's nvEncLockBitstream failed with 8 and nvEncDestroyEncoder faulted in the driver. Now: sessions open synchronous (the Linux driver has no async mode), per async session a FIFO of (bitstream, event) in submission order and one completion thread that takes the blocking lock and sets the event; async cap 1 for every session; EOS with a NULL event flushes and returns 8 (as measured). Windows evidence: the owner's Windows 11 + RTX 5070, nvreplay.exe (team/hevc/probe/probe57-win-output.txt 446-513): cap 1, EncodePicture 0/17/17/0, outputs in decode order, 150 in -> 150 out. Kill switch NEUTRON_NVENC_ASYNC=0 (old paths exactly). Lab 11.10-235nva: nvreplay.exe HEVC/H.264 async 4/4 = Windows line for line (bar driver API 13.1 / max B 7), streams byte-identical to sync, forced sync 4/4, kill 4/4; known-bad (kill or 235 + forced async) 3/3 = 1 of 150 + page fault; nvd3d.exe (D3D11 session) async 6/6; VEGAS Pro 2027 HEVC render 2/2 fix (1743 async pictures, decode clean), kill 1/1; Resolve 21.2 free start no difference beyond base rate.
0003 (mftnv): the Linux driver keeps ONE NVENC client API version per process (the last NvEncodeAPICreateInstance's), so a second client in the process made the first one's session open fail with 15 (seen between the new NVIDIA encoder MFT backend, 227a89, and GStreamer's nvcodec). nvEncOpenEncodeSessionEx now re-creates the driver instance with the client's apiVersion right before the open. Windows: the NVIDIA MFTs are in-process driver DLLs next to an application's own NVENC code (structure SOLID, round 57/58; two versions side by side INFERRED, not probed). Kill switch NEUTRON_NVENC_CLIENT_VERSION=0. Lab 11.10-235mf: probe nvver.exe fix 2/2 open 0, kill 2/2 open 15; nvreplay.exe 4/4 as with 0002; 16 Resolve Deliver runs with its NVENC start lines.
build-external.sh: nvencodeapi64.dll marker gate += "NEUTRON_NVENC_ASYNC=0:" and "NEUTRON_NVENC_CLIENT_VERSION=0:" (the bare names are prefixes of other markers). Bridge md5 in the lab runtimes: bdd7449c (235mf, 235av).

### patch 227a88 — `…z×227-a88-waorig` (the owner on the Lightroom/Premiere top-panel trade-off, 11-28: "I don't see why there has to be any compromise here. There's no reason why it matters where the panel sits.") — lab panelfree (11-28) — IN TEST 11.10-234
winewayland display.c / waylanddrv.h / window.c / wayland_surface.c / wayland_sni.c + win32u window.c (on top of 227a87 kpsync, 227a74 kwin-place, 227a29 wplace). Design: Win32 gets the layout of a Windows desktop with the taskbar at the bottom (the only place Windows 11 has for it): every monitor's rcWork / SPI_GETWORKAREA is the real work area's SIZE (KWin's maximize area per output, else the measured top inset, as before) placed at the monitor's corner, the panels' space coming off its right and bottom; rcMonitor, the virtual screen, monitor-touch and every size are unchanged; WINDOWPLACEMENT workspace == screen by construction (227a29's mapping is 0 without a toggle). The panels' real corner is handled only at the Win32 <-> KWin boundary: the desktop process writes each output's real work-area corner to a volatile registry value (HKLM\Software\Wine\NeutronWorkAreaOrigin\<output>) BEFORE it publishes the monitor list, and every process converts with it in kwin-place (set_position, maximized first-map corner, read-back), app-move's KWin script, layer-shell tray menus, tray click points and subsurfaces across two scales. Invariant: every Win32 point relative to rcWork maps to the same place on screen as on 233; only absolute Win32 numbers change. Also (kwin-place-wpl): win32u NtUserSetWindowPlacement drops the "__wine_neutron_default_pos" mark, the driver re-reads it (SetWindowPlacement at the CW_USEDEFAULT rect, e.g. Lightroom saved in the work area's top-left corner, reached the driver as SWP_NOMOVE and KWin's session restore grew the first frame around its center: -795,32). Kill switches NEUTRON_WORKAREA_ORIGIN=0 (desktop process publishes origin 0 + the work area below/beside the panels = 11.10-233) and NEUTRON_KWIN_PLACE_WPL=0. Lab (runtime 11.10-233b = 233 + winewayland.so x2 + win32u.so x2; nested KWin 6.8.3, his layout 175 % + 100 %, 32 px top panel): Lightroom Classic reopen where moved 2/2 per case on top / bottom / left panels incl. the top-left corner (233: rejected -> "in the center"), his own saved prefs (60,0,3840,2044) open at his upper-right place at once; winpl round 54 on one output 0 of 32 vs Windows' rule for top / bottom / left panels (n=2 per edge); dlg55/dlg56 relative columns identical to 233; Photoshop / Illustrator maximized = KWin's area, Premiere 2026 under the panel (= 233); fullscreen probe over the panel; monitor drag one follow per crossing; GNOME start + reopen alive. Owner check on his desktop (runtime 11.10-233b, 11-28), verbatim: "Ran the tests. Looks good to me". Imperfect (named): fullscreen windows sit on the output's corner and normal windows on the work area's corner, so between those two kinds Win32 coordinates differ by the top/left panel; rects saved in screen form on a top-panel desktop by older runtimes (before 227a29, or 233a) come back one panel lower once; a panel moved or resized while windows are open shifts them by its thickness at the next kwin-place check; a panel on EACH monitor is untested (per-output origins written, but no lab panel on a second output); the Win32 rows past rcWork's bottom (Windows' taskbar band) lie past the output's edge; GNOME gets only the new numbers (no kwin-place there). Named consequence found 11-29 (lab rsdlg, SOLID): a window an app centers on rcMonitor (DaVinci Resolve's 'Change Project Frame Rate?' box, Win32 rect identical on 216r3/235) shows half a top panel lower than the output's center, because Win32 (0,0) is the work-area corner; Windows with a bottom taskbar gives the same relation (box at the monitor center, half a taskbar below the work-area center). Windows-correct on the Win32 side; no fix.

### patch 227a87 — `…z×227-a87-kpsync` (Neutron#61 reporter on 231.2: "The Lr window initially (and briefly) opens at the correct size but it still opens in one location on the screen and then jumps to the correct location") — lab kpfast (11-28) — IN TEST 11.10-233
winewayland window.c (on top of 227a74 kwin-place). Lightroom Classic creates its frame at CW_USEDEFAULT, shows it (KDE maps it at its own centered place) and ~20 ms later puts it at its saved place with SetWindowPlacement; kwin-place saw that move in WindowPosChanged but only POSTED it to the window's thread, which Lightroom keeps busy for ~3 s while it builds its UI, so set_position went out 3.16 s late and the window grew to its saved size around KDE's center first. Windows: SetWindowPos / MoveWindow / SetWindowPlacement move the window before they return; WindowPosChanged already runs on the window's own thread inside that call, so the post was only a hop. Fix: WindowPosChanged sends the position itself after its win_data lock: a shown top-level via neutron_kp_place (same guards: unread user move wins, compositor output move in the last 2 s wins, 10 placements per 10 s); an xdg_toplevel not shown yet gets set_position at once (target from the Win32 rect's monitor). The posted messages stay as checks (WM_WAYLAND_KWIN_PLACE wparam 1 acts only when the frame is not at the Win32 place; lab: Premiere's main window once refused the immediate move and the post placed it). Log "neutron-kwin-place: ... (sent at once)" / "... before the compositor showed it". Kill switch NEUTRON_KWIN_PLACE_SYNC=0 (posted only, = 230f/232). Lab (runtime 11.10-230g = 230f + this, winewayland.so x2 only; nested KWin 6.8.3): reporter's desk (3840x2160 @150 %) 230f mapped centered, +132 ms saved size at the center, +3.07 s jump; 230g straight to the saved place in +18..+22 ms (jg1-jg4, jo2 original #61 rect), saved size arrives there; his desk (175 % + 100 %) jm1/jm2 +20 ms; kill jk1/jk2 = the 3 s centered frame and jump back; menu bar (9 clicks) popups == 230f, 0 compositor/SC_MOVE moves. Photoshop/Illustrator/Premiere 2026 window lists == 230f (n=1 per arm). Imperfect (named): the CW_USEDEFAULT frame is still shown at KDE's place for the ~20 ms between its first commit and the app's SetWindowPlacement (one frame, at the small default size; removing it needs holding the first buffer with an enforced bound: not done); an app that moves its top-level many times in one burst without pumping now sends each move (the post coalesced them) and the existing 10-per-10-s limit then leaves that window where it is (logged); a window parked off screen right after showing goes off screen at once (Photoshop's 202x55 window to -32768: Windows parity).

### patch 227a86 — `…z×227-a86-wtref` (latent: the 227a81 flaw in wintab32's tablet pump thread) — lab gapwt (11-28) — IN TEST 11.10-232
wintab32 wintab32.c. The tablet pump thread runs a GetMessage loop until process exit and wintab32 held no reference on itself: an app that FreeLibrary's wintab32 after WTInfo/WTOpen leaves the thread returning into unmapped code. Windows: a DLL that runs an until-exit thread pins itself (GET_MODULE_HANDLE_EX_FLAG_PIN). Fix: create_internal_window pins wintab32 (GetModuleHandleExW FROM_ADDRESS | PIN) before it starts the thread; log "neutron-wintab-thread-ref: pinned wintab32.dll ...". Kill switch NEUTRON_WINTAB_THREAD_REF=0. Lab probe wtfree (WTInfo, FreeLibrary, 5 wake-ups): fix clean 4/4 (x86_64 2, i386 2), kill faults 3/3 at tablet_thread_proc right after GetMessageW; Photoshop 2026 pen path (useWinTab=1) pinned + quit clean n=1. Not covered: contexts an app opened stay open after its FreeLibrary (as for any pinned DLL); no app has been seen to unload wintab32 yet.

### patch 227a85 — `…z×227-a85-mtouch` (lab c4d/dcpin: Cinema 4D logs "CRITICAL: Stop: No neighbouring display found" on his monitor layout) — lab gapwt (11-28) — IN TEST 11.10-232
winewayland display.c. KWin reports integer logical geometry (his 175% monitor 2194.29 -> 2194, the 100% neighbor at 2195); output_info_array_resolve_overlaps scaled that to DISPLAY2 at x=3841: a 1 px gap after the 3840 px monitor (also 2161 for a monitor below, and down a chain). Windows: the monitor layout has no gaps, Display settings snaps each monitor to a neighbor's edge (INFERRED). Fix: after the proportional move, an edge of the moved output within 1 logical px of the anchor's opposite edge is placed exactly on it in physical px, x and y independently; every other relation keeps the proportional position (a real 3 px gap stays). Kill switch NEUTRON_MONITOR_TOUCH=0. Lab (11.10-230f, PMv2 mon.exe): his layout touch 3/3 vs gap 1/1; below, 3-monitor chain and 100-175-100 touch vs gap; real gap kept (fix == kill); C4D CRITICAL line 0/3 runs vs 2/2; window follow across monitors identical. Not covered: the DPI-unaware view of a mixed-dpi layout (DISPLAY1 scaled, DISPLAY2 raw) is unchanged.

### patch 227a84 — `…z×227-a84-fatomic` (his words 11-28: "the file dialog window itself flickers when moving via drag between screens") — lab fdflick (11-28) — IN TEST 11.10-232
winewayland window.c + wayland_surface.c + waylanddrv.h (on top of 227a74/a79). Not KWin snapping (same loop with snapping off): a dpi oscillation. Our follow moved the window to the other monitor (SWP_NOSIZE) and committed one frame at its OLD pixel size with the NEW scale before WM_DPICHANGED resized it; KWin re-fit the size change around the grab point, the frame center crossed back, and the follow ran again (his 10:28 AM log: 53 alternating follows + WM_DPICHANGED in one drag). Windows: ONE WM_DPICHANGED when the larger part crosses, the suggested rect applied before the desktop is composed again. Fix: no reconfigure/commit of the toplevel between the follow's move and its WM_DPICHANGED resize (capped at 1 s). Kill switch NEUTRON_FOLLOW_ATOMIC=0. Lab (11.10-230e, his layout desk): 4 WM_DPICHANGED over 4 drags and 0 width changes n=2; 230d 22/20 with the strict 168<->96 alternation n=2; kill switch 20 n=1; Photoshop/Illustrator main windows dragged to the 100% screen unchanged. Not covered: an app that resizes LATER (posts its own resize after WM_DPICHANGED) shows its old size until it does, as on Windows.

### patch 227a83 — `…z×227-a83-fdscale` (his words: "The actual file dialog - OUR FILE DIALOG - is not scaled right") — lab fdscale (11-27) — IN TEST 11.10-232; CONFIRMED on his desktop on 230c/230d (C719: "The file dialog scales properly on the 100% monitor now")
comdlg32 itemdlg.c + shell32 ebrowser.c/iconcache.c/shell32_main.h/shlview.c + win32u window.c + include/wine/neutronui.h (needs 227a82). Windows: a PMv2 window moving between monitors gets WM_DPICHANGED with a suggested rect and its child windows WM_DPICHANGED_BEFOREPARENT/AFTERPARENT; the common item dialog is laid out again and its icons come at the window's dpi. Fix, one kill switch per piece: NEUTRON_DPI_CHILD_NOTIFY=0 (win32u: BEFOREPARENT/AFTERPARENT around both WM_DPICHANGED senders), NEUTRON_PM_ICONS=0 (shell32: the system image lists at another dpi, same indices), NEUTRON_FD_DPI_CHANGE=0 (item dialog, browser and view re-layout on WM_DPICHANGED), NEUTRON_PM_WINDOW_DPI=0 (neutron_window_dpi = GetDpiForWindow for per-monitor-aware windows). Lab (11.10-230c): Open button 0.219 in on both screens (230 on the 100% screen 0.385 in), re-fits on drags both ways (PS n=2, AI n=3, probe), 175% screen 0 pixels differ vs 230, Premiere moved between screens 0 pixels differ vs 230 (child-notify regression check); each kill switch removes exactly its piece. Not covered: list rows 0.240 in at 100% vs 0.208 in at 175% (comctl32 ROW_PADDING 6 px unscaled, his call); user32 still does not re-scale other programs' #32770 dialogs on WM_DPICHANGED; SHGetImageList/Shell_GetImageLists callers outside shell32 keep the system-dpi lists.

### patch 227a82 — `…z×227-a82-dlgdpi` (his 230 check 5: "The actual file picker opened in the right spot, but the scaling was wrong") — lab m2dlg (11-27) — IN TEST 11.10-232
user32 dialog.c + comdlg32 itemdlg.c + shell32 ebrowser.c/shlview.c. Wine laid every dialog out at the system dpi (168) whatever monitor it was on; 230's remembered size in DIPs then gave a 96-dpi window with 168-dpi content on his 100% screen. Windows (Per Monitor v2 automatic dialog scaling): a PMv2 dialog is scaled to its monitor's dpi. Fix: a top-level dialog of a PMv2 thread whose owner (else the active window) is on a monitor whose dpi differs from the system dpi gets the template font at that dpi (DS_SETFONT size, 0x7fff = the message font for that dpi, system-font templates' base units scaled) and AdjustWindowRectExForDpi; the item dialog re-measures at GetDpiForWindow; the explorer browser and the shell view's list/tree fonts at the window's dpi. On the system-dpi monitor nothing changes (175% screen: 0 pixels differ vs 230). Kill switch NEUTRON_DLG_PM_DPI=0. Lab (11.10-230a, his layout desk, PS 2027): 100% screen picker laid out at 96 n=5; 230 n=3 and the kill arm n=1 = 168 content. Not covered here: icons and a re-layout after a move (227a83).

### patch 227a81 — `…z×227-a81-dcthref` (lab c4d: every quit of Cinema 4D 2026 / Team Render crashed, 6 of 6) — lab dcpin (11-27) — IN TEST 11.10-232; the main-line variant of release-231.2's 227a80 (same +/- lines; that file applies here only with offsets, so main skips a80, as it skipped a73)
dcomp device.c. Our builtin dcomp started process-lifetime threads (the presentations blit thread, the opt-in freeze watch) and one reaper per retired swap chain, with no reference on its own module; when an app unloaded dcomp (Cinema 4D's gui.module at quit) the blit thread woke in unmapped code (fault at dcomp+0x7CD8, then the app's own unloaded crash handler, then winedbg). Windows: a DLL that runs its own threads keeps itself loaded while they run (GetModuleHandleEx FROM_ADDRESS + FreeLibraryAndExitThread; GET_MODULE_HANDLE_EX_FLAG_PIN for threads that never end). Fix: presentations_init pins dcomp before it starts the lifetime threads; each reaper takes its own reference and leaves through FreeLibraryAndExitThread. Kill switch NEUTRON_DCOMP_THREAD_REF=0. Lab (11.10-230d): C4D License Manager quit clean n=3, Team Render Client n=2, kill switch = the crash back n=1; Photoshop 2026: 3/3 reapers released, quit clean. 230d also ran on his desktop (C719). Not covered: other builtins that run their own threads (wintab32 = 227a86).

### patch 227a79 — `…z×227-a79-mfollow` (lab lr61i's 229pg gap: a maximized window's Win32 rect did not follow when the panel moved; and on a 225 % bottom-panel desk the first maximize went 90 px under the panel) — lab fold230 (11-26) — IN TEST 11.10-230
winewayland window.c + waylanddrv.h (needs 227a77). A configure carries only a size: the configure path resized the maximized window in place (SWP_NOMOVE), kept it (maxkeep), or max-workarea re-placed it into its top-inset model of the work area (no left/bottom edge); lr61i's log shows the published work area was already the new one at each configure, so the stale decision was the configure path's. Windows: a maximized window is its monitor's work area grown by its frame, and maximized windows are re-laid when the work area changes [INFERRED, app-bar docs]. Fix: per maximized toplevel record the work area its rect was a maximized rect of + the frame overhang (0..64 px; a rect resized in place keeps left/top for all sides); when the same monitor's work area changed and has the last configure's size (3 px tolerance: KWin sends whole logical px), move the window there with the same overhang; checked at each maximized configure and at WM_WAYLAND_MAXFOLLOW (the desktop process posts it to visible maximized top-levels after each monitor-list rebuild), whichever comes last. max-workarea skips a configure whose size the published work area already has and uses the re-read area after its sync report when it has the configure's size. Kill switch NEUTRON_MAXFOLLOW=0. Lab (fold230, 11.10-229pq, wa.exe maximized, panel bottom->top->left->bottom at 150 %): 7/7 rects = work area + 5 px frame, both arrival orders seen; kill switch 6/7 wrong = 229pg. 225 % bottom panel: maximized owner (-5,-5) 3841x2070 vs 229pg/kill (-5,85) 3850x2080. Not covered: maxkeep's in-place resize at fractional scales (pre-existing); no WM_SETTINGCHANGE broadcast for KWin-reported changes; the broadcast-driven move of a same-size area change not produced in the lab.

### patch 227a78 — `…z×227-a78-dlgmem` (a file dialog came back at its remembered place for a normal owner; Windows puts it at the client corner) — lab fold230 + his rounds 55/56 (11-26) — IN TEST 11.10-230
comdlg32 itemdlg.c + filedlg.c + cdlg.h (needs 227a76). His Windows (216 dpi, work 0,0-3840,2070): the remembered place comes back with a MAXIMIZED owner (round 55 O2 151,151) and not with a normal one, even when the moved rect lies inside the owner (round 56 A F2/N2 at the client corner 129,129, size 1980x1120); an unhooked GetOpenFileName shares the item dialog's per-program state (G 1980x1121 after N2, G2 2041x1161). Round 55 O2 G (state last stored at the normal O1) opens at the maximized O2's client corner. Fix: place only when the owner is maximized AND the state was stored with a maximized owner (value version 2) (rule INFERRED: every measured case fits; numbers SOLID), kill NEUTRON_FILEDLG_PLACE_MAXOWNER=0 (lr61h's inside-the-owner rule); Wine's classic Explorer GetOpenFileName/GetSaveFileName without hook/template reads + writes the "exe:<name>" state, kill NEUTRON_FILEDLG_OFN_SHARE=0. Lab (fold230, 225 % desk with work area 0,0-3840,2070, his dlg56/dlg probes, 11.10-229pq): F2/N2 at the client corner 1980x1121, G 1980x1121 + G2 2041x1161 (= Windows), Y2-Y5 nudge 825 (Windows 826), O2 F2 at the remembered place, O2 G at the client corner with the remembered size (11.10-230q); kill: F2/N2/G at the moved place. Not covered: classic GetOpenFileName with no state keeps its template size (Windows half the monitor); hooked H keeps Wine's classic template; Wine's frame metrics (+5,+62 vs +14,+65).

### patch 227a77 — `…z×227-a77-waedge` (Neutron#61: "trying to interact with anything in the LRC window, including the title-bar, moves the window") — lab lr61i (11-26) — IN TEST 11.10-230; the 229-line variant of release-231.1's 227a73 waedge (same feature, rebased on max-workarea/kwin-place)
winewayland: new wayland_workarea.c + display.c/dllmain.c/unixlib.h/waylanddrv_main.c/waylanddrv.h/Makefile.in. The work area per output comes from KWin (a script in the desktop process reads clientArea(MaximizeArea) and calls back over the desk's session bus); every panel on its own edge, as Windows' taskbar. Kill switch NEUTRON_WORKAREA_EDGES=0 (measured top inset). Lab lr61i: winpl 0/32 vs Windows on bottom/top/left panel desks, reporter rect -> LrC opens at its own default, LrC's own rect not shifted, his 2-monitor layout. See C680.

### patch 227a76 — `…z×227-a76-itemdlg` (Neutron#61 follow-up: the item file dialog's size and the per-GUID/per-program memory) — lab lr61h + his round 55 (11-26) — IN TEST 11.10-230
comdlg32 itemdlg.c. Default size = half the monitor, remembered size per client GUID else per program (HKCU\Software\Wine\Neutron\FileDialogState, DIPs), ClearClientData forgets it, template 324 DLU (Windows' 1244 px at 216 dpi, so the bottom nudge matches). Kill switches NEUTRON_FILEDLG_DEFAULT_SIZE=0, NEUTRON_FILEDLG_STATE=0, NEUTRON_FILEDLG_TEMPLATE_H=0. Its place rule is replaced by 227a78.

### patch 227a75 — `…z×227-a75-dlgorig` (Neutron#61 follow-up: a top-level dialog's WINDOW goes at the owner's client corner, as on Windows) — lab lr61h + his round 55 (11-26) — IN TEST 11.10-230
user32 dialog.c. Wine put the dialog's CLIENT area at the owner's client corner (window one caption higher); Windows (round 55 D0 client +0,+0, D1 +75,+50 = 30,20 DLU) puts the window there. Kill switch NEUTRON_DLG_CLIENT_ORIGIN=0.

### patch 227a74 — `…z×227-a74-kwplace` (Neutron#61: "Why can't the two sides of this stay synced and agree with each other") — lab lr61f/lr61g (11-25/26) — IN TEST 11.10-230
win32u window.c + winewayland window.c/waylanddrv.h/wayland_surface.c/wayland_pointer.c. Win32->KWin: org_kde_plasma_surface.set_position before a new toplevel's first commit, on app moves within a monitor and on un-maximize; KWin->Win32 read-back for CW_USEDEFAULT and session-restored windows and after a Wine title-bar move. A maximized first map sends its work-area corner (so KWin maximizes on the window's own monitor). Kill switch NEUTRON_KWIN_PLACE=0. Lab: first-map placement exact and jump-free n=2, LrC reporter rect + max->restore KDE == Win32 n=2, user drag -> LrC saves -> relaunch at the dragged place n=2, monitor-2 maximized first map n=3, kill = 229 (C666).

### patch 227a72 — `…z×227-a72-plbound` (Neutron#61: "trying to interact with anything in the LRC window, including the title-bar, moves the window") — lab lr61c/d/e + his winpl round 54 (11-25) — IN TEST 11.10-230; also pre-release 11.10-231.1 (same code, there on top of 227a71 = a29 rebased)
win32u window.c. Lightroom Classic restores its saved normal placement with SetWindowPlacement: (2480,2137)-(4400,3189) on the reporter's 3840x2160 @150 % monitor with a 38 px bottom panel. Wine's make_rect_onscreen moves a normal rect only per axis and only when that axis is entirely outside the work area, so the rect was kept with its caption below the screen; KWin showed the window whole, wineserver clamped the cursor, and every click landed on the caption row: HTCAPTION, SC_MOVE, xdg_toplevel.move. Windows (round 54, winpl.exe, 3840x2160 @225 %, bottom taskbar): SetWindowPlacement keeps the normal rect unless it lies ENTIRELY outside the work area (touching = inside; sweeps k = 0..200 px on every edge kept); when it moves, the WHOLE rect goes inside the work area on both axes, size kept (Lightroom's rect -> (1920,1018)); the same for hidden, visible and maximized windows (SW_RESTORE restores to the moved rect); CreateWindowEx and SetWindowPos never move a rect. Fix: make_normal_rect_onscreen for SetWindowPlacement's normal rect only (nearest monitor's work area). Kill switch NEUTRON_PLACEMENT_BOUNDS=0 (= Wine's make_rect_onscreen). Applies after 227a29 (placement-workspace). Not covered: our work area puts a bottom panel's inset at the TOP (a moved rect ends 57 px lower than on Windows); rects Windows keeps partly off screen stay partly off (keep-reachable is not folded; the KWin position sync, lab lr61f, is separate work); multi-monitor choice of work area not measured on Windows.

### patch 227a70 — `…z×227-a70-tpidle` (Neutron#60: "Photoshop 27.8 hangs when switching back after saving a PSD as PDF on Wayland") — lab ps60/ps60b/ps60c/ps60d + his tpidle round 53 (11-25) — IN TEST 11.10-230; also pre-release 11.10-231.1
ntdll threadpool.c. Photoshop runs Save As > Photoshop PDF on a private thread pool; the worker that ran it holds Adobe PDF Library per-thread state whose destructor (Photoshop.exe's TLS callback, under the loader lock) joins PDFL's own threads, which block on the loader lock in their own thread exit: a permanent deadlock. Wine retired an idle worker after 5 s, so the deadlock followed 5-10 s after every PDF save (stock 217/229: 16 of 16 hung). Windows (round 53, tpidle.exe): workers are reused last-in-first-out (20 of 20 items on one thread; Wine 8 threads, 0 of 20) and retire only once their POOL has been idle ~2 minutes (first exit 121.8-122.3 s, all gone by 125.4 s; the last worker of a pool without objects exits too). Fix: per-worker condition variables on a per-pool idle stack (LIFO wake); retire after 120 s of pool idle; v2 decides retire eligibility before choosing the wait, so a worker that may not retire waits a full period instead of spinning (v1 idled Illustrator/Lightroom/Premiere at 5-7 CPUs). Kill switches NEUTRON_TP_LIFO=0 (shared condition variable, oldest waiter first) and NEUTRON_TP_WIN_TIMEOUT=0 (5 s per-thread timeout = the #60 hang again). Lab (229tq = 229 + this): #60 flow 0 of 8 hung (+10 s/+150 s, ntsync off/on, n=2 each), kill switch 1 of 1 hung; tpspin 0 % at idle. Not covered: worker-factory thread throttling (Wine still starts a worker per busy submit) -> a higher idle thread plateau (Photoshop ~+95, Illustrator ~+65, Lightroom ~+40), flat over 5 min, not growth; a pool idle more than 2 minutes after a PDF save still retires the save worker (same lock rule as Windows); 120 s vs Windows' ~122 s not pinned.

### patch 227a69 — `…z×227-a69-longhdr` (Neutron#62: "When using some of the AI enhanced presets (mostly ones from cobalt) i get the "Some AI models failed to download, please try again later"") — lab lr62 (11-25) — IN TEST 11.10-230; also pre-release 11.10-227.2 (hotfix line)
winhttp request.c. read_reply() read every response header line into a fixed 1460-byte stack buffer and read_line() silently dropped the rest, so a line over 1459 bytes arrived shortened with no error. Camera Raw's model downloader (CameraRaw.dll, WinHTTP) gets a 302 from photos.adobe.io whose Location is a pre-signed CloudFront/S3 URL longer than 1449 characters; the cut removed X-Amz-SignedHeaders/X-Amz-Signature, S3 answered 400 AuthorizationQueryParametersError on every dereflect/dereflect_fractional_upsampler file and retry, and Lightroom Classic showed the red "Some AI models failed to download. Please try again later." banner on AI presets that need those models. Windows (documented): WinHTTP bounds the whole response header block by WINHTTP_OPTION_MAX_RESPONSE_HEADER_SIZE (64 KB default) and fails beyond it with ERROR_WINHTTP_HEADER_SIZE_OVERFLOW; it never shortens a single line. Fix: read_line() grows a heap buffer up to 64 KB per line. Kill switch NEUTRON_WINHTTP_LONG_HEADERS=0 (= the 1460-byte buffer exactly; one-shot ERR line "gate ... resolved to N"). Lab (LrC 16.0.1.1, model cache emptied, Adaptive: Subject > Warm Pop): 227 banner 2/2 + 400 on every file; 227 + fix 2/2 no banner, 4/4 http=200, dereflect.data 234098752 B on disk; same build gate 0: downloads fail 2/2 (banner 1/2); 229 + fix 1/1; AI Sky mask + Denoise still work; localhost harness 302 to a 2143-char path + 3000-byte header: stock 1449/1427, fixed 2165/2143 + 3000/3000, gate 0 = stock (64- and 32-bit). Not covered: ERROR_WINHTTP_HEADER_SIZE_OVERFLOW (a line over 64 KB is still cut, not failed); wininet has the same pattern at 4096 bytes/line (dlls/wininet/http.c), untouched. Same file on main and on release-227.2.

### patch 227a68 — `…z×227-a68-mxframe` (a window maximized at its first show ends up with its frame INSIDE the screen, client 8 px narrower, after a stale stored work area) — lab lab25 (11-25) — IN TEST 11.10-229
winewayland window.c (needs patch 212, max-workarea: 226/228 line only). The first maximized configure resized the window in place to the configure's size (maxkeep, SWP_NOMOVE), which kept the left/top frame overhang and cut the right/bottom one; at the next configure max-workarea's overhang test needed all four sides and fell back to "the configure's size at the work area's origin", so the maximized window sat at (0,32)-(3440,1440) instead of (-4,28)-(3444,1444). Windows: get_min_max_info's default maximized rect is the work area grown by the frame border on all four sides. Fix: when only left/top are a plausible overhang, use them for all four sides. Kill switch NEUTRON_MAX_WORKAREA_FRAME=0. Lab (lab25, 11.10-228wk = 228 + 227a67 + this, probe maxprobe.exe at 3440x1440 @1, top panel 32): stored file 1 px off -> fix 2/2 (-4,28)-(3444,1444), kill switch same build 2/2 (0,32)-(3440,1440); with NEUTRON_WORKAREA_KEYED=0 (238 px stale first map) this alone also ends right 2/2, legacy 2-field stale files 2/2. Not covered: an app whose WM_GETMINMAXINFO makes an asymmetric maximized rect is re-placed symmetric here (the app's next re-maximize restores its own).

### patch 227a67 — `…z×227-a67-wakeyed` (after a scale/resolution/monitor change, the first maximized start uses the prefix's old .neutron-maximized-inset: the window runs 206 px off the bottom, Lightroom Classic filmstrip clicks land wrong) — lab lab25 (11-25) — IN TEST 11.10-229
winewayland display.c + waylanddrv.h + window.c. display.c (workarea#2/#3) persisted the compositor's maximized LOGICAL HEIGHT per output name and applied it whenever plausible for the output's current logical height (measured <= lh, lh - measured < lh/4): 1202 stored on the 175% 4K screen (logical 1234) passed on a 3440x1440 @1 output (238 < 360) and published a work area 238 px down; max-workarea (212) cannot correct the first configure of a window maximized at its first map (it has entered no output yet). Windows: a monitor's work area is the monitor minus the appbars as they are now; nothing is remembered. Fix: output lines get a third field, the output's logical height at measurement ("DP-1 1202 1234"; older runtimes read the first two fields). Same logical height -> the stored height as before; different -> carry the reserved space (lh - h; KDE/GNOME panels are sized in logical px) to the current height. A 2-field line (older runtime) is used as before and gets the field at the next measurement. Kill switch NEUTRON_WORKAREA_KEYED=0. Lab (lab25, desk 3440x1440 @1 + top panel 32, file as the runtime writes it on the 175% desk): 227 probe final 202 px off the bottom 2/2, LrC (-4,234 3440x1408) = lr59's repro; 227wk (227 + this) probe right from the first map 2/2, LrC maxkeep KEEPING 2/2; 228 probe final wrong 6/6, LrC first map (-4,234) then max-workarea re-place 3/3; 228wk (228 + this + 227a68) probe right from the first map 2/2, LrC exact first map 2/2; NEUTRON_WORKAREA_KEYED=0 same build: 238 px down again; reverse (stored at 3440 @1, run at 175% 4K) 228 1/2 frame-inside, 228wk 2/2 right; his matching case (175%, legacy line) identical rects 228 vs 228wk, line rewritten keyed. Not covered: a panel change together with the geometry change carries the old panel's space (max-workarea/maxkeep correct it at the first configures; panel 30 + scale change: REJECTED 0, Illustrator 2026 painted with its menu row); the single first-line value (files from before workarea#3); SPI_GETWORKAREA keeps its process-start value after the rebuild + WM_SETTINGCHANGE (stock too, separate win32u gap).

### patch 227a66 — `…z×227-a66-clipbox` (Neutron#59: "Lightroom CC Camera Matching Profile does not stay selected") — lab lr59 + lr59c, his clipbox round 52 (11-24) — IN TEST 11.10-228; also pre-release 11.10-227.1 (hotfix line)
win32u clipping.c. NtGdiGetAppClipBox intersected the clip region's box with the DC's device rect through intersect_rect(), which leaves max/min leftovers in the rect when the intersection is empty, so a NULLREGION result came back with a box such as (0,0)-(0,-26). Lightroom Classic's Profile Browser keeps each profile group in its own child window and, on mouse-up, reads every group's visibleRect (GetDC + GetClipBox); when a tall group (Camera Matching, B&W) pushes the following groups wholly below the toplevel, that inverted box turns into an invalid range and the click handler stops before the profile is applied: the tile gets the selection border, the hover preview shows, the profile reverts. Windows (probe round 52, owner's box): a child wholly below its parent gives NULLREGION (0,0)-(0,0); Wine 227 gave (0,0)-(0,-1646). Fix: a NULLREGION result returns an all-zero box. Kill switch NEUTRON_CLIPBOX_EMPTY_ZERO=0. Lab (227cz = 227 + this win32u.so): 3440x1440 Camera Matching + B&W 4/4 + 4/4 applied (two sessions), kill switch on the same build 0/4, 227 fails (n=8, also 217 and 184: an old bug); 3840x2160 2/2 unchanged. Not covered: mapped DCs (non-identity window/viewport) and RTL layouts with an empty clip also get (0,0)-(0,0) now (Windows not measured there). Workaround without the fix: Profile Browser view menu Grid -> List. Same file on main and on release-227.1.

### patch 227a65 — `…z×227-a65-dcd3d12` (Neutron#58: "Illustrator Type Tool causes editing area to return to welcome screen.") — lab ai58 + rel58 (11-23) — IN TEST 11.10-226; also pre-release 11.10-217.2 (hotfix line)
dcomp device.c + winewayland.drv wayland_surface.c. Illustrator 2027/2026 with GPU Performance on draw the canvas into a vkd3d-proton D3D12 swap chain; the Type tool's on-canvas type bar holds a real Edit child (the font-size field) over it, so children-over-chain (patch 161) put the chain's client surface below the window surface and left the canvas to the bridge's copy. The bridge read chains only as ID3D11Texture2D: GetBuffer answered E_NOINTERFACE ("diag: GetBuffer failed hr 0x80004002"), nothing was copied, and the window surface's old pixels showed (the Home screen in 2027, a flat gray area in 2026) until the field hid. Fix: (1) dcomp reads back an 8-bit single-sampled D3D12 chain (the last presented buffer, CopyTextureRegion on a direct queue the bridge owns, fence-waited, 250 ms cap) and draws it through the window's DC like a D3D11 one; (2) dcomp marks a window __wine_dcomp_blit only while its chain is readable that way, and takes an earlier mark back otherwise; (3) winewayland's children-over-chain keys on the live mark, not the sticky latch. For D3D11 chains nothing changes (always readable, so live mark == latch). Windows: DWM composes every swap chain and the child windows above it. Kill switches NEUTRON_DCOMP_D3D12_COPY=0, NEUTRON_DCOMP_MARK_READABLE=0 (both off == 225). Lab: Ai 2027 192 dpi 217/225 Home screen 4/4, fixed 2/2, D3D12_COPY=0 -> field empty 2/2, both off -> Home 2/2; Ai 2026 217 3/3 gray, fixed 2/2; 168 dpi (rel58) 225 Home/gray vs fixed in 2027 + 2026; Ps/Ae/LrC/Pr/An no regression (n=2 where anything differed); typing cost +0.75 s CPU per 4.7 s burst while the type bar covers the canvas, at or below the CPU view. Not covered: 10-bit/FP16 D3D12 chains (unmarked: children hidden under the chain), no GPU ordering with the app's queue (copy runs one blit tick after Present), GNOME and NVIDIA+Intel hybrid not run. Same file on main and on release-217.2 (offsets only on 217's files, -F0).

### patch 227a64 — `…z×227-a64-glfloat` (Neutron#57: "After Effects 2026 freezes permanently when OCIO color management (built-in or custom ACES config) is enabled while footage is in the project.") — lab ae57f + glfloat, his wglpf round 51 (11-23) — IN TEST 11.10-225; also pre-release 11.10-217.1 on the hotfix line (same file)
opengl32 wgl.c only (224's and 217's wgl.c are byte-identical; 0 offset/fuzz on both). After Effects' hidden OpenColorIO GL window (113x18) calls the legacy ChoosePixelFormat with cColorBits 128, depth 32, stencil 32; our legacy list holds every EGL config that draws to a window, so NVIDIA's RGBA16F configs ("RGBA, 64 color bits") won and the window needed a float16 Wayland EGL surface. The reporter's log lacks that one drawable; the lab shim that makes it fail or block reproduces the freeze 4/4 (0/3 without). Windows (probe round 51, owner's RTX 5070): its legacy list ALSO holds the float formats, but ChoosePixelFormat returns an 8-bit format (11 = RGB a0, depth 24, stencil 8). Fix: wglChoosePixelFormat skips formats whose WGL pixel type is float; the list, the numbering, DescribePixelFormat and wglChoosePixelFormatARB stay unchanged. The OCIO window gets format 70 (RGBA8 d24 s8) like every other After Effects GL window. On NVIDIA the only legacy formats above 32 bits are the float ones, so "skip float" and "never exceed the screen depth" pick the same format there. Windows also picked an a0 format where Wine picks RGBA8; that stays as is. NEUTRON_GL_LEGACY_NO_FLOAT=0. Not covered: an app that walks DescribePixelFormat itself can still pick a float format (as on Windows); non-float formats above 32 bits (Mesa RGBA16 UNORM) stay selectable.

### patch 227a63 — `…z×227-a63-tthadv` (Arial "File name:" 50 px in a 48 px dialog label at 96 dpi: hinted TrueType text wider than Windows and wrapping) — lab mssans2 + ttrender, his advmet round 49 + ttprobe round 50 (11-21) — IN TEST 11.10-223
win32u freetype.c: a hinted request on a TrueType face WITH instructions (glyf + fpgm/prep/glyph programs), untransformed and horizontal, takes its advance from a FT_LOAD_TARGET_MONO load, the one hinting that runs the font's x instructions and reads hdmx (FreeType's v40 interpreter ignores both for NORMAL/LCD targets, so Wine's advance was the rounded linear advance); metrics, black-and-white, grayscale and outline requests load MONO (image and advance from one hinting); ClearType (HRGB/HBGR/VRGB/VBGR) keeps the LCD (v40) image fitted to the MONO advance: x scaled about the pen by hinted / natural advance, stroke weight kept (FT_Outline_EmboldenXY in x by (1 - scale) x the face's natural "l" stem, measured once per font). MONO loads of an instructed face go through a second FT_Size of the same pixel size (FT_New_Size / FT_Activate_Size) so neither size object re-runs prep on every mode change. Fonts without instructions keep 227a52's NEUTRON_ONE_ADVANCE_PER_SIZE rule (the two exclude each other); CFF fonts and GGO_UNHINTED are untouched. Replaces the unfolded mssans2-tt-hinted-advance v2 (all-MONO, B/W shapes under ClearType). Kill NEUTRON_TT_HINTED_ADVANCE=0 (== 222); NEUTRON_TT_CLEARTYPE_IMAGE=0 (== v2: ClearType takes the MONO outline too). Files: win32u freetype.c. Windows: round 49 (advmet, Arial 7.06 / Verdana / Times New Roman, lfQuality 0/3/4/5) GDI widths = hdmx where hdmx has the size, else the B/W hinted widths, at every quality; round 39 (rprobe) grayscale/B/W = the B/W hinted outline, ClearType stems at the outline's natural width also in a 15 % narrower cell; round 50 (ttprobe) ClearType pixels decode exactly to sixths of a px; of the fit rules FreeType can express, scale-about-pen with weight kept is closest (mean edge error 0.98 sixths over 796 rows; plain scale 1.04, centered 1.15, natural 1.75, B/W positions 1.73). Lab 11.10-222tu (222 + this win32u.so 64 + 32): advmet 75/75 rows + every Arial per-glyph width == Windows (222: 62 of 75 differ); ttprobe round 50 unpatched / v2 / this: a-z width lines 8 / 60 / 60 of 60, advances 216 / 360 / 360 of 360, ClearType glyph |diff| of 255 Arial 31.5 / 28.5 / 16.0, Times 29.4 / 27.8 / 15.3, Verdana 22.8 / 20.6 / 10.7, grayscale 14.6 / 0.7 / 0.7; kill switches byte-identical to 222 and to v2; desk 96 + 168 on 222 + new-CLI prefixes (MS Shell Dlg / Microsoft Sans Serif = Arial) n=2: notepad, message box, License Wizard 0 px, winecfg 12825 / 39243 px (intro wraps one word later = Windows' widths), Photoshop 96 0 px outside regions that vary unpatched; first-use bench (40248 ClearType draws) 222 1.78-1.80 s, v3 (no second size) 3.86 s, this 1.19-1.24 s. Not covered: x hinted at 1/16 px under ClearType (no FreeType mode; edges 0.16 px from Windows on average, Arial "w" at -11 px widened 26 % vs Windows' 8 % centered); ClearType ABC / GetGlyphOutline boxes stay the B/W box (Windows reports the ClearType box in 54 of 120 rows; A + B + C and advances equal); ClearType ink 2-5 % above Windows (filter + gamma, as 222); transformed text and vertical layout keep v40; gasp no-grid-fit ranges (Arial <= 8 ppem) hinted too; builtin gdiplus and GGO_NATIVE callers now get the B/W hinted outline / grayscale image (not compared with Windows).

### patch 227a62 — `…z×227-a62-shfont2` (DS_SHELLFONT dialogs followed "MS Shell Dlg" instead of "MS Shell Dlg 2") — lab mssans2, his advmet round 49 (11-21) — IN TEST 11.10-222
user32 DIALOG_CreateIndirect: a DIALOGEX template with both DS_SHELLFONT bits and the face "MS Shell Dlg" (any case) creates its font as "MS Shell Dlg 2", as Windows documents and does; DS_SETFONT alone, other faces, classic DIALOG templates and the message-box font (point size 0x7fff) are unchanged. This lets the CLI point "MS Shell Dlg" at Arial (Windows: Microsoft Sans Serif, which the CLI maps to Arial) without moving DS_SHELLFONT dialogs off Tahoma; the CLI keys that mapping on this patch's kill-switch name in user32.dll (x86_64 and i386). Kill NEUTRON_DLG_SHELLFONT2=0. Files: user32 dialog.c. Windows: round 46 (dlu, 216 dpi) DS_SETFONT "MS Shell Dlg" base 14,29 vs DS_SHELLFONT "MS Shell Dlg 2" 13,29; round 48 (msmet) "MS Shell Dlg" -> Microsoft Sans Serif, "MS Shell Dlg 2" -> Tahoma; round 49 (advmet) six template rows, the patch on 11.10-221mb matches Windows on the face for all six and on the base units for the DS_SHELLFONT rows; round 49 census: Windows' own comdlg32/comctl32/user32/oledlg/msacm32 dialogs are plain DS_SETFONT, so Wine's builtin dialogs keep following "MS Shell Dlg". Lab (with the CLI's Arial mapping): AutoCAD Select File "Files of type:" 62/109/138 px == his Windows Arial row; VEGAS aviplug.dll dialog 793 (plain DS_SETFONT) 168 dpi clipped labels 2 -> 0, 96 dpi 0/0. Not covered: property-sheet frames that take the first page's font; 5 plain "MS Shell Dlg" shell32 dialogs whose Windows counterparts are mostly DS_SHELLFONT.

### patch 227a61 — `…z×227-a61-spiface` (SPI_GETNONCLIENTMETRICS answered "Selawik" for a stored "Segoe UI") — lab idfont (11-21) — IN TEST 11.10-222
win32u sysparams get_real_fontname: a stored face that is itself a family in the font list (a real family, or a Replacements family whose target is the FontSubstitutes target of the same name) is returned as stored, so the six NONCLIENTMETRICS / icon-title fonts the CLI writes as "Segoe UI" 9 pt come back as "Segoe UI" as on Windows; aliases only FontSubstitutes knows ("MS Shell Dlg") still resolve to an enumerable face (user32 tests). Adobe prefixes (HKCU Replacements "Segoe UI" = Adobe Clean vs FontSubstitutes "Segoe UI" = Selawik) keep answering "Selawik" so the system text and GDI's lookup stay the same font (lab idF1: answering "Segoe UI" there turned InDesign's Type menu into Adobe Clean). Kill NEUTRON_SPI_FONT_FACE_STORED=0. Files: win32u font.c, ntgdi_private.h, sysparams.c. Lab 11.10-221ig (64+32): ncmprobe in a new-CLI prefix six x "Segoe UI" (GetTextFace "Segoe UI"), kill switch "Selawik" as 221. Not covered: a FontSubstitutes-only alias (Windows returns the stored alias); Windows parity in Adobe prefixes needs the two entries to agree first.

### patch 227a60 — `…z×227-a60-menulcd` (InDesign's Type > Font names garbled under ClearType) — lab idfont2 (11-21) — IN TEST 11.10-222
win32u menu.c, owner-drawn-menu readable-text rule (after WM_DRAWITEM, dark palette only): a pixel whose every channel is at or below the menu color is black ink over the menu color whatever its tint and is now mapped channel by channel with the rule's own formula, so ClearType edge pixels (InDesign's AdobeOwl draws the names with GDI+ TextRenderingHintClearTypeGridFit when SPI says ClearType) become the menu text color like the cores; pixels with any channel above the menu color (previews, emoji, icons) are untouched, neutral pixels map as before, light palettes are never touched. Windows: light menus, nothing recolors; the dark palette and the recoloring are ours. Kill NEUTRON_MENU_OWNERDRAW_LCD=0 (neutral pixels only). Files: win32u menu.c. Lab 11.10-221lc, new CLI, InDesign 168 Type > Font, dark pixels in the name column: stock 221 36741 / 36668, fix 972 / 972, kill 36741 / 36741, standard smoothing 922 / 922; harness odmenu-lcd stock/kill FAIL (657), fix PASS; Premiere/After Effects fix vs kill 0 px. Not covered: dark saturated artwork in such a row is lightened like black artwork already was.

### patch 227a59 — `…z×227-a59-dcreap` (Premiere's GPU memory +~72 MiB per export, never returned) — lab dcompleak (11-21) — IN TEST 11.10-222
dcomp: the presentation worker drops, every 16 ticks (~0.3 s), registered presentations whose window was destroyed, exactly as a target release does (async release off the locks, shared px section unmapped); the app's own Release then destroys the swap chain as on Windows. Premiere makes a new "DroverLord" preview window + windowed D3D12 swap chain each time Export mode opens; DXVK's PresentBase hook registers every windowed chain and register_presentation kept a reference that only a re-registration for the same window or a target release dropped. Windows: nothing but the app holds a windowed chain; DWM drops a destroyed window's content. Kill NEUTRON_DCOMP_DEAD_WINDOW_REAP=0. Files: dcomp device.c. Lab 11.10-221dr, Premiere 2026, 5 H.264 exports + 5 min idle + close, n=2 per arm: kill 1384 -> 1680 MiB (idle 1676, closed 1513; swap chains created 6 destroyed 0; registrations 1 -> 7), fix 1298 -> 1290 (idle 1290, closed 1091; created 6 destroyed 6); every export 4496 frames; 216/217 grow like the kill arm. Photoshop + Illustrator GPU paths render the same in both arms. Not covered: a chain the app keeps after destroying its window (same as Windows).

### patch 227a58 — `…z×227-a58-hkcrmrg` (per-user classes, file types and URL protocols invisible: AutoCAD's sign-in reply never came back) — lab urlproto (11-20) — IN TEST 11.10-222
kernelbase registry.c: HKEY_CLASSES_ROOT is the merged view of HKCU\Software\Classes over HKLM\Software\Classes as on Windows (Wine's own advapi32 test_classesroot* tests, merged upstream with todo_wine + skip, no implementation): opens find the HKCU key first, value reads/writes go to the HKCU key when it exists, new subkeys go under HKLM, deletes take HKCU first, enumeration lists HKCU then HKLM-only entries, handles are tagged (low bits 2) and track their side. Autodesk Identity Manager's adskidmgr scheme, Adobe's adobe+ppro / adobe+aftereffects Frame.io schemes, Animate's per-user .fla types, per-user MSIs now resolve. Kill NEUTRON_HKCR_USER_MERGE=0. Files: kernelbase registry.c, advapi32 tests registry.c (todo_wine removed). Lab 11.10-221hk: advapi32 registry 64-bit 7221 -> 7340 tests, 0 skipped, only change 4 todo passes; 32-bit 7625 -> 7744, same; kill == 221 exactly; shell32/shlwapi assoc tests identical lines; AutoCAD copy `reg query HKCR\adskidmgr\shell\open\command` + `wine start adskidmgr://...` launches Identity Manager (f3, f4) vs "no application associated" (k3, k4); Photoshop .psd launch 0 px 4/4. Not covered (INFERRED): HKLM fallback for missing HKCU values, merged RegQueryInfoKey, HKLM enumeration order, RegDeleteTree's HKLM twin, COM's direct \Registry\Machine opens (per-user COM servers still unseen by CoCreateInstance), Wow64 shared-key list.

### patch 227a57 — `…z×227-a57-actpal` (AutoCAD CLOSE took ~15 s before the Start page) — lab acadfile, his round 47 (11-20) — IN TEST 11.10-222
win32u input.c set_active_window: WM_QUERYNEWPALETTE / WM_PALETTEISCHANGING are sent on activation only when the screen is a palette device (RASTERCAPS RC_PALETTE), and the WM_PALETTEISCHANGING broadcast is a notify message, as on Windows (ReactOS co_IntSendActivateMessages: PUSIF_PALETTEDISPLAY + UserSendNotifyMessage). Before, every activation answered TRUE by AutoCAD's frame broadcast SendMessageTimeout(HWND_BROADCAST, SMTO_ABORTIFHUNG, 2000) and waited on every other thread's windows: 48 sends per CLOSE, five at the full 2 s. Kill NEUTRON_ACTIVATE_PALETTE=0 (old blocking broadcast). Files: win32u input.c. Lab 220p/220af, AutoCAD 2027 signed-in copy, 168 dpi, CLOSE of an unmodified drawing: on 4.2/2.7/4.2 s and 5.8/11.8/4.2 s, off 30.2/19.5/10.3 and 31.7/14.9/14.9 s, stock 220m 16.4/15.0/14.9 and 14.9/14.9; palreg regressions (220af, both arches): stalls 0. Not covered: WM_PALETTECHANGED from RealizePalette (still SendMessageTimeout).

### patch 227a56 — `…z×227-a56-msxmlsi` (AutoCAD hung on close and grew Profile.aws to 131 MB) — lab acadtest, his round 45 (11-20) — IN TEST 11.10-222
msxml3 node.c: insertBefore(x, ref=x) and replaceChild(x, x) leave the node in place and return S_OK + the node (DOM pre-insert / replace rules); before, domnode_insert_domnode unlinked the child and list_add_before'd it in front of its own unlinked entry, making the parent's child list an endless run of that node (save() streamed the same <AcApData> forever, nextSibling never NULL, later siblings lost). AutoCAD calls StorageRoot.replaceChild(AcApData, AcApData) on exit. Kill NEUTRON_MSXML_SELF_INSERT=0 (one ERR "neutron-msxml-self" line names the call, first 3 per process). Files: msxml3 node.c. Lab 220m, AutoCAD 2027 (new drawing, RIBBONCLOSE, RIBBON, title-bar X): fix 2/2 gone within 6 s, Profile.aws 49.5 KB with one <AcApData>; kill 3/3 and stock 220 1/1 hang, Profile.aws +3 MB/s; probe domself "a b c" vs "a b b b ..."; msxml3 domdoc tests 43107, same 25 failures in all arms. Not covered: inserting an ancestor of the parent (cycle) is still not refused.

### patch 227a55 — `…z×227-a55-dwfit` (Storyboard Pro's trial screen: "mu st", "Ac tivate" letter gaps at 168 dpi) — lab sbgap2, his round 44 (11-20) — IN TEST 11.10-222; v3 (kill switch also read from the Unix environment, fix222) IN TEST 11.10-224
dwrite glyph run analyses in GDI_CLASSIC, GDI_NATURAL, NATURAL and NATURAL_SYMMETRIC: the FreeType size is em size x transform scale when the transform only scales (fitting at the device size; was: fitted at the truncated em, then stretched), uninstructed TrueType fonts (Selawik, Wine's Tahoma) load with FT_LOAD_TARGET_LIGHT in the NATURAL modes, and glyph origins split by Windows' rules (NATURAL x nearest sixth, NATURAL_SYMMETRIC y nearest fifth, NATURAL y and GDI x nearest whole pixel; was: truncated) with the fraction in the glyph cache key; GDI-compatible advances round the size for the glyph AND the design-unit conversion; per-face glyph cache 32 KB -> 960 KB while on (NEUTRON_DWRITE_GLYPH_CACHE_KB still overrides). Rotating/shearing transforms, ALIASED, OUTLINE and NATURAL_SYMMETRIC_DOWNSAMPLED untouched. DirectWrite-wide (Direct2D text in Adobe menus/tabs takes the same path). Kill NEUTRON_DW_NATURAL_FIT=0 (all of it, cache size included), read in dwrite.dll from the process's Windows environment and, when the variable is not there, from the Unix environment the process was started with (v3: one unix call; the neutron-gateresolved line names which). Files: dwrite dwrite_private.h, font.c, freetype.c, unixlib.h. Windows round 44 (dwprobe, Segoe UI 17 x 1.75): fix matches Windows on scale (17 x 1.75 == 29.75 x 1), x/y phase counts and change points in all four modes, GDI advances 25.784 16.865 12.885 (t 10.909 vs 9.922: Selawik autohinted). Lab 11.10-221nh, Storyboard trial screen 168 n=2/arm: gap error rms 0.25/0.31 px, 0 pairs >= 1 px vs kill 1.10/1.14, 18+18 pairs; in-app 10 pairs -> 0; Ps/Id/Pr/AE regression: strings end ~1 px further right, no layout change; dwbench 0.82 vs 0.57 ms/frame; dwrite/d2d1 tests 0 new failures. Not covered: y in the GDI modes, ALIASED, bearings in GetGdiCompatibleGlyphMetrics, transforms in the GDI-compatible advance calls, per-stripe ClearType coverage.
v3 (fix222, 11-21; replaces v2 in place, same file name): what was seen (fold222, runtime 222): FL Studio 2026's browser panel (a WebView2 page) drew the Black Friday banner 6085 px differently from 221 with NEUTRON_DW_NATURAL_FIT=0 and all eight 222 switches off; 222 with 221's dwrite drew it like 221. Mechanism: v2 read the switch only from the Windows environment; Chromium (WebView2's msedgewebview2.exe) starts its sandboxed renderer, the process that draws the page's text, with a filtered Windows environment, so the variable never reached it (only the browser process logged the gate line). A Wine process's Unix environment is inherited through fork() whatever its Windows block holds, so v3 falls back to it. Other switches read only from a PE module's Windows environment have the same gap; not changed here. Lab 11.10-222ks (222 + v3 dwrite 64 + 32): dwprobe 64- and 32-bit n=2 per arm, outputs byte for byte: switch off == 221, on == 222; parent clears the Windows variable (cmd /c set NEUTRON_DW_NATURAL_FIT=&&), Unix env =0: 222 (v2) draws the new rules (the miss), v3 == 221 and logs "Unix environment"; FL Studio browser panel vs 221 run 1: 221 run 2 0 / 0 px, v3 + =0 runs 1, 2 banner 0 px, panel 0 px, two gate lines (browser "(environment)", windowless renderer "(Unix environment; ...)"), 222 + =0 banner 12614 px, one gate line; v3 on vs 222 panel 0 px / 3 px one level (run variance); Storyboard Pro trial 168 dpi switch on n=2 per arm: 222 == v3 0 px, gaps L1 rms 0.35 / max 0.86 px, 0 pairs >= 1 px. Fold (fold224): v3 file (md5 e332e980) re-cut with diff -u on main's 223 source with v2 reversed (a55 is the last patch touching dlls/dwrite): 0 offset/fuzz, regenerated file byte-identical; patched dwrite files == fix222's built lab source.

### patch 227a54 — `…z×227-a54-dwsysrp` (DirectWrite default rendering params were constants: gamma 2.0, contrast 0, ClearType level 0, FLAT) — lab fsparity, his fsprobe rounds 42 + 43 (11-19) — IN TEST 11.10-221
IDWriteFactory::CreateRenderingParams / CreateMonitorRenderingParams now come from the system's text settings as on Windows: per display, HKCU then HKLM \Software\Microsoft\Avalon.Graphics\DISPLAYn (GammaLevel /1000, EnhancedContrastLevel /100, GrayscaleEnhancedContrastLevel /100, ClearTypeLevel /100, PixelStructure); without keys gamma 1.8, enhanced contrast 0.5, ClearType level 1.0, grayscale contrast 1.0, rendering mode DEFAULT, pixel geometry from SPI_GETFONTSMOOTHINGORIENTATION. Not ClearType (FontSmoothingType 1) -> level 0 + FLAT (INFERRED). Kill NEUTRON_DWRITE_SYSTEM_RENDERING_PARAMS=0 (upstream constants). Files: dwrite main.c. Windows: round 42 (fsprobe v1) 1.8 / 0.5 / 1.0 / 1 / 0; round 43 (fsprobe2) the same on the default and the per-monitor params, HKCU Avalon.Graphics present with no values, HKLM absent = the no-key defaults. Lab 218fp fix vs kill: fsprobe v1 Type 2 == Windows 13/13 lines, 32-bit agrees, Avalon HKCU-over-HKLM path read; dwrite tests 0 new failures; Photoshop 96/168, InDesign 96 0 px between arms (n=2), Wine's D2D raster output byte-identical. Not covered: rendering mode with smoothing off (Windows may say ALIASED), Wine's d2d1 3x1 ClearType averaging and no alpha-target downgrade.

### patch 227a53 — `…z×227-a53-spictr` (SPI_GETFONTSMOOTHINGCONTRAST answered 0 where Windows answers 1200) — lab fsparity, his fsprobe rounds 42 + 43 (11-19) — IN TEST 11.10-221
win32u sysparams: a stored FontSmoothingGamma of 0 (clean Windows profile and Wine prefix) reads back as 1200 at load time; a value set through SPI_SETFONTSMOOTHINGCONTRAST is returned as set (0 included, user32 sysparams test passes on Windows). DirectWrite's GDI-mode GetAlphaBlendParams gamma = contrast/1000 now 1.2 instead of 0.0. Wine's GDI text gamma (font.c, stored 0 -> 1400) and the written registry default 0 unchanged. Kill NEUTRON_SPI_CONTRAST_DEFAULT=0. Files: win32u sysparams.c. Windows: rounds 42 and 43 both SPI 1200 with registry dword 0. Lab 218fp fix vs kill: fsprobe 1200 / 0 at Type 1 and 2, 64- and 32-bit; sysparams test 171/171 identical failure lines; notepad/message box/winecfg 96 + 168 0 px; Photoshop/InDesign/Premiere never ask for it (0 gate lines). Not covered: an ABSENT value (INFERRED 1200).

### msyh.ttf Hangul advance widths (`build/overlay/fonts/msyh.ttf`, `build/fix-msyh-hangul.py`) — InDesign 2027 in Korean: the menu bar's Korean labels drew their syllables on top of each other — lab lang (11-29) — IN TEST 11.10-235
Wine's msyh.ttf ("Microsoft Yahei" = WenQuanYi Micro Hei, added by wine-tkg's font patch) is the font the CLI's GDI+ CJK font links name for Japanese, Chinese and Korean text drawn by Microsoft's GDI+ (InDesign's menu bar). What was wrong: in that file 11170 of the 11172 Hangul syllables U+AC00..U+D7A3 carry advance 256 of 2048 units while their outlines span 128..1968 (~1840 units); kana, Han and the other two syllables carry 2048. GDI+ (and Wine's GDI / FreeType) advance by that value, so every Korean label was one blob wide. Windows: Malgun Gothic's syllables are full width (font data defect, not a behavior; no Windows probe needed). What changed: only the advance word of those 11170 hmtx records (-> the font's em, 2048, the width its other full-width glyphs have), the hmtx table checksum and head.checkSumAdjustment; same size, 11172 bytes differ, glyph order / outlines / instructions / names / cmap identical (fontTools). Carried as an overlay file like Tahoma's (patch(1) cannot carry a binary diff; the build has FONTFORGE empty and installs the committed srcdir .ttf): build.sh's overlay step copies it over src/wine-git/fonts/msyh.ttf after _prepare. Reproducible: build/fix-msyh-hangul.py (needs python fontTools; not run by the build) on the pinned wine-tkg tree's fonts/msyh.ttf (sha256 999207b9bcd84f38…, = 11.10-234's share/wine/fonts/msyh.ttf) gives build/overlay/fonts/msyh.ttf sha256 5c326d9b0b888f52… (== lang's font/msyh.ttf). License: COPYING.msyh already travels in licenses/wine. No kill switch (data file; the old file is the 999207b9 one above). Lab lang, InDesign 2027 installed in Korean with CLI 05c918a: menu bar overlapping 2/2 on 234, readable 2/2 on lab runtime 11.10-234k (= 234 + this file, wine.inf untouched); Photoshop Korean 11 menus on 234k. English/German/Japanese/Chinese text: glyphs untouched by construction. Not covered: the 232 other (non-Hangul) glyphs whose advance is under 0.6 of their outline (not looked at).

### Tahoma strike tables renamed EBLC/EBDT -> bloc/bdat (`build/overlay/fonts/tahoma.ttf`, `build/overlay/fonts/tahomabd.ttf`, `build/tahoma-strikes-retag.py`) — Photoshop's small panel labels 1-bit aliased at 96 dpi under ClearType — lab psct (11-19) — IN TEST 11.10-220
Photoshop reads the font FILE (GetFontData and the file on disk that HKLM ...\Fonts names in the running runtime); when Windows says ClearType and the file has an embedded bitmap strike (EBLC/EBDT) at the label's ppem, it draws that text through GDI with lfQuality NONANTIALIASED + ETO_GLYPH_INDEX = the strike, 1-bit. Wine's FontForge-built Tahoma/Tahoma Bold carry strikes at 8-13, 15, 16 ppem; Microsoft's Tahoma has none (his Windows 11, psprobe round 41: no strikes, hinted). The two table RECORDS are renamed to Apple's names for the same tables (bloc/bdat), the directory re-sorted, head.checkSumAdjustment recomputed; no table's bytes, offset, length or checksum change. FreeType reads bloc/bdat as before (psprobe: identical pixels and widths at q3/q4/q5), GetFontData('EBLC'/'EBDT') fails as on Windows. Carried as overlay files (a patch cannot carry a binary diff; patch(1) refuses git binary diffs; the build has FONTFORGE empty and builds out of tree, so makedep installs the committed srcdir .ttf and never regenerates it from tahoma.sfd). Files = 219's (066be33f… / 1dd48916…) run through build/tahoma-strikes-retag.py (= psct's wine-tahoma-strikes-retag.py; --check, --restore gives the originals back byte for byte): tahoma.ttf sha256 1e8f4bce…, tahomabd.ttf a87f3164… (== psct's tested 11.10-218pv, == `git apply` of psct's tahoma-strikes-bloc-bdat.mypatch). No kill switch (data). Lab 218pb vs 218sx, Type 2: Ps 96 dpi labels smooth 2/2 vs 1-bit 2/2, 168 dpi 0 px; notepad/message box/winecfg 0 px; InDesign Preferences labels now smooth (its own strike text), reflow up to ~10 px, nothing clipped. Not covered: other Wine data fonts with strikes (none on Photoshop's path in the lab).

### patch 227a52 — `…z×227-a52-ctreg2` (Photoshop options bar shifts between ClearType and grayscale; Toon Boom License Wizard "AC TIVATE"; host fontconfig decided smoothing) — lab selawik2 + psct, his psprobe round 41 (11-19) — IN TEST 11.10-220
REPLACES selawik2's cleartype-registry.mypatch (never folded; do not apply both). Part 1 (selawik2): the prefix's FontSmoothing / FontSmoothingType / FontSmoothingOrientation and lfQuality decide the smoothing, not the host's fontconfig default. Kill NEUTRON_FONT_SMOOTHING_REGISTRY=0. Part 2 (psct): a TrueType face without instructions (Wine's Tahoma, Selawik) has ONE advance per size at every lfQuality, as Windows (Tahoma/Tahoma Bold/Segoe UI at -9..-21 px, q3 = q4 = q5 in all 24 rows): every outline load uses the light target; where the font has a strike for the ppem (EBLC/EBDT or bloc/bdat), the strike glyph's advance is the advance for every format. Kill NEUTRON_ONE_ADVANCE_PER_SIZE=0. Files: win32u font.c, freetype.c. Lab 218pv (= 218pb + this) rule vs kill n=2: Ps 96 options bar Type 1/Type 2 constant +2 (was +2 then +3), Layers column 0 px within arms; 168 == before; wizard Type 1 "ACTIVATE" even vs "AC TIVATE"; notepad/message box/winecfg text narrower (Tahoma on its strike advances), nothing clipped; Tahoma -12 q3 "Normal" hash == Windows. Not covered: Tahoma Bold strikes wider than MS bold; 2 px step at Photoshop's first button group in both arms; hinted/CFF fonts and DirectWrite untouched.

### patch 227a51 — `…z×227-a51-mfh264` (DaVinci Resolve 21.2 Deliver H.264: "Cannot find appropriate codec for encoding the video frame") — lab resolve3, his Windows probe rsencw round 40 (11-19) — IN TEST 11.10-220
winegstreamer's H.264 encoder MFT made usable the way Windows' is: ICodecAPI with Windows' defaults (mf/tests test_h264_encoder) mapped to x264enc / nv*h264enc / openh264enc properties, GetInputStatus / GetOutputStatus, MF_MT_MPEG_SEQUENCE_HEADER (Annex B SPS+PPS) once the input type is set, MFSampleExtension_DecodeTimestamp on output, PTS/DTS mapped back from the encoder's 1000-hour segment and set by Windows' measured rule (DTS = k-th input time; PTS on the frame-rate grid + the encoder's reorder delay). mf/tests/transform.c: the 15 h264enc ICodecAPI todos removed. Kill NEUTRON_MF_ENCODER_CODECAPI=0 (old stubs, raw times). Lab 216r3: F6, F7 (nvh264enc) + X9 (x264enc) "Finished recording 150 frames", decode clean, DTS strictly increasing, edit media time 0, 38 dB vs source; kill K6 (and K1, K4, base B1) "WMF Encoder cannot be initialized" / no file; probe DTS == Windows 18/18. Not covered: GStreamer's 2-frame reorder delay vs Windows' 1 (PTS one frame later), mid-stream ICodecAPI changes, no HEVC encoder MFT.

### Selawik 1.01 in the runtime (`build/overlay/fonts/selawk*.ttf`, `build/licenses/selawik/LICENSE.txt`, `build/package.sh`) — the "Segoe UI" stand-in, owner's decision (11-19) — IN TEST 11.10-219
The five original TrueType files of Microsoft's Selawik_Release.zip 1.01 (sha256 selawk e9d98518…, selawkb f0db5e17…, selawkl 8e19d073…, selawksb 0a9e9d05…, selawksl 86209603…), untouched (SIL OFL 1.1: a renamed or altered font may not be called Selawik), installed by package.sh into share/wine/fonts with licenses/selawik/LICENSE.txt and a licenses/README line. Wine loads that folder in every prefix, so GDI, DirectWrite and Microsoft's GDI+ see the family with no per-prefix copy (lab selawik: files merely copied into windows/Fonts are invisible to DirectWrite and GDI+). The CLI aliases "Segoe UI" to it (Replacement Adobe Clean, Selawik, Tahoma; FontSubstitutes = the first TrueType-only one). System UI fonts (WindowMetrics) unchanged: undecided (selawik2). Lab selawik on 218sw: InDesign/Animate/Illustrator menu bars readable in Selawik 2/2 each, PS/Pr/AE pixel-identical, VEGAS starts 2/2 (+ Adobe-Clean-both-formats prefix 2/2), PT counter whole 2/2.

### build wiring (external/sources.conf, external/build-external.sh) — nvenc patches column, nvcuda/nvenc marker gates, nvcuda64.dll in the driver store — IN TEST 11.10-219
sources.conf: nvenc now takes patches/nvenc (vgpu2). build-external.sh: nvcuda gate + NEUTRON_CUDA_SEM_FORGET, NEUTRON_CUDA_D3D11_TWIN, NEUTRON_CUDA_ARRAY_FORMAT, NEUTRON_CUDA_UNMAP_SYNC; new nvencodeapi64 gate NEUTRON_NVENC_D3D11 / _INPUT_FORMATS / _ASYNC_CAPS; natives row (lab resolve) stages the nvcuda bridge a second time as system32/DriverStore/FileRepository/nv_dispi.inf_amd64/nvcuda64.dll, where NVIDIA's own CUDA loader (DaVinci Resolve ships it) looks after 227a47's DRIVERIMAGEPATH answer; the unchanged CLI stages it (lab: real `prefix provision`, Rs3).

### external: dxvk `0011-neutron-alloc-info.patch` — CreateSharedHandle publishes the allocation size/offset for every shared texture (lab vgpu4, 11-19) — IN TEST 11.10-219
nvcuda's shared twin (nvcuda 0005) is created shared in processes without NEUTRON_DXVK_EXPORT_TEXTURES, and needs the real Vulkan allocation size and offset to import it; that private data was published only with the variable =1/2. Private data only; no allocation or sharing change. Supersedes vgpu2's export-on-interop (export mode 2: Premiere +~250 MiB GPU memory after an export, every session). No kill switch of its own (NEUTRON_CUDA_D3D11_TWIN=0 stops the twin).

### external: nvenc `0001-neutron-d3d11-sessions.patch` — NVENC for D3D11 sessions (VEGAS Pro 2027 "Hardware Encoder: NVIDIA" rendered on the CPU) — lab vgpu/vgpu2 (11-18) — IN TEST 11.10-219
D3D11 encode sessions run over CUDA (the D3D11 texture through the CUDA interop), D3D11 input formats, async-encode caps answered as Windows. Lab 215vh: fix 1743 NvEncEncodePicture, nvidia-smi enc>0; kills NEUTRON_NVENC_D3D11=0, NEUTRON_NVENC_INPUT_FORMATS=0, NEUTRON_NVENC_ASYNC_CAPS=0 2/2 each: 0 EncodePicture (MainConcept CPU size). First Neutron patch for nvenc (sources.conf column above).

### external: nvcuda `0004-neutron-sem-forget.patch` + `0005-neutron-d3d11-interop-twin.patch` — VEGAS Pro 2027 clip import + NVDEC through a shared twin (lab vgpu, vgpu2, vgpu4; 11-18/19) — IN TEST 11.10-219
0004: a destroyed external semaphore is forgotten (VEGAS's clip import). Kill NEUTRON_CUDA_SEM_FORGET=0. 0005: cuGraphicsD3D11RegisterResource of a texture not created SHARED_NTHANDLE registers a shared twin (same size/format) created on its device; map copies texture -> twin (waits), unmap syncs the stream and copies back; map flags tracked; multithread protection turned on once; CUarray format per DXGI format (NEUTRON_CUDA_ARRAY_FORMAT=0), unmap stream sync (NEUTRON_CUDA_UNMAP_SYNC=0). Kill NEUTRON_CUDA_D3D11_TWIN=0. Lab 215vn: VEGAS 12/12 registrations via the twin, 150 cuvidDecodePicture over the clip (n2) vs kill 0 registered, 0 decodes 2/2; Premiere GPU memory 1074/1136, 1067/1129 = 215 (mode-2 build 1386 after export). Not covered: textures with mips/arrays/MSAA; two extra GPU copies per map/unmap of a registered non-shared texture.

### patch 227a50 — `…z×227-a50-cplx` (DaVinci Resolve quits at the first second of playback: "unimplemented function ucrtbase.dll.cabsf") — lab resolve2 (11-19) — IN TEST 11.10-219
cabs/cabsf/cabsl, conj/conjf, cexpf, csqrtf, cpow, _Cmulcc/_Cmulcr/_FCmulcc/_FCmulcr implemented in msvcrt/math.c (ucrtbase + msvcr120; were stubs; Resolve's AmbisonicsBridge.dll and saf_mkl imports). Finite values as the UCRT; Annex G special cases not all mirrored. No kill switch. Lab 216r2: probe/cplx.exe all correct; Resolve before 1/1 abort at playback, after 1/1 played to the clip end. Applies on 227a49.

### patch 227a49 — `…z×227-a49-oclenv` (DaVinci Resolve "No Supporting GPUs Found" on the RTX 5070) — lab resolve2 (11-19) — IN TEST 11.10-219
The CLI sets AMD_OCL_BUILD_OPTIONS_APPEND for every launch (#44, ROCm); Wine copied it into the Windows environment. Resolve treats any of twelve GPU-debugger/profiler variables (that one included) as "LsManager.-2.NumGPUs = 1" and refuses to start. AMD_OCL_BUILD_OPTIONS(_APPEND) join Wine's host-only variables (is_ignored_env_var): the Unix environment keeps them (ROCm still reads them), WINE-prefixed import still works. Kill NEUTRON_HIDE_HOST_OCL_ENV=0. Lab 216r2: fix F1, F2 CUDA board manager + Project Manager vs kill K1, K2 the fatal dialog; envprobe fix 2/2 hidden from getenv_s in parent and child, Unix environ keeps it.

### patch 227a48 — `…z×227-a48-pciloc` (Windows parity: the GPU's real PCI location; Control\Video\{VideoID}\Video) — lab resolve2 (11-19) — IN TEST 11.10-219
win32u reads VK_EXT_pci_bus_info: DEVPKEY BusNumber (real bus, was the GPU index), Address, LocationInformation; writes the volatile Video key (Driver = SPDRP_DRIVER string, DeviceDesc, Service=nvlddmkm for NVIDIA; his round-37 Windows values). setupapi answers SPDRP_BUSNUMBER / SPDRP_ADDRESS (REG_DWORD) from the DEVPKEYs (both always failed). Kills NEUTRON_GPU_PCI_LOCATION=0, NEUTRON_GPU_VIDEO_KEY=0, NEUTRON_SETUPAPI_PNP_LOCATION=0 (a kill arm needs a prefix that never ran the fix). Lab: probe bus 1 dev 0 fn 0 = lspci 2/2, each kill reverts its part; Resolve GPUDetect "Win32: 1" vs 0 -- parity, not the start blocker. Not covered: AMD/Intel Service, FeatureScore; GUIDs upper case. Applies on 227a47.

### patch 227a47 — `…z×227-a47-qryreg` (DaVinci Resolve "supports CUDA -1.-1": NVIDIA's own CUDA loader finds no driver) — lab resolve (11-19) — IN TEST 11.10-219
D3DKMTQueryAdapterInfo(KMTQAITYPE_QUERYREGISTRY) answered (was "type 48 not handled"): ADAPTERKEY from the adapter's Class key, DRIVERSTOREPATH / DRIVERIMAGEPATH = the vendor's DriverStore package folder (+ its kernel driver file), SERVICEKEY Status FAIL; the display class key gets ProviderName. Resolve's bundled nvcuda.dll loader then loads nvcuda64.dll from that folder (staged by the build wiring row above). Kills NEUTRON_D3DKMT_QUERYREGISTRY=0, NEUTRON_GPU_PROVIDER_NAME=0. Lab 216rs: fix a1, a2 "supports CUDA 13.5", provider 'NVIDIA' vs kill k1, k2 CUDA -1.-1 / p1, p2 provider ''; cuprobe on Resolve's loader cuInit 0 2/2 vs 100 2/2. (The start refusal itself was 227a49.)

### patch 227a46 — `…z×227-a46-sesstrt` (GNOME/mutter 51 killed Lightroom Classic at start: "xdg_session_v1@46: error 2: Tried to restore an already mapped toplevel", since 227a04) — lab fold218 + gsess (11-19) — IN TEST 11.10-219
Every commit of a wayland_surface's wl_surface is recorded; clear_role no longer commits a never-committed wl_surface; restore_toplevel only for the first toplevel of a never-committed wl_surface (a committed one is not put in the session); a window shown again gets remove_toplevel + add_toplevel of its name (never restored twice in a process) -- the strictest reading of xdg-session-management-v1 on every compositor. Named KWin change: within one run a hidden-and-re-shown window is placed as a new one, not put back at its pre-hide place (Media Composer's main window per project open); between runs unchanged. Sub-switch NEUTRON_WAYLAND_SESSION_STRICT=0 (227a04 behavior); NEUTRON_WAYLAND_SESSION=0 unchanged. Lab: mutter 51 stock died 1/1 (+fold218 2/2), fix alive at 60 s 4/4 launches, 2nd launch restored 2/2, STRICT=0 died 4/4; KWin restore probe + PS maximized on Virtual-1 2/2 each; sway no change.

### patch 227a45 — `…z×227-a45-msidlg` (Toon Boom Harmony / Storyboard Pro installer finish page: link buttons cut to one line, "se Activation Tu") — lab sbp, his Windows probes msibtn/msibtn2 (11-19) — IN TEST 11.10-219
msi PushButtons get Windows' styles (WS_GROUP | BS_MULTILINE; the focused PushButton BS_DEFPUSHBUTTON, else Control_Default's), an empty TextStyle color no longer passes 0x80000000 to SetTextColor (no pixel change), a TOP-LEVEL dialog's EndDialog Return is success (was 1626; SpawnDialog children unchanged). Kills NEUTRON_MSI_BTN_MULTILINE, NEUTRON_MSI_BTN_DEFAULT, NEUTRON_MSI_NULL_COLOR, NEUTRON_MSI_RETURN_OK (=0). Lab 216m: msibtn2 fix 2/2 == Windows styles exactly, kill 2/2 old; real Storyboard Pro install finish page fix 4/4 wrapped labels, kill 4/4 = plain 216 pixel-exact; Wine msi package tests 4644/0 both. Not covered: transparent heading black on the dark theme (Windows' logic), 168-dpi dialog unit scale (Tutorial line on the edge, QuickTime 4th line cut).

### patch 227a44 — `…z×227-a44-rdrkeep` (VEGAS Pro 2027: main window blank grey under the render box) — lab vgpu3/vgpu4, his Windows probe redraw34 (11-18/19) — IN TEST 11.10-219
get_window_surface() keeps a top-level's real surface while WM_SETREDRAW FALSE has cleared WS_VISIBLE (unless it is being hidden or holds only the dummy surface); the frame's pixels survive child create/destroy churn, as Windows keeps the redirection surface (probe: old pixels stay with 0 WM_PAINT). Kill NEUTRON_REDRAW_OFF_KEEP_SURFACE=0. Lab 215vm: fix m1, m2 drawn vs kill mk1, mk2 blank (0.0 std-dev) 2/2; 7/7 blank on every earlier build. Not covered: GetPixel while redraw is off returns the old pixel (Windows CLR_INVALID).

### patch 227a43 — `…z×227-a43-mbsncat` (VEGAS Pro 2027 "Problem Report" when GPU acceleration starts: stub ucrtbase _mbsncat_s) — lab vgpu (11-18) — IN TEST 11.10-219
_mbsncat_s / _mbsncat_s_l implemented (msvcr80-120, ucrtbase, _o_ forms). Kill NEUTRON_MBSNCAT_S=0 (raises the stub exception, A/B only). Lab 215vg: fix 2/2 editor + playback, kill 2/2 Problem Report.

### patch 227a42 — `…z×227-a42-clextsz` (VEGAS Pro 2027 offers only "Off" for GPU acceleration) — lab vgpu (11-18) — IN TEST 11.10-219
opencl filter_extensions() counted the rest of the host string per extension (5981 bytes for ~950); VEGAS reads CL_PLATFORM_EXTENSIONS into 4096 bytes, got CL_INVALID_VALUE, "Devices: 0". Exact strlen + 1 now (as a Windows ICD). Kill NEUTRON_CL_EXACT_EXT_SIZE=0. Lab 215vg: fix 2/2 RTX 5070 listed, kill 2/2 "Devices: 0".
> 227a42-227a50 regenerated with diff -u on main's 218 source (each body identical to its agent's file, header unchanged); sequential apply on a fresh 218 copy 0 offset/fuzz; check-patch-order OK (same 9 review flags as before). External patches regenerated on fresh pinned checkouts + the existing patches, git apply --check OK in order.

### patch 227a41 — `…z×227-a41-rawdpi` (AutoCAD 2027 on the 100% screen: clicks never reach its Privacy Settings dialog, the keyboard works) — lab acad2/acad3 on his output layout (11-17/18) — IN TEST 11.10-218, 11.10-219
Lab-found on his layout (175% screen + 100% screen, each with a 32 px top panel). AutoCAD is system-dpi aware (168). Its owned Privacy dialog follows the main window onto the 100% screen through neutron_follow_owned, which calls set_raw_window_pos from a per-monitor-aware scope; the raw rect was converted at the thread's dpi (0 = no scaling) and set_window_pos does not map a per-monitor caller into a DPI-virtualized window, so raw (4537,522) was stored as the dialog's virtual rect, which lies between the two screens in virtual coordinates. win32u counted the dialog on the 175% screen (presented 800x548 on the 100% output) while wineserver routed each click through the 100% screen's mapping to the disabled main window. Windows converts a per-monitor caller's physical coordinates into a DPI-virtualized window's own. set_raw_window_pos now converts in the window's own DPI context when the window is not monitor-aware and the caller's dpi differs (thread context restored after); monitor-aware windows unchanged. NEUTRON_RAWPOS_WINDOW_DPI=0. Lab runtime 215a3 (215 + this): both boxes untick + OK 2/2 vs kill 2/2 and stock 215 2/2 unchanged; the dialog on the 175% screen 2/2 OK; Harmony License Wizard, Affinity main + Welcome, Photoshop 2026 maximized on V1: rects identical to 215 (n=1 each). Not covered: set_window_pos itself still does not map a per-monitor caller's coordinates for a DPI-virtualized window (upstream behavior); AutoCAD's black strip on a panel-less 100% screen (acad3 item 2, no fix). Applies on 227a40.

### patch 227a40 — `…z×227-a40-noptrwp` (a process ended with "Failed to read events from the compositor" after SetCursorPos/ClipCursor on a seat with no pointer) — lab ink (two Photoshop runs) + fold216 (11-18) — IN TEST 11.10-216
Lab-found, not reported by him. WAYLAND_ClipCursor sent wp_pointer_warp_v1.warp_pointer with pointer->wl_pointer == NULL when the seat had no pointer (tablet-only/touch-only seat, mouse unplugged, nested KWin without a fake-input client); libwayland refused to marshal it ("null value passed for arg 1"), marked the display failed and the next event read terminated the process. wayland_set_cursor had the same hole (wl_pointer.set_cursor on a NULL proxy for a NULL hwnd). Windows keeps a program running without a mouse (SetCursorPos/ClipCursor succeed). While there is no wl_pointer the warp (and its forced-lock fallback) is skipped and dropped, and set_cursor skips the wl_pointer part (tablet-tool cursor still set); first 3 skips log "neutron-warpguard" at ERR. NEUTRON_WARP_NOPTR_GUARD=0. Probe warpprobe.exe (fold216/warp, lab runtime 215wg): no pointer fix 3/3 run to the end vs kill 2/2 marshal error + "terminating process" when a pointer appeared; with a pointer fix 2/2 == kill 2/2 (6 identical warp requests). Not covered: why Photoshop's dialog appeared in ink's runs; a pointer that appears later does not get the dropped warp. Applies on 227a39.

### patch 227a39 — `…z×227-a39-ptrpen` (Photoshop on Windows Ink gets no pressure: "Why does neutron have to flip a switch manually when pen pressure is automatically detected and applied on Windows?") — lab ink + his Cintiq checks (pressure, eraser, panels, side button) (11-18) — IN TEST 11.10-216
winewayland fed the pen to Windows only as WinTab packets + plain mouse events, so a program on the Ink path (Photoshop with useWinTab=0, Windows' default) drew without pressure. A process that never opens a WinTab context now also gets each tool frame as one pen POINTER input (WM_POINTERENTER/UPDATE/DOWN/UP/LEAVE, PT_PEN, pressure 0..1024, tilt, rotation, barrel/inverted/eraser flags) before the frame's mouse event, which carries the 0xFF515700 pen signature; wineserver gives each tool a pointer id while in range, targets the window under the pen (the DOWN window until UP) and merges waiting UPDATEs into history; win32u/user32 answer GetPointerType/Info(+History/Frame)/PenInfo(+History/Frame)/Devices/DeviceRects/DeviceProperties/RawPointerDeviceData/CursorId and SkipPointerFrameMessages (7 new user32 exports). WinTab programs: nothing changes (byte-identical packets and mouse stream). The lower side button held in the air is a contact of its own with SECONDBUTTON (Photoshop's brush picker), own switch NEUTRON_PEN_HOVER_CLICK=0. Kill switch NEUTRON_POINTER_PEN=0 (diag NEUTRON_POINTER_PEN_DIAG=1). Probe inkprobe.exe fix 4/4 324 pointer messages vs kill 3/3 0; Photoshop Ink path tapered 6/6 vs kill uniform 4/4; WinTab probe packets fix == kill == 215; Photoshop WinTab path tapered both arms; side button picker 4/4 vs 0/4. Not covered (header): RealTimeStylus/WinRT pen apps, WM_POINTERDEVICE*/ACTIVATE/CAPTURECHANGED, new WoW64 struct conversion, pen pointers to another process's child, winex11. Applies on 227a38.

### patch 227a38 — `…z×227-a38-tabcur` (Neutron#56: "When pen tablet are used the cursor suddenly changed to cross shaped made it hard to use for drawing purposes.") — lab penc + his Cintiq check (11-18) — IN TEST 11.10-216
winewayland never set a cursor for a tablet tool (no zwp_tablet_tool_v2.set_cursor, no cursor-shape get_tablet_tool_v2), so KWin showed its fallback crosshair for the pen while the mouse got the Win32 cursor. Each tool now gets its own cursor surface + shape device, set at proximity_in, at every SetCursor for the window under the tool and over another process's child (published shape), with the tool's proximity serial. NEUTRON_TABLET_CURSOR=0 (diag NEUTRON_TABLET_CURSOR_DIAG=1). Probe curprobe.exe fix 5/5 = the probe's cursor per phase, byte-identical to wl_pointer's, vs kill 3/3 + 214 4/4 0 tool requests; Photoshop brush outline / precise / eraser cursors on the pen; pressure-neutral (press: WinTab packet stream byte-identical fix/off/214, Photoshop taper identical). Not covered: over another process's child the pen shows the last published shape (same limitation as the pointer).

### external: vkd3d-proton `0005-neutron-linear-image-alias-flag.patch` — AutoCAD 2027 "Graphics Configuration - Display Driver Error" on its first launch, then quits — lab acad/acad2 (11-17) — IN TEST 11.10-215
AutoCAD's first-run graphics certification creates five R32G32B32_FLOAT Texture2Ds; NVIDIA has no optimal tiling for that format, so vkd3d-proton makes them LINEAR, and since maintenance11 it adds VK_IMAGE_CREATE_ALIAS_SINGLE_LAYER_DESCRIPTOR_BIT_KHR, which the driver refuses on a linear image (vkCreateImage -11, CreateCommittedResource E_FAIL). Windows' D3D12 creates them. The flag is left off for linear images (one layer, one mip) and their views get the pre-maintenance11 NVIDIA 2D->2D_ARRAY treatment; optimal-tiled images unchanged. NEUTRON_VKD3D_LINEAR_ALIAS_FLAG=0 (build-external.sh's d3d12core marker gate learns it). First launch dialog 0/2 vs kill 2/2 (5 x -11 each); stock 214 dialog every first launch (1/1 + 3/3 + acad 2/2). Not measured: other vendors (flag now off for linear images on every vendor; view remap NVIDIA-only).

### patch 227a37 — `…z×227-a37-ggodraw` (Toon Boom Harmony's License Wizard loses the left stem of letters: "Emai", "Passwo-d", "_icenses") — lab tb (11-17) — IN TEST 11.10-215
A DPI-unaware Qt 6.4 app draws Tahoma black-and-white at 96 dpi from Wine's embedded bitmap strikes, but GGO_METRICS measured the outline, whose black box starts one pixel right of the strike at 16 ppem; Qt sizes each glyph image from GGO_METRICS and the stem fell outside. On a DC whose text draws black-and-white, GGO_METRICS now takes its black box and origin from GGO_BITMAP of the same glyph (advance unchanged); antialiased/ClearType DCs untouched (Windows' Tahoma has no strikes: metrics and drawn glyph agree). NEUTRON_GGO_METRICS_DRAWN=0. Probe ggo.exe 86 METRICS!=BITMAP lines on 214, 0 fixed; License Wizard whole 2/2 vs kill broken 2/2 (214 4/4 broken). Not covered: strike glyph advances ("LIC ENSE" spacing).

### patch 227a36 — `…z×227-a36-zonepar` (AutoCAD 2027 opens with no ribbon, command line or status bar, then ".NET Assertion Failed: Failed to get status bar item with key AcSbGridDisplay") — lab acad/acad2 + his Windows probe mapzone.exe (11-17) — IN TEST 11.10-215
WPF asks MapUrlToZone for every image URI and throws on a negative zone; AutoCAD's ribbon resource images are res:///… URLs (empty authority), which Wine's no-host rule gave URLZONE_INVALID, so the whole resource dictionary failed. Windows (his box): zone 3 for res:///…, res://missing.dll/x and http:///x; CoInternetParseUrl(PARSE_SECURITY_URL) of an unresolvable res: URL is E_FAIL. "scheme://" + empty host now takes the domain/ProtocolDefaults lookup ("http:host"/"http:/host" keep URLZONE_INVALID, as Wine's Windows-verified tests expect); urlmon's CoInternetParseUrl maps a handler's MK_E_SYNTAX to E_FAIL (mshtml's own ParseUrl unchanged). NEUTRON_URLMON_ZONE_PARITY=0. mapzone.exe = Windows lines exactly vs kill/214 old lines; urlmon tests 0 failures in all 3 arms; AutoCAD later launch: licensing screen, no assertion 2/2 vs kill 2/2 assertion. Not covered: GetSecurityId for empty-authority URLs.

### patch 227a35 — `…z×227-a35-rfc3161` (WinVerifyTrust: an RFC 3161 time stamp's time is the signing time) — lab acad (11-17) — IN TEST 11.10-215
Windows parity only, not needed for AutoCAD under Wine: Autodesk's cert (valid 2025-07-08..2026-07-07, RFC 3161 stamp 2026-02-03) now builds its chain at the stamp time (status 0) instead of Wine's 1/1/1601 "system time" on the blob path (status 1). NEUTRON_WINTRUST_RFC3161=0. n=1 trace each way; AutoCAD passes with the kill switch 2/2. Not covered: the stamp's own signature is not verified. Applies on 227a31.

### patch 227a34 — `…z×227-a34-svcses0` (AutoCAD 2027 install: "Autodesk CER Service" never starts, cer.msi 1627, the bundle rolls back) — lab acad (11-17) — IN TEST 11.10-215
Go's svc.IsWindowsService() (like .NET's) answers "service" only when the parent is services.exe in session 0; Wine put every process in session 1, so cer_service.exe never called StartServiceCtrlDispatcher and services.exe gave up (1053). Other processes now see system processes (services.exe, started services, winedevice, plugplay, unsecapp) in session 0 in SystemProcessInformation and ProcessSessionInformation; a process's own view stays session 1 (PEB, token, object directory; moving it would cut Local\ objects shared with the user's programs). NEUTRON_SVC_SESSION0=0 (environment of the process that starts wineserver). Rev 2: on 2/2 RUNNING vs off 2/2 STOPPED after 11 s; rev 1 on 2/2 vs off 2/2, stock 214 2/2 STOPPED.

### patch 227a33 — `…z×227-a33-appkey` (AutoCAD 2027 install "Error 4000", part 2 of 2: RegLoadAppKeyW was a stub) — lab acad (11-17) — IN TEST 11.10-215
The stub returned 0xdeadbeef, so AdixHandler's open of the package's registry.dat failed (E_HANDLE). Now NtLoadKey under \Registry\A\neutron-appkey-<pid>-<tick>-<n> (SeRestorePrivilege for the call) and NtOpenKeyEx with the caller's access, as Windows' application hives. NEUTRON_APPKEY=0. Load + open 2/2 vs kill 2/2 0xdeadbeef; real install: AutoCAD Shared 2027 installed (48 packages). Not covered: the hive stays loaded until wineserver exits; no write-back. Needs 227a32.

### patch 227a32 — `…z×227-a32-regf` (AutoCAD 2027 install "Error 4000", part 1 of 2: binary registry hives) — lab acad (11-17) — IN TEST 11.10-215
The .adix package carries Registry.dat, a Windows binary hive; wineserver's load_registry read only Wine's text format (RegLoadKey 1017). load_regf() reads nk/vk/lf/lh/li/ri/db cells into the target key, as NtLoadKey mounts any hive on Windows. NEUTRON_REGF=0 (environment of the process that starts wineserver). Load 3/3 vs kill 1017 2/2. Not covered: no write-back to the file; security descriptors, class names and stored times ignored.

### patch 227a31 — `…z×227-a31-p7xblob` (AutoCAD 2027 web installer stops at 4%: "Install error ... Error 4005", package "AutoCAD Shared 2027") — lab acad (11-17) — IN TEST 11.10-215
Autodesk's MSIX SDK checks the signature origin with WinVerifyTrust(WTD_CHOICE_BLOB, P7X SIP) on AppxSignature.p7x; Wine: "SoftpubLoadMessage unimplemented for 3" -> unknown origin -> 0x8BAD0042. Windows hands the blob to the SIP gSubject names. SOFTPUB_LoadBlobMessage (SIP from gSubject, MSSIP_ADDINFO_BLOB), a P7X branch in CryptSIPGetSignedDataMsg, the P7X SIP registered in DllRegisterServer (wineboot -u re-registers wintrust). NEUTRON_WINTRUST_BLOB=0. msixprobe (Autodesk's own msix.dll) 214 fail 2/2, fix pass 2/2, kill fail 2/2; real install passed the signature step 4/4. Not covered: blob member data not hashed (the MSIX SDK checks the digests itself); P7X SIP has no Put/Create/Verify.

### patch 227a30 — `…z×227-a30-unminim` (VEGAS Pro 2027 opens with every pixel black) — lab vegas/vblack (11-17) — IN TEST 11.10-215
Not black: minimized. VEGAS shows its main frame minimized at startup and maximizes it later; winewayland sent xdg_toplevel.set_minimized, xdg-shell has no un-minimize request, so KWin kept it minimized (the black was the empty desk). And any configure of a minimized toplevel was taken for a taskbar restore (SC_RESTORE ~1 s after the app minimized it). When the application itself restores a window we minimized, a new xdg_toplevel is mapped (as hide + show); only an ACTIVATED configure counts as the compositor's restore; other configures of a Win32-minimized window are acked only. NEUTRON_APP_UNMINIMIZE=0. VEGAS drawn 7/7 runs (f2-f5, s1, s2, mf1) vs kill 4/4 black, 214 7/7 black; harness gdipf min->max and self-min + KWin restore both as Windows. Not covered: a compositor un-minimizing without activating. In 215 it sits on 227a26/a28's winewayland (separate hunks; tested alone on 214).

### patch 227a29 — `…z×227-a29-wplwork` (GetWindowPlacement/SetWindowPlacement in workspace coordinates for top-level windows) — his words for the family: "When I used meta shift left to move it to the main monitor it appeared off screen and the wrong scale." + lab wplace (11-17) — IN TEST 11.10-215
Wine used screen coordinates for rcNormalPosition; Windows uses workspace coordinates (screen less the work area's offset from the monitor corner) for a top-level window without WS_EX_TOOLWINDOW, and Qt converts as on Windows, so each round trip moved a window by the work-area offset under a top panel. Mapped at the API boundary only (Get: screen -> workspace, Set: back), by the rect's monitor, in the caller's dpi; win32u's own callers keep screen coordinates. NEUTRON_PLACEMENT_WORKSPACE=0. Probe wpl.exe = documented rule at every step 2/2 vs kill 2/2 = 214. Does NOT change Media Composer's restored rect (its +56 is its own arithmetic, the same on Windows with a top taskbar, INFERRED). Not covered: ptMinPosition/ptMaxPosition, Get/SetInternalWindowPos stay screen. Applies on 227a25.

### patch 227a28 — `…z×227-a28-frmfit2` (Media Composer's main window past the work area after New Project / its own Restore / Meta+Shift; Boris FX Hub opened half off screen) — his words for the family: "When I used meta shift left to move it to the main monitor it appeared off screen and the wrong scale." + lab place3/mcb3/wplace (11-17) — IN TEST 11.10-215
KWin places a new window itself, keeps the frame's top-left when the client grows, and restores its own remembered place on un-maximize; Windows puts a created/shown/resized/restored top-level where its Win32 rect says. When a normal toplevel commits a new size, is first shown, or makes its first normal commit after maximized/fullscreen, the frame is probed (two unmapped xdg_popups) and moved with org_kde_plasma_surface.set_position to the application's place (Win32 rect on the compositor's output) if it ran past the work area, or on a re-show/restore the app placed it itself meanwhile; nothing during a Meta+Shift move; otherwise KWin's place (the user's) stays. Replaces place3's frame-fit (least-distance fallback gone). NEUTRON_FRAME_FIT=0 (NEUTRON_FRAME_FIT_DBG=1 logs). MC restored main = app's place 2/2 (f4, f5) vs kill 137,109/1058,317 off screen 3/3; owner's sequence Composer 0,32 2/2 (o5, o6) vs kill 2/2 off; probe restore rf 2/2 + uf 2/2 vs kill 3/3 KWin's place; Harmony fix = kill (0 px). Not covered: an app that places its window past the work area gets it there (MC's Restore, as on Windows); Win32 and compositor on different outputs left as is; nothing without plasma_shell; KWin's zero-size session entry not removed.

### patch 227a27 — `…z×227-a27-ncbtnfr` (Media Composer's title-bar buttons "fighting" with Wine's on hover) — his words: "I noticed that our minimize maximize and close button in the title bar are fighting with the ones that the main window draws itself though" / "It's when you move the mouse over them" + lab mcnc + his Windows probe rounds (ncbtn.exe, round 30) (11-17) — IN TEST 11.10-215
DefWindowProc's caption-button hover highlight (June neutron-caption-buttons) drew Wine's buttons into a frame the app paints itself (MC answers HTMINBUTTON/HTMAXBUTTON/HTCLOSE over its own buttons). Windows draws 0 px on hover/leave there but draws the pushed button on WM_NCLBUTTONDOWN; WM_SETICON draws 0 (Wine drew its whole caption). With 227a21's WIN_NC_DEFAULT_PAINT: for an app-painted frame no hot button, no TME_NONCLIENT arming, nothing drawn on WM_NCMOUSEMOVE/WM_NCMOUSELEAVE, and WM_SETICON does not repaint the caption; press tracking unchanged; Wine-painted frames keep the highlight. NEUTRON_NCBUTTON_APPFRAME=0, NEUTRON_SETICON_NCPAINT=0. Probe hover fix 0 (n=4) vs kill 990 (n=4), SETICON 0 (n=4) vs 48000 (n=4); MC (his signed-in copy) fix 0 px 2/2 vs kill 2/2 Wine's buttons drawn; Notepad identical both arms. Left as is: WM_NCACTIVATE(lparam -1) into an app frame (Windows 78677 px, Wine 0). Needs 227a21.

### patch 227a26 — `…z×227-a26-fsclnt` (Harmony dragged by its title to a panel-free 100% screen ends up fullscreen-sized, hanging over the 175% screen) — lab tb/hdpi (11-17) — IN TEST 11.10-215
A framed window whose restored size is exactly the monitor counted as fullscreen (visible rect covers the monitor), so winewayland asked for set_fullscreen mid-drag and KWin's configure + follow moved it to the other output at 168 dpi (or snapped and stored it fullscreen). Windows changes no state for a framed window the size of its monitor. A window with WS_CAPTION, not maximized/minimized, counts as fullscreen only when its CLIENT covers the monitor; caption-less windows keep the upstream rule. NEUTRON_FS_CLIENT=0. ON 4/4 fits at 100% vs OFF 4/4 wrong (2 x tb's symptom, 2 x fullscreen + stored). Only with a 100% screen that has no panel; his layout (panels on both) fit 1/1 stock. Not covered: an app with WS_CAPTION drawing its own frame in a monitor-sized client.

### patch 227a25 — `…z×227-a25-pmmvmfw` (Harmony's UI keeps the old screen's scale after Meta+Shift, both directions) — lab tb/hdpi (11-17) — IN TEST 11.10-215
Inside a dpi-changing move (pm-move-dpi sends WM_DPICHANGED before the move) GetDpiForWindow already reported the new dpi but MonitorFromWindow still measured the rect being left; Qt switches QScreen from MonitorFromWindow at the top of WM_DPICHANGED, so it kept the old monitor's device pixel ratio. On Windows a window's dpi is its monitor's. In that scope MonitorFromWindow answers the monitor of the move's pending rect; after-the-fact moves (pm-move-after) unchanged. NEUTRON_PM_MOVE_MFW=0. 100->175%: ON 5/5 vs OFF 3/3 (+ stock 1/1) wrong; 175->100%: ON 4/4 vs OFF 3/3; Affinity regression 1/1. Not checked by hdpi: Media Composer (wplace's 214wp5 MC runs carried it).

### patch 227a24 — `…z×227-a24-pipecli` (DisconnectNamedPipe on a pipe's CLIENT end: "Unsupported ioctl 110004") — lab vegas/pipe (Boris FX Hub), Windows measured on his box (pipeprobe rounds 27/28) (11-17) — IN TEST 11.10-215
Lab-found, not reported by him; Boris FX Hub's hand-off was never broken. Windows: client DisconnectNamedPipe fails err=1, the raw FSCTL pends (overlapped) and completes at once with STATUS_ILLEGAL_FUNCTION, or returns it in place (synchronous), IOSB written, nothing disconnected; Wine returned STATUS_NOT_SUPPORTED at once (err=50). wineserver's pipe_client_ioctl now does that (completion packet posted, also with SKIP_ON_SUCCESS); kernelbase DisconnectNamedPipe waits when the request pends (err=1, not 997). NEUTRON_PIPE_CLIENT_DISCONNECT=0 (read once by wineserver). Probe R5/R5b = Windows lines 2/2 vs kill old lines 2/2; kernel32 pipe tests 0 failures, ntdll 15 = 214; Hub 2/2; PS/Pr/Pro Tools start. Not covered: the SERVER end pends ~15 ms on Windows, Wine still succeeds at once (every pipe server uses it: own patch).

### patch 227a23 — `…z×227-a23-pfxfont` (Media Composer got the host's Open Sans 3.003 instead of its own 1.10) — lab clip (11-17) — IN TEST 11.10-214
The CLI registers host fonts in HKLM Fonts; Wine loaded them as prefix fonts and the newer version won, so an app's own installed font of the same face lost. A font installed in the prefix now wins over host and Wine-folder fonts of the same face, whatever the version (Windows has only the prefix's). NEUTRON_PREFIX_FONTS_FIRST=0. MC labels 1646 px change (bold glyph shapes); PS/Pr/LrC font census 0 of ~1,390 lines changed. Not the cause of MC's clipped dialog text (clip2).

### patch 227a22 — `…z×227-a22-sysfont` (SPI_GETNONCLIENTMETRICS returned an empty face name) — lab clip3 (11-17) — IN TEST 11.10-214
Two threads could read a system font entry half-loaded; menu/message/status font came back with no face name (seen in MC at 168 dpi). One lock around loading, reading and writing these entries; Windows never returns an empty face. NEUTRON_SYSFONT_ENTRY_LOCK=0. Probe 0/5 vs 5/5 empty.

### patch 227a21 — `…z×227-a21-setnc` (Media Composer's loading dialog title cut in half for a frame) — his report + lab clip4/clip5 + his Windows probe round 26 (11-17) — IN TEST 11.10-214
WM_SETTEXT called paint_caption directly, drawing Wine's 44-row caption into Avid's self-painted 29-row strip (DWM NC rendering disabled). Windows draws nothing on SetWindowText for a window that paints its own frame (his capflash: 0/0), but does on WM_NCACTIVATE (31278). New flag WIN_NC_DEFAULT_PAINT (set when WM_NCPAINT reaches DefWindowProc, cleared before Wine sends WM_NCPAINT): SETTEXT draws the caption only when set. NEUTRON_SETTEXT_NCPAINT=0. capflash 0 (n=3) vs 16704; MC cut 0/2 vs 2/2; Notepad/LrC/Pr titles unchanged; PS main window now skips the caption (paints its own frame). Gap: user32 msg tests don't run on the nested desk.

### patch 227a20 — `…z×227-a20-ownpar` (Affinity's Welcome falls behind its main window, gets a taskbar entry; owned windows dragged along on Meta+Shift) — his call C437 + lab owned (Fable 5.2) / ownedv (11-17) — IN TEST 11.10-214
Owned toplevels (227a03/227a07) get their owner as xdg parent again (above owner, no task entry; not WS_EX_APPWINDOW); when KWin's sendToOutput drags an inactive owned window along with its owner, it is put back with org_kde_plasma_shell set_position (no script, nothing loaded in KWin; works with KWin 6.8.3's real permissions); a new window the compositor opens on another output is followed at once (ofr2's follow-first) except an owner opened under its owned frame / a window the app placed itself. Without plasma_shell (GNOME, wlroots): parent only. NEUTRON_OWNED_PARENT=0, NEUTRON_OWNED_SENDBACK=0, NEUTRON_FOLLOW_FIRST=0, NEUTRON_OWNER_PLACE_FIRST=0. Affinity 4/4+3/3 vs 0/3; MC first-ever 6/6, restored 10/10 + 12/12; regression FL/Inno/LrC/PS/Pr/Filmora/CapCut = or run variation.

### patch 227a19 — `…z×227-a19-tabitem` (Lightroom Classic Print tips ignore Esc/Return) — lab lrtip2/lrtip3 + his 2 Windows probes (11-16) — IN TEST 11.10-212
GetNextDlgTabItem(dlg, NULL, FALSE) with no WS_TABSTOP control returned NULL; Windows returns the first control (also hidden/disabled; WS_EX_CONTROLPARENT entered; prev(NULL) NULL; next(c1) c1) — his tabfirst.exe run, 7/7 reproduced, cases added to user32 tests/dialog.c. LrC focuses that control when its tip goes modal, then Esc/Return close it. NEUTRON_TABITEM_FIRST=0. LrC 4/4 vs 0/4; PS/Pr dialogs Tab/Esc unchanged 4/4. (Develop/Library tips: Windows parity already, C438.)

### patch 227a18 — `…z×227-a18-svcrdy` (Pro Tools iLok "Error 2000: background component ... not running") — lab ldsvc (11-16) — IN TEST 11.10-212
Boot ended once each auto-start service reported its first status; PACE's LDSvc reports RUNNING before creating its pipes and Pro Tools opens the pipe once. services.exe now holds end-of-boot until each auto-start service leaves START_PENDING and every named pipe it lists as a trigger endpoint exists (WaitNamedPipeW, bounded by the service's wait hint, at least 10 s). NEUTRON_SERVICES_WAIT_READY=0. Injected 3 s hold 9/10 vs 0/10; 20 s 6/7 vs 0/3; +0-5 ms normally. Not covered: service triggers.

### patch 227a17 — `…z×227-a17-selfctx` (a thread reading its own context while another suspends it hangs forever) — lab pth2 (11-16) — IN TEST 11.10-212
A self get_thread_context with a pending suspend context returned PENDING and the thread waited for a context only it could deliver. Now the request reads it directly. NEUTRON_SELF_CONTEXT_NOWAIT=0. Probe dr.exe 6/6 vs 3/3 hang (PACE's debug-register code can reach the same race).

### patch 227a16 — `…z×227-a16-rdrnolk` (Pro Tools hangs at start on an invisible iLok message box) — lab pth2 (11-16) — IN TEST 11.10-212
PACE shows MessageBoxW from its DllMain (loader lock held); that first window loads winewayland, whose reader thread waited on the loader lock, so no compositor event was read and the box never mapped. The reader thread is created with THREAD_CREATE_FLAGS_SKIP_LOADER_INIT. NEUTRON_WAYLAND_READER_NOLOCK=0. Probe 3/3 vs 0/2; Pro Tools forced 2/2 vs 1/1 hang. x86_64 tested only.

### patch 227a15 — `…z×227-a15-ptrace` (Pro Tools freezes at "Initializing Databases") — lab phang (11-16) — IN TEST 11.10-212
PACE asks Get/SetThreadContext(DEBUG_REGISTERS) ~1000x per start; wineserver PTRACE_ATTACHed (real SIGSTOP); when the target sat in a long btrfs fsync the 3 s watchdog fired, DETACH failed ESRCH, and the queued SIGSTOP later group-stopped the process. Now PTRACE_SEIZE+INTERRUPT (no queued signal), ESRCH checked with tgkill before declaring a thread dead, leftover tracees detached, a process_vm EPERM fails one request instead of flipping the whole server to ptrace. NEUTRON_PTRACE_SAFE=0. Repro 3/3 vs 3/3 stopped; fault injection 6/6; natural 0/10 vs 1/10; PS quit unchanged (pth2, 7/arm).

### patch 227a14 — `…z×227-a14-keepord` (Pro Tools Learn tab flickers) — lab pt5 (11-16) — IN TEST 11.10-212
wayland_surface_reconfigure_client placed each client subsurface at the bottom of its siblings on every update (Learn panel and the Edit window's gray surface swapped ~2x/s). Placed only when new or when its above/below state changes; the stacker restores sibling order. NEUTRON_CLIENT_KEEP_ORDER=0. 24/24 vs 0/24; LrC quit unaffected (lrq 3/3/3). Regenerated for 227a01-a13 (offsets 5/133).

### patch 227a13 — `…z×227-a13-dndbtn` (Pro Tools accepts a file dropped from Dolphin but imports nothing) — his report + lab pt4 (11-16) — IN TEST 11.10-212
During a Wayland drag from another app the left button was up in Wine's async key state (on Windows it is held until after Drop); DFW's drag tracking polls GetAsyncKeyState. VK_LBUTTON is down in the async state from desktop-drag enter to Drop/leave (no click messages). NEUTRON_DND_BUTTON=0. 6/6 vs 0/4; his hand check: imports. First-track timeline shift = PT's own strip, scales with dpi (C410).

### patch 227a12 — `…z×227-a12-dndpar` (Pro Tools froze on a file drop; later drags lost) — his report + lab ptd (11-16) — IN TEST 11.10-212
user32 sent DragLeave only when the data object was released (Qt keeps it), ignored DragEnter's effect, and winewayland never finished refused/timed-out offers (Dolphin stuck). DragLeave/Drop once per target as DoDragDrop documents, enter effect honored, offers finished. NEUTRON_DND_PARITY=0. Probe 2/2 vs kill; Premiere Project panel 3/3 imports (was first drop lost); Premiere start 8/8 (prchk).

### patch 227a11 — `…z×227-a11-exclclk` (Pro Tools AAE -9093 within 20 s of Play) — lab pt3 (11-16) — IN TEST 11.10-212
Exclusive event-mode render ticks were paced on PipeWire's stepped stream time (4/4/8 ms for a 5.33 ms period) with a blocking timing round trip under the lock. Even QPC tick per period, slow drift steer (<= 0.5%), async timing request, interpolated GetPosition. NEUTRON_WASAPI_EXCL_CLOCK=0. Play >=129 s 3/3 + 2/2, Record 20 s 2/2 vs -9093 2/2. Applies on 227a10.

### patch 227a10 — `…z×227-a10-exsync` (Pro Tools AAE -6137 "Error reading/writing audio device buffer" on Play) — his report + lab pt2 (11-16) — IN TEST 11.10-212
Exclusive capture and render are two PulseAudio streams; the first capture read of a pass was often empty -> engine restarts. Render event only when a period is free, prime refill replaces the oldest period, capture pulls what Pulse holds, one input period in reserve, two periods of silence at Start. NEUTRON_WASAPI_EXCL_SYNC=0. 2/2 vs 1/1. Applies on patch 221.

### patch 227a09 — `…z×227-a09-kwinmv` (227a08's KWin move made safe) — lab sess6 (11-16) — IN TEST 11.10-212
The move script runs only by its own new id (Script<id>.run; never the global start(), which starts other stopped scripts; a reused id after an unload -> fallback), from a private 0700 temp file deleted after, then unloadScript is verified. Proof: other scripts never ran, list unchanged, no files left (5 runs + collision test). Fallback ends inside the work area with one unmap/map (NEUTRON_APP_MOVE_REMAP=0) 4/4 vs 4/4 off. LrC secondary + PS floated panel on monitor 2 unchanged.

### patch 227a08 — `…z×227-a08-appmove` (Media Composer Select Project too tall; app-moved windows spill) — his report + lab sess5 (11-16) — IN TEST 11.10-212
(1) Driver follow moves are applied first and announced after (Windows order; WM_DPICHANGED used to arrive while MonitorFromWindow still named the old monitor, Qt kept the old scale). NEUTRON_PM_MOVE_AFTER=0. 14/14 vs 3/3. (2) An app moving its own mapped top-level to another monitor: on KWin a one-shot script moves it (NEUTRON_KWIN_MOVE=0), elsewhere Win32 follows the real output (NEUTRON_APP_MOVE=0). 10/10 vs spill 2/2.

### patch 227a07 — `…z×227-a07-ownfrm` (Media Composer Composer drags the main window; relaunch spills) — lab sess4 (11-16) — IN TEST 11.10-212
Owned WS_CAPTION|THICKFRAME|MAXIMIZEBOX window = own xdg_toplevel, no parent (NEUTRON_OWNED_FRAME_TOPLEVEL=0); a session-restored window larger than KWin's stored size takes it (NEUTRON_SESSION_FIT=0). MC 9/9 vs 0/2; spill 3/3 vs 2/2. KNOWN REGRESSION (ofr C426): Affinity's Welcome drops behind its main window on click and gets a taskbar entry; owned-window design under review (C434/C437).

### patch 227a06 — `…z×227-a06-follow1` (window moved between monitors laid out for the wrong one) — his report + lab sess3 (11-16) — IN TEST 11.10-212
A SetWindowPos inside the app's own DPI move starts from that move's pending rect (NEUTRON_PM_MOVE_NESTED=0); one follow per output change, never re-entered, outputs spanning windows follow the preferred scale, kept inside the work area, owned dialogs move along (NEUTRON_FOLLOW_ONCE=0). His stored KWin state reproduced first; main window 14/14, Composer Left 3/3.

### patch 227a05 — `…z×227-a05-follow` (normal windows moved/restored onto another output keep the old dpi) — lab sess2 (11-16) — IN TEST 11.10-212
wayland_window_follow_output handled maximized/fullscreen only; normal top-levels now move to the output's monitor in Win32 (patch 200's WM_GETDPISCALEDSIZE/WM_DPICHANGED). Guards: output scale == preferred scale; a brand-new window's first placement only when session-restored. NEUTRON_FOLLOW_OUTPUT_NORMAL=0. Probe 6/6 vs 6/6.

### patch 227a04 — `…z×227-a04-session` (windows reopen where the user left them; owner in front) — his call C396 + lab sess (11-16) — IN TEST 11.10-212
xdg_session_manager_v1 (KWin 6.8): one session per (prefix, exe), id in HKCU\Software\Wine\Wayland\Sessions\<exe>, names class/style/size/ordinal (never the title), restored maximize dropped when the app opens normal; no-op without the global. NEUTRON_WAYLAND_SESSION=0. Owned window mapped on its owner's screen -> owner activated (NEUTRON_XMON_OWNER_FRONT=0). Probe 5/5 vs 4/4; his check: "The session restore was fine".

### patch 227a03 — `…z×227-a03-ownmon` (Media Composer main window pulled ~2195 px off screen) — lab avid3 (11-16) — IN TEST 11.10-212
An owned window on a different monitor than a non-maximized owner stays its own toplevel, not xdg-parented. NEUTRON_OWNED_SUBSURFACE_SAME_MONITOR=0. 3/3 vs 2/2; LrC filmstrip/secondary, PS floating panel, Premiere panels unchanged.

### patch 227a02 — `…z×227-a02-anchcyc` (Media Composer: every window vanishes after New Project) — his report + lab avid2 (11-16) — IN TEST 11.10-212
The popup-anchor rule anchored the Composer to a progress window owned (through the main window) by the Composer: a cycle, the compositor showed nothing. Never anchor a popup to a window it owns up its owner chain. NEUTRON_POPUP_ANCHOR_NO_CYCLE=0. 2/2 vs 2/2 black.

### patch 227a01 — `…z×227-a01-lazyime` (Media Composer "Your active Keyboard Setting will now be changed") — his report + lab avid2 (11-16) — IN TEST 11.10-212
winewayland reported the IME HKL e0010409 at every text-input focus (Windows: 04090409 for a US keyboard); MC compares the HKL's language with its Keyboard Setting. The plain layout is kept until the input method actually sends IME text (as winex11). NEUTRON_WAYLAND_LAZY_IME_HKL=0. 4/4 vs 3/3. Not tested: a real IME user.

### patch 226 — `…z×226-serial-check` (Media Composer: '"COM1" is in use by another application' at "Autoconfiguring Transport Machines") — lab mc3 (11-15) — IN TEST 11.10-211 (test build, not a beta-2 candidate)
mountmgr's set_dosdev_symlink() checked that a serial device opens (open + tcgetattr) but returned FALSE (= STATUS_SUCCESS) when it did not, so every /dev/ttyS0-31 Linux creates without a UART became COM1-COM32. Now a failed check fails: only ports that open are published, as Windows lists only present hardware. Not covered: real ports the user cannot open (not in uucp/dialout) are not listed. NEUTRON_SERIAL_CHECK_FAILS=0. Lab mc3 on 208mc3 (his MC copy, C380 permissions). Made on 208's tree; applies to main unchanged.

### patch 225 — `…z×225-unixlib-init` (Media Composer start-up crash, part 2: IME state reset on every thread) — lab mc3 (11-15) — IN TEST 11.10-211 (test build, not a beta-2 candidate)
get_unixlib_funcs() used dlsym(handle, "__wine_unix_lib_init"), which also searches dependencies: winevulkan.so, opengl32.so, winewayland.so and wineps.so have no init of their own, so loading their PE side re-ran win32u's init (3x in one process), which since upstream c9e4e015254 recreates the pthread key holding every thread's user_thread_info (default input context, default IME window, hook depth lost). Now only the library's own symbol is used (dlinfo link map vs dladdr; glibc only, other platforms keep the old lookup). Not needed by itself for MC to reach its project window (kill-switch run reached it with patch 224 present). Applies after 222 (same file). NEUTRON_UNIXLIB_OWN_INIT=0. Lab mc3 (208mc3). Made on 208's tree; applies to main unchanged.

### patch 224 — `…z×224-wl-enter-ime` (Media Composer: empty "AvidMediaComposer" windows pile up, then a stack-overflow crash) — lab mc3 (11-15) — IN TEST 11.10-211 (test build, not a beta-2 candidate)
Every wl_keyboard.enter asked for the plain layout HKL (04090409) and KWin's text_input.enter right after asked for the IME variant (e0010409): two WM_INPUTLANGCHANGE per focus change. Media Composer answers each with a modal keyboard-locale question; the dialog's focus flips it again, nested ~55 deep. Once text input has been seen, keyboard enter asks for the same IME variant. NEUTRON_WAYLAND_ENTER_KEEPS_IME=0. Lab mc3: 7/7 crash -> 5/5 main window; MC reaches "Select Project" 2/2 on 208mc3 (C389). Made on 208's tree; applies to main unchanged.

### patch 223 — `…z×223-mpr-connected` (Media Composer hangs at "Initializing Avid Media Access Volume Manager", main thread 100%) — lab mcsrt (11-15) — IN TEST 11.10-211 (test build, not a beta-2 candidate)
AvCoreM2W10.dll loops WNetEnumResourceW until ERROR_NO_MORE_ITEMS; with no network provider WNetOpenEnumW(RESOURCE_CONNECTED) returned 1222 and a NULL handle, then 487 forever. Windows always has the LanmanWorkstation provider and ends an empty enumeration with ERROR_NO_MORE_ITEMS (INFERRED for a machine with no mapped drives). Now a connected enumerator is opened with no provider and ends at once. NEUTRON_MPR_CONNECTED_EMPTY=0. Lab mcsrt: 2/2 past vs kill 2/2 hang (C388). Made on 208's tree; applies to main unchanged.

### patch 222 — `…z×222-soft-virtuallock` (Media Composer "EssentialResourceNotAvailableError" at "Reloading plugin: OpenIO_MultiplexIO.acf") — lab mcsrt (11-15) — IN TEST 11.10-211 (test build, not a beta-2 candidate)
Open I/O SRT raises its working set by 128 MiB (succeeds) then VirtualLock(128 MiB); Wine's NtLockVirtualMemory is mlock() and the host RLIMIT_MEMLOCK is 8 MiB (systemd default), so it failed. Windows grants a lock within the working set the app raised: when mlock fails with ENOMEM/EAGAIN/EPERM and every page of the range is committed and accessible, the lock reports success (nothing pinned; one ERR line per process). Not covered: Wine has no working-set quota, so a lock Windows would refuse with ERROR_WORKING_SET_QUOTA now succeeds when the host also refuses. NEUTRON_SOFT_VIRTUAL_LOCK=0. Lab mcsrt: 5/5 vs kill 2/2 error (C388). Made on 208's tree; applies to main unchanged.

### patch 221 — `…z×221-wasapi-exclusive` (Pro Tools: "Currently selected input device could not be initialized ... exclusive mode disabled (AAE -6131)", Quit only) — his 11-15 report — IN TEST 11.10-211 (test build, not a beta-2 candidate)
Pro Tools' default engine opens "Windows Audio Device" in exclusive mode; winepulse refused all 60 IsFormatSupported(EXCLUSIVE) queries and mmdevapi refused exclusive + EVENTCALLBACK. Windows allows exclusive mode by default. Exclusive mode is now emulated over PulseAudio/PipeWire (device formats accepted, event-driven exclusive with buffer == period). NEUTRON_WASAPI_EXCLUSIVE=0. Lab avid (208avu, his PT copy): Pro Tools reaches its Dashboard (C385). Made on 208's tree; applies to main unchanged.

### patch 220 — `…z×220-user32-ptr-frames` (Pro Tools: "Pro Tools Sketch.aaxplugin could not be loaded ... Could not find imported function") — lab avid (11-15) — IN TEST 11.10-211 (test build, not a beta-2 candidate)
The PACE-wrapped plug-in imports user32 GetPointerFrameTouchInfo, GetPointerFrameTouchInfoHistory, GetPointerPenInfoHistory, SkipPointerFrameMessages (Windows 8+ exports). Added like Wine's GetPointerTouchInfo: FALSE + ERROR_CALL_NOT_IMPLEMENTED. No kill switch (an export cannot be switched off without the load error). Lab 208avt: error before, none after (3 runs). Made on 208's tree; applies to main unchanged.

### patch 219 — `…z×219-d2d1-surface2` (Pro Tools: only an empty gray dialog in the center of the screen) — his 11-15 report — IN TEST 11.10-211 (test build, not a beta-2 candidate)
DFW.dll wraps its D3D11 textures with CreateSharedBitmap(IID_IDXGISurface2); d2d1 accepted only IDXGISurface/1, left the bitmap NULL and DrawBitmap faulted (caught by DFW, dialog empty). Now IDXGISurface2 is accepted and its bitmap options come from the texture's bind flags as for the other surface IIDs. NEUTRON_D2D_SURFACE2=0. Lab avid 208avt (C381). Made on 208's tree; regenerated for main (offsets 57/27 lines, after patch 213).

### patch 218 — `…z×218-server-rt-priority` (Media Composer: "ThreadImpWin: Can't set ABSOLUTE thread priority" at "Configuring Digital I/O Subsystem") — his 11-15 report — IN TEST 11.10-211 (test build, not a beta-2 candidate)
CoreThreads.dll enables SeIncreaseBasePriorityPrivilege then NtSetInformationThread(ThreadPriority, <= 30); Wine's server refused 16-31 outside REALTIME_PRIORITY_CLASS. Windows' check is the privilege, not the class: a caller holding it enabled may set 16-31 (Wine-side priority only; no host realtime scheduling). NEUTRON_THREAD_PRIORITY_PRIVILEGE=0. Lab probe 208av refused 2/2 vs 208avt ok 2/2 (C381). Made on 208's tree; applies to main unchanged.

### patch 217 — `…z×217-powrprof-host-profile` (Media Composer: Power Scheme "Balanced" may not be optimal) — his 11-15 ask (C382) — IN TEST 11.10-211 (test build, not a beta-2 candidate)
His words: *"Can't we do anything to pass through the linux side power plan so it matches in Wine?"* powrprof gets a unixlib (powrprof.so, libdbus dlopen'd): the active scheme is read live from power-profiles-daemon ActiveProfile (org.freedesktop.UPower.PowerProfiles, then net.hadess.PowerProfiles; never auto-starts a daemon), sysfs platform_profile fallback: performance -> High performance, balanced -> Balanced, power-saver -> Power saver; mirrored to ActivePowerScheme. An app's PowerSetActiveScheme stays in the prefix until Linux changes; the host is never changed. Applies after 216. NEUTRON_POWER_PROFILE_PASSTHROUGH=0. Lab ppd 208ppd matrix all PASS (fake daemon/sysfs, real daemon, 32-bit, kill A/B) (C384). The package must contain powrprof.so.

### patch 216 — `…z×216-powrprof-schemes` (Pro Tools: "AAE.dll could not be loaded ... Could not find imported function in specified DLL") — his 11-15 report — IN TEST 11.10-211 (test build, not a beta-2 candidate)
AAE.dll's PACE runtime resolves imports itself and stops at the first miss: powrprof PowerDuplicateScheme, PowerDeleteScheme, PowerWriteFriendlyName, PowerWriteDCValueIndex and kernel32 GetProcessorSystemCycleTime (the complete miss list from its inner import table). Power schemes are now stored under HKLM\SYSTEM\CurrentControlSet\Control\Power\User\PowerSchemes as on Windows (default Balanced); GetProcessorSystemCycleTime added. NEUTRON_POWRPROF_SCHEMES=0, NEUTRON_PROCESSOR_CYCLE_TIME=0. Lab 208 dialog 2/2 vs 208av 0/2 (C377). Made on 208's tree; applies to main unchanged.

### patch 215 — `…z×215-netapi-local-accounts` (Media Composer: "CWinAdminCredential: #UM003: 1008") — his 11-15 report — IN TEST 11.10-211 (test build, not a beta-2 candidate)
Avid's installer runs CreateUser.exe to make a hidden local account (NetUserAdd, LsaLookupNames2, NetUserSetInfo 1003, LogonUser) and store it under HKLM\Software\Avid Technology\User Mode; Wine kept the account in its own process only, CreateUser exited 255, no key, MC throws #UM003. Local accounts now persist in the prefix (HKLM\SAM, NT hash only, never the password), NetUserSetInfo/NetUserDel work, lookups resolve them and LogonUser checks the hash and returns a copy of the process token. Not covered: one Unix user, so no separate SID/profile; LsaAddAccountRights stays a stub. NEUTRON_LOCAL_ACCOUNTS=0. Lab probe 2/2 vs #UM003 (C377); his desktop 208av: #UM003 gone, trial intact (C379). Made on 208's tree; applies to main unchanged.

### patch 214 — `…z×214-mf-alloc-callback` (Camera Raw Crop tool crashes Bridge / Photoshop) — lab btw/crc (11-15) — IN TEST 11.10-211 (test build, not a beta-2 candidate)
session_append_node() called SetCallback through an unchecked QueryInterface(IID_IMFVideoSampleAllocatorCallback) on the sink's allocator; Vista SP2's evr.dll (from Microsoft's .NET 4.0 XP package) has none -> NULL call at MF.dll+0x1c985. Now that allocator is not used when it lacks the callback interface. NEUTRON_MF_ALLOC_CB=0. CLI main also pins evr/dxva2/uiautomationcore to builtin (0af3d97). Lab crc: Bridge 3/3 + Photoshop 2/3 crash -> 0 (C371). Made on 208's tree; applies to main unchanged.

### patch 213 — `…z×213-d2d1-nested-mask` (Premiere 2026 Metadata lists: top-right corner square on about half of first starts) — lab prc/prm (11-14/11-15) — IN TEST 11.10-211 (test build, not a beta-2 candidate)
When an outer layer's mask is a rect list (dirty region), a nested layer's shaped mask was neither stencilled nor reported (install_mask_rects returned early, push_layer_stencil required no rect list): clipped to its bounding box. The nested shape is now stencilled inside the ancestor's rect list. NEUTRON_D2D_NESTED_MASK=0. Lab prm: 8/8 rounded vs 5/10 (C376). Made on 208's tree; regenerated for main (offset 710 lines: beta-2's d2d1 patches 190/191/205 sit above).

### patch 212 — `…z×212-winewayland-max-workarea` (Illustrator 2026 starts without its menu bar row after a display-scale or panel change) — lab il54/lrb/aim (11-14/11-15) — IN TEST 11.10-210 (test build, not a beta-2 candidate)
The prefix's stored maximized height (.neutron-maximized-inset) can be from another desktop state (another scale, panel, copied prefix); the first maximize of a start then uses a stale work area and Illustrator answers WM_NCCALCSIZE from it. At the first maximized configure that shows the window's own monitor has a different work area: publish it synchronously, broadcast WM_SETTINGCHANGE(SPI_SETWORKAREA) as Windows does on a work-area change, re-place the window in the re-read work area (raw move, WS_MAXIMIZE + restore rect untouched). NEUTRON_MAX_WORKAREA=0. Lab aim (208aw): 168 -> 144 dpi 3/3 menu present vs kill 2/2 missing, stock 4/4 missing; stale inset 3/3 rect right vs stock 6/6 wrong; without the broadcast 0/3. Not covered: bottom/side panels; one stale frame on the first maximize; a work-area change while the app runs. Made on 208's tree; on main 62 lines lower (hidden-grab code above), code unchanged.

### patch 211 — `…z×211-dwrite-inline-metrics` (Photoshop Adjustments panel: "Presets" and "Single adjustments" tab labels drawn on top of each other; preset categories run off the panel) — lab c27/psa (11-15) — IN TEST 11.10-210 (test build, not a beta-2 candidate)
UXP keeps one IDWriteTextLayout per inline formatting context and re-measures it on every relayout; its inline-block objects answer a different size per call. Wine asked IDWriteInlineObject::GetMetrics only while building clusters, so the first (empty-label) size stuck for the layout's life. Now every query that reads cluster widths (GetMetrics/1, Draw, GetLineMetrics, GetOverhangMetrics, HitTest*, GetClusterMetrics, DetermineMinWidth) re-asks each inline object and recomputes lines/overhangs/min width on a change; DetermineMinWidth restarts from 0. Only layouts holding inline objects. NEUTRON_DWRITE_INLINE_METRICS=0. Lab psa (208psa, PS 2026 + 2027): fix 2/2 at 168 dpi + 2/2 at 96 dpi vs base 4/4 overlap, kill 2/2 overlap; only the tab-strip pixels differ fix vs kill; Pr 2026 / Ai 2027 UXP panels unchanged. Not covered: exactly which calls re-ask on Windows (probe psa/probe/inlineprobe.exe); this asks on every query (superset).

### patch 210 — `…z×210-server-unlock-not-locked` (SQLite "(2058) winUnlockReadLock ... Lock violation" in every Adobe app's log; Lightroom 10 catalogs) — lab lrl, from his 11-14 Lightroom log (Windows-parity fix found on the way) — IN TEST 11.10-210 (test build, not a beta-2 candidate)
unlock_fd() failed an unlock that matches no lock with STATUS_FILE_LOCK_CONFLICT (33); Windows returns STATUS_RANGE_NOT_LOCKED (ERROR_NOT_LOCKED 158, MS-FSA 2.1.5.8, Wine's own kernel32 test_LockFile todo). SQLite's winUnlockReadLock treats only 158 as benign. NEUTRON_UNLOCK_NOT_LOCKED=0 (wineserver's environment). Lab lrl (204ll): sqlitelock probe 158/0xc000007e 2/2 vs kill 33/0xc0000054 2/2; Lightroom 10 catalog 2058 lines 6x per session -> 0. NOT the cause of his Lightroom restart report. Not covered: lock ownership still per open, not per (open, process, key).

### patch 209 — `…z×209-winewayland-restack-detached` (Lightroom (cloud) froze after "Copy to Cloud": UI stops answering) — his 11-14 report (Lightroom 10, Adobe2027, runtime 204) — IN TEST 11.10-210 (test build, not a beta-2 candidate)
neutron_restack_apply's scanned-surface (NEUTRON_SCAN_CLIENT) block admitted a client surface whose subsurface was detached (hidden window) and called wl_subsurface_place_above(NULL): libwayland faulted inside a win32u syscall, Wine returned an access violation to the app, and win_data_mutex stayed held by the abandoned unix frame -> the main thread's next SetWindowPos deadlocked on itself. Now the same guard as the zlist loop (wl_subsurface present, same toplevel). NEUTRON_RESTACK_DETACHED=0. Lab lrl (204ll): fixed 0/6 deadlocks vs kill 2/4, unfixed total 5/8. Not covered: whether this is behind his catalog-error restart (not shown); other unix-side faults while holding win_data_mutex.

### patch 205 — `…z×205-d2d1-stroke-degen` (Lightroom (cloud) pill buttons: square spike at the top-left corner) — C316/C325 (11-14) — IN TEST 11.10-204
A line segment whose two ends coincide within 8 float ulps gets no stroke band and no join; the join at its far end uses the segment before it; a figure closing within that tolerance is an exact closure. Fills untouched. Lightroom 10 strokes each pill as an open path (1.5-3 px, miter, limit 10) with a 9.5e-7 back-step at the arc start; patch 100's 180-degree miter extension (limit*width/2) drew the spike. NEUTRON_D2D_STROKE_DEGEN=0. Lab 203lb (team lrb): spike score fix 0/0, kill 10/10, stock 11/10, 187 d2d1 10/10, 190-off/191-off 10/10; Wine d2d1 tests 17045, same 2 known failures; Pr 2026 / Ai 2026 / LrC 16 pixel-identical. Not covered: reversals >= 1e-5; Windows' short-segment cutoff (probe lrb/probe/spurprobe.exe); short Beziers.

### patch 204 — `…z×204-mfmediaengine-hwnd-playback` (Photoshop 2026/2027 tip videos: gray box) — C315/C320 (11-14) — IN TEST 11.10-204
IMFMediaEngine rendering mode: with MF_MEDIA_ENGINE_PLAYBACK_HWND and no output format (UXP's dynamic-torqnative.dll), decode to RGB32 and a presenter thread draws each due frame into the window (StretchDIBits, aspect kept, border color); UpdateVideoStream implemented; mfmediaengine imports user32/gdi32. NEUTRON_MFENGINE_HWND=0. Lab 203pv (team psv): 6/6 plays (PS 2027 x4, 2026 x2, frames change) vs kill 4/4 gray; Premiere 2026 playback unchanged (code not reached). Not covered: GDI not DXGI/DComp present; layered colorkey-0 tip could show pure-black video pixels (INFERRED); PLAYBACK_VISUAL; rich tool tooltips (UXP video + AAC) unreached.

### patch 203 — `…z×203-msvcrt-keep-fetched-locale` (from le-birnes / LinDobe 0146, PR neutron-wine#5, LGPL-2.1+, DCO) — C306 (11-14) — IN TEST 11.10-203
strtod, the scanf family, _strlwr_s_l/_strupr_s_l/_strnicmp_l/_mblen_l/_mbtowc_l keep the locale they fetched for nested calls, so another thread's setlocale cannot free it mid-call (use-after-free in fpnum_parse_bnum; After Effects 2027 crash under LinDobe). Not on Neutron's Adobe path (Microsoft's ucrtbase via our shim, ucrtbase=n,b): AE 2027 0/7 crashes on 200 without it. Wine-correctness fix for programs using Wine's msvcrt/ucrtbase. Their test: localerace 3/3 page fault -> 3/3 PASS on 187 + this.

### patch 202 — `…z×202-wintypes-apiinfo` (Lightroom (cloud) 10 stops at startup: "(unknown C++ exception)") — C303 (11-14) — IN TEST 11.10-203
ApiInformation Is*Present queries returned E_NOTIMPL; Lightroom 10's ui.dll asks IsTypePresent(Windows.Devices.Haptics.InputHapticsManager), C++/WinRT throws hresult_not_implemented, the Organize module never inits. Now S_OK + TRUE/FALSE as on Windows (present = registered runtime class or known API contract). NEUTRON_APIINFO=0. Lab 200al: 4/4 main window + edit vs 3/3 (kill) + 5/5 (stock). Not covered: enums/structs/interfaces not registered as runtime classes and member queries answer FALSE. Lab agent a27l.

### patch 201 — `…z×201-user32-text-on-light` (vMix Add Input / Settings labels pale gray on white) — C294/C300 (11-14) — IN TEST 11.10-202
vMix's frmInput TabPages are BackColor=White by design, its skin pass skips them, and unset label/button text falls back to the system button-text color = Neutron's dark palette 224 gray (1.3:1). DrawTextExW: only when the text color IS the dark palette's button/window text and the pixels under the text give < 2:1, draw black (Windows' default palette value); never with Windows' palette; palette unchanged; mirror of the 10-11 readable-control-text rule. NEUTRON_TEXT_ON_LIGHT=0. Lab 200v3: 4/4 black vs 4/4 pale (kill) + 2/2 (stock); dark probe + file dialog identical. Not covered: text outside DrawTextEx. Lab agent vmx3.

### patch 200 — `…z×200-pm-move-dpi` (Ableton Live 62 px too tall on the 100% Cintiq) — C292 (11-14) — IN TEST 11.10-201/202
A cross-monitor SetWindowPos of a per-monitor top-level: the window's dpi becomes the landing monitor's for the whole call and PMv2 gets WM_GETDPISCALEDSIZE + WM_DPICHANGED BEFORE WM_WINDOWPOSCHANGING (Windows' documented order); the fork sent WM_DPICHANGED after, so Live kept the leaving monitor's min size. NEUTRON_PM_MOVE_DPI=0. Lab 199ab: 1920x1080 4/4 vs 1918x1142 4/4 (kill); maximized on 175% = work area; PS/LrC on both outputs = KWin's frame. Lab agent abc2 (Fable).

### patch 199 — `…z×199-resampler-dmo` (vMix: no audio; resampler DMO all E_NOTIMPL) — C293/C296 (11-14) — IN TEST 11.10-201/202
Audio Resampler DSP DMO side (IMediaObject + IWMResamplerProps) implemented on winegstreamer's audioconvert/audioresample, porting wine-11.12's behavior (upstream uses a bundled FFmpeg). NEUTRON_RESAMPLER_DMO=0. Lab: 1 kHz tone 999.9 Hz, meters 0.30, 0 stubs n=2 vs silence + ~6,100 stubs. Not covered: SetUserChannelMtx order, default up/downmix, half-filter length, property keys. Lab agent vmx2.

### patch 198 — `…z×198-d3dx9-effect-compiler` (vMix 29 crashed at "D3DStartup" right after trial registration) — C288/C293 (11-14) — IN TEST 11.10-200
Wine's builtin d3dx9 (preferred over an app's shipped Microsoft d3dx9_43) had ID3DXEffectCompiler as a stub: D3DXCreateEffectCompiler returned S_OK without writing *messages (SlimDX read an uninitialized pointer: "Attempted to read or write protected memory"), CompileShader returned E_NOTIMPL. Now *messages always written, source preprocessed at creation, GetFunctionByName + CompileShader/CompileEffect through the existing compiler. NEUTRON_D3DX_FXCOMPILER=0. Lab 199vx: vMix main window 150 s at 30 fps 2/2 vs dialog 2/2 + stock 1/1; 22 shader compiles in the traced run. Not covered: GetDesc/technique/parameter queries; vMix's resampler SetInputType E_NOTIMPL loop (separate, agent vmx2). Lab agent vmx1.

### patch 197 — `…z×197-win32u-directx-key-driver-version` (Neutron#53: Premiere's GPU check flags an Intel Arc for an old driver it doesn't have) — C283/C286 (11-13) — PRE-RELEASE 11.10-187.1, IN TEST 11.10-199
win32u wrote a FIXED QWORD 35.0.15.8180 to HKLM\Software\Microsoft\DirectX\{adapter}\DriverVersion for every GPU while the class key holds the real version string; Windows keeps them equal. GPUSniffer reads the QWORD; Adobe's bundled SystemCompatibilityReport blocklist flags Intel Arc builds below 101.6314 (DVASE-6630). Now the QWORD encodes driver_version (encoder from patch 193). NEUTRON_DXKEY_DRIVER_VERSION=0. Lab: QWORD 35.0.16.2070 vs 35.0.15.8180 (kill = plain 187); NVIDIA GPUSniffer 529 unchanged. A second Intel gate (D3D11 "Intel Device Information" counter, absent in DXVK) is open. Lab agent i53b.

### patch 196 — `…z×196-dwrite-design-metrics` (Cavalry practically frozen after sign-in: 20 GB from an emoji glyph's garbage metrics) — C280/C282 (11-13) — IN TEST 11.10-198
GetDesignGlyphMetrics set a pixel size first; FreeType refuses it for bitmap-only Noto Color Emoji (error 23) and Wine returned S_OK with the output UNWRITTEN (stack garbage, then cached). Out-of-range glyph indices hit the same path for every font. Now design-unit metrics are read without a pixel size; an unloadable glyph returns zeroed output. NEUTRON_DW_DESIGN_METRICS=0. Lab 196cw: Cavalry 1.38 GB 3/3 vs 19.8-21.9 GB 3/3; packaged 198 probe real metrics vs garbage on kill. Not covered: color emoji not drawn. Lab agent cav2.

### patch 195 — `…z×195-pm-move-monitor` (Ableton Live opened on the 100% Cintiq lands off every monitor; Welcome dialog invisible; maximize 1.75x) — C277 (11-13) — IN TEST 11.10-197
An unaware thread moving a per-monitor-aware window: map_dpi_winpos / rect_thread_to_win_dpi mapped the rect through the monitor it was LEAVING. Now pm_window_target_dpi() uses the monitor it lands on; a maximized window's WM_DPICHANGED suggestion is the move's rect. NEUTRON_PM_MOVE_MONITOR=0. Lab 196ab: on-screen 5/5 vs off 4/4, dialog clickable 3/3 vs 0/2, maximize 3843x2143 2/2 vs 6720x3683 2/2; PS/LrC n=1 OK. Leftover: Live 62 px too tall on the 100% screen (client size from the leaving dpi); Windows message order unmeasured (his Windows PC has one monitor). Lab agent abc1.

### patch 194 — `…z×194-winebrowser-activation-token` (sign-in browser opens behind the app on KDE) — C277 (11-13) — IN TEST 11.10-197
ShellExecute from the process owning the foreground window asks win32u -> winewayland (new xdg_activation_v1 binding, focused surface + last input serial) for a token; XDG_ACTIVATION_TOKEN + DESKTOP_STARTUP_ID reach the Unix child through __wine_unix_spawnvp; not foreground -> both stripped. GDI driver version 108 -> 109 (wineps rebuilt). NEUTRON_ACTIVATION_TOKEN=0. Lab 196wb (nested KWin 6.8.2): front 2/2 vs behind 2/2 (stock + kill), not-foreground keeps focus 3/3, PS Help links 2/2. Not covered: helper-process launches (rundll32/cmd start/explorer), keyboard-triggered, 32-bit apps. Lab agent wbr1.

### patch 193 — `…z×193-win32u-host-driver-version` (Filmora: GPU check never re-runs; Windows reports the real driver version) — C272/C274 (11-13) — IN TEST 11.10-196
win32u reported a FIXED NVIDIA DriverVersion 35.0.15.6094 (=560.94) whatever the host runs. Now the host NVIDIA driver in Windows format (620.70.06 -> 35.0.16.2070) to the class key, SetupAPI and the DirectX key; AMD/Intel keep Wine's strings (no faithful mapping). Kill switch NEUTRON_GPU_DRIVER_VERSION=0. Not the cause of Filmora's box (2/2 either way), but Filmora re-runs its GPU check only when the version changes: an install that already disabled the GPU gets it back (2/2). Pr CUDA, PS sniffer 2070 vs 6094 kill, LrC unchanged (reads DXVK's 35.0.19.9999). Lab agent fgpu2.

### patch 192 — `…z×192-opencl-execcaps-null` (Filmora's OpenCL check crashed on Wine's opencl.dll) — C272 (11-13) — IN TEST 11.10-196
clGetDeviceInfo(CL_DEVICE_EXECUTION_CAPABILITIES) wrote through a NULL value pointer on the normal size query. Upstream Wine bug. With it and the CLI's programs opencl=b (Filmora's bundled Khronos loader finds no platform: Wine registers no OpenCLDriverName / Khronos Vendors ICD), Filmora's box 0/2 and GPU on vs box 2/2 + GPU off persisted. Lab agent fgpu2.

### external dxvk-dxgi 0007 + dxvk-stock 0002 `neutron-expose-nvidia` — his C274 (11-13) — IN TEST 11.10-196
DXVK's upstream default reports an NVIDIA GPU with AMD's vendor id 0x1002 unless DXVK_ENABLE_NVAPI=1 (2019 nvapiHack for games without NVAPI). Neutron ships dxvk-nvapi; the default broke it (NvAPI_Initialize -6) in every process without our DXVK conf. Now the real vendor by default; explicit dxgi.hideNvidiaGpu = True still wins; NEUTRON_DXVK_HIDE_NVIDIA=1 restores upstream. Pr CUDA 3/3, PS RTX 5070 detected. Lab agent fgpu1.

### patch 191 — `…z×191-d2d1-aa` (Premiere jagged/aliased round UI edges; smooth on Windows) — his C271 (11-13) — IN TEST 11.10-195
d2d1 stored the antialias mode and never used it (pixel-centre pass/fail, single-sample), so PER_PRIMITIVE == ALIASED. Fix (device.c, d2d1_private.h): PER_PRIMITIVE fills get the exact per-pixel covered area (axis-aligned rects analytic, other fills from the shape's edges in the PS, curves in 16 steps), strokes and fills over the edge budget a 32-sample coverage mask; ALIASED unchanged. Kill switch NEUTRON_D2D_AA=0. His Windows aaprobe/aaprobe2: fix within a few px on every row (FracRect exact); kill 0 partial; d2d1 tests 0/17045; aaperf fills faster, strokes ~2x; Premiere CPU no measurable change. Lab agent jag2.

### patch 190 — `…z×190-d2d1-tess-robust` (Premiere pill shapes: d2d1 CDT recursed on a zero-length edge until the stack overflowed (hang), or "Triangle not found" → bounding-box mask) — lab hang1 (11-12) — IN TEST 11.10-194 (his run 11-13: 0 "Triangle not found" vs 15-220 on 190-193, C270)
Figures closing 1 ulp off their start made resolve_beziers split crossing curve triangles 47-90 times (vertex fan 4e-14 apart); cut_edges stopped at the start vertex, connect built a self-loop, insert_segment's collinear branch recursed on it. Fix A: insert_segment depth bound, no zero-length recursion, cut walk back to start → FALSE → ear-clip fallback. Fix B: check_bezier_overlap ignores a crossing within 1e-3 of a corner of both edges. Kill switch NEUTRON_D2D_TESS_ROBUST=0. Lab 193hb: 6000-case sweep 0 hangs n=3 (kill: hangs n=2); long pills 0 CDT failures, 12 verts (kill: 1 failure, 32→160 verts); Wine d2d1 tests 0/17045 both. Open (pre-existing, untouched): pills narrower than their radius underfill 8-28 px vs GDI.

### patch 189 — `…z×189-d2d1-tessfail-keepstate` (Premiere "Direct2D Drawbot error": D2DERR_WRONG_STATE from GetBounds on a closed path whose draw-time tessellation failed) — his C263/C266 (11-12) — IN TEST 11.10-193
Kill switch NEUTRON_D2D_TESSFAIL_KEEPSTATE=0. Lab db1 (192s, injected failure): 0/0 vs 3/3 errors; LrC histogram curves 2/2 = stock. His prefix on 193: Events panel clean. Not covered: Wine still can't triangulate Premiere's narrow pills (bounding-box clip); a pill with width == radius hangs with the stencil on (open).
### patch 188 — `…z×188-win32u-owner-band-below` (Mister Horse PM dialogs ignored clicks: main window stayed topmost via a hidden owned IME window) — his C263/C266 (11-12) — IN TEST 11.10-193
Kill switch NEUTRON_OWNER_BAND_BELOW=0. Windows: owned windows leave the topmost band with their owner (SetWindowPos docs). Lab dc1 (192c) 3/3 vs 3/3; patch-141 probe + PS Preferences unchanged. His prefix on 193: clicks work.
### patch 187 — `…z×187-winewayland-hidden-grab-hold` (floating Adobe panel tab drag froze at the hidden frame's corner) — his C262 (11-12) — IN TEST 11.10-192/193
Kill switch NEUTRON_PTR_HIDDEN_GRAB=0. Lab mh10 (191d): AE 2/2, Pr 4/4 dock vs 2/2 + 2/2 frozen. His prefix on 192: docks first try in AE + Pr; he confirmed the hide-on-drag matches Windows.
### patch 186 — `…z×186-kernelbase-readdirectorychangesexw` (newer Mister Horse plugins: AE/Pr abort on start, unimplemented ReadDirectoryChangesExW) — his C261 (11-12) — IN TEST 11.10-191+
Contributor's patch from PR neutron-wine#4 (@Tutuzaooo), unchanged; no kill switch (an export). His prefix on 191: AE starts, previews load.
### patch 184 — `…z×184-dcomp-cef-composition` (Mister Horse panels: CEF composition chain bound to DXVK's dummy window; flat frames dropped) — his C258/C259 (11-12) — IN TEST 11.10-189/190
Kill switches: NEUTRON_DCOMP_COMMIT_REHOME=0, NEUTRON_DCOMP_UNIFORM_FRAMES=0. Lab mh5 (188pa): AE AC panel, Pr PC panel, Animate New Document draw 2/2 each, blank 2/2 with the switch; no context loss, no 10 s WebGL block. CLI side: launch lets CEPHtmlEngine use composition chains (NEUTRON_CEF_COMPOSITION=0).
### patch 185 — `…z×185-w6432dir-registry` (Adobe UPIA: "Failed to fetch common uxp Install path") — his C258/C259 (11-12) — IN TEST 11.10-189/190
wine.inf writes ProgramW6432Dir/CommonW6432Dir. No runtime kill switch (registry data). Lab mh6 (188u): install 2/2, values deleted fails 2/2. CLI side: ensure_upi_system_db (UPI's customhook -i). His prefix 11-12: UPIA installed Animation Composer for Premiere, status 0.
### external dxvk 0009 `0009-neutron-swap-state-lock.patch` (Product Manager crash/freeze while installing: SwapDeviceContextState unlocked vs the dcomp bridge readback) — his C260 (11-12) — IN TEST 11.10-190
Kill switch NEUTRON_DXVK_SWAPSTATE_UNLOCKED=1. Lab mh9 probe under load: 189 5/19, fix 0/27, kill 7/19 (p=0.0009). His prefix: 5 failures on 189 during lab load.

### patch 146 — `…z×146-pnp-empty-ids` (Ableton USB audio driver installer crash / MSI 1603 (empty hardware-ID lists)) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_PNP_EMPTY_IDS=0. Lab: smoke183 driver MSI exit 0 2/2. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 145 — `…z×145-wininet-redirect-keeps-connect` (Topaz model HEAD requests answered 400 after the CDN redirect) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_WININET_REDIRECT_KEEPS_CONNECT=0. Lab: headtest 200 x3 (183rc 2/2, 185rc 2/2), switch 400. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 144 — `…z×144-msi-enumproductsex-squash` (Topaz Photo MSI install hang (MsiEnumProductsEx on squashed GUIDs)) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_MSI_ENUM_SQUASH=0. Lab: team topaz; smoke183 rc 0 x2. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 143 — `…z×143-widl-winmd-complete` (the .winmd metadata 142 reads (widl writes complete WinRT metadata)) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: (with 142). Lab: team winrtmeta; as 142. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 142 — `…z×142-winrt-resolve-namespace` (Affinity dies when the Canva sign-in link returns (RoResolveNamespace)) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_RO_RESOLVE_NAMESPACE=0. Lab: team winrtmeta; hand-off alive 3/3 + 4/4. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 141 — `…z×141-owner-topmost-band` (Affinity "License activation failed" box under the sign-in dialog) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_OWNER_TOPMOST=0. Lab: team affinity2; box on top 3/3 + 4/4. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 140 — `…z×140-owned-subsurface-reconf-keepz` (Affinity sign-in dialog hidden under its Welcome panel; plus the crop-origin resync: Photoshop canvas stale after restore) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_OWNED_RECONF_KEEPZ=0 / NEUTRON_CROP_ORIGIN_RESYNC=0. Lab: keepz2 hand-off 2/2 vs 0/2; 185rc dialog on top 4/4; Photoshop stale canvas after restore 182 1/2, 185rc 0/3, RESYNC=0 1/1. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 139 — `…z×139-dwrite-gdiinterop-lock` (Affinity GDI-interop race (NULL interop / freed interop on several threads)) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_DWRITE_GDIINTEROP_LOCK=0. Lab: team affinity2; smoke183 the race path seen 7/12, 0 crashes. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### patch 138 — `…z×138-dwrite-cache-live-lookup` (Affinity startup crash about 1 in 3-4 (stale DirectWrite font-cache lookup)) — his C201 (11-06, beta-2 candidate) — SHIPPED in 11.10-187 (via 185, never published)
Kill switch: NEUTRON_DWRITE_LIVE_LOOKUP=0. Lab: team affinity; smoke183 12/12 alive. Lab candidate 11.10-185rc (team integ185): program smoke 15/15, Adobe 9 apps vs 182 no regression.
### external dxvk 0007 `0007-neutron-composition-present.patch` + 0008 `0008-neutron-inline-copy-fixed-images.patch`, dxvk-dxgi 0004 `0004-neutron-dcomp-hook-log-once.patch` + 0005 `0005-neutron-vblank-sleep.patch` — his C201 (11-06) — SHIPPED in 11.10-187 (via 185, never published)
0007: Product Manager blank / one frame (composition swap chains presented) | NEUTRON_DXVK_COMPOSITION_PRESENT=0 | mhpm2 + 185rc 2/2 (needs CLI 2fd7353). 0008 (ae47e's 0007, renumbered): After Effects "Cannot relocate image" storm on shared keyed-mutex textures | NEUTRON_DISABLE_INLINE_COPY_SKIP=1 | relocate 0 vs 47 x2. dxgi 0004: bridge PresentBase logged once per swap chain | NEUTRON_DXVK_PRESENT_LOG=1 | dcomplog (in 183rc). dxgi 0005: 40% idle CPU spin in WaitForVBlank -> sleep | NEUTRON_DXVK_VBLANK_SPIN=1 | Product Manager 0.6% vs 40.7%; Topaz 13-31% vs 56%. build-external.sh: d3d11 must-strings + dxgi_switches += NEUTRON_DXVK_VBLANK_SPIN.

### patch 137 — `…z×137-cl-d3d11-hostbuffer` (cl_khr_d3d11_sharing copies through OpenCL-owned host memory, never the D3D11 mapping) — his "Yes to both" (11-06, test build 172.3) — in test build 11.10-172.3 (pre-release); PROVEN on ROCm, building into 11.10-185
Neutron#47 on ROCm (RX 7600 XT, gfx1102, runtime 172.1): the reporter's conformance run 66 pass / 16 fail -- every image check in both directions and every format, first wrong texel 0,0; every buffer and error-code check passes. 135 handed the D3D11 Map pointer (DXVK staging = memory of RADV) and D3D11's RowPitch to BLOCKING clEnqueueWriteImage/ReadImage: legal OpenCL. Cause INFERRED: ROCm pins host pointers for image transfers and stages when it cannot; another driver's mapping cannot be pinned. Fix: each shared object gets a CL_MEM_ALLOC_HOST_PTR buffer (tightly packed); CPU copy between the D3D11 mapping and that buffer, clEnqueueCopyBufferToImage / CopyImageToBuffer on the device after the app's wait list and the unmap; acquire/release still complete on return. Kill switch NEUTRON_CL_D3D11_DIRECT_COPY=1 (= 135's transfers).
Lab (team agent cl11b): NO repro without AMD (Mesa 26.2.6 rusticl on llvmpipe + DXVK on lavapipe: 135 82/82). Fix vs kill switch, same build: 82-check exe 82/82 x2 both arms on NVIDIA and rusticl; new 93-check cl-d3d11-conformance2.exe (`ab` = both arms in one run; plain-image checks without sharing code, kernel-only reads, byte dump of the first wrong texel; validated vs a planted known-bad, 7/7 caught) 93/93 both arms x2 on both ICDs and on 172.1. AE 26.5 Advanced 3D on the #44 spoof (182cb): renders pixel-identical to 135, 400 acquires/releases, no errors; acquire 3.13 vs 2.46 ms, release 2.01 vs 1.51 ms (about +2.4 ms per frame). PROVEN on ROCm (the reporter, 11-06 9 PM, test build 11.10-172.3, RX 7600 XT gfx1102): conformance2 `ab` -- this patch 91/93, 135's copies 69/93. The only 2 failures with this patch are the CONTROL checks with no sharing code at all: a plain OpenCL image written from / read into a D3D11 Map pointer (67 / 2203 wrong texels); the same transfers from application memory pass. So the mechanism is SOLID: ROCm's image host transfers on a pointer into the Vulkan driver's (RADV) mapping come out wrong; this patch never hands one over. Every sharing check passes, incl. 1080p/4K frame sequences (acquire 6.1 ms / release 1.9 ms per 1080p frame on ROCm, vs 11.7 / 3.0 with 135's copies). After Effects: "Draft 3D now working, layer controls behaving normally, on classic 3D or Advanced 3D" (screenshot checked: Draft 3D viewer + layer gizmo).

### patch 136 — `…z×136-fd-floor` (Wine's own file descriptors live at 1024 and up, so a host library's select() never sees a number past FD_SETSIZE) — his "Yes start building 172.2" (11-06, hotfix) — SHIPPED in 11.10-184
Neutron#46 (Lightroom Classic 15.6, Ubuntu Studio 26.10): the Auto Culling tip appeared without its graphics and Lightroom quietly closed; both crash logs end with glibc's "*** bit out of range 0 - FD_SETSIZE on fd_set ***: terminated". winegstreamer starts GStreamer with --gst-disable-registry-fork (upstream since 2010), so a stale plugin registry is rescanned inside the app the first time a clip plays; a Wine process keeps its own fds at the lowest free numbers (server pipes ~3.6 per thread, one fd per ntsync object: Lightroom 1,267-1,556 fds with 950-1,022 of 0-1023 in use, Photoshop ~2,000, Premiere ~3,400 with all 1,024 in use), so a host plugin's new fd lands at >= 1024 and FD_SET aborts the process; the abort leaves the registry unwritten, so every launch rescans and dies. Caller (Ubuntu 24.04, gdb): OpenNI2's PS1080 driver, XnLinuxUSB.cpp:308 FD_SET on its udev monitor fd (gstreamer1.0-plugins-bad -> libopenni2-0); the Intel msdk stack imports neither select nor __fdelt_chk. Fix: wine_server_receive_fd() and server_pipe() move each new fd to 1024+ with F_DUPFD_CLOEXEC before its number goes to the server; on failure (RLIMIT_NOFILE <= 1024) the low fd stays and one err line says so. Kill switch NEUTRON_FD_HIGH=0. File: dlls/ntdll/unix/server.c. Written by team agent lr46b, imported by the main session.
Lab 183w (= 183rc + this ntdll.so, driver 615.78): probe exe with a select() plugin, fresh registry: switch 2/2 abort / fix 2/2 survive; Ubuntu 24.04 container with Ubuntu's own plugins + ntsync: switch 2/2 abort (the reporter's exact message) / fix 2/2 survive, switch with openni2 removed 1/1 survive; Lightroom tip with a fresh registry: switch 2/2 gone / fix 2/2 clip plays, registry written, 156 of ~1,500 fds below 1024; Photoshop 2026 + Premiere 2026 open and work (n=1); 32-bit ntdll same. NOT covered: winewayland shm memfds and Premiere's 10 other low pipes; the in-process scan itself; the reporter's Ubuntu 26.10 plugin set and Intel iGPU. Dry-run clean on 172+135 and on 182+135.

SHIPPED in 11.10-184 (release-184 `ecb5a42` = 172 + this patch only; built as 11.10-172.2 and re-versioned so every CLI selects it, his option A, C197). Recheck vs 172: Ps, Pr, AE, Id, AME, Au, LrC, Ai, An -- no difference caused by the patch (agents hotfix1722 + hotfix1722b, n=2; AE not starting in one prefix whose Dynamic Link session was killed fails identically with NEUTRON_FD_HIGH=0, prefix state). Published Latest 2026-11-06 (his "Yes to both"); fresh HOME beta.39 `setup` -> 184, ntdll.so carries NEUTRON_FD_HIGH.

### patch 135 — `…z×135-cl-d3d11-sharing` (OpenCL cl_khr_d3d11_sharing, so After Effects on AMD/Intel gets Advanced 3D) — his C185 (11-05) — committed, not built
Neutron#47 (AMD RX 7600, AE 26.5): Advanced 3D refused. AE offers it only when Mercury's GF device hands AfterFXLib an ID3D11Device (FL >= 11_0, adapter >= 4e9 bytes); on the OpenCL path GPUFoundation makes that device only via cl_khr_d3d11_sharing + clGetDeviceIDsFromD3D11KHR, which Wine's opencl filtered out (make_opencl) and clGetExtensionFunctionAddressForPlatform stubbed. New dlls/opencl/pe_d3d11.c (PE side only): extension on GPU devices/platforms; the six KHR functions; adapter<->device match by PCI location (DXGI adapter -> DXVK IDXGIVkInteropAdapter -> VK_EXT_pci_bus_info vs cl_khr_pci_bus_info / CL_DEVICE_TOPOLOGY_AMD / NV PCI ids), then UUID, then vendor, returning the host's own cl_device_id only for the adapter that is that GPU; CL_CONTEXT_D3D11_DEVICE_KHR / INTEROP_USER_SYNC stripped and checked; shared objects = host buffers / 2D / 3D images (Khronos DXGI table); acquire/release = copies through a staging resource under ID3D11Multithread, complete on return; spec error codes; one hidden reference per shared object. make_opencl lists the six hand-written wrappers. Kill switch NEUTRON_DISABLE_CL_D3D11_SHARING=1. Written by team cl11 (clcore + claex), imported by the main session.
Lab (NVIDIA RTX 5070; AMD path via the #44 spoof): conformance exe 82 checks (6 formats both ways, subresources, 3D, 1080p/4K, threaded immediate context, refcounts, 26 error paths) 82/82 n=2 with and without the spoof; kill switch = 182. AE 26.5 Advanced 3D on the AMD path: accepted 3/3, viewer renders + animates, renders identical; kill switch refused 2/2 (= 182); advertise-only 182a viewer black 2/2. Classic 3D, Premiere 2026 and Media Encoder 2026 on the OpenCL path unchanged vs the kill switch. Renders differ from CUDA only in shadow darkness (182a without sharing renders the same: Calder OpenCL vs CUDA, not this). Cost ~7 ms per displayed frame (acquire 2.1 + release 1.35 ms avg, texture + buffer). NOT covered: zero copy (release always writes back); cl_nv names; PREFER_SHARED_RESOURCES; events are markers; NV12; 32-bit untested (no 32-bit host OpenCL here); a real AMD/Intel box (matching exercised only through the spoof). Conformance exe: /var/tmp/neutron-lab/team/cl11/clcore/test/.

### patch 134 — `…z×134-follow-workarea` (a maximized window moving onto a screen nothing was maximized on yet lands in its real work area) — his C183 "have an agent chase this" (11-05) — committed, not built
Seen in the lab (regress182, mixed-scale desk: 175% primary with a top panel + 200% screen without one): Photoshop 2026 maximized and moved to the 200% screen (Super+Shift+Right), started there, or maximized and placed there by KWin showed its MENU BAR ABOVE the top of the screen and a ~33-logical-px black strip at the bottom, identical on 181 and 182c. Wayland has no work-area protocol: an output nothing was maximized on in this prefix gets display.c's 32-logical-px titlebar estimate, so its rcWork started 64 raw px below the top; wayland_window_follow_output moved the window there with the full height (64 px past the bottom) and reported the real height by PostMessage, published only AFTER the move; Photoshop read the estimate while handling the move, so its client sat 64 px above its window and its window region cut the menu-bar row. Now, when the configure's work area differs from the published one, the measurement goes to the desktop process synchronously (SendMessageTimeout, 1 s, SMTO_ABORTIFHUNG) before the move and the window moves into the re-read work area (placed from the measurement on a timeout). Only maximized (not fullscreen) follow moves whose configure belongs to that output. Kill switch NEUTRON_FOLLOW_WORKAREA=0. Files: winewayland.drv window.c, wayland_output.c, waylanddrv.h.
Lab 182p (= 182c + this winewayland.so, team agent ps200; V1 unmeasured each run): maximized + Super+Shift+Right ON 2/2 correct / OFF 2/2 bug; started on V1 ON 2/2 / OFF 2/2; restored + Super+PageUp onto V1 ON 2/2 / OFF 2/2; ON captures pixel-identical (0 px) to the known-good (V1 already measured); single 175% screen ON vs OFF 0 px (n=1); LrC moved to V1: rect now right, looks the same (n=1). NOT covered: Premiere not moved to V1 in the rig (untested); a window maximized directly on an unmeasured output without a follow move (no path found); WM_DPICHANGED suggested rect scaled twice (seen, not changed).

### patch 133 — `…z×133-ptr-release-destroyed` (a mouse button pressed on a window the app then destroys gets its release, as on Windows) — his C181 team plan (11-04) — committed, not built
Seen in the lab tracing CapCut 9.7: CapCut closes its menu by DestroyWindow() inside WM_LBUTTONDOWN on the menu's overlay; KWin holds an implicit grab on the pressed surface, sends its release to nobody once the client destroys it, then sends wl_pointer.enter for main (no button state). Wine never sent WM_LBUTTONUP, so VK_LBUTTON stayed down (main got WM_MOUSEMOVE with MK_LBUTTON). Windows routes the up to the capture window or the window under the cursor. Now wayland_surface_destroy (under the pointer mutex) records buttons held on the destroyed pointer-focus surface; the next enter or button event first sends their release (NtUserSendHardwareInput); a late real release of one already released is dropped; a new press ends the wait. Kill switch NEUTRON_PTR_RELEASE_DESTROYED=0. Files: winewayland.drv waylanddrv.h, wayland_pointer.c, wayland_surface.c. Upstream has the same gap.
Lab (team agent capcut2, desk-b): stock 181 0 of 4 click-closes delivered an up (+waylanddrv: no release event at all); 181e traced 1/1, WM_LBUTTONUP to main 47 ms after the press (the test click holds 50 ms); untraced 2 releases for 3 click-closes (one not accounted for); kill switch on the same build 0/2. CapCut's Escape unchanged (3/6), separate cause. Photoshop 2026 File + Escape 2/2 on 181e; Premiere 2026 cycle 2 hit the menu-bar-after-Escape bug that 128 fixes (181e does not contain 128). NOT covered: a release while the pointer stays on another client's surface is sent only when it next enters one of ours.

### patch 132 — `…z×132-activate-prev-window` (when the active window goes away, the window active before it gets the activation, as Windows) — his C181 team plan (11-04) — committed, not built
CapCut 9.7: when its menu (unowned layered tool window) closed, Wine activated the EditPilot tool window, not main; activate_other_window tried the owner, then the first activatable window in z-order, tool windows included. Windows (his box, actprobe + actprobe2, 2/2 each): the window active before (spwndActivePrev), after the owner; a tool window below, layered or not, owned or not, and a never-active normal window above the previous one are passed over; with the previous one minimized or hidden, nothing of the process. Now set_active_window records the queue's previous active window on the newly active one (WND.active_prev, calloc'd); activate_other_window: owner (unchanged), then active_prev if it exists, can be activated (visible, enabled, not minimized) and isn't owned by the window going away, then the z-order walk passing over WS_EX_TOOLWINDOW. Kill switch NEUTRON_ACTIVATE_PREV=0. Files: win32u/ntuser_private.h, input.c, window.c. Written by team agent capcut (stopped silent at 9:15 PM), tested and imported by the main session.
Lab 181k2: actprobe2 2/2 = Windows in 8 of 9 (d1, main minimized: Neutron activates it, Windows nothing; plain 181 the same, not this path); switch off on the same build = plain 181 2/2; actprobe 2/2 = Windows. CapCut Escape (armk, 6 per arm, same build): on F W F W F W, off F W F W F W, so NOT the Escape cause; ships for Windows parity. ⚠️ Adobe check (menus, dialog close, PS Preferences OK) not done yet: part of the pre-182 regression pass.

### patch 131 — `…z×131-tray-host-polish` (full first tray menu on XFCE/waybar, menus those trays never close, program names in notifications) — his C181 team plan (11-04) — committed, not built
On 123-126 with XFCE (labwc + xfce4-panel), waybar and Cinnamon: the first right-click drew a placeholder-sized menu with a scroll arrow; after a dismissed menu the program stayed in TrackPopupMenu until the next right-click; balloons were titled with the tooltip. GTK/libdbusmenu trays draw the layout they hold at the click and never send dbusmenu "closed" (bus monitor: only "clicked"). Now (1) explorer remembers each program's last tray menu (HKCU\Software\Wine\Explorer\TrayMenus, keyed by exe path) and hands it over right after NIM_ADD as the icon's starting layout (idle dbusmenu icons only); every click still asks the program, as Windows does; (2) a button or key press in the program ends the tray wait with 0, as the menu closing does on Windows (`__wine_systray_menu_active` matches the request; a later tray answer is ignored); (3) notification app name = version info FileDescription, else ProductName, else exe name. Kill switches NEUTRON_TRAY_MENU_MEMORY=0, NEUTRON_TRAY_MENU_INPUT_END=0. Files: include/ntuser.h, win32u/menu.c, explorer/systray.c + Makefile.in (version), winewayland.drv/wayland_sni.c.
Lab 181t (team agent tray; traytest v4): first open XFCE 182 rows 2/2 vs 26 with the switch 1/1; Hyprland/waybar full 2/2 vs 38-row placeholder 2/2; Cinnamon full at the icon 1/1 (rig fixed: pointer outside Xwayland, xdotool inside, xapp-sn-watcher restarted in the nested session). Click into the program ends the menu with 0 in the same ms, XFCE 2/2, Hyprland 2/2; switch off: the next right-click ends it 1/1 each. Notification name "Tray Test Program" XFCE + GNOME 1 each, exe-name fallback works. sway + Hyprland: app-drawn menu at the click, floating, Escape and choice 1/1 each. Plasma unchanged 1/1, GNOME first open full at the icon. NOT covered: a program's very first right-click ever (placeholder on XFCE/waybar); an app-drawn (125) menu does not close on a click on the EMPTY desktop on sway/Hyprland (no Wayland event; an xdg_popup grab would be the fix); waybar before any left-click opens app-drawn menus at 0,0; Cinnamon Escape untestable in the rig. Pre-existing on 181 too (GNOME devkit rig, 1/1 each): right-click + Escape makes the icon vanish and the program stays in its menu until exit, unverified on a real GNOME session.

### patch 130 — `…z×130-child-create-dpi` (a per-monitor-aware program's child windows are created at the size asked) — found by team agent dpi (11-04) — committed, not built
NtUserCreateWindowEx maps CREATESTRUCT through map_dpi_create_struct; for a per-monitor-aware thread (get_thread_dpi() == 0) it picked the dpi to map from with monitor_dpi_from_rect on cs.x/y/cx/cy, which for a child are parent-client coordinates, not screen ones. Desk G (175% primary, 200% to its right): a child asked at (20,20) 300x100 in a window on the 200% screen came out (23,23) 343x114; one asked past the primary's right edge shrank to 7/8. Now the mapping is skipped for a child when the thread is per-monitor aware and the window monitor aware (SetWindowPos/MoveWindow already treat those coordinates as the child's own dpi). Top-levels, unaware and system-aware threads unchanged. Upstream 11.10 has the bug. Kill switch NEUTRON_CHILD_CREATE_DPI=0. File: win32u/window.c.
Windows INFERRED (dpichild.exe, as 129). Lab 181d: both children as asked 7/8 (one run printed nothing, cause not found, not repeated in 4 timed runs), kill switch mis-scaled 2/2, stock 181 3/3; FL 181 vs 181d same 68 windows and rects. ⚠️ Every per-monitor-aware app (Photoshop, Lightroom Classic, ...) creates its children through this: an Adobe pass on a mixed-scale desk, and the empty run chased, before a release build. NOT covered: a per-monitor thread creating a child of a window of another awareness (old mapping kept).

### patch 129 — `…z×129-child-dpi-root` (another process's child window answers with its top-level's dpi) — his C181 team plan (11-04) — committed, not built
FL Studio 2026's TNumBar and two TVectorPanel children reported another dpi when asked from another process (lab: 192, the 200% second screen; the 96 seen earlier INFERRED from a 100% one); inside FL they report 168. get_win_monitor_dpi for WND_OTHER_PROCESS took the window's own rect, and those panels run past the maximized window's right edge. Now it takes the GA_ROOT ancestor's rect, only in the default walk (NEUTRON_DPI_WALK). Upstream 11.10 does the same as before. Kill switch NEUTRON_CHILD_DPI_ROOT=0. File: win32u/sysparams.c.
Windows INFERRED: probe `team/dpi/probe/dpichild.exe` (sha256 706abd80…) needs two monitors at different scales (else prints NOT DECISIVE). Lab 181d (team agent dpi, desk G 175% + 200%): dpichild other-process query 168 in 7/8 (one empty run, see 130), kill switch 192 2/2, stock 181 192 3/3; FL listed from another process: 181 65 at 168 + 3 at 192, 181d all 68 at 168, same rects, FL's look unchanged. NOT covered: children whose awareness differs from the top-level's; FL's plugin bridge (INFERRED same path).

### patch 128 — `…z×128-menu-bar-escape` (after Escape, a click on another menu-bar item opens it) — his C181 team plan (11-04) — committed, not built
Premiere and Lightroom Classic: click File, Escape, click Edit: no dropdown, 2/2 each (Photoshop, Illustrator fine). A plain Win32 test does the same, so it is Wine's: in menu mode with no dropdown open, menu_mouse_move still opened the hovered bar item's dropdown, the click then landed on an already "popped" item, and its release met TF_RCVD_BTN_UP (left set by File's release, never cleared), which closes the menu. A move and click at once failed the same way. Now, in that state, hovering only moves the highlight; a click that opens a dropdown clears the stale flag; a click on an item whose dropdown is already open still closes the menu (unchanged). Kill switch NEUTRON_MENU_BAR_ESCAPE=0. File: win32u/menu.c.
WINDOWS MATCHED (his probe run 11-04 ~6 PM, Windows 11 at 216 dpi): menuprobe's 12 lines identical to lab 181n (rerun 11-04, desk-f); plain 181 differs at exactly A3 (hover opened Edit), A4 (click closed it) and C3 (move+click closed it). SOLID. Lab 181n (= 181 + 127 + 128, team agent menus): menuprobe Escape and move+click cases fixed 2/2, hover-then-click and click-twice unchanged, kill switch = 181; Premiere (copy of PgD-pr2) 181 no dropdown 2/2, 181n Edit opens 2/2, kill switch no dropdown 2/2; LrC 181 0/2, 181n 2/2; Photoshop and Illustrator Edit opens 2/2 on 181n. NOT covered: menus opened by hover after a dropdown was already open, the system menu.

### patch 127 — `…z×127-flat-menu-grayed` (grayed menu items drawn once in the palette's gray, not doubled) — his C181 team plan (11-04) — committed, not built
Seen 11-04 with 124's kill switch and in any classic Win32 menu: grayed items drew doubled, embossed. draw_menu_item draws a disabled item twice in FIXED colors (a white copy 1 px down-right, then 0x808080) whatever the palette; on Neutron's dark menus the white copy is the brightest thing in the row. Neutron prefixes run flat menus (UserPreferencesMask byte 2 bit 0x02); with flat menus Windows draws a disabled item once in COLOR_GRAYTEXT. Now, with flat menus, item text and shortcut text are drawn once in GrayText; 3D menus keep the emboss. Kill switch NEUTRON_FLAT_MENU_GRAYED=0. File: win32u/menu.c.
Lab 181m (team agent menus, desk F at 175%, `team/menus/menutest`; near-white px / brightest px in the grayed row): 181 229 / 251; 181m 0 / 105, 2/2; kill switch 229 / 251; flat menus off for the session 229 / 251 (emboss unchanged). Premiere on 181n: single gray grayed items. NOT covered: 3D menus under a dark palette (fixed-color emboss), owner-drawn items.

### patch 126 — `…z×126-tray-plasma-own-menu` (on Plasma every tray menu is the app's own, at the click) — his "Option b" (11-04) — committed, not built
125 moved a Plasma tray icon to the dbusmenu after its app's first Win32 menu (later menus Plasma-drawn, the first one different, the icon re-registered and possibly moving once). Now that ContextMenu probe is opt-in (NEUTRON_TRAY_PLASMA_DBUSMENU=1), so on Plasma every tray menu is the application's own window at the click, as Windows shows tray menus; GNOME/XFCE/waybar keep the dbusmenu (their trays only offer it). Lab 180u (= 180 + 125 + this), nested Plasma 6, traytest v4: right-click / Escape / right-click both the app's own menu at the click, Escape 0, never re-announced, 2/2; opt-in switch on the same build: re-announced, 2nd click Plasma's menu, 1/1.

### patch 125 — `…z×125-tray-menus-v2` (tray menus at the click for Qt/custom-popup apps + 124 polish) — his C179 — committed, not built
A topmost captionless popup an app shows within 2 s of a tray click (and its submenus while open) maps as a zwlr_layer_shell_v1 surface at the app's own Win32 position (KWin, sway, Hyprland, labwc; GNOME unchanged): no taskbar entry, keyboard on-demand, no exclusive grab and NO full-screen layer (the prototype's shield and 20 s delayed dbusmenu answer were rejected: a hung app must never block the desktop). On Plasma (XDG_CURRENT_DESKTOP contains KDE) an icon starts WITHOUT dbusmenu so Plasma calls ContextMenu(x, y) with the real point; if the app then shows a Win32 menu, explorer lets it open at the click and re-registers the item under a new name with dbusmenu, so later right-clicks are Plasma-drawn at the icon (the icon may move once). Qt/custom-popup apps never touch dbusmenu on Plasma, so 124's invisible 3x3 placeholder menu that ate the next click cannot occur. Polish: dbusmenu path gets the last known click point instead of 0,0; balloon app name = first line of the icon's tooltip. Kill switch NEUTRON_TRAY_POPUP_LAYER=0. Files: winewayland.drv Makefile.in, wayland.c, waylanddrv.h, wayland_sni.c, wayland_surface.c, window.c, new wlr-layer-shell-unstable-v1.xml.
Lab 180t (agent, nested Plasma 6 on desk E + podman): Filmora (Qt) first right-click at the icon 2/2 fresh launches, Escape 2/2 / outside 1/1 / choice 1/1, reopened 3/3, no click eaten; traytest custom popup at the click 3/3, closes 1/1 each way; traytest Win32 menu at the click 2/2, Escape 0 2/2, re-registered 2/2 then Plasma's menu 2/2, "Second" 2, real point delivered. Kill switch: 180 behavior (Filmora no menu; traytest Plasma menu from the 1st click with cursor 0,0). GNOME 51 and XFCE (labwc) unchanged from 180. NOT covered: XFCE/waybar first popup still placeholder-sized and no "closed" (app stays in TrackPopupMenu until the next right-click); GNOME Qt menus placed by mutter, apps get 0,0 there and on XFCE without a prior click; Plasma Win32-menu apps' FIRST menu is Neutron's Win32 style, later Plasma's; sway/Hyprland not run (layers are not tiled: inferred); balloon name not from version info.

### patch 124 — `…z×124-sni-dbusmenu` (tray menus open at the icon, drawn by the desktop) — his C178 "Do it" — committed, not built
On 123 a tray icon's Win32 menu opened as its own toplevel, which KWin centered with a taskbar entry (Windows: at the icon). Now each SNI item also exports com.canonical.dbusmenu: when the desktop's tray asks for the menu, explorer tags the icon's window (WINE_SYSTRAY_MENU_PROP), the app's own TrackPopupMenu(Ex) on that window sends WM_ENTERMENULOOP/WM_INITMENU/WM_INITMENUPOPUP, copies the HMENU to explorer instead of showing it (text with & -> _, separators, grayed, check/radio, submenus), keeps pumping messages until the tray reports a click or a close, then returns as Windows does (WM_COMMAND / WM_MENUCOMMAND, the id with TPM_RETURNCMD, 0 on cancel). No Win32 menu within 1 s (Qt QMenu such as Filmora's, custom menu windows): 123's path. The win32u gate is that window property only; every other menu runs unchanged. Kill switch NEUTRON_SNI_DBUSMENU=0. Files: win32u/menu.c, winewayland.drv/wayland_sni.c, include/ntuser.h, programs/explorer/systray.c. Lab trap: unix-side `L""` is 32-bit wchar (property names read as "_", a second open hung; no build warning).
Lab 179d (agent): scripted host returns 13 / 21 (submenu) / 0 (close) / 0 (grayed), WM_COMMAND and WM_MENUCOMMAND, both callback versions, a second open ends the first with 0, menu in 1-12 ms; nested Plasma 6: menu at the icon in Plasma's style, submenu, Escape 0 2/2, click 13 2/2, outside 0 2/2, checks right; GNOME + AppIndicator (which asks for every menu ahead and never calls ContextMenu, so 123 alone did nothing there): at the icon, click 13 2/2, Escape/outside 0, first open 3/3 + 1 unrepeated failure right after session start; waybar: full menu from the 2nd open (first drawn in a placeholder-sized popup); Filmora (Qt) stays on 123's path 3/3; kill switch: 123's centered Win32 menu back. NOT covered: XFCE/Cinnamon/Hyprland menus, Qt/non-Win32 menus (layer-shell possible on KWin/sway/Hyprland, not GNOME; investigated only), owner-draw/system menus, item bitmaps, hover WM_MENUSELECT, waybar never reports close (app stays in TrackPopupMenu, pumping, until the next open/click), swaybar has no dbusmenu (sway tiles 123's menu window). Seen: with the kill switch, grayed Win32 menu items draw doubled/embossed under the Neutron palette (separate).

### patch 123 — `…z×123-sni-tray-icons` (tray icons in the desktop's own tray; Wine's floating tray window gone) — his C177 — committed, not built
Found 11-04 (Filmora's tray icon made explorer show its standalone `Shell_TrayWnd` over the app). winewayland answers explorer's pNotifyIcon with a StatusNotifierItem over D-Bus (libdbus dlopen'ed, one connection per icon, serviced by one thread in explorer; IconPixmap from the HICON after Wine MR 2808's conversion; tooltip/title UTF-8; NewIcon/NewToolTip/NewTitle; NIS_HIDDEN off the bus; clicks relayed as explorer does per uVersion with the cursor set to the click point; NIF_INFO balloons as org.freedesktop.Notifications with NIN_BALLOON* back; dead owners removed within 1 s; watcher restart re-registers). No watcher / no libdbus / NEUTRON_SNI=0: explorer's floating window as before. Also two general winewayland fixes the tray menus needed: a #32768 menu owned by an unmapped root gets its own toplevel (was a subsurface of a never-mapped owner, invisible, in the floating tray too; NEUTRON_ORPHAN_MENU=0), and keys are released when the driver destroys the focused surface (Escape closing a menu repeated forever; NEUTRON_RELEASE_DESTROYED_FOCUS=0).
Lab 179s (agent, nested Plasma 6 on the lab desk's own bus + a scripted watcher): test icon and Filmora 16's icon in Plasma's tray with tooltips, left click reaches the app, right click opens the app's menu (Filmora: Open / Screen Recorder / Exit), Escape/choice close it, no floating window; spec host: properties, pixels before/after a change, both click versions, double/middle click, balloon events, hide/show, watcher restart, kill cleanup, Unicode tip. Kill switches each bring the old behavior back. CapCut menu (lab, `agents/capcut/armv.sh`): 179 first Escape lost 6/6, 179s 3/6 alternating (the release fix explains part of it). NOT covered: menu placement (KWin centers it, taskbar entry while open; at the icon needs dbusmenu), click-outside dismissal, icons already in the floating window when a watcher appears later, NIN_KEYSELECT, other desktops not run (GNOME+AppIndicator, XFCE, Cinnamon, waybar: none installed here). ⚠️ Before a release build: lab regression pass on Adobe apps (menus, keys) for the two general fixes.

### patch 122 — `…z×122-mshtml-root-zoom` (Filmora installer banner cut at the right and bottom) — his "Yes, fix the zoom" (11-04)
The installer fits its 640x360 page into 600x338 with `body.style.zoom = 0.9375` (IHTMLStyle3 put_zoom). Wine's put_zoom stored it and WARNed "stub" (Gecko 2.47 has no CSS zoom), so the slide was cut 44 px right / 26 px bottom and the pagination dots hidden. Now a zoom put on the TOP document's body or documentElement inline style sets Gecko's page zoom (set_viewer_zoom, the same path as OLECMDID_OPTICAL_ZOOM). Numbers, "93.75%", "normal"; zoom 1 leaves the page zoom alone unless the document zoomed it before. New `HTMLDocumentNode.neutron_root_zoom` (calloc'd, 0 = never). Not covered: other elements (still a stored stub), style sheets, frames, a host's optical zoom combined with body zoom (IE multiplies; this sets). No kill switch (only acts where Wine did nothing before).
Lab 178h (= 178g + this mshtml.dll both arches): installer banner whole slide + six dots; 178g cut. Test pages `C:\zt-*.html` in PgI-filmora3 via `rg/zoomtest.sh VER MODE` (400x200 block, device px): script body zoom "50%" 399 (178g 799), zoom 1 799, div zoom 0.5 799, 0.5 then 1 799. ⚠️ Lab trap: a `file:` URL's `#hash` did not reach the page script (no style access in the trace); one file per mode.

### patch 121 — `…z×121-scaled-layered-attributes` (Filmora installer: promo banner black while it downloads) — committed `71204ec`, not built
Found 11-04 (his "Why not just RE the installer banner with ghidra?"). Eight black-box host tests (lab/axhost) had all rendered the page. Ghidra on the stub (DuiLib linked in; skin = ZIPRES 133): the banner is a WebBrowserEx under `CMaskWnd` "wae_mask", an owned layered window 600x330 (mask.xml: `layeredimage=""`, a full-size Label `bkcolor="#01ffffff"`, the minimize button), painted by DuiLib's layered WM_PAINT with UpdateLayeredWindow(ULW_ALPHA, AC_SRC_ALPHA). (1,1,1) = premultiplied (1,1,1,1) shown opaque. Hiding the mask live showed the slide. NEUTRON_LAYER_TRACE: the mask's driver surface layered with alpha_mask 0 -> applied ff000000; the shadows of the same installer alpha_mask ff000000. Cause: at 175% the DPI-unaware window's surface is win32u's scaled wrapper, which handed color_key/alpha_bits/alpha_mask to its target only when the shape bitmap changed; DuiLib's WM_SIZE window region already made the shape the whole window, and a veil with no zero-alpha pixel gives the same shape. Fix: hand them on at every flush (window_surface_set_layered dirties the target only on a change). Kill switch NEUTRON_SCALED_LAYERED=0. Probably upstream too (same scaled_surface_flush), not checked against upstream master.
Lab: axhost `masklaterg` (installer-style veil + DuiLib region, 32-bit, `rg/axveil.sh` pixel judge) 178f black 2/2, 178g (= 178f + this win32u.so both arches) page 2/2, 178g + kill switch black 1/1; no region or DPI-aware: page on 178f. Installer on 178g: banner + carousel + minimize button. Null results kept: Wine's gdiplus writes the #01ffffff fill as (1,1,1,1) in 32/64-bit (`lab/gdipfill`); an owned layered popup created layered, or made layered later in WM_PAINT, composites fine without a region.
Still different from Windows (separate, not this patch): the installer sets `body.style.zoom = 0.9375` to fit the 640x360 page in 600x338; Wine's put_zoom stores it and WARNs "stub", so the page shows unscaled, cut 44 px right / 26 px bottom (pagination dots hidden).

### patch 120 — `…z×120-treeview-expander-cleared-ground` (tree lines ran through the expander triangles; his pick B, C175) — committed `8d47155`, not built
Our triangle expander (…n-comctl32-treeview-triangle-expander) did not clear what was under it; the boxed +/- it replaced was a filled rectangle, so lines stopped at it. Shown three variants (triangle over lines / triangle on cleared ground / boxed +/-), he picked B. FillRect of the item background over the glyph square before Polygon. Builds into comctl32 AND comctl32_v6 (PARENTSRC). Neutron-shell chevrons (file dialog) return earlier, unchanged. Lab 178f: FL installer Choose Components, line breaks around each triangle (zoom), 178 runs through.

### patch 119 — `…z×119-filedialog-long-filter-names` (VSDC: "Files of type" empty in the Import dialog) — OUR BUG (file dialog restyle, 85) — IN 11.10-178 (built, not published)
Found 11-03 (C172, open item "VSDC Open dialog Files of type empty"). The restyle owner-draws the filter combo and read items into WCHAR[256], returning "" for longer ones; VSDC's first three filters are 756/357/406 chars, so the field and the top three dropdown rows were blank (+relay: CB_GETLBTEXTLEN 756, then DrawTextW(L"")). Now read at the item's length into a heap buffer in both paint paths; DrawText's DT_END_ELLIPSIS cuts it. Lab 177e: field "All Video and Image Files (*.avi;..." + the three rows drawn; 177d blank 2/2. Lab trap: the combo is CBS_OWNERDRAWFIXED and the drawing proc lives in comdlg32.dll (address in the builtin range, matched in /proc/PID/maps); my first guess was VSDC's Codejock skin.

### patch 118 — `…z×118-user32-readable-disabled-text` (disabled button labels invisible under the dark palette) — IN 11.10-178 (built, not published)
Found 11-03 (C172, the open "disabled control labels unreadable" item). DrawState(DSS_DISABLED) embosses COLOR_3DHILIGHT (+1,+1) under COLOR_3DSHADOW; Neutron's palette gives them 1.3:1 and 1.2:1 against the face (43), so a disabled push button's label disappeared (Inno's grayed "Next" on the license page = empty button). When neither emboss color reaches 2:1 against COLOR_BTNFACE, draw once in COLOR_GRAYTEXT (106, 2.6:1), as Windows' themed controls color disabled text. Classic palettes unchanged by the numbers (Wine default shadow 2.3:1, Windows classic ~2.7:1; not run). Patch 114's contrast helper split into sys_color_contrast_on_face. Not covered: controls that emboss by their own code (comctl32 toolbar). No kill switch (color-only, palette-conditional, as 114).
Lab (177 + this = lab 177d, VSDC installer in PgI-vsdc2): disabled Next reads gray 2/2; enabled Next normal; Back/Cancel/radios unchanged. Same page on 176: empty button.

### `nc-window-dpi.mypatch` (win32u defwnd.c, menu.c, sysparams.c, win32u_private.h + server/window.c) — Per-Monitor v2 windows get their non-client area at the window's DPI (Ableton: "the title bar for ableton is oversized on the cintiq") — IN TEST 11.10-188 (not published)
Found 11-11 on his real desktop (agents ablv + ncdpi, C251). Two bugs: wineserver stored every per-monitor-aware toplevel with the default PMv1 context, so no window ever reported PMv2; and defwnd.c (caption, buttons, frame, WM_NCCALCSIZE, hit-test) + menu.c (menu bar height, font) used system-DPI metrics (168). Fix: the server keeps PMv2; sysparams.c gets a per-thread "non-client dpi" scope that default_window_proc and NtUserGetTitleBarInfo open for PMv2 windows, inside which defwnd.c/menu.c read get_system_metrics_for_dpi and take caption/menu fonts at that dpi. Windows (Learn, DPI_AWARENESS_CONTEXT): PMv2 non-client areas and NTUSER menus scale per monitor; PMv1 only after EnableNonClientDpiScaling; system/unaware are bitmap-stretched. Kill switch `NEUTRON_NC_WINDOW_DPI=0` (win32u + wineserver). Source `/var/tmp/neutron-lab/team/ncdpi/nc-window-dpi.mypatch` (sha256 bb2ed098…).
Lab (187nc, his desktop): ncprobe PMv2 on the 96-dpi screen 49 px (= Windows' 96-dpi metrics), PMv1/SYS/UNAWARE unchanged; kill reports PMv1, 83 px. Live on the Cintiq fix 53 px 3/3, Wine rect = KWin frame; kill 87 px 2/2, 808x677 in a 1920x1048 frame. DP-1 90 px both arms. PS 2026 + LrC both screens n=1 OK. Not covered: EnableNonClientDpiScaling stub, no re-scale on monitor change (WM_DPICHANGED suppressed in this fork), app context menus + frame scroll bars at system dpi, i386 win32u.

### `bridge-blit-window-dpi.mypatch` (dcomp device.c + winewayland.drv dllmain.c) — our copy threads measure the window in ITS DPI context (Ableton Live: Learn View shrinks the whole UI to 1/1.75) — IN TEST 11.10-188 (not published)
Found 11-11 on his real desktop (agents recheck + ablv, C251); same on 187. Live calls SetProcessDpiAwareness(0) and wraps its UI thread in per-monitor contexts. Our dcomp bridge thread and winewayland's WebView2 consumer thread run in the process default (unaware), so GetClientRect returns logical sizes (2194x1154 for 3840x2020) and StretchDIBits fills the top-left 1/1.75; once Learn View's child covers the swap chain the bridge copy is what shows. Fix: GetClientRect in the target window's DPI awareness context (as win32u dce.c does for window surfaces). Windows: new threads start in the process default context and GetClientRect answers in the caller's context; DWM composes these chains itself, nothing copies. Kill switch `NEUTRON_DCOMP_BLIT_WINDOW_DPI=0` (both modules). Source `/var/tmp/neutron-lab/team/ablv/bridge-blit-window-dpi.mypatch` (sha256 35676ea6…, dry-run clean on the integ187 tree).
Lab (187ab, his desktop): fix 2/2 full size + Learn page fills its pane (client=3840x2020), restore/re-maximize clean; kill 2/2 shrunk (client=2194x1154). PS 2026, LrC, FL Studio (WebView2 browser) n=1 OK. Not covered: px_overlay path.

### external: dxvk-dxgi `0006-neutron-vblank-no-early-return.patch` — WaitForVBlank never reports a vblank early or twice (Topaz: every click slow) — IN TEST 11.10-188 (not published)
Found 11-11 on his real desktop (agent topreal, C251). Regression from OUR dxvk-dxgi 0005 (vblank-sleep): one NtDelayExecution can wake a few µs before the target vblank by QPC, so the next WaitForVBlank targets the same vblank and returns at once. Qt 6.10's vsync thread (qdxgivsyncservice.cpp) skips the update when a wait returns in ≤1 ms and sleeps 16 ms < 16.67 ms, which keeps it trapped; QML frames stop for seconds. Fix: loop the sleep until QPC ≥ target. Windows: a vblank is reported once, after it happens. Kill switch `NEUTRON_DXVK_VBLANK_EARLY=1` (must be added to `dxgi_switches` in build-external.sh). x64 dxgi only (32-bit has no 0005). Source `/var/tmp/neutron-lab/team/topreal/dxvk-dxgi-0006-neutron-vblank-no-early-return.patch` (sha256 0660621d…, after 0001–0005, `git apply --check` clean).
Lab (187tp, his desktop, 24 scripted actions): fix 24/24 drew, mean 9/10 ms, 2/2; kill switch 21/24 and 13/24, up to 2.2 s. Qt-loop replica: fix 6/6 never stuck, kill 3/6 stuck. PS 2026 + LrC n=1 OK. Topaz idle ~20% of a core (its slideshow now draws).

### external: dxvk-stock `0001-neutron-d3d9-one-surface.patch` — a copy-mode D3D9 chain keeps every present in the window's one surface (Affinity: UI and canvas take turns vanishing) — IN TEST 11.10-188 (not published)
Found 11-11 on his real desktop (agent affreal, C251); same on 182. Affinity 3.3.3's WPF UI is D3D9Ex SwapEffect COPY with dirty-rect presents. DXVK sent full presents to the window's Vulkan subsurface and partial ones through GDI to the window surface; on Wayland those are two surfaces, and the restack puts the Vulkan one below the window surface once the canvas child has a client surface, so UI and canvas alternate. Fix: after a copy-mode chain's first sub-rectangle present, every present goes through the window's bits (first switch copies the whole back buffer) and the chain's Vulkan surface is dropped. Windows: all of these land in the window's one surface. Kill switch `NEUTRON_D3D9_ONE_SURFACE=0`. Source: `/var/tmp/neutron-lab/team/affreal/neutron-d3d9-one-surface.patch` (sha256 1e228313…, against dxvk-stock 02bcc98c, `git apply --check` clean).
Lab (187af, his real desktop, scripted 10 steps): fix 10/10 good r6+r8; kill switch on the same build 8/10 broken r7+r9; WPF software render 10/10 good (control). PS 2026 Home + open recent, LrC Library + Develop n=1 OK, 0 one-surface and 0 GDI-path lines. Cost: full presents of such a chain pay a GDI readback. Not fixed: hover highlight on tool buttons.

### patch 117 — `…z×117-dwm-blur-behind-alpha` + external dxvk `0006-neutron-blur-behind-alpha.patch` (CapCut: opening a menu blacks out the screen around it) — IN 11.10-177 (built, not published)
Found 11-03 (his "keep going", C171). CapCut 9.7's menus, floating EditPilot button and home window are frameless translucent Qt 6.2 windows drawn with Direct3D 11: WS_EX_LAYERED + LWA_ALPHA 255, a blt-model DISCARD RGBA swap chain, and DwmEnableBlurBehindWindow with an empty region (Qt's translucency method; Windows then blends the window surface, where blt-model presents land, by its alpha). A menu is a screen-sized popup transparent but for the menu. Wine: DwmEnableBlurBehindWindow a stub, the layered surface forced opaque, DXVK presenting OPAQUE -> black. Now: dwmapi sets a window flag via NtUserCallHwndParam_SetDwmAlpha (win32u copies it to every surface of the window; winewayland composites such a surface with its pixels' alpha, GDI pixels kept opaque, hit-testing unchanged) and marks the window `__wine_dwm_alpha`; DXVK 0006 presents a blt-model swap chain into a marked window with VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR when the surface offers it. `struct window_surface` gained a field: win32u and every driver must come from the same build. Not covered: the blur itself, constant alpha < 255 on top, blur-behind enabled after the swap chain exists, DwmExtendFrameIntoClientArea (stub). Kill switches NEUTRON_DWM_ALPHA=0 (both halves), NEUTRON_DXVK_PREMULTIPLIED=0 (DXVK half).
Lab (176 + this + 0006 = lab 176c, PgI-capcut): menu over the editor 3/3 (submenus too), EditPilot black box gone. NEUTRON_DWM_ALPHA=0 black 1/1 (175t black 2/2); NEUTRON_DXVK_PREMULTIPLIED=0 black 1/1. Photoshop 2026 New Document + typed name, captures unchanged (with an earlier 0006 that also premultiplied composition swap chains; that case was dropped as unproven: in PS it only hit DXVK's hidden dummy windows). Filmora makes no blur-behind calls. ⚠️ Lab trap: the first wrong guess was a COMPOSITION swap chain (CapCut logs dcomp lines too); a one-line AlphaMode/SwapEffect log showed DISCARD + IGNORE. Measure the swap chain before designing.

### patch 116 — `…z×116-shape-hittest` (Filmora's first-run walkthrough eats every click and drop; layered windows take input at their transparent pixels) — IN 11.10-176 (built, not published)
Found 11-03 running Filmora 16 through `neutron programs` (his "keep going", C170). The walkthrough is "FMaskWindow", a WS_EX_LAYERED per-pixel-alpha popup over the whole main window, dimmed except for fully transparent holes over the control to use. Windows hit-tests a layered window by its shape (color-keyed and fully transparent pixels let the mouse through, "Layered Windows", Microsoft Learn). Wine ignored the pixels in both places a click is routed: the Wayland input region was the whole surface, and the server's is_point_in_window (WindowFromPoint, OLE drop-target lookup) skipped only LAYERED|TRANSPARENT windows. Now winewayland sets win32u's surface shape (window region, color key, all-zero pixels) as the input region, applied with the buffer at commit (scale + crop origin, re-applied on change and on every new wl_surface), and win32u reports a layered window's shape to the server (new request `set_window_hit_region`, appended, protocol 949 -> 950; from the window-dpi surface, not a DPI-scaled wrapper's target). >4096 rects: whole window, as before. Not covered: constant alpha 0 via SetLayeredWindowAttributes (no shape computed). Kill switch NEUTRON_SHAPE_HITTEST=0 (both halves).
Lab (175 + this, PgI-filmora): the whole walkthrough, Import -> Open -> drag clip to timeline -> drag RGB Stroke -> Play -> Export (file written); its close button still clicks. NEUTRON_SHAPE_HITTEST=0 on the same build: Import click eaten 2/2. Input region alone (no server part, lab 175s): clicks pass, the timeline drop is refused. Photoshop 2026: New Document + typed name, "Generate Image" coach mark's "Got it" dismisses it. Animate 2024: New Document as before. ⚠️ Protocol bump: wineserver, ntdll.so and win32u.so must come from the same build (both arches).
Packaging: the build's make_requests runs AFTER the user patches, so this patch carries protocol.def and only a 948 -> 949 hunk in server_protocol.h; the regeneration lands on 950 (175 is 949). 176's unix modules + wineserver are byte-identical to lab 175t; on the package the walkthrough's Import click and timeline drop work.

### patch 115 — `…z×115-hkl-sign-extended` (WinForms apps: OverflowException in InputLanguage.Culture, vMix 29) — IN 11.10-175 (built, not published)
Found 11-03 running vMix 29 on Microsoft .NET 4.8 (his C168 "test it"): "System.OverflowException ... at System.Windows.Forms.InputLanguage.get_Culture()" from Control.WmInputLangChangeRequest. WinForms does `(int)handle` (checked) on the HKL; 64-bit Windows sign-extends 32-bit handles, so IME (0xE001xxxx) and custom-layout (0xF0xxxxxx) HKLs fit there. Wine built every HKL zero-extended (UlongToHandle / (HKL)(UINT_PTR)), and winewayland sends an IME HKL in WM_INPUTLANGCHANGEREQUEST to any window with an input context: any 64-bit WinForms app on the Wayland driver. Now LongToHandle in user32 LoadKeyboardLayoutW, win32u get_locale_kbd_layout, imm32 IME HKLs, winewayland get_layout_hkl/get_ime_hkl, winex11 IME HKL. Locale HKLs (bit 31 clear) unchanged.
Lab (prefix with .NET 4.8): exception 2/2 without (173j, 174); with (lab 174a) vMix reaches its language + registration dialogs 2/2. Photoshop 2026 on 174a: New Document name typed + document created, same as 174. On the 175 package: vMix (PgI-dn1) reaches Registration, no exception.

### patch 114 — `…z×114-user32-readable-control-ring` (check boxes and radio buttons invisible under the dark palette) — IN 11.10-174 (built, not published)
Found 11-03 in FL Studio 2026's installer ("Install for" radios); approved 11-03 (his "Your idea for installer radio buttons sounds fine to me": draw the ring readable only where it is unreadable, palette untouched). The classic control is a COLOR_WINDOW face in a ring of the 3D edge colors; Neutron's palette (face/window 43, edges 16-60) puts an unchecked control at ~1.2:1 against its background and a disabled mark (ButtonShadow 30) at ~1.2:1; WCAG 2.1 asks 3:1 of control outlines. In DrawFrameControl (user32 + comctl32 v6 buttons draw through it): when neither COLOR_WINDOW nor any ring edge color (COLOR_WINDOWFRAME for flat/mono) reaches 3:1 against COLOR_BTNFACE, the ring is drawn flat halfway between window and window-text colors (Neutron: 133, 3.8:1) with a face-colored inner band; disabled = GrayText outline and mark. Palette unchanged; readable palettes draw as before (Wine default: dark shadow 4.8:1). x86_64 AND i386 (NSIS installers are 32-bit).
Lab: `/var/tmp/neutron-lab/ctl/ctltest.c` (every state; ctl5 = user32 buttons, ctl6 = comctl32 v6) on 173i nearly invisible, on 173j outlined; FL installer radios readable (173j with the i386 user32). Not checked in an Adobe dialog. Not changed: disabled labels' embossed text, tree-view expander arrows.

### patch 113 — `…z×113-dwrite-font-cache-per-loader` (WebView2 text drawn with another web font's glyphs) — OUR BUG (zzz5) — IN 11.10-174 (built, not published)
Found 11-03 on FL Studio 2026's Browser > SOUNDS once 112 made it render (his "Keep working on webview2"): every web-font string was shifted by a constant per font ("SOUNDS" as "UQWPFU", "Search Sounds" as "Ugctej"Uqwpfu", track titles one letter off). Our parsed-font cache (`neutron-zzz5-dwrite-parsed-font-cache`) matched a cached FreeType face by reference key + face index only. A reference key names a file only to its own loader; Skia loads each web font through its own IDWriteFontFileLoader with an EMPTY key, so every web font after the first got the first one's parsed font: shaping read the right cmap, drawing used another font's outlines. The cache entry now records the loader, matches on it, and holds a reference on it (a released loader's address cannot be reused while the entry lives). Local files (one shared loader) unchanged. Any app with web fonts in WebView2 or CEF can reach this.
Lab: FL SOUNDS on 173 + 112 + DXVK 0005 (lab 173h) shifted; + 113 (173i) every string right, 2 of 2.

### patch 112 — `…z×112-dcomp-webview2-window-hosted` (FL Studio Browser > SOUNDS empty; any window-hosted WebView2 blank) — IN 11.10-174 (built, not published)
Found 11-03 (FL Studio 26.1.7, WebView2 154; also a minimal WebView2 host, `/var/tmp/neutron-lab/wv2t/wv2host.c`). Four steps, each measured:
1. `DCompositionCreateDevice(IID_IDCompositionDevice)` was E_NOINTERFACE (only the desktop device existed). Chromium's software output (OutputDeviceBacking) CHECKs it: the GPU process crashed 6 times and the browser quit ("GPU process isn't usable. Goodbye."). The device now also answers the original IDCompositionDevice, forwarding to the same implementation.
2. Chromium's GPU process presents into its "Intermediate D3D Window" (child of the browser process's window, inside the host app's window). The bridge took it for same-process and blitted into a detached DC. A target whose top-level window belongs to another process is now cross-process (shared-memory path); only reached when no CEF panel host matched.
3. A composition swapchain Presents with no window; every frame went to the pending hwnd, DXVK's hidden DXVKDUMMYWINDOW (the same mechanism the CEF `enableDummyCompositionSwapchain = False` workaround of 2026-08-04 avoided). A Present on a swapchain a committed visual registered now marks that presentation (identity through ID3DDestructionNotifier, which DXVK's swapchain dispatcher forwards to the swapchain inside).
4. The readback took GetBuffer(0): after a flip-model Present that is the NEXT back buffer (BufferCount presents old, never drawn after a first Present); it now reads the presented buffer (index BufferCount-1), what DWM shows. A static page presents once, so it never showed.
winewayland's present consumer also presents registered windows of another process whose top-level is ours.
Needs `dxgi.enableDummyCompositionSwapchain = True` for msedgewebview2.exe (CLI: programs DXVK conf; the Adobe confs set it globally). Needs DXVK 0005 for whole frames.
Lab: wv2host on 173d (step 1 only) grey; 173g (1-4) page shown 2/2; with a counter + DXVK 0005 (173h) every frame whole 2/2, `NEUTRON_DXVK_COPY_FORWARD=0` torn. FL SOUNDS renders (173i, 2/2). Regression on 173i, lab: Photoshop 2026 (Home = WebView2, now through DComp + the bridge as on Windows; new document; UXP Adjustments) identical to 173 side by side; Premiere 2026 project (program monitor, 2 CEP panels, 1 WebView2) renders; Animate 2024 CEP Home + New Document render; Audition main UI renders.
⚠️ Behavior change: Adobe's WebView2 surfaces (PS Home, a PS panel, Premiere's WebView2, IMS sign-in) now take Chromium's DirectComposition output instead of its windowed fallback. Rendered identically in the lab; watch them in his session.

### external: dxvk `0005-neutron-dxgi-copy-forward.patch` + dxvk-dxgi `0003-neutron-present1-parameters.patch` — DXGI's dirty-rect copy-forward (2026-11-03) — IN 11.10-174 (built, not published)
DXGI's contract (Microsoft Learn, "Flip model, dirty rectangles, scrolled areas"): on Present1 with dirty rects, a multi-buffer (FLIP_)SEQUENTIAL chain gets, from the previous frame, the areas the previous BufferCount-1 frames updated minus this frame's. DXVK presented the buffer as it stood, and dxgi handed d3d11 nullptr for the parameters. Chromium's software output copies one damage rect into buffer 0 of a 2-buffer chain and calls Present1, so every other frame showed text from two frames ago and never-drawn (black) areas. d3d11 now does the copy (CopyForwardDirtyRegion); dxgi passes the parameters (D3D12 still nullptr). Scroll rect not handled. Kill switch `NEUTRON_DXVK_COPY_FORWARD=0`. Both series apply in order to clean checkouts at the pin and reproduce the tested trees.
⚠️ Lab trap: a prefix keeps its own DXVK copies in system32; a lab runtime with the same stamp never replaces them. Copy `lib/wine/dxvk/x86_64-windows/*.dll` into the test prefix or the DXVK change is not what runs.

### patch 111 — `…z×111-winealsa-midi-connectable-ports` (FL Studio: "The driver was not enabled" / "The MIDI input device is already allocated") — IN 11.10-174 (built, not published)
Found 11-03 on FL Studio 26.1.7 (his "Finalize the work on FL studio"). FL enables the MIDI inputs it detects; its two PipeWire inputs came up FAIL with those two error dialogs, at startup and in MIDI settings. Wine listed every sequencer port with read or write access as a MIDI device, and PipeWire's own ports ("PipeWire-System", "PipeWire-RT-Event", flags `rwe-` in /proc/asound/seq/clients) refuse subscription, so midiInOpen could only fail; and the failed open left the device marked open, so FL's retry got MMSYSERR_ALLOCATED. A port is now a MIDI device only when ALSA's aconnect would list it (access + SUBS capability, not NO_EXPORT; Windows lists only MIDI devices that open), and a failed midiInOpen disconnects, clears the device and drops its sequencer reference. A real MIDI keyboard (kernel port, `RWe-`) is listed as before.
Lab: Wine's winmm midi test (standalone): 173 = 855 tests, 2 failures (midiInOpen dev 0/1 rc 3, the PipeWire ports); with 111 = 445 tests, 0 failures. FL Studio, fresh copies: 173 both PipeWire inputs FAIL + error dialog; 173 + 111 (lab runtime 173m) 2/2 only Midi Through Port-0 listed, no error.

### patch 110 — `…z×110-winewayland-detach-orphaned-subsurfaces` (FL Studio died at startup with "no parent")
Found 11-03 bringing up FL Studio 26.1.7 (GitHub Discussion #42, his "start with FL Studio"). A captioned WS_EX_NOACTIVATE popup turned from a toplevel into an owned subsurface; the role change destroyed its wl_surface while another window was still a wl_subsurface of it, and the next set_position on that child is a protocol error ("wl_subsurface#69: error 0: no parent"): the compositor dropped the connection and the app terminated. Before a wayland_surface is destroyed (role change or window gone), `neutron_detach_subsurfaces_of()` clears the subsurface role of every window parented to it and detaches client (GPU) subsurfaces on it; their next update re-parents them. Any app can reach this, not only FL Studio.
Lab: every launch died before; with 110 FL Studio's main window, welcome screen and settings come up, one detach logged.

### patch 109 — `…z×109-crypt32-verify-signed-auth-attrs` (FL Studio: "The validity of the program could not be verified")
Wine bug 60231. WinVerifyTrust returned TRUST_E_CERT_SIGNATURE (80096004) for FL64.exe, FLEngine_x64.dll and the FL Studio installer (Image-Line's current certificate): verification hashed a re-encoding of the decoded authenticatedAttributes, which does not reproduce the signer's bytes here. PKCS #7 / CMS (and Windows) hash the attributes as the signer encoded them (the [0] IMPLICIT tag read as SET OF). The decoder now keeps each SignerInfo's encoded attributes and verification hashes those; an unrecognized structure falls back to re-encoding.
Lab: Wine's crypt32 msg tests 1026 / 0 failures before and after; WinVerifyTrust 0 before and after on Photoshop.exe, AdobeOwl.dll, Premiere, AdobeIPCBroker x3, MicrosoftEdgeUpdate.exe; FL's three files 80096004 -> 0; FL64.exe with a signed attribute value altered, or the signature altered: 80096004 before and after.

### patch 108 — `…z×108-win32u-blend-argb-fast` (Photoshop panel resize: faster alpha blending) — SHIPPED in 11.10-172
His words (11-02, on 171): *"the resizing could definitely be a lot smoother"*. blend_rects_8888 (AlphaBlend with a per-pixel alpha source) took 29% of Photoshop's main-thread user time during a panel resize: four divisions by 255 per pixel. Fully transparent source pixels now leave the destination alone, fully opaque ones replace it, the rest are blended four at a time with SSE2 (the division as (t + (t >> 8)) >> 8, t one past the dividend, exact for all 8-bit values; channel sums combined with OR as blend_argb() does, so malformed non-premultiplied sources spill the same way). Bit-exact: 16.3 million pixels compared, 0 differ. Overlapping blends inside one bitmap keep the per-pixel loop. Kill switch `NEUTRON_BLEND_FAST=0`.
Lab: the function's share 29% -> 14%; CPU per size change 23.3/29.4 vs 25.1/30.8 ms without (both pairs, about 5%).

### external: dxvk `0004-neutron-shared-shader-modules.patch` — one shader set for the D3D11 devices on the warm Vulkan device (2026-11-02) — SHIPPED in 11.10-172
Same report. With 0003 each throwaway D3D11 device still compiled Direct2D's shaders and their pipelines again: a second shadow draw on the same device costs 1.1-1.5 ms, the first about 4 ms more (`harnesses/d2dshadow.cpp`, Photoshop's main device held open). The devices on the warm Vulkan device now share one D3D11ShaderModuleSet kept with the warm slot (shaders with class linkage or an immediate constant buffer stay per device). Kill switch `NEUTRON_DXVK_SHARED_SHADERS=0`.
Lab, Photoshop panel resize, 4 runs each alternating: 19.2 vs 22.9 ms CPU per size change, 312 vs 246 size changes per drag, page faults per change 2900-3500 vs 4260-4750 (every pair).

### patch 107 — `…z×107-d2d1-builtin-effects-blur-affine` (Photoshop's floating panels had no drop shadow) — SHIPPED in 11.10-172 (built in 171, which was never published)
Found 11-01 in the panel-lag trace; his order 11-02, *"then tackle the missing panel shadows"*. Wine's built-in Direct2D effects are property stubs: DrawImage() of an effect's output drew nothing ("Unhandled image"). AdobeOwl.dll draws each floating panel's shadow as bitmap -> 2D affine transform -> Gaussian blur -> DrawImage into the shadow bitmap. Lab census (a NEUTRON_LAB d2d1 naming the chain behind every unhandled draw, never shipped): 34 such draws in one panel resize, none in a six-app pass (launch, Open dialog, close).
`d2d_device_context_render_effect()` renders GaussianBlur (two separable passes, weights from StandardDeviation, at most 64 taps a side and spaced wider beyond, soft border grows the output by 3 sigma, hard clamps) and 2DAffineTransform (each output pixel mapped back through the inverse TransformMatrix, nearest or linear, soft or hard border) into intermediate target bitmaps on the input's DPI grid, then draws the result like a bitmap. The passes run in a device context state of their own, swapped in and back out, so D2D's state and the app's are untouched. Shaders compiled once per process; the per-device objects live in `d2d_device->shaders`. Any other effect still ends in "Unhandled image". Kill switch `NEUTRON_D2D_EFFECTS=0`.
Lab on 170 + this d2d1, kill switch A/B in the same runtime: soft shadow about 10 px, heavier below, no seams (`preserved-fixes/panel-shadow/`); resize median 22/25 ms (170: 21-32); white-canvas blocks in 2 of 118 shots (170: 4 of 118; the full-area count flags the shadow darkening the pasteboard to 0x20, a false positive); Wine's d2d1 suite 17045 tests, the same 2 failures as stock 170. Not compared with a Windows capture.

### patch 106 — `…z×106-win32u-layered-resize-keep-bits` (dark blocks while a Photoshop panel resizes)
SHIPPED in 11.10-170. His test on 170: *"looks good now"*.
His words (11-01): *"resizing has empty blocks before it paints in fully"*, *"The blocks were dark grey like the UI"*, on 169 *"There are still grey blocks and resizing is very slow and laggy"*. Replaces the first 106 `win32u-resize-hold-layered`, built in 169, which did NOT work: it waited on the update region, and Photoshop redraws a panel through its own queue, not WM_PAINT, so it had nothing to wait for.
The panel, a layered window, resizes with SWP_NOCOPYBITS, so valid_rects is NULL, the new surface kept nothing and stayed the 0x20 fill. Three parts: (1) keep_bits copies the old pixels into the new surface. (2) `move_window_bits_surface` takes `keep_invalid`: it excluded the update region, and after such a resize that is all of the window's own pixels, its title row and edges, so only the children were copied and those stayed dark. (3) A layered window that grew is held back until drawing reaches its new edges (`neutron_resize_hold_edges`, 3 px short of the far edge, 34 ms cap counted from the first step). A new size only reaches KWin with a commit (`set_window_surface_contents`), so the old frame stays whole meanwhile. Two traps: `window_surface_set_shape` sets the bounds to the whole surface, which reads as drawing, so under this hold it leaves them and the end of the hold publishes everything; Photoshop sets width and height in two SetWindowPos calls, so the edges add up. Kill switches `NEUTRON_LAYERED_KEEP_BITS=0`, `NEUTRON_RESIZE_HOLD_EDGES=0`.
Lab, compositor screenshots through 16 fast drags (`pv.sh` + `pv-score.py`, a block = dark fill at least 7 px thick): 169 blocks in 5 of 119 shots, median 258,076 px, biggest 458,912; 106 + external 0003 in 5 of 118, median 2,322, biggest 7,798; hold off in 19 of 118, median 5,910. What stays is a thin edge sliver, about 3 frames in 100 at the cap; a window that takes longer than 34 ms to paint shows its old stale area. Shrinking has no hold.

### patch 105 — `…z×105-winewayland-subsurface-output-scale` (Photoshop panel could not reach another screen)
His words (11-01): *"when I tried dragging to the cintiq it just started jumping wildly back and forth. It did not go anywhere but it's original location"*. His log: 28 pairs of `neutron-dpichg` 168->96, 96->168 in one drag. A panel owned into a 175 % main window is a subsurface; when it crosses onto the 100 % output its window.scale becomes 1, and reconfigure_subsurface divided the position by that, though wl_subsurface_set_position is in the parent's coordinates. Lab, fixed trace: motion wayland_xy=-1499 local, screen_xy=2160 for a real cursor at 3754. Fix: with different scales, position = logical(child) - logical(parent), each by the output the point is on (output logical rect against raw rect), and pointer and tablet come back the same way. NEUTRON_SUBSURFACE_OUTPUT_SCALE=0. Lab: 168 22 flips and the panel back at its start; fix 2 flips per crossing, slow and fast, lands where dropped, resizes on that screen, comes back. The lab's second output cannot be 1920 wide (Virtual outputs share one mode). Built in 11.10-169 (not published).

### patch 104 — `…z×104-winewayland-subsurface-owner-chain` (Photoshop floating panels would not resize or move)
His words (11-01): *"resizing broke the panel. It did not resize and cannot be moved. When it is attempted the panel disappears and it is now stuck in the top left corner"*. Not from 103: plain 166 does the same in the lab. A floating panel is an OWL.Dock owned by its OWL.ShadowView (GW_OWNER), so it became a subsurface of the shadow. Photoshop hides the shadow for a drag; the shadow's surface unmapped, the panel with it, and KWin sent wl_pointer.motion(0,0) for the rest of the drag (WAYLAND_DEBUG). Windows does not hide an owned window with its owner. Fix: the owner chain is read before win_data_mutex, and the parent is the nearest owner with an xdg surface. Kill switch NEUTRON_SUBSURFACE_OWNER_CHAIN=0. Lab, same build and steps: off = shrinks, docks left; on = resizes, moves, to the other monitor and back. Six-app pass matches plain 166 (`preserved-fixes/illustrator-startup-hang/regression/`). Built in 11.10-168 (not published); the panel steps pass on the package.

### patch 103 — `…z×103-win32u-surface-region-after-lock` (Illustrator hung at startup behind a dark splash, any app can)
update_surface_region() applied shape and clip under the user lock, and set_shape flushes into the driver: user_lock -> win_data_mutex, against winewayland's many win32u calls under win_data_mutex. Read live with gdb on a hung Illustrator (Hy0166r11): main owns user_mutex, waits on win_data_mutex; thread 99 owns win_data_mutex in WAYLAND_WindowPosChanged, waits on user_mutex; the loader_section pile-up is a thread pool worker exiting behind them. Upstream Wine has both halves. Fix: read under the lock, apply after it; audit3.py found no other surface or driver call under the user lock in win32u. Kill switch NEUTRON_REGION_AFTER_LOCK=0. Evidence and tools: `preserved-fixes/illustrator-startup-hang/`. Built in 11.10-167 (not published).

### patch 102 — `…z×102-win32u-scaled-surface-average` (a window on a lower-DPI monitor: blocky repaints, broken thin lines)
His words (10-30): *"the edge of the canvas changing and becoming slightly blocky when I drew on or near the edge. The edge also cuts a line that's drawn through it"*, *"only happens WHILE the stroke is being drawn"*. Animate 2024 (`dpiAware=true`, system DPI 168) on his 1920x1080 100 % monitor beside the 175 % one.
scaled_surface_flush shrinks each repainted rectangle with STRETCH_HALFTONE. Wine's halftone is bilinear (halftone_32: 2 pixels per axis), so at 1.75 it skips source pixels, and each flush gets its own ratio from the rounded rectangle. Hence damage only inside the repaint rectangle, gone when a bigger repaint follows. Fix: area averaging on one grid from the surface origin, opaque 32 bpp only, shrink only; NEUTRON_SCALED_AVERAGE=0 for the old path. Applies to every window whose DPI differs from its monitor's, not only Animate.
Lab (`harnesses/animate-edge/`, `an-ab.sh` + `an-score.py`; fakeptr DRAGHOLD_MS, capture with the button down; Virtual-1 at scale 1 beside Virtual-0 at 1.75; Animate 100 % zoom): same stroke, two runs each: off = dashed edge, 90 of 8208 edge pixels changed, both runs; on = 0, both runs. At 175 % (no scaled surface) the edge never changes. The live stroke stays a little stepped on both outputs. Cost, stand-alone benchmark of this code: 29 ms for a full 3360x1890 repaint (a plain 2x2 bilinear of the same size: 14 ms), 0.7 ms for a 400x400 repaint.
NOT this patch: *"The edge also cuts a line that's drawn through it"*. That is the stage outline drawn across the finished stroke, on either output, with 102 on or off, and he measured the same on Windows (10-30): parity, nothing to fix. Shipped in 11.10-166 (Latest, 10-30); packaged lab check, same stroke: on 0, off 90; his 100 % monitor: *"Edge is clean on 100%"*.

### patches 97-101 — Wine's d2d1 tests back to Windows' results (34 + 12 failures of ours, all gone)
His *"I would do the d2d1 work before anything"* (10-30), after le-birnes' note in neutron-wine#3. Wine's d2d1 tests, full suite (17045 checks,
single-threaded, `harnesses/d2d1-tests/`): untouched 11.10 = 2 (succeeded-in-todo, same with everything), 163 = 48, with 96-101 = 2. Those
tests carry Windows' results. Regression checks, 164 vs 164 + these: Premiere with a project open 0 pixels differ (of a full 175% window; two
164 runs also 0), After Effects only the Frame Render Time text; `d2shapes.exe` (hard cubic fills and strokes) 0 bytes differ from 163, ~77,000 px
from clean Wine, so the bite fix stands. Shipped in 11.10-165: app pass clean, suite on its own DLL = 2.
- **97 `d2d1-cubic-pieces-one-curve`:** cubic-bezier-subdivide stored each piece as a curve of its own, so Simplify and ComputeArea ignored the
  tolerance (ellipse 141.4 vs 100 at tolerance 200) and hit testing saw pieces. Cuts are now SPLIT_BEZIER, as at an intersection; the original
  controls are stored once. -3.
- **98 `d2d1-transformed-lazy-tessellation`:** a transformed geometry copied its source's still-empty fill and nothing filled it in, so a transformed
  path not drawn before drew NOTHING. Pending + by-value copy on first use, like groups. -20.
- **99 `d2d1-group-unclosed-member`:** a group is a snapshot; an unclosed member is empty for good. Deferred path made GetBounds fail and picked up
  the member once closed. Built at once in that case. -3.
- **100 `d2d1-stroke-turn-miter-extension`:** D2D's miter join is clipped at the miter limit, so a stroke carries on past a 180 degree turn by
  limit * width / 2. Wine's 25.0f was that for limit 10 at width 5; at Premiere's widths it was the spur we removed in July. The shader places it now, from
  the real width and limit, miter joins only. Premiere width 1, limit 3: 1.5 px, the July bound. -6.
- **101 `d2d1-wic-pool-release-factory`:** parked WIC targets hold the factory, so it never reached zero and the pool drain never ran. Drain when only they
  are left; don't park after the app released the factory. -10.

### patch 96 — `…z×96-d2d1-compute-area-lazy-tessellation` (ComputeArea gave 0 and Tessellate no triangles on a closed path). Patches 93-96 shipped in 11.10-165.
Found with Wine's own d2d1 tests, after le-birnes flagged failures in neutron-wine#3 (10-30). Lazy tessellation (neutron_lazytess)
defers triangulation from Close to the first fill, but d2d_geometry_compute_area and d2d_geometry_tessellate read fill.faces without
d2d_geometry_require_tessellation. test_path_geometry expected 1.70e4 and got 0; ellipse ComputeArea got 0. Both now require it.
Scratch copy: failures 34 -> 32, path area passes. The ellipse then gives 141.42 vs 100, which is the cubic patch, not this.

### patch 95 — `…z×95-winhttp-queue-async-receive-response` (async WinHttpReceiveResponse waits for the server) — by le-birnes
From le-birnes/AdobeWine 0046 (LGPL-2.1). With WINHTTP_FLAG_ASYNC Windows returns from WinHttpReceiveResponse at once and
reports HEADERS_AVAILABLE later; Wine read the reply inside the call when the request had been sent, i.e. in the usual call
from the SENDREQUEST_COMPLETE callback, so the caller waited for the server. Photoshop calls it holding its own lock, which
its main thread needs at exit. The read is queued only when the call comes from one of the request's own task callbacks;
app-thread calls still read inline (keeps winhttp:notification at 0 failures).
MEASURED (his `wine/tests/winhttp/asyncrecv.c` + `asyncflow.c` with the local test server, same method, only winhttp.dll
swapped): asyncrecv shipped FAIL (hang), control FAIL (3001 ms), patched PASS (0 ms); asyncflow PASS on all three. Every
other test of his suite unchanged. Not yet checked in Photoshop under Neutron.
CHECKED UNDER NEUTRON 10-30: real Photoshop quit (Ctrl+Q to process gone) 10.3, 16.2 s -> 1.5, 1.5 s; prefs saved, log ends normally, no crash report after a quit. 64-bit modules swapped; full build is 164.

### patch 94 — `…z×94-oleaut32-save-typelib-empty-strings` (InDesign cannot be scripted from other programs) — by le-birnes
From le-birnes/AdobeWine 0088 (LGPL-2.1). ICreateTypeLib2::SaveAllChanges failed with E_UNEXPECTED, and wrote nothing, as
soon as the library held an empty string (WMSFT_compile_strings took WideCharToMultiByte's 0 for a zero-length string as an
error). InDesign's "Support for Visual Basic" plug-in builds `Resources for Visual Basic.tlb` with hundreds of empty doc
strings, so the file was never written and InDesign's COM object answered GetIDsOfNames("DoScript") with
DISP_E_UNKNOWNNAME. An empty string is now stored with length 0. Upstream master has the old code.
MEASURED (his `wine/tests/typelib/emptydoc.c`, same method as patch 85, only oleaut32.dll swapped): shipped and control
SaveAllChanges 0x8000ffff / LoadTypeLibEx 0x80029c4a FAIL, patched PASS (saved, loaded, empty doc string read back). Real
app in AdobeWine: InDesign 2026 scripted over COM (DoScript) in its 219-function run. Not yet checked under Neutron.
CHECKED UNDER NEUTRON 10-30: real InDesign on 163: GetIDsOfNames Name/DoScript 0x80020006, no tlb -> Resources for Visual Basic.tlb written, DoScript("2+3") = 5.

### patch 93 — `…z×93-rpcss-drop-classes-of-exited-servers` (COM to a restarted Photoshop fails until rpcss restarts) — by le-birnes
From le-birnes/AdobeWine 0086 (LGPL-2.1), offered in Discussion #37. A COM server that is killed or crashes never calls
CoRevokeClassObject, so rpcss kept handing out its class object; CoCreateInstance of a restarted Photoshop then failed with
RPC_S_SERVER_UNAVAILABLE (0x800706ba) because the object's pipe was gone. Windows forgets the registration when the process
dies. rpcss now keeps a handle to the registering process (I_RpcBindingInqLocalClientPID) and skips and drops its entries
once it has exited. Upstream master has the old code.
MEASURED (his reproducer `wine/tests/rpcss/exitclass.c`: a server registers a class with a fresh CLSID, is killed, the class
is created again; v11.10-158 runtime, Xvfb, scratch prefix, only rpcss.exe swapped, built from the 11.10-158 tree): shipped
FAIL (0x800706ba), control build without the patch FAIL, patched PASS (REGDB_E_CLASSNOTREG, as Windows). Real app in
AdobeWine (Wine 11.18): Photoshop 27.11 -> COM -> kill -9 -> start -> COM: 0x800706ba before, "27.11.0" after. Not yet
checked in Photoshop under Neutron.
CHECKED UNDER NEUTRON 10-30 (his "test le-birne's PR", 163 vs 163 + this rpcss): real Photoshop, kill -9, then CoCreateInstance: 0x800706ba x2 -> starts a new Photoshop (/Automation -Embedding) and connects. Offered in PR neutron-wine#3 as 85; ours had reached 92.

### patch 92 — `…z×92-kernelbase-volume-path-unix-mount` (Lightroom refused catalogs reached through Z:)
Found testing his *"I also want to test launching an app through a project file in the file manager"* (10-30). A double-clicked .lrcat
reaches Lightroom as Z:\home\...; it answered "cannot open the catalog ... because Lightroom cannot save changes to this location"
(network / removable / read-only), then "corrupt" and the catalog picker. Same file by its C:\ path opens. ntdll reports every Unix
mount as IO_REPARSE_TAG_MOUNT_POINT, so GetVolumePathNameW stopped there and answered Z:\home\artist\ (lab bind mount; any machine with
/home mounted apart answers Z:\home\, and any catalog on a Linux drive outside the mapped folders answers its own mount). Lightroom
wants a drive root. Fix: a real mount point carries reparse data, a Unix mount has none (FSCTL_GET_REPARSE_POINT ->
STATUS_NOT_A_REPARSE_POINT), so the walk goes on and answers Z:\. Lab (Ex161 copy, runtime 162 + this kernelbase, same catalog and
prefix): opens, lock + wal on the Z: copy, closes clean; NEUTRON_VOLUME_UNIX_MOUNT=1 brings the refusal back with Z:\home\artist\.
Y:\ pointing at the same folder also opened before the patch. Shipped in 11.10-163.

### patch 91 — `…z×91-win32u-sm-maximized-fullscreen-workarea` (Windows parity: SM_C[XY]MAXIMIZED / SM_C[XY]FULLSCREEN)
Found chasing his *"Camera raw opened too high up on screen and can't be moved"* (10-29). Upstream computed these from the whole
screen (FIXME "subtract ... application toolbars"), and SM_CYMAXIMIZED added TWO caption heights: at 3840x2160 175% with a 56 px top
panel Wine said CYMAXIMIZED 2250 and CYFULLSCREEN 2195, taller than the screen. Windows: work area + 2 x (frame + padded border), and
work area height - caption. Now: 2114 / 2059 (crprobe). Wine's own maximize code does not read them; only apps do. Kill switch
NEUTRON_SM_WORKAREA=0. **Did NOT fix Camera Raw** (still y=-44 with it; lab copy 11.10-162sm). Shipped for parity (his rule). Shipped in 11.10-163.
Also seen, not fixed: SPI_GETWORKAREA caches its first answer in the FIRST caller's DPI (physical here) and gives it to DPI-unaware
callers too (crprobe unaware thread: (0,56)-(3840,2160) instead of (0,32)-(2194,1234)).

### patch 90 — `…z×90-winewayland-gl-hidden-swap-nowait` (Illustrator 2026 froze on New Document with GPU Performance on)
His words (10-29): *"GPU performance was already turned off. Turning it on causes Illustrator to freeze when making a new doc"*.
His Illustrator 2026 is 30.6, whose GPU check picks the OPENGL renderer (AISniffer `OpenGLRenderer`); 30.8.2 picks DirectX 12, which is
why the lab (all 30.8.2) never froze. Lab with 30.6 (AE2026 copy, recovery data moved aside, GPU Performance on, 161): Create ->
title stuck at the first fit (46.13 %), home screen stays, menus dead; every thread asleep; main thread in an infinite single-fd
ppoll. `+wgl` trace: the main thread's SECOND wglSwapBuffers on the new document's GL child (style 56000000, created vis=0) never
returns (the first did). Cause: a hidden window's client surface is detached (wayland_client_surface_update), so it gets no frame
callbacks, and with a swap interval EGL waits for the previous swap's frame callback -> forever. Illustrator draws the document while
its window is still hidden, as on Windows (thrwatch: document hidden for ~0.6 s), where a present to a hidden window never blocks.
Upstream master has the same swap code. FIX: wayland_drawable_swap asks `wayland_client_surface_is_attached()` (new, win_data_mutex
only) and swaps a detached window with eglSwapInterval 0, restoring the window's interval after. Kill switch NEUTRON_GL_HIDDEN_NOWAIT=0.
LAB (lab runtime copy 11.10-161gl = packaged 161 + this winewayland.so x86_64): fix ON 2/2 -- document at 92.69 % within 3 s, a
rectangle draws, View menu offers "View using CPU" (= drawing on the GPU), File > Exit clean; fix OFF on the SAME binary 1/1 frozen
(plus 161 stock 2/2 frozen). BUILT in 11.10-162 (release-162, local; package lab: New Document OK, rectangle draws). Not published. HIS DESKTOP 10-29: "illustrator fix works. New doc opens without freezing on GPU". SHIPPED in 11.10-162 (Latest 10-29). Not paced: a hidden GL window that renders nonstop now runs unthrottled until shown.

### patch 89 — `…z×89-ntdll-tls-one-call` (every app's startup + Illustrator's first document: TLS for loaded DLLs)
Loading a DLL with a TLS directory, Wine's alloc_tls_slot() opened every thread (NtGetNextThread), asked the server for its TEB
(NtQueryInformationThread) and closed it: 3 round trips per thread per DLL; Illustrator (~300 threads) ~19k requests on its first
document (lab trace). Windows' loader allocates the blocks and makes ONE NtSetInformationProcess(ProcessTlsInformation) call per
operation (ProcessTlsReplaceVector when the slot array grows, ProcessTlsReplaceIndex for the slot). Now the same: structures in
winternl.h, `virtual_set_tls_info()` walks the TEBs in-process under virtual_mutex (like virtual_clear_tls_index), loader holds its
lock. Any failure (wow64 thunk, OOM, NEUTRON_TLS_ONECALL=0) falls back to the old loop with nothing changed. tlstest (40 TLS DLLs,
64/300 threads, vectors grow past 32): all pass on/off/plain 160; loads 35 vs 74 ms (64 thr), 39-66 vs 205-224 ms (300 thr).
Illustrator 2025 doc 1, same binary on vs off: main thread voluntary switches 41,242 vs 60,328; docs 2/3 unchanged.
Kill switch NEUTRON_TLS_ONECALL=0. BUILT in 11.10-161 SHIPPED in 11.10-162 (Latest 10-29). (release-161, local; 0 patch/hunk failures, markers in ntdll.so/win32u.so both arches, protocol 949; packaged harnesses pass). Not published. Lab copy 11.10-160p4 = 86-89.

### patch 88 — `…z×88-win32u-server-prop-cache` (Illustrator slow to make a new document: GetProp round trips)
Same report as 86. Illustrator's main thread made 27,858 get_window_property round trips while making one document (doc 1; 3,824
on doc 2), all on its own windows, ~all for two names (`hwnd-prop:adobe.owl.win32.widget.messa…` 18,147, `dvaui::ui::OS_Window::property`
9,556). Windows reads the property list from the desktop heap. The server publishes `prop_serial` in window_shm_t (former `__pad2`,
no layout change), bumps it on every change (`bump_prop_serial()`), and returns it plus the atom from set/remove_window_property;
win32u keeps a copy of its own windows' properties (WND `props`) and answers GetProp from it only while the shared serial equals
the one its last own change returned (another process's change: server again; our next change drops the copy for that window).
'#' names and names that could match a by-number string atom go to the server. proptest.exe (21 checks, cross-process included)
identical on/off/plain 160; trace: get_window_property 27,858 -> 4 (doc 1), 3,824 -> 7 (doc 2). Protocol 949.
Kill switch NEUTRON_PROP_CACHE=0. BUILT in 11.10-161 SHIPPED in 11.10-162 (Latest 10-29). (release-161, local; 0 patch/hunk failures, markers in ntdll.so/win32u.so both arches, protocol 949; packaged harnesses pass). Not published. Lab copy 11.10-160p3.

### patch 87 — `…z×87-win32u-tree-shm-other-process` (Illustrator slow to make a new document: window-tree round trips)
Same report as 86. GetParent, GetAncestor(GA_PARENT) and GetWindow(GW_OWNER) of ANOTHER process's window still asked the server
(get_window_tree) although window-tree-shm publishes every window's parent and owner. Illustrator's main thread: 16,896 requests
(doc 1; 3,459 doc 2), all for 33 windows of Adobe's panel processes (CEPHtmlEngine). Now read from shared memory; trace of the
patched build: 0. Kill switch NEUTRON_TREE_SHM_OTHER=0 (NEUTRON_TREE_SHM=0 turns off all of window-tree-shm). BUILT in 11.10-161 SHIPPED in 11.10-162 (Latest 10-29). (release-161, local; 0 patch/hunk failures, markers in ntdll.so/win32u.so both arches, protocol 949; packaged harnesses pass). Not published.

### patch 86 — `…z×86-ntdll-server-sync-fd-with-create` (Illustrator slow to make a new document: semaphore round trips)
His words (10-29, 160 on his desktop): *"It's still just as slow to make a new document. On Windows the artboard is where it should
be from the beginning, but in Neutron, it loads in at the top left of the work area before it maximizes and centers itself"*.
Measured (OPEN-ISSUES, Illustrator entry): making a document, Adobe Color Engine's coordinator thread creates ~23k semaphores and
needs 3 wineserver round trips per semaphore (create_semaphore, get_inproc_sync_fd on first use, close_handle), ~69k blocking
requests on the path the main thread waits for; Windows does it without leaving the kernel (semabench on his Windows machine:
Create+Wait+Release+Close 0.91 us vs 13.6 us here; every other sync call within 10 %). The create requests for events, mutexes
and semaphores now carry `send_inproc_fd`; the server sends the ntsync fd with the reply (`send_new_inproc_sync_fd()`, same fd and
access as get_inproc_sync_fd) and the client caches it under fd_cache_mutex (`cache_new_inproc_sync()`). Protocol 948 (both
ntdll.so builds and the wineserver change together). Lab A/B (Illustrator 2025, same binary, NEUTRON_OWNER_GROUP=0 in both arms,
3 A4 documents each): coordinator voluntary switches 112-114k vs 134-138k per document; artboard centered +2.40/+1.62/+1.71 s vs
+2.59/+1.74/+1.84 s (capture resolution ~0.13 s). Imperfect: create and close stay one round trip each (Windows: none).
Kill switch NEUTRON_SYNC_FD_ON_CREATE=0. BUILT in 11.10-161 SHIPPED in 11.10-162 (Latest 10-29). (release-161, local; 0 patch/hunk failures, markers in ntdll.so/win32u.so both arches, protocol 949; packaged harnesses pass). Not published. Protocol-version hunk fixed in ec52f48 (946->947 at apply time; the first 161 build failed on it). Lab copies 11.10-160sf, 11.10-160p3. Trace of the patched
build: get_inproc_sync_fd ~23k -> 3/0. 86+87+88 together, same binary on vs off (Illustrator 2025, 3 docs): main thread
60.3k/15.2k/15.3k vs 92.8k/19.4k/19.3k voluntary switches, artboard centered +2.34/+1.71/+1.77 vs +2.69/+1.78/+1.89 s;
Illustrator's wineserver requests 174k -> 115k (doc 1), 96k -> 66k (doc 2).

### patch 85 — `…z×85-win32u-ime-owner-and-owner-group` (Illustrator's home screen showing between New Document and the new document)
His words (10-28, checking 159): *"Illustrator feels a little slow going into a document"*. Same Illustrator version (2025) on his
Windows machine vs the lab: on Windows the document is built while the New Document dialog is still up and the dialog closes after
it (+731..788 ms after Create); under Wine the dialog closed at +40 ms and the home screen showed until the document appeared (2-3 s
on 2026, whose own home linger is longer). Call stacks from his Windows machine (harnesses/msglog): the dialog closes with
ShowWindow(SW_HIDE) from Adobe's UXP code, and Adobe's dispatcher message, sent from another thread, is delivered INSIDE
win32u!NtUserShowWindow; Windows was waiting on a window of another process in Illustrator's popup family: the IME window of
CEPHtmlEngine (the extension-panel process), owned by an Illustrator window. Windows rules measured on his machine
(harnesses/swp-ownergroup.exe): (A) a thread's default IME window is owned by its active top-level (and by the focus window's top
level when the focus is another thread's child); (B) any SetWindowPos that touches z-order sends WM_WINDOWPOSCHANGING
(NOMOVE|NOSIZE|NOACTIVATE) to every top-level of the same root owner, hidden ones, IME windows and other threads' windows included,
synchronously; a SWP_NOZORDER change touches only the window. Wine had neither. This adds: neutron_ime_follow (owner at the IME
window's creation, on focus and on activation), neutron_ime_release (an IME window is not destroyed with its owner, as on Windows),
neutron_notify_owner_group (after the window's own WM_WINDOWPOSCHANGING, before the change is applied; other threads with
SMTO_ABORTIFHUNG 5 s; no second round from a member's handler; skipped for SWP_NOSENDCHANGING), and an ERR line naming the member
when the round waits over 50 ms. Under the patch swp-ownergroup matches Windows (IME owners; whole group; waits 152-156 ms on the
slow thread; another thread's message handled inside the call), except the initial owner and that SetActiveWindow alone does not
raise the window in Wine. Lab Illustrator 2025 with CEP running: both on, 3/3 dialog closes after the document appears (+537..619
ms); NEUTRON_OWNER_GROUP=0 1/1 and NEUTRON_IME_OWNER=0 2/2 dialog first. Illustrator 2026 2nd document: dialog after the document
(waited 1007 ms on the Libraries CEP process); right panel draws. No side effects in PS 2026 (docked, 2 docs, Ctrl+O, flash
unchanged at Windows parity), Premiere 2026, LrC, AE 2026 (Open dialogs; 0 waits over 50 ms). Imperfect: Windows sends the round
in the group's new z-order with the window among them; here the window's own message comes first.
Kill switches NEUTRON_IME_OWNER=0, NEUTRON_OWNER_GROUP=0. BUILT in 11.10-160 SHIPPED in 11.10-162 (Latest 10-29). (10-29; release-160 = 159 + `8e26bfd` +
`df40e5a`; 0 patch/hunk failures, `neutron-ownergroup` string in win32u.so). Lab runs of the packaged 160 inconclusive (lab
handling, not evidence either way). Installed on his desktop from the local build for his test; NOT published.

### patch 84 — `…z×84-win32u-remove-owl-force-show` (Illustrator's right dock blank after a second document)
REMOVES the psdock workaround that `neutron-zzz-ps2026-complete` (2026-07-20) carried into win32u: "Path B" force-show of
every hidden OWL.Dock/TabPane/TabGroup/Palette on any OWL.Document creation (scoped in Sept by `…docshow-scope-armed-document`),
the welcome-screen dismiss from four hooks (creation, NtUserSetParent reparent, hide via GWL_STYLE/SWP, show of a PSViewC),
the opt-in HSHELL_WINDOWREPLACED emitter ("Path A"), and the relayout trace switch only the walk armed. Its own comment called
it "exactly the force-show half of the app-side neutron_psdock.c helper, ported into win32u". He never approved a workaround:
in July he asked for a native fix to replace psdock ("so we don't have to rely on a hacky workaround"); this was the psdock
force-show moved into Wine and reported as the native fix. Windows never force-shows an app's windows.
Found 10-28 chasing Illustrator's blank right dock (his "Chase this"): the walk showed Illustrator's unselected panel tabs
(OWL.Palette, "revealed 7 window(s)") over the selected one at the second document. A/B with a test switch (lab 158):
walk on blank 3/3, off draws 2/2. With all of it removed (lab 158 + this win32u.so, fresh signed-in copies, 0 walk/welcome log
lines): PS 2026 home > New docks, 2nd document docks, a photo opened as a 3rd document docks; PS 2025 (26.11.8, lab install)
home > New and a 2nd document dock; Illustrator 2nd document draws Properties (1/1). Lab-rig only, on BOTH builds (not this patch):
a dark 842x606 dialog on Ctrl+O, and a dark 500x1000 tip box after opening a 3rd document. On his desktop Ctrl+O opens the file
picker normally and he has seen no broken tooltip in months (10-28); the lab prefix's Documents folder is a real directory, so
not that. Not chased.
PRE-RELEASED in 11.10-159 (10-28; release-159 = 158 + `75d7d54` + `04fac4c`), Latest stays 158 until his desktop check. No kill switch.

### patch 83 — `…z×83-winewayland-clickthrough-live` (Photoshop's "Try Adjustments presets" tip could not be dismissed)
Found 10-28 while taking press screenshots (lab Photoshop 2026, 11.10-157, nested KWin 175%): the coach mark's "Got it" and
"Try it now" lit up under the pointer but no click (or Escape) dismissed it. The open item "undismissable tooltip" (OPEN-ISSUES,
escalated since July; seen once in person on the build tester's machine 09-09) is this. The tip is an owned `#32770`
(94000004, ex 90000 = WS_EX_LAYERED|WS_EX_CONTROLPARENT) made an owned SUBSURFACE, 500x1000 logical, content in a
WS_EX_NOACTIVATE DroverLord child; `hitprobe.exe`: WindowFromPoint at the button = the tip's child, no capture, NCHITTEST
client. +win,+hook,+waylanddrv trace: pointer_handle_button went to the MAIN window's surface, window_from_point(scope main)
returned PSViewC (the document view), and the pointer never entered the tip's surface. Photoshop fades the tip in by setting
WS_EX_TRANSPARENT (ex 90020) around each of 20 SetLayeredWindowAttributes steps -- win32u's update_window_state after each one
re-ran wayland_win_data_create_wayland_surface, which gave the surface an EMPTY input region (layered + transparent) -- and
clearing it after with SetWindowLong alone, which WAYLAND_SetWindowStyle ignored. Windows evaluates the bits at click time.
Fix: WAYLAND_SetWindowStyle updates the input region when WS_EX_LAYERED or WS_EX_TRANSPARENT changes (shared helper with the
create path); a subsurface (desync) commits it at once, a toplevel or popup takes it with its next commit (committing one there
could carry a configure ack ahead of its buffer -- the remaining gap: a toplevel that clears the bit and never repaints).
Kill switch NEUTRON_CLICKTHROUGH_LIVE=0. Same gap in upstream winewayland.
MEASURED (lab, fresh reflink copies of the signed-in AeSignin prefix, same steps: open a photo, the tip appears, click "Got it"):
157 FAIL 2/2 (press -> main window surface, tip stays); 157 + this winewayland.so PASS 1/1 (pointer_handle_enter on the tip's
surface, press there, tip closes on the first click); same .so with NEUTRON_CLICKTHROUGH_LIVE=0 FAIL 1/1.
SHIPPED in 11.10-158 (release-158 = 157 + `d254eae` + `04d5f74`; Latest 10-28). Build: 0 patch/hunk failures, marker in
winewayland.so. Package real diffs vs 157: winewayland.so x2 + recipe/stamp files + the ucrtbase shim (ImageBase only).
On the PACKAGE (lab, fresh signed-in copies): the tip closes on the first click (press on the tip's surface), 0 faults;
Premiere 2026 opens a project and plays (00;00;04;09 after ~4 s), 0 faults. Clean room: beta.33 `setup --runtime-version
11.10-158` rc 0, tree == tarball; downloads == dist.

### patch 82 — `…z×82-comctl32-listview-doublebuffer-background` (stale Add/Remove inside Lightroom's preset list)
With patch 81 in place, restoring then maximizing Lightroom's Export dialog left a copy of the preset pane's Add/Remove
buttons inside the grown preset list (2/2, 10-28). The NEUTRON_PPM frame dump (in 156) showed the stale pixels are in the
window's own surface, and RedrawWindow did not clear them. The list is a report SysListView32 (comctl32_v6, style 5601740d,
LVS_EX_DOUBLEBUFFER, background 0x2b2b2b, two items) that never receives WM_ERASEBKGND (Lightroom's subclass takes it;
+listview trace: 0 erase messages in a session). With no erase pending, LISTVIEW_Refresh copied the old window contents
into its back buffer, so the old buttons under the newly exposed rows stayed. Native answers WM_ERASEBKGND with TRUE for a
double-buffered list (comctl32 tests/listview.c, `todo_wine expect(1, r)`), so it must paint the background in WM_PAINT.
Fix: the double-buffered refresh fills the back buffer with the background color when it is not CLR_NONE, and
WM_ERASEBKGND returns TRUE (the todo_wine is removed from the test). A CLR_NONE list keeps the copy (parent shows through).
MEASURED: harness `lvstale.exe` (double-buffered list over a magenta parent, subclass eats WM_ERASEBKGND, grown 100->160 px,
pixels read back in-process): 156 FAIL 18000 magenta px, erase answer 0 (2/2); patched PASS 0 px, answer 1 (2/2);
`lvstale.exe transparent` PASS on both (parent shows through). Lightroom (156 + patches 81/82 in a runtime copy): restore ->
maximize leaves one Add (2/2); Plug-in Manager list draws normally.
SHIPPED in 11.10-157 (package real diffs vs 156: winewayland.so x2, comctl32.dll x2, comctl32_v6.dll x2 + recipe/stamp files;
lvstale 64-bit + 32-bit PASS on the package, 156 32-bit FAIL; LrC, Photoshop 2026, Premiere 2026 launch clean on it).

### patch 81 — `…z×81-winewayland-maximized-short` (Lightroom's maximized Export dialog kept a stale frame)
Seen 10-27 in the #41 lab run, measured 10-28 (lab LrC 15.6, 11.10-156, nested KWin 175% + 32 px top panel): Export dialog
maximized -> its panels stayed at their old size and place, the moved controls blank; RedrawWindow of every Lightroom window
changed nothing. The dialog (96cd0000 = WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME|WS_MAXIMIZEBOX|clip, ex 101, owned)
maximizes like any window (harness `maxstyle.exe`: same styles -> (-4,28) 2202x1210) and Lightroom then sizes itself to (-3,29)
2194x1199 on a (0,32) 2194x1202 work area (no WM_GETMINMAXINFO fields set, `minmax.exe`). config_is_compatible() refused every
commit of a maximized surface smaller than the configure: 42000+ "REJECTED maximized config" in one session, nothing presented.
Fix: a maximized window short of the configure is accepted; the xdg geometry keeps the configured size (xdg-shell requires it)
from where the window meets the work area, and a 1x1 transparent, click-through subsurface at its far corner makes the surface
tree that large. The window draws at its own size and the gap is empty, as on Windows. Also the wider-but-shorter case (Lightroom
passes 2200x1201, 2200x1198). Only windows that were never committed before take the new path. Kill switch NEUTRON_MAX_SHORT=0.
MEASURED (lab, 156 + this winewayland.so in a runtime copy, same prefix and steps): dialog opened maximized draws completely
(2/2 sessions), restore + maximize draws, Cancel at its maximized position closes it, REJECTED 0 and "ran outside" 0 per
session (156: 42000+); `maxstyle.exe overlapped` still (-4,28) 2202x1210 with no maxshort line. Strings vs 156: only the two new
messages. The stale Add left after restore -> maximize (2/2) was a separate comctl32 bug: patch 82.
SHIPPED in 11.10-157 (release-157 = 156 + `2c265a8` + `d2464cc` + `acfd456`; Latest 10-28).

### patch 80 — `…z×80-notepad-default-font` (installer readmes in tiny text)
Seen 10-26: FabFilter's installer opened its readme in Notepad at about 5 points (his 175% screen, 168 dpi). Notepad's
default font was "System" at a fixed lfHeight -12 (9 points only at 96 dpi); "System" is a bitmap font, so it does not
grow with the DPI, and closing Notepad saved iPointSize 51 + "System", so every later run kept it. Windows 8 and later
default Notepad to Consolas, Regular, 11 points: the default is now that, sized with the DPI (as a stored iPointSize is
read), FIXED_PITCH | FF_MODERN so a prefix without Consolas gets GDI's fixed-pitch fallback (Courier New, then Liberation
Mono). Settings Notepad already saved are kept (Format > Font changes them). Upstream master has the old default.
A size-only change (9 points at the DPI, still "System") was tried first: saved 90 but drew the SAME pixels (diff = the
caret only), which is how the bitmap face was found.
SHIPPED in 11.10-156 (release-156 = 155 + `827b665` + `9097c92`; package real diffs vs 155 = notepad.exe x86_64 + i386; lab on the
package: 64-bit 2/2, 32-bit 1/1; downloads == dist; fresh HOME `setup --runtime-version 11.10-156` rc 0, tree == tarball; Latest).
MEASURED (lab, 155 vs 155 with the patched notepad.exe, 168 dpi, nested KWin, no saved settings, readme stand-in, WM_CLOSE):
provisioned prefix (core fonts): 155 saved 51 / "System", bitmap text (2/2); patched saved 111 / "Consolas", Courier New
at 11 points (2/2). Bare prefix: patched drew Liberation Mono at 11 points. (111: the saved value is converted back from
26 px, as before; it reads back as 26 px.)

### external: dxvk `0003-neutron-warm-vulkan-device.patch` — the last Vulkan device is kept for the next D3D11 device (2026-11-01)
SHIPPED in 11.10-170. His test on 170: *"looks good now"*.
His words (11-01): *"resizing is very slow and laggy"*. Photoshop's main thread ran flat out during a panel resize, 80% of it in the kernel. Each step, `AdobeOwl.dll` (+0x1b525f) calls D3D11CreateDevice, then D2D1 CreateDevice and CreateDeviceContext, for a throwaway device that draws the panel's shadow (Gaussian blur + 2D affine effects at the panel's size). Normal app behavior, cheap on Windows; under DXVK each one is a new VkDevice: 47 opens of /dev/nvidiactl, about 34 threads. `harnesses/d3dcreate.exe`: create about 90 ms, release about 28 ms, with or without another device held. The instance was already shared.
`D3D11InternalCreateDevice` now gets its Vulkan device through `neutronCreateDevice`: the D3D11 device is new each time, only the DxvkDevice under it is kept, and it is handed on once the slot holds the only reference, the device is healthy and the adapter matches. Capped at 256 reuses because DxvkPipelineManager keeps every shader until its device goes. Kill switch `NEUTRON_DXVK_WARM_DEVICE=0`.
Lab, same runtime, one fast drag out and back (`pq.sh` + `pq-lag.py`): switch off median step 180 and 164 ms, 11 size changes each way; on 21 and 22 ms, 35 and 33. With patch 106 on top 21-32 ms over 4 runs. Memory, 60 drags (`pm2.sh ROUNDS=30`): flat at about 6,620 MB from round 23, threads flat. Every D3D11 app goes through this, so the six-app check is required.
Not fixed, seen in the same log: `d2d_device_context_DrawImage` does not handle an effect's output (`Unhandled image`), so that shadow never reaches its bitmap.

### external: nvcuda `0001-neutron.patch` — per-call diagnostics moved to TRACE (2026-10-25)
The shipped nvcuda printed three diagnostics with ERR on every call: `neutron-luid` per cuDeviceGetLuid (521 lines in a 12 s
Premiere 2026 playback), `neutron-alloc` per cuMemAlloc_v2 and `neutron-2d` per large 2D copy. They are TRACE now
(`WINEDEBUG=+nvcuda` still shows them); logic unchanged. One-time messages, the playback experiment's own lines (only with
it armed) and real failures stay ERR. Patches 0001 + 0002 apply to the pinned commit 772b344 unchanged otherwise. SHIPPED in 11.10-153
(package: nvcuda.dll the only real difference vs 152; lab Premiere 2026 playback to the end on the package: err:nvcuda 530+ -> 5
one-time lines, 0 faults).

### `...c77-clip1.mypatch` (2026-12-17) — #79 clipboard lost with an app open (niri / wlr data-control)
"When I have Premiere pro opened, it loses my clipboard" (niri). Every Wine process had a zwlr data-control device (our
drag-and-drop patches create the data devices per process) and imported each Linux copy with no clipboard window:
EmptyClipboard + delayed SetClipboardData left the clipboard owned by nobody, the clipboard window then exported it
back (text/plain;charset=utf-8 + winewayland tag, 0 bytes) and took the selection from the Linux app. Now only the
process hosting the clipboard window creates the data-control device and imports, as upstream intends (the
wl_data_device path already had this guard). KWin 6.8 (ext data-control only) never hit it. Kill switch
NEUTRON_CLIPBOARD_ONE_PROCESS=0. Files: winewayland.drv/wayland_data_device.c.

### `...c78-ofown.mypatch` (2026-12-18) — neutron-wine#12 owned dialog invisible while its owner is minimized
QuickBooks Desktop 2020 setup.exe: "only the 160x31 proxy appears; the 701x398 dialog is completely invisible". The
owned-subsurface rule made the dialog a wl_subsurface of its MINIMIZED owner (WS_VISIBLE|WS_MINIMIZE), and a
subsurface is seen only with its parent. Also: a hidden/never-shown owner left the dialog a toplevel, and showing the
owner re-roled the mapped dialog into an empty subsurface. Now an owned window shown while its owner is off screen
(minimized, hidden, not shown; owner chain checked) is a toplevel and stays one while shown; the next Win32 show decides
afresh; a live subsurface still goes and comes back with a minimized owner (Windows hides owned windows of a minimized
owner); an iconic owner inside its own SC_RESTORE/SC_MAXIMIZE counts as on screen (DefWindowProc re-shows its popups
before restoring it), so minimize/restore keeps them subsurfaces. Win32 state only, no geometry test. Open: a rule-1
toplevel is lost after the APP's own ShowWindow(owner, SW_MINIMIZE) + SW_RESTORE (owned-toplevel path, also on 262). Kill switch NEUTRON_OWNED_OFFSCREEN_OWNER=0. Files: winewayland.drv/window.c,
waylanddrv.h. Lab: team/i12 (probe ownmin.exe).

### `...c79-minop.mypatch` (2026-12-18) — owned popups hidden at EVERY minimize of their owner (neutron-wine#12 follow-up)
Windows 11 probe (r96, ownmin.exe vis|min2|min|hide swfirst): the app's own ShowWindow(owner, SW_MINIMIZE) hides an
owned dialog exactly like SC_MINIMIZE (WM_SHOWWINDOW FALSE/SW_PARENTCLOSING, then the ShowWindow hide; vis=0) and
SW_RESTORE re-shows it (SW_PARENTOPENING). Upstream Wine did it only in DefWindowProc's SC_MINIMIZE/SC_RESTORE/
SC_MAXIMIZE. Now win32u show_window() calls ShowOwnedPopups at the owner's WS_MINIMIZE transition (every path:
ShowWindow minimize/restore cmds, SetWindowPlacement, SC_*); the SC_* cases no longer call it. Hidden after the owner
is minimized, re-shown after it is restored (upstream SC_RESTORE re-showed them first). Also closes c78's open item
(a c78 toplevel / NEUTRON_OWNED_SUBSURFACE=0 toplevel lost at the app's SW_MINIMIZE + SW_RESTORE). Not covered: a
COMPOSITOR minimize (no xdg minimized state; KWin's v6 "suspended" also fires on a desktop switch; KWin keeps modal
xdg children on screen, e.g. PS New Document). Kill switch NEUTRON_MINIMIZE_OWNED=0; NEUTRON_WL_DIAG=1 -> neutron-minown.
Files: win32u/window.c, win32u/defwnd.c. Lab: team/i12 NOTES "i12b" (ownmin 17/17 line-identical to Windows).

### `...c80-alpha.mypatch` (2026-12-18) — per-pixel-alpha layered windows scaled with their alpha (neutron-wine#13)
Reported by the neutron-wine#13 reporter; reproduced and fixed independently (team/i13). win32u's scaled_surface
(window dpi != monitor dpi) left UpdateLayeredWindow (alpha_mask) surfaces out of the area average (patch 102) and
used NtGdiStretchBlt in the DC's default BLACKONWHITE mode, which ANDs merged pixels when shrinking: posterized
gradients and text (lab, one 100% output + LogPixels 168: text MAE 8.73 -> 3.46, gradient p99 error 63 -> 1, n=3).
Now: shrink = the same area average (premultiplied ARGB averages linearly), enlarge = bilinear on all four channels
(Wine's HALFTONE drops alpha; was nearest-neighbor), color-keyed surfaces stay on the stretch with
STRETCH_DELETESCANS (keeps the key exact). Opaque windows unchanged. On the owner layout only the enlarge half applies
(DPI-unaware layered window on the 175% output); a system-aware window on the 100% output is scaled by KWin, not
win32u. Kill switch NEUTRON_SCALED_AVERAGE_ALPHA=0; NEUTRON_WL_DIAG=1 -> neutron-scaledsurf. File: win32u/dce.c.

### `...c81-gnome.mypatch` (2026-12-18) — GNOME/Mutter window gaps: popup before parent (crash), unminimize by activation, no late set_modal, owned rect rebuild, app-move read-back, probed work area
Lab team/gnome1 "gnome4" (owner's "Approved" plan; gaps measured by "gnome3" on 263). GNOME Shell/Mutter 51.1 nested
(175% + 100%, and one 100% monitor), LogPixels 168, probe wp3.exe; KDE nested KWin (175% + 100%) for the gates. Six
fixes, one kill switch each (all six off = 263): (1) xdg_popups of a surface are destroyed before its role goes, deepest
first, then re-decided in their own thread (own toplevel while the parent has no role, popup again after the parent's
configure) -- Mutter killed the app at SW_HIDE with a mapped owned popup ("destroyed popup not top most popup"); all
compositors; NEUTRON_POPUP_BEFORE_PARENT=0. (2) off KDE the app's SW_RESTORE from minimized activates the same toplevel
(xdg_activation, last press serial) instead of a remap Mutter re-centers; NEUTRON_UNMINIMIZE_ACTIVATE=0. (3) off KDE
xdg_dialog set_modal only before the first commit (a later owner disable moved a non-modal dialog 48 px);
NEUTRON_DIALOG_LATE_MODAL=1 restores. (4) read-back rebuilds owned subsurface/popup Win32 rects from the owner's rect +
their placed offset (were thrown (805,327) after an app move to monitor 2); NEUTRON_OWNED_REBUILD=0. (5) read-back right
after an app move within its monitor (1/s, 3 per 10 s); NEUTRON_APP_MOVE_READBACK=0. (6) the read-back's popup-probe
area is reported as the output's work-area measurement (no 32 px guess on a panel-less 2nd monitor; origin model
unchanged); NEUTRON_WORKAREA_PROBED=0. Files: winewayland.drv/{window.c,wayland_surface.c,waylanddrv.h}. Numbers: see
the lab NOTES (team/gnome1 NOTES.md "gnome4") and the 264 READY.md.

### `...c82-pbpre.mypatch` (2026-12-19) — Hyprland: an owned panel that stood in for a popup while its owner was hidden is decided again when the owner is back; its stand-in configure does not resize it — IN 11.10-265 (r265, LOCAL test build, unpublished)
Lab team/hypr3 (Hyprland 1.0-bar pass, owner's "Yes"). Nested Hyprland 0.56.2 (175% + 100%), LogPixels 168, probe wp3.exe.
On 264 an owner hide/show (SW_HIDE, SW_SHOW) with a shown captioned owned panel (c36 popup of the tiled owner) brought the
panel back as an application window: c81's re-decision ran inside the owner's ShowWindow before the owner had a role, the
#12 owned-offscreen-owner rule 2 then kept that stand-in toplevel; it had no parent at its first commit, so Hyprland tiled
it (the owner's tile split in half), its tile configure resized the Win32 panel (380x500 -> 1069x649), and it stayed tiled.
Now (off KDE): a stand-in's configure is handled as a normal (state 0) configure (Win32 rect stays the application's), and
once the owner is mapped and configured again rule 2 no longer holds it, so the role is decided as for any owned window
(popup on a tile, subsurface elsewhere). Fix 2/2 (main keeps its tile, panel a 380x500 popup again) vs
NEUTRON_PBP_REDECIDE=0 2/2 (= 264). Residual: the panel keeps its old screen place when Hyprland re-inserts the owner in
another tile slot. Kill switch NEUTRON_PBP_REDECIDE=0. File: winewayland.drv/window.c.

### `...c83-niri.mypatch` (2026-12-19) — niri: a plain configure size is the column (niri-column), MAXIMIZED is a real maximize (niri-max) — IN 11.10-265 (r265, LOCAL test build, unpublished)
Lab team/niri1 (niri pass after Hyprland, owner's "Yes"; the 1.0 bar of 12-07). niri 26.04 nested (winit) in a lab KWin desk,
default config, 175% (LogPixels 168), probes hp.exe + wp3.exe, natives GTK 4.24 + PySide6 6.12. (1) niri-column: niri sends a
tiled window its column size in a configure WITHOUT a tiled state (tiled_* only with prefer-no-csd) and upstream Wine ignores
the size of a stateless configure, so every Wine main window kept its own size in its column (800x514 where GTK/Qt fill
616x768; Mod+F, Mod+R, set-column-width did nothing; after restore / leaving fullscreen it stayed 1280x800). On niri only
(NIRI_SOCKET or XDG_CURRENT_DESKTOP=niri) the size of a stateless configure is applied as the window's normal size
(resizable windows only, > 1 logical px difference, never minimized windows or c81/c82 popup-before-parent stand-ins).
Kill switch NEUTRON_NIRI_COLUMN=0. Fix n=2 = natives on start, Mod+F, presets, max/restore, fullscreen and back, consume;
NEUTRON_NIRI_COLUMN=0 n=2 = 264. (2) niri-max: an application SW_MAXIMIZE got niri's configure(1280x800, maximized), and
c32's tiled-not-max check (neutron_tnm_check / neutron_tnm_reapply) demoted it because niri's learned popup area
(1264x784) is not the output size; SW_RESTORE then sent no unset_maximized and the window stayed 1280x800. On niri the
MAXIMIZED state stands as sent (both checks return early). Kill switch NEUTRON_NIRI_MAX=0. wp3 A/B n=2: fix maximized,
restore -> column 616x768, 0 demotions; switch 0: 3 demotions, restore stuck 1280x800. Clipboard (i79 suite) 6/6 on niri.
KDE/GNOME/Hyprland: both gates are off (no niri socket / desktop name). Not covered: niri's own tile position is not read
back; a live output-scale change can leave a wrong size (gap exists either way); niri multi-monitor; Adobe runs used the
column-only module. Files: winewayland.drv/{window.c,wayland_surface.c}.

### `...c84-laa.mypatch` (2026-12-19) — WoW64 never hands out the top 64 KB; 4 GB only with the large-address-aware flag is OPT-IN (GitHub neutron-wine#16) — IN 11.10-265 (r265, LOCAL test build, unpublished)
Lab team/i16 (owner's "Yes. Include it"; part 1 made opt-in by the owner for 265, numbers team/laa2). Reported by the
neutron-wine#16 reporter: on a pure-WoW64 build the 32-bit Inno Setup 6.4 Ableton installer (no LAA flag) died with
"Invalid pointer operation". (2, ON) in a 64-bit host process (new-style WoW64) wow64's zero-bits mask 0xffffffff let
map_view search up to 0x100000000: FastMM4's top-down VirtualAlloc(0x60000) got 0xfffa0000 and its end wrapped to NULL;
every 32-bit-range request is now capped at the reported HighestUserAddress (0xfffeffff / 0x7ffeffff). The shipped
old-style runtime (32-bit host process) already stopped at 0xffff0000: no change there. Kill switch NEUTRON_LAA_WINDOWS=0.
(1, OFF by default) wine-tkg's LAA patch defaults the WINE_LARGE_ADDRESS_AWARE override ON, so every 32-bit program gets
4 GB (Windows: 2 GB, highest 0x7ffeffff, unless the exe sets IMAGE_FILE_LARGE_ADDRESS_AWARE). NEUTRON_LAA_RESPECT_PE=1
makes the override follow the exe flag (WINE_LARGE_ADDRESS_AWARE=1 still forces 4 GB). Opt-in because: Adobe Desktop
Service (the only no-flag 32-bit process in an Adobe session) fits in 2 GB offline (58% of the low 2 GB at its peak, laa2)
but online use is unmeasured, and under part 1 VirtualQuery in no-flag processes reports unused low space as MEM_RESERVE
(b04's HIGH_FREE part is LAA-only); both to be fixed before part 1 is enabled. NEUTRON_LAA_WINDOWS=0 = 264 behavior
(RESPECT_PE ignored). Lab i16 (first version, part 1 on), probe laatest.exe with/without --large-address-aware, n=2:
old-style no-flag exe 4 GB -> 2 GB (7FFEFFFF, 2020 MB reservable), flag exe unchanged; pure-WoW64 top-down FFFA0000 wrap ->
ends at FFFF0000/7FFE0000; Ableton 12.4.16 (Inno 6.4.0) "Invalid pointer operation" at 004076D4 2/2 kill switch, 0/2 fix;
Inno 5.4.3 + 6.1.0 silent installs pass on all arms. r265: default = 264 limits, RESPECT_PE=1 = i16's numbers (see 265
READY.md). Not covered: pure-WoW64 explicit-address VirtualAlloc above HighestUserAddress still granted. Files:
ntdll/unix/virtual.c (modules: ntdll.so x86_64 + i386).

### `neutron-msi-regkey-local.mypatch` (2026-12-19) — a registry key path no longer makes its feature run-from-source (GitHub neutron-wine#17) — IN 11.10-266 (rf1718, LOCAL test build, unpublished)
Reported by Randy Northrup (RandyNorthrup): "query_feature_state() misclassifies registry keypaths (00:\..23:\) as
INSTALLSTATE_SOURCE". The stored component key path is a file path, "NN:\key\[name]" for a registry key path (00-03,
20-23 = 64-bit view; MsiGetComponentPath docs) or "NN\path" (disk id) for run-from-source. MsiQueryComponentStateW
already checks the third character (':' = registry = local; Wine's msi tests pass "01:" as LOCAL on Windows);
query_feature_state checked only two digits, so every feature with a registry-keypath component was SOURCE (4).
Fix: one classifier keypath_is_source() for both (Randy's condition). Kill switch NEUTRON_MSI_REGKEY_LOCAL=0 (feature
query = 265). Lab rf1718: own MSI (probe msikp.exe, a feature with a registry-keypath + a file-keypath component,
per-machine). Results: team/rf1718/NOTES.md. Not covered: Microsoft documents no run-from-source registry form, and
Wine writes NO component value for a registry-keypath component installed run-from-source (feature -> ADVERTISED);
64-bit components stored with the 32-bit root (02: not 22:); MsiGetComponentPath returns ABSENT for registry key
paths. Files: msi/msi.c (module msi.dll x86_64 + i386).

### `windows-web-zjson-collections.mypatch` (2026-12-19) — JsonArray / JsonObject implement their declared collection interfaces, Stringify, TryParse (GitHub neutron-wine#18) — IN 11.10-266 (rf1718, LOCAL test build, unpublished)
Reported by Randy Northrup (RandyNorthrup): "JsonArray missing IVector<IJsonValue> ... crashes Microsoft OneNote 365 on
startup"; his patch (neodesk c39e0ef 27-windows-web-json-collections-and-stringify.patch) reviewed line by line as the
reference. JsonArray: IJsonValue, IVector/IVectorView/IIterable/IIterator<IJsonValue>, IStringable; JsonObject: IJsonValue,
typed IMap/IMapView/IKeyValuePair/IIterable/IIterator, IStringable; JsonValue: Stringify, TryParse, IStringable;
GetRuntimeClassName/GetTrustLevel; GetNamed<Type> keeps its reference until read; Parse no longer leaks on trailing text.
Changed from Randy's: sorted members + binary search (the PropertySet map's order and O(log n), not a linear
insertion-order table), per-object/array lock + change serial (E_CHANGED_STATE on stale views/iterators, as
wintypes/map.c), ReplaceAll takes new references before releasing old ones (his could free a passed-in element),
NULL elements refused (E_POINTER) instead of turned into JSON null, shortest round-trip numbers (his %.17g gave
"0.10000000000000001"). Supersedes neutron-jsonobject-homescreen (retired). Kill switch NEUTRON_JSON_COLLECTIONS=0:
265's interface set (IJsonArray only; IJsonObject + typed IMap), Stringify/TryParse E_NOTIMPL. Lab rf1718: probe
jsontest.exe + Premiere Home / Photoshop Home + Discover regression; results team/rf1718/NOTES.md. Files: windows.web
json_array.c, json_object.c, json_value.c, private.h (module windows.web.dll x86_64 + i386).

### `...c85-clpl.mypatch` (2026-12-20) — opencl: list only platforms that have a device, as Windows' OpenCL loader does (cl-hide-empty-platforms) — lab ocl82 — IN 11.10-267 (r267, LOCAL test build, unpublished)
Lab team/ocl82 (GitHub Neutron#82, while looking for the Sapphire cause). Premiere 26.5.2 on an RTX 5070 logs
"GPUFoundation/OpenCL: Querying devices failed": the host lists Mesa's Rusticl as a second platform with zero devices
(no RUSTICL_ENABLE), Premiere's clGetDeviceIDs(GPU) on it returns CL_DEVICE_NOT_FOUND. Windows' OpenCL.dll loads an ICD
only for a present adapter, so every listed platform has a device. clGetPlatformIDs (now a PE wrapper; make_opencl +
pe_thunks.c) leaves out platforms with no device of type ALL or CUSTOM; none left = CL_PLATFORM_NOT_FOUND_KHR. Also an
extension list with no supported entry reports size 1 (the NUL) instead of 0 (under NEUTRON_CL_EXACT_EXT_SIZE). Premiere
renders through CUDA on NVIDIA with or without it (never creates an OpenCL context there): a log/platform-list parity
fix, not shown to fix Sapphire. Kill switch NEUTRON_CL_HIDE_EMPTY_PLATFORMS=0. Files: opencl/{make_opencl,pe_thunks.c,pe_wrappers.c}.

### `...c86-subt.mypatch` (2026-12-21) — winewayland: no subsurface outlives its parent when a window loses its window surface; a live, mapped parent is committed when its subsurface goes (subsurf-teardown, GitHub neutron-wine#19) — IN 11.10-267 (r267, LOCAL test build, unpublished)
Credit: idea and first patch by Randy Northrup (RandyNorthrup), neutron-wine#19 (found while auditing the teardown paths
for Microsoft Office's shadow windows). Two of its three parts taken, written in our tree; the Office
MSO_BORDEREFFECT_WINDOW_CLASS gate was declined (app-specific, outside what Neutron covers). (a) WAYLAND_WindowPosChanged()
!surface branch: neutron_detach_subsurfaces_of() before wayland_surface_destroy(), as wayland_win_data_destroy() and the
role change already do (a subsurface left on a destroyed parent gets a "no parent" protocol error on its next request).
(b) wayland_surface_clear_role() SUBSURFACE: after wl_subsurface_destroy, commit the parent wl_surface so a
damage-tracking compositor repaints the uncovered area at once -- only when the parent is the live wl_surface of the
window the subsurface was placed on, was committed before, holds a role object and content, and no resize transaction
holds a client image for its next commit. Never a hidden or never-committed wl_surface (C609 / patch 227a46
session-strict: mutter refuses restore_toplevel on a wl_surface with any earlier commit). Kill switch
NEUTRON_SUBSURF_TEARDOWN=0 (both parts). Lab r267: results team/r267/NOTES.md. Files: winewayland.drv window.c,
wayland_surface.c (module winewayland.so x86_64 + i386).

### `...c87-wmen.mypatch` (2026-12-21) — wmvcore, qasf: Windows Media Video 7, 8 and Windows Media Audio 9.2 encoding; the WM ASF Writer filter — IN 11.10-268 (r268, LOCAL test build)
On top of the writer patches of 236 (227a93 and the one after it). Encoders: external/wmenc (libneutron-wmenc.so, x86_64 + i386;
FFmpeg 8.0.1 wmv1/wmv2/wmav2, LGPL, static, hidden symbols), loaded by full path next to wmvcore.so, never the host's FFmpeg.
IWMCodecInfo3 lists the encoders that open; LoadProfileByData reads profile XML; IWMStreamConfig2/3, IWMVideoMediaProps,
WMCreateWriterFileSink, SetOutputFilename, input formats/properties, simple index. Any other codec in a profile fails in
BeginWriting with NS_E_VIDEO/AUDIO_CODEC_NOT_INSTALLED; nothing is substituted or relabeled. qasf: CLSID_WMAsfWriter.
Lessons: nAvgBytesPerSec of the audio stream must be the encoder's exact bit rate / 8 (decoders choose tables from it; the
rate of the rounded packets broke 3 of 43 formats); vMix feeds 48 kHz into the 44.1 kHz format it picks, so the writer resamples.
Vegas Pro also needs header attributes on the writer (IWMHeaderInfo3: headerinfo.c; Wine's todo tests for it pass now) and
WMCreateIndexer (indexer.c; the spec stub ended the program): it reports success for a file that has its time index and logs a
FIXME when an index by frame numbers was asked for, which is not written.
IWMProfileManager2::SetSystemProfileVersion stays a stub on purpose: with it Media Encoder replaces the WMV 9 of its presets by
WMV 7 and reports "Done" without a file; without it the job says "Failed".
Kill switch NEUTRON_WM_ENCODERS=0. Needs the unix lib: a runtime with this patch and without external/wmenc lists no codecs.
**Windows 11 reads the files to the end (round 99, 2026-12-22, the 2 s test files of 2ee1af9):** IWMSyncReader, Media Foundation and
DirectShow, 4 of 4 files, 59 of 59 pictures, 46 of 46 sound objects, same bytes, 1 kHz tone at 999.75 ms. Cause of round 98's 0xc00d002f,
MEASURED one change at a time: a sound object split over two packets. Windows delivered exactly the objects before the first split one
(3 in V7, 8 in V8); old file + "never split" reads to the end, new file + "split again" stops. Key flag, packet duration, stream
properties, codec list, index placeholder, replicated bytes, packet size and preroll change nothing. Media Foundation read the old files too.
Taken over from round 99: packet size 400 to 8000 (28 kbit/s and from 1 Mbit/s up), E_FAIL from ConfigureFilterUsingProfile outside a
graph, the writer's 23 attributes, send duration in 100 ns units (Windows has read no file with these header and size changes yet). Found in
vMix files: packet send times went back (3 of 994 packets) when a picture came after newer sound; fixed, with a test. Confirmed as they were: preroll 3000 without a window, 0 with window 0;
the five video inputs asked. The probe's sound was not in Windows' own files (its profile had one stream): no reference for sound there.
Left different: send times (Windows paces them at the bit rate), 1444-byte packets (200 kbit/s, 1 s window), window 0 raises the bit
rate field on Windows, overhead in the bit rate fields, padding 3954 against 3928, the picture duration extension at 28 kbit/s (Windows: none), sound
objects of one frame, frame index objects, order of a program's attributes after the 23 (INFERRED).
Lab: team/wmv2/NOTES.md, team/wmv1/NOTES.md.

### `...c88-qzst.mypatch` (2026-12-21) — quartz: Stop() after a Run() that failed half way stops the filters that did start — IN 11.10-268 (r268, LOCAL test build)
Without it vMix hangs when a WMV 9 recording is refused (n=3), with it the program goes on and quits normally.
Kill switch NEUTRON_GRAPH_PARTIAL_STOP=0. Test: quartz/tests/filtergraph.c.

### `...c89-hkwv.mypatch` (2026-12-21) — kernelbase: a key below an HKCR handle stays in the handle's 32-bit or 64-bit view (hkcr-wow64-view, GitHub neutron-wine#21) — lab i21 — IN 11.10-268 (r268, LOCAL test build)
Regression in a58-hkcrmrg (222 to 267), reported there with its cause. hkcr_open rebuilt a child
from the classes root with the child's own flags only, so a child of a KEY_WOW64_32KEY handle landed in the 64-bit view (open,
create, delete, RegDeleteTree, RegSetKeyValue, RegGetValue; both directions; every generation). Effect: a 32-bit MSI with a
Class table installed by the 64-bit msiexec leaves its classes in the 64-bit view (CoCreateInstance 80040154 in 32-bit
programs), and its uninstall removes a 64-bit registration of the same CLSID. The HKLM side is now opened below the parent's
real key, as before a58; the HKCU side uses the path plus the view worked out from parent and child. Matrix of 894 cases per
process vs merge off, n=2: 267 148/187 differences, fixed 0/0 (the reported 6-line change 55/108: conflicting flags). Wine's
msi:action 64-bit 6 failures -> 0; new advapi32 test_classesroot_redirection. No own kill switch (restores the pre-a58 view);
NEUTRON_HKCR_USER_MERGE=0 still turns the merged view off. MEASURED on Windows 11 (round 99): below a 32-bit HKCR handle a
child stays in the 32-bit view, also with KEY_WOW64_64KEY; HKCR and HKLM\Software\Classes agree in every line. Classes
already registered in the wrong view need a reinstall of that program. Files: kernelbase/registry.c,
advapi32/tests/registry.c.

### `...c90-rvhg.mypatch` (2026-12-22) — user32, shell32, explorer: a window that never reads its messages no longer freezes the folder window that opens a file (reveal-nohang, Discussion #73) — lab reveal1 + reveal2 — IN 11.10-268 (r268, LOCAL test build)
"if I double click on file both Premiere and Explorere freeze." Reproduced for the Explorer half (Premiere 26.5.2, 256 and 267,
KDE and GNOME, .png; Illustrator 2026, 267): the file's class opens through DDE, DdeConnect() broadcast WM_DDE_INITIATE with no
time limit, and a running Premiere or Illustrator has 4-8 top-level windows whose threads never read messages (After Effects and
Photoshop: none). Premiere itself never froze in the lab.
(a) DdeConnect() asks all threads at once whether they read messages, sends WM_DDE_INITIATE to the windows of a thread as soon as
it answers, stops at the first conversation and waits 30 s at most, for all silent threads together. Windows 11 (26200, one run per
case) returns after 16 ms without silent windows, 30.0 s with one, 30.0-45.0 s with four; it does not skip a window that is
already silent. The first version gave up after 5 s: ShellExecute() then started a second copy of a program that was busy for
10 s and lost the document at 20 s. (b) a folder view opens files from a thread of its own, so its window stays usable during that
wait; (c) SHOpenFolderAndSelectItems() waits 5 s at most for the folder window; (d) IShellWindows::FindWindowSW() leaves out
windows that no longer exist (after a killed folder window every later reveal of that folder failed). Kill switch
NEUTRON_REVEAL_NOHANG=0 (all four). Files: user32 dde_client.c + tests/dde.c, shell32 shlfolder.c, shlview.c, explorer desktop.c
(user32.dll, shell32.dll, explorer.exe, x86_64 + i386).

### `...c91-nafm.mypatch` (2026-12-22) — explorer, shell32: show files and folders in the desktop's own file manager (native-file-manager, Discussion #73) — lab reveal1 + reveal2 — IN 11.10-268 (r268, LOCAL test build); default ON (owner, 12-22: "as long as that doesn't cause any issues itself")
All entry points end in explorer.exe, which asks org.freedesktop.FileManager1 (gdbus, dbus-send or busctl), then xdg-open for
the folder if the default program for folders is a file manager, then opens its own window, now with the files selected. A file
manager that gives no answer in 10 s also ends in the own window. The Unix programs get a clean environment. Unchanged: /desktop,
/root, no path, virtual folders, Start Menu folders, SEE_MASK_NOCLOSEPROCESS on a folder, programs started through explorer.exe.
The dlls/shell32 test of SHOpenFolderAndSelectItems looks for Wine's own window (5 failures otherwise): run it with the switch at
0. Kill switch NEUTRON_NATIVE_FILE_MANAGER=0. Files: explorer explorer.c, shell32 shlexec.c, shlfolder.c (shell32.dll,
explorer.exe, x86_64 + i386).

### `...c92-dxdg.mypatch` (2026-12-22) — dxdiagn: DirectX 12 and the host driver's real date and version; win32u: DriverDate in the registry is the Linux driver's date (dxdiag-modern, GitHub neutron-wine#22) — lab par1 — IN 11.10-268 (r268, LOCAL test build)
Reported in that issue. dxdiagn returned "DirectX 9.0c" and a driver date of 1/1/2016 everywhere, and win32u wrote
the current day as the display class key's DriverDate (so WMI's and SetupAPI's date changed every day). dxdiagn now returns what
Windows 11 returned to a read-only probe (12 / 0 / " " / "" / "DirectX 12", DDI 12, "32.00.0016.1088" version form, driver date in
local time) and reads version, date, chip and DAC type from the class key; new szDriverModel from D3DKMT ("WDDM 3.1"). The date in
the registry is the modification time of the loaded Vulkan driver library (by file name, any folder), per GPU; for placeholder times
(OSTree, Nix) the file's creation time; unknown driver or no Vulkan: the current day as before. NVIDIA's kernel module date is not
used (open module = the day it was compiled for the kernel). Also "Intergrated RAMDAC" -> "Integrated". Kill switches
NEUTRON_DXDIAG_MODERN=0 (dxdiagn), NEUTRON_GPU_DRIVER_DATE=0 (registry). dxdiagn tests both arches: 18 failures on 267 with the new
lines, 0 with the patch. Not run: RADV, ANV, NVK, AMDVLK. Files: dxdiagn/{provider.c,Makefile.in,tests}, win32u/{d3dkmt.c,sysparams.c,win32u_private.h}.

### `...c93-pgfl.mypatch` (2026-12-22) — wine.inf: PagingFiles is REG_MULTI_SZ "?:\pagefile.sys" (pagingfiles-default, GitHub neutron-wine#24) — lab par1 — IN 11.10-268 (r268, LOCAL test build)
Reported in that issue. Was REG_SZ "C:\pagefile.sys 27 77", the default of old Windows versions. Every prefix update
rewrites the line (no FLG_ADDREG_NOCLOBBER, as before), so existing prefixes get the new value and an own edit is lost at the next
runtime update. Nothing in Wine reads the value. No kill switch. File: loader/wine.inf.in.

### `...c95-fdsk.mypatch` (2026-12-22) — shell32, explorer: open documents without a Windows program in the desktop's own program (files-to-desktop) — lab reveal2 — IN 11.10-268 (r268, LOCAL test build)
Where ShellExecuteEx() would show "There is no Windows program configured to open this type of file", and for pictures that still
belong to Wine's own Internet Explorer (.png, .jpg, .gif from mshtml.inf: an empty window and the box "DDE failure."), explorer.exe
/neutron-open hands the file to xdg-open. Programs, scripts and launchers are refused by name and by content; types of installed
Windows programs and callers with SEE_MASK_FLAG_NO_UI are unchanged. Pictures no longer go through DDE. Applies after c91. Kill
switch NEUTRON_FILES_TO_DESKTOP=0. Files: shell32 shlexec.c, explorer explorer.c (shell32.dll, explorer.exe, x86_64 + i386).

### `...c98-cxun.mypatch` (2026-12-22) — msvcrt, ucrtbase, vcruntime140_1: C++ unwind records as in Microsoft's runtime (cxx-ms-unwind) — lab lrc1 — IN 11.10-268 (r268, LOCAL test build)
Destructors of a function compiled with /EHs were skipped, and a mutex held there stayed locked, whenever the exception was
caught through another handler than the function's own: Microsoft's vcruntime140.dll (v3) next to Wine's vcruntime140_1.dll (v4),
which is the pair Neutron's prefixes run, and also Wine's own v3 and v4 handlers in both directions. Same code in upstream Wine.
Each Wine handler knew only its own unwind record; Microsoft's (14.29 to 14.51, v3 and v4) mark it with 15 parameters and
0x19930520 in slot 8. Now both Wine handlers write and accept that mark; the v4 continuation addresses move from slots 8/9 to 12/9.
Test build/tests/cxx-unwind: 108 chains x 4 table variants, n=2, equal to Microsoft's DLLs: 268 272 of 864, patched 864 of 864
(Microsoft v3 + Wine v4, and Wine + Wine), switch at 0 272 of 864. The v4 tables are translated by hand from clang's v3 tables.
With Neutron's ucrtbase shim and Microsoft's ucrtbase behind it as well: 136, 432 and 136 of 432 (n=2).
Wine v3 + Microsoft v4 (not a pair Neutron uses): 832 of 864, a rethrow inside a catch block crashes as before the patch.
Wine tests msvcrt, ucrtbase, msvcr70 to msvcr120, msvcrtd, both arches, n=2: 0 failures before and after. No live proof in an Adobe app yet.
Kill switch NEUTRON_CXX_MS_UNWIND=0 (read when each module is loaded). Files: msvcrt/{cppexcept.h,except.c,handler4.c,main.c,msvcrt.h}.
Modules, x86_64 only: crtdll, msvcrt, msvcrtd, msvcr70, msvcr71, msvcr80, msvcr90, msvcr100, msvcr110, msvcr120, ucrtbase,
vcruntime140_1. i386 modules are unchanged (compared section by section).

### `...c99-ldrr.mypatch` (2026-12-22) — ntdll: exceptions find their handler while another thread loads or unloads a DLL (ldr-lookup-retry) — lab lrc1 — IN 11.10-268 (r268, LOCAL test build)
Exception dispatch searches the loader's module tree without a lock; a DLL load or unload rebalances the tree, and a search at
that moment missed a module that is there. The frame was then taken for one without unwind data, the handler was lost and the
process ended: "Unhandled exception", or "call_seh_handlers invalid frame" + "unable to dispatch exception". The writers now
count their changes, and a search that found nothing is repeated if the tree changed. The reader takes no lock.
Test build/tests/ldr-lookup (plain Windows calls, no Adobe): 256 died in 12 of 12 runs of 5 s, 268 in 6 of 6; patched 0 of 32,
0 missed lookups in 169 million walks; without DLL loading 0 misses in either. Switch at 0: 5 of 6 died. No live proof in an Adobe app yet.
Found from a Lightroom Classic 2026 crash with the same two log lines; that this was its cause is likely, not proven.
Kill switch NEUTRON_LDR_LOOKUP_RETRY=0 (read at process start). File: ntdll/loader.c. Modules: ntdll, x86_64 and i386.

### `...d00-sehd.mypatch` (2026-12-22) — ntdll: log the exception when its frames leave the stack (seh-diag) — lab lrc1 — IN 11.10-268 (r268, LOCAL test build)
At "invalid frame" in call_seh_handlers, once per process: exception code, address and parameters as module + offset, registers,
and a second walk over the frames; it says when only the first walk had missed a module. Applies after c99-ldrr. Handled
exceptions log nothing. Test: build/tests/ldr-lookup, mode b.
Kill switch NEUTRON_SEH_DIAG=0 (read at process start). Files: ntdll/{loader.c,ntdll_misc.h,signal_x86_64.c}. Module: ntdll x86_64.

### `...d01-mmid.mypatch` (2026-12-23) — winmm: DRV_QUERYFUNCTIONINSTANCEIDSIZE stores a ULONG (mme-id-size) — lab aud83 — IN 11.10-269 (r269, LOCAL test build)
Premiere Pro 2020 stayed on its splash screen (Neutron#83): its loop over the sound devices keeps the 32-bit size and the loop
counter next to each other, and Wine's 8-byte store set the counter back to 0 in every round. Endless with two or more devices;
winepulse adds a default device, so one real device is enough. Old Wine code (2011), not one of our patches. 64-bit programs only.
Test build/tests/mme-id-size (own program, null devices): 256 and 268 never ended in 18 of 18 runs each, patched 0 of 18, switch at 0: 18 of 18.
MEASURED on Windows with the same program: 4 bytes for every device, 64-bit and 32-bit, and the loop ends.
Not proven: Premiere 2020 itself, which was not available.
Kill switch NEUTRON_WINMM_ID_SIZE=0. File: winmm/waveform.c. Modules: winmm, x86_64 and i386 (i386 unchanged in behavior).

### `...d02-clgl.mypatch` (2026-12-23) — opencl: cl_khr_gl_sharing over host memory copies (cl-gl-sharing) — lab i81c — runtime 271
DaVinci Resolve on an OpenCL GPU stopped at "Loading Fairlight Engine" (Neutron#81): its contexts carry CL_GL_CONTEXT_KHR + CL_WGL_HDC_KHR,
Wine passed the Windows handles to the host, which refuses them. New file pe_gl.c, modelled on pe_d3d11.c: acquire and release copy
through a host buffer, a thread of ours holds a GL context that shares with the application's. No native sharing: NVIDIA's OpenCL refuses
EGL contexts from native programs too. The extension is not listed (a Windows driver lists it); NEUTRON_CL_LIST_GL_SHARING=1 lists it.
Tested on NVIDIA only; not on Intel or AMD, and not from a 32-bit program.
Kill switch NEUTRON_DISABLE_CL_GL_SHARING=1. Files: opencl/{pe_gl.c,pe_wrappers.c,pe_d3d11.c,opencl_private.h,Makefile.in,make_opencl}. Module: opencl.dll, x86_64 and i386.

### `...d03-clev.mypatch` (2026-12-23) — opencl: clSetEventCallback (cl-gl-sharing) — lab i81c — runtime 271
It was a stub that returned CL_INVALID_OPERATION: Resolve's GPU thread ended at its first asynchronous read back, no picture. Now through the
queue and thread of the context messages. Applies after d02-clgl (pe_wrappers.c, make_opencl).
Kill switch NEUTRON_CL_EVENT_CALLBACK=0. Files: opencl/{unix_wrappers.c,unixlib.h,pe_wrappers.c,pe_thunks.c,make_opencl}. Modules: opencl.dll AND opencl.so (ship both), x86_64 and i386.

### `...d04-glsh.mypatch` (2026-12-23) — opengl32: sync objects are shared between contexts that share objects (cl-gl-sharing) — lab i81c — runtime 271
A fence was valid only in the context that made it. Resolve asks for its fences in another one, never got an answer and never used a
texture again: 9.2 GB for one 1080p clip and "Your GPU memory is full", with CUDA on 270 as well. With the patch 1.1 GB (CUDA) and 1.3 GB (OpenCL), steady.
Kill switch NEUTRON_GL_SHARE_SYNCS=0. Files: opengl32/{wgl.c,thunks.c,make_opengl}. Module: opengl32.dll, x86_64 and i386.

### `...d05-crsh.mypatch` (2026-12-23) — kernelbase, ntdll: a crashed process ends, whatever locks its threads hold (crash-exit) — lab crash — branch crash-exit, runtime 271
A program that crashed inside the heap stayed on the screen, frozen, forever (Neutron#82): no debugger was ever started. The crashed
thread started winedbg with HeapAlloc() and CreateProcessW(). With a damaged heap that crashed again and the thread waited for an
event only it could set; with the heap, loader or PEB lock held by another thread it waited for that thread. The debugger is now
started without the heap and without a lock of the process, and the debugger's break-in thread skips the DLL notifications, for which it
needed the heap and the loader lock (winedbg gave up after 10 s without a backtrace). No time limit added. A program's own
unhandled exception filter and debugged programs are unchanged. winedbg's crash dialog is unchanged too: with a display, the process ends
when the dialog is closed. Applies after c99-ldrr and d00-sehd.
Test build/tests/crash-exit (own console programs), hung runs on 270 / patched, n=5 each: damaged heap 5/0, heap lock elsewhere 5/0
and 5/0, loader lock elsewhere 5/0 and 5/0, PEB lock elsewhere 5/0, five threads + heap lock 5/0. Heap or loader lock held by the
crashed thread itself: 10 s without a backtrace, now under 0.3 s with one. 13 other cases: the same before and after.
Still through CreateProcessW(): an AeDebug debugger given by a relative path, or by a name that is not in a system directory.
AeDebug\Auto = 0 (not the default) still shows its question box from the crashed process.
Not measured on Windows. No live proof in an Adobe app yet.
Kill switch NEUTRON_CRASH_EXIT=0 (read at the crash, and by the debugger). Files: kernelbase/debug.c, ntdll/{loader.c,ntdll_misc.h,process.c}.
Modules: kernelbase, ntdll, x86_64 and i386.

### `...d06-plag.mypatch` (2026-12-24) — winepulse: the sound clock keeps up with a slow sound server (pulse-catchup) — lab i82p — runtime 271
pulse_timer_loop() moved the app's clock one period per pass, although a pass takes longer than a period once the server's round trip exceeds
about 5 ms. The clock then ran slow for good; Premiere's playhead jumped back about 200 ms again and again (Neutron#82). Late passes now advance by the
periods really played, the padding is corrected after an underflow, and data goes out when the server asks. Shared mode only.
Premiere, same module off / on: +5 ms 0.83 and 0.92x / 1.000x twice, +8 ms 0.55x / 1.000x. Lab only, no sound hardware.
Kill switch NEUTRON_PULSE_CATCHUP=0. File: winepulse.drv/pulse.c. Module: winepulse.so, x86_64 and i386.

### `...d07-gwtx.mypatch` (2026-12-24) — user32, win32u: GetWindowTextA of a window that does not exist returns no text — lab r272fix — local build only
For window 0 or an invalid handle the call converted its unfilled heap buffer and returned what the memory held before as the window's text. Now it returns
an empty string and 0. GetWindowTextA/W and InternalGetWindowText set ERROR_INVALID_WINDOW_HANDLE, as the length functions did.
Test program, 271 / new: 16 of 48 checks failed / 0, 64-bit and 32-bit. No kill switch. Files: user32/win.c, win32u/window.c. Modules: user32.dll, win32u.so.

### `...d08-cust.mypatch` (2026-12-24) — comdlg32: IFileDialogCustomize::SetControlState changes the control on the screen too — lab r272fix — local build only
The state was set as a window style only, so a disabled button went on looking enabled and a hidden control stayed visible. Now EnableWindow and ShowWindow, also
for radio buttons, menus and visual groups; the controls are laid out again when one is shown or hidden; the focus leaves a disabled control.
Test program, dark and light: 18 of 44 checks failed / 0. The new layout, the group and the focus are inferred, not measured on Windows. No kill switch.
File: comdlg32/itemdlg.c. Module: comdlg32.dll.

### `...d09-wpos.mypatch` (2026-12-24) — winmm: waveOutGetPosition gives what has been played — lab r272fix — local build only
The position counted the frames handed to the audio engine, up to 100 ms more than had been played, and the count in bytes stopped at 2^31. Now it follows the
engine's clock and wraps at 32 bits. What the sound server and the hardware still hold is not taken off.
Test program, 271 / new: up to 114 ms / 14 ms ahead, 20 of 82 checks failed / 0. Silent private sound server only, no real app.
Kill switch NEUTRON_WINMM_PLAYED_POSITION=0. File: winmm/waveform.c. Module: winmm.dll.

### `...d10-cpark.mypatch` (2026-12-24) — winewayland: a client surface outside a window is parked, never without a Wayland role (client-park) — lab r272g — runtime 272
A Vulkan FIFO present to a window that was not shown yet crashed the whole GNOME 48 session: the client surface had no role, and Mesa (24.3 and later)
gives such a present a target time (commit-timing-v1). Hidden or moved to another parent while presenting, the program was ended on
GNOME 48 and 51 ("Commit already has timestamp"). A client surface outside a toplevel is now a desync subsurface of one never shown
wl_surface per process (neutron_park_subsurface; wl_subsurface stays NULL, so "is it in a window" answers as before).
That surface has a 1x1 transparent buffer. Without it KWin 6.8.4 lost a surface that got its first picture while parked and then moved into a shown
window: not drawn, vkWaitForPresentKHR never returned, Illustrator 2026 hung making a document (cause inside KWin inferred, source not read).
Nested desktops, software Vulkan, 271 / patched / switch off: GNOME 48.7 session lost 9 of 9 / 0 of 9 / 9 of 9; hide and show, reparent on 48.7
and 51: program ended every time / never / every time. KWin, sway: same rates and pictures as 271.
Not covered, the same on 271: FIFO presents to a hidden window block forever without fifo-v1 (sway); on GNOME a window that presented faster than the
refresh rate while hidden stays still after it is shown until Mesa's target times are reached.
With the buffer, NVIDIA: Illustrator 2026 new document 5 of 5 on KWin, present-wait across the move finished 3 of 3 on KWin, 3 of 3 on GNOME 48.7 and 51.
Not tested: AMD, Intel, Illustrator on GNOME, other compositors, the i386 module.
Test build/tests/client-park (vkt.c Vulkan and glt.c OpenGL Windows programs, ct.c and move.c native clients).
Kill switch NEUTRON_CLIENT_PARK=0. Files: winewayland.drv/{wayland_surface.c,waylanddrv.h}. Module: winewayland.so, x86_64 and i386.

### `...d11-hpace.mypatch` (2026-12-24) — win32u: vsynced Vulkan presents to a hidden window run at the display's speed (hidden-pace) — lab r272g — runtime 272
A window that kept presenting FIFO while hidden stood still after it was shown on GNOME (Mesa's target times had run ahead of the clock); Direct3D 11
programs with Present(1) hung. While a window is hidden, or inside a hidden or minimized one, the host now gets MAILBOX or IMMEDIATE per present
(VK_EXT_swapchain_maintenance1, turned on by us when the program did not), and vkAcquireNextImage* hands out images at the refresh rate, at most 60 per second.
Back to FIFO with the first present after the window is shown. Pacing alone was not enough: 4 of 10 runs of shown / hidden / shown still stood still.
Nested desktops, software Vulkan, 271 / patched: GNOME 48.7 and 51 lost or still / right picture, first new frame on screen after 9 to 41 ms;
KWin hidden 22 to 29 per second / 58 to 61, sixth new image after 77 to 149 ms / 33 to 52 ms. No graphics card driver or real application tested yet.
Not covered: hidden after being shown without fifo-v1 (sway) still blocks; minimizing on GNOME ended a FIFO program until d12; OpenGL.
Test build/tests/client-park (vkt.c Vulkan, dxt.c Direct3D 11; both run on Windows; selfstack.c prints the stack of a hanging glt).
Kill switch NEUTRON_HIDDEN_PACE=0. File: win32u/vulkan.c. Module: win32u.so, x86_64 and i386.

### `...d12-fresh.mypatch` (2026-12-24) — winewayland: a window with a GPU picture that is shown again gets a new wl_surface (fresh-surface) — lab r272g — runtime 272
A FIFO program that minimized and restored its window, or hid and showed it, was ended on GNOME 48.7 and 51 ("wl_surface already has a buffer
committed"; 256 and 271 too). The commit that takes the buffer away waited in Mutter's queue behind commits that carry the GPU subsurface, and
get_xdg_surface came before it was active. xdg-shell forbids that and no event tells when it is active, so a wl_surface that ever had a subsurface is
replaced before the next role; client surfaces and owned subsurfaces move over. Same for every compositor; windows without a subsurface unchanged.
Three rounds of minimize / hide and show, rectangles and picture compared, 90 runs each: KWin 90, GNOME 48.7 and 51 89 each (two single misses,
see the patch), no protocol error. sway: a hidden FIFO program still hangs, the same 11 of 30 cases as in 271. No graphics card or real application tested.
Test build/tests/client-park (vkt.c mode mm; hideext.c hides Vulkan extensions, for d11).
Kill switch NEUTRON_FRESH_SURFACE=0. Files: waylanddrv.h, wayland_surface.c, window.c. Module: winewayland.so, x86_64 and i386.

### `...d13-unmin.mypatch` (2026-12-24) — winewayland: a program that restores its own window gets it back when the desktop turns the activation down (unminimize-check) — lab r272g — runtime 272
Off KDE a program's own restore asks for an activation. Mutter turns it down when no window of the program has the focus, so after one click or key
the window stayed away (271 too). Two roundtrips after activate the driver looks: still minimized, then the window is mapped again, as without a token.
The desktop then places it itself. GNOME 48.7 and 51: 2 of 2 each back; activation accepted: nothing mapped again, 2 of 2 each. Follow-up to c81 (2).
Kill switch NEUTRON_UNMINIMIZE_CHECK=0. Needs d12. File: window.c. Module: winewayland.so, x86_64 and i386.

### `...d14-glat.mypatch` (2026-12-24) — opengl32: keep the whole attribute list of a context — lab pr25disp — not built yet
The saved list ended at the first 0, also a value, so a context made again after wglShareLists lost its compatibility profile and glBegin drew nothing (black
Premiere monitors on Adobe's OpenGL display without CUDA). Now it is copied in name and value pairs. Small program and Premiere 2025: missing 2 of 2, there 2 of 2.
64-bit only; no AMD or Intel card. Mesa without it: MESA_GL_VERSION_OVERRIDE=4.6COMPAT. No kill switch. File: opengl32/unix_wgl.c. Module: opengl32.so.

### `...d15-mwait.mypatch` (2026-12-25) — winewayland: a GPU panel that moves to another window waits until the old one was drawn without it (move-wait) — lab mv273 — for runtime 273, not built into a release yet
Moving a GPU panel between windows (dock, undock) could end the whole GNOME session (Mutter 48.7 and 51 use a freed actor when a subsurface goes from
one toplevel to another at once; seen with 256 and 272), and the panel could be drawn in the window it had left. The client surface now stays parked until a
frame callback of the old toplevel, or, when that is hidden or gone, of the new one; at most 150 ms (NEUTRON_MOVE_WAIT_MS). The event thread finishes the
move, nobody blocks; presents are paced meanwhile. Only on Mutter.
Nested desktops, software Vulkan, with / without the wait: GNOME 51 240 runs, 0 with use after free, 0 sessions lost / 180 runs, 164 and 18;
GNOME 48.7 180 runs, 0 and 0 / 120 runs, 120 and 0. Panel missing 1 frame per move (1 to 3 when the old window goes at once).
Not tested: graphics card, real applications, Hyprland, niri. Not covered: owned windows (subsurfaces themselves) that move to another toplevel.
**struct client_surface (include/wine/gdi_driver.h) grew: needs a full build, every driver and win32u together.** Needs d10, d11.
Known and older (256, 271, 272; not touched): on KWin a panel moved out of a window that was hidden first stays invisible until its new window is shown again. Fixed by d18-hmove.
Tests build/tests/client-park (vkt.c modes swap to moveidle and hideback, glt.c swap). Kill switch NEUTRON_MOVE_WAIT=0.
Files: winewayland.drv/{waylanddrv.h,waylanddrv_main.c,window.c,wayland_surface.c}, win32u/vulkan.c, include/wine/gdi_driver.h. Modules: winewayland.so, win32u.so, x86_64 and i386.

### `...d18-hmove.mypatch` (2026-12-25) — winewayland: a GPU panel that leaves a hidden window is drawn in the next one on KWin (hidden-move) — lab mv273 — for runtime 273, not built into a release yet
On KDE a panel stayed empty when a program hid the floating window first and then put the panel into another window, until that window was minimized
or hidden and shown again; OpenGL with vsync hung (256, 271, 272). KWin 6.8.4 looks whether a surface is shown only when its buffer or its parent's
comes or goes, not when it gets another parent (measured with heal.c, source not read). A client surface that leaves a hidden toplevel now goes for a
moment under a surface of its own that gets its pixel after it. The common parking surface is not touched. On every compositor; nothing new for a
move between two windows on screen.
Nested KWin, software Vulkan, with / without: six kinds FIFO 5 of 5 / 0 of 3 each, second thread 6 of 6 / 0 of 6, OpenGL 64 and 32 bit 4 of 4 / 0 of 4.
With d15 on: 25 kinds x2 right on KWin, GNOME 48.7, GNOME 51; GNOME 51 120 runs, 0 with use after free, 0 sessions lost.
Not tested: graphics card, real applications, Hyprland, niri. Needs d10, d15.
Known and older, not covered: glt.c hidemove can hang in SwapBuffers on GNOME (24 runs: 272 15, d15 + d18 8): a panel in a new window whose first configure
the same thread still has to answer.
Tests build/tests/client-park (vkt.c hiderev, hidetwice, hideown, twopan, fourpan, hidethr; glt.c hidemove; heal.c). Kill switch NEUTRON_HIDDEN_MOVE=0.
Files: winewayland.drv/wayland_surface.c. Modules: winewayland.so, x86_64 and i386.

### `...d19-dpost.mypatch` (2026-12-25) — server: a message is not queued for a window that has just been destroyed (dead-post) — for runtime 273
PostMessage from another thread could queue a message for a window destroyed a moment before. One of Wine's own messages then hung the thread that
owned the window: PeekMessage(PM_NOREMOVE) found it and could never remove it. Premiere Pro 2026 stopped taking clicks this way after being minimized
during playback (272 once in 126, 273 once in 52; read from the live process). Same code upstream, not a Neutron change. The server now refuses the
message with ERROR_INVALID_WINDOW_HANDLE, as on Windows.
Test build/tests/dead-post/deadpost.c: hung 2 of 2 / 0 of 2 with the change. No switch.
Files: server/queue.c. Modules: wineserver.

### `...d20-dragr.mypatch` (2026-12-25) — winewayland: a drag ends when the button goes up, also when the window it began on is hidden (hold-to-release) — lab mv273 — for the runtime after 273, not built into a release yet
GNOME 51: a floating Premiere panel dragged by its tab into the main window stayed in the drag until one more click (273 5 of 5, 272 3 of 3). Mutter 51 moves the pointer
focus between the surfaces of one client while a button is down, so wl_pointer.leave comes in the middle of the drag; hidden-grab-hold (187) took it for the end of the grab and
took the role of the pressed surface away; after that Mutter 51 sends no motion and no release until the next press (measured with hidegrab.c, source not read). The empty input
region is not the cause.
The hold now belongs to the window the first button went down on (wayland_pointer.grab_hwnd) and lasts until the last button is up. Shown again before that, the window keeps its
role. A subsurface with a GPU child or an owned popup is held too, without a buffer; that ends the frozen position of such a drag on KWin (left open in 187).
Nested desktops, dragrel.c, this / 273 / switch off: GNOME 51 lost 0 of 35 / 35 of 35 / 35 of 35; KWin frozen position 0 of 10 / 10 of 10 / 10 of 10; GNOME 48.7 and sway no
difference. DoDragDrop from a panel that is hidden at its start and a popup that hides itself at the press work on GNOME 51 now too.
Not covered: a toplevel or a destroyed window under the button; a release inside GNOME's overview. Not tested: graphics card, real applications, Hyprland, niri, a pen.
Tests build/tests/drag-release (dragrel.c, dragmore.c, hidegrab.c). Needs 187. Kill switch NEUTRON_PTR_HOLD_TO_RELEASE=0 (187's own switch NEUTRON_PTR_HIDDEN_GRAB=0 turns both off).
Files: winewayland.drv/{waylanddrv.h,wayland_pointer.c,wayland_surface.c,window.c}. Modules: winewayland.so, x86_64 and i386.

### `...d21-spawn.mypatch` (2026-12-25) — ntdll: a process is started without copying the caller's page tables (spawn-vfork) — lab wz274 — for runtime 274, not built into a release yet
Contributed by Willian Zanella (willzmkv), pull request 28, with our changes. fork() copied the page tables of the whole program twice per start and
stalled every thread that wrote to memory meanwhile; Premiere Pro 2027 starts CCLibrary.exe twice about every 26 s and playback stopped for half a
second each time (contributor's measurement). Both children now share the caller's memory until the loader runs, as in posix_spawn().
Our changes: build_argv() releases its work buffer (it now runs in the caller, which lost 0.6 KB per start, 63 KB with a 30,000-character command line);
the loader's environment is built in the caller, not on the child's 256 KB stack (with 70,000 Unix variables no program started, 3 of 3).
Lab, no card, 273 / this: CreateProcess with 8 GB in use 276-375 / 2.4-3.7 ms, longest pause of another thread 94-128 / 0.1-0.7 ms; 2 GB 70-88 / 2.3-2.8 ms.
800 checks of arguments, environment, directory, pipes, handle, exit code from 8 threads, 64-bit and 32-bit: 0 failed. Wine's process, console, heap,
loader tests: no more failures than 273. Not covered: fork_and_exec(), __wine_unix_spawnvp(). Not tested: Premiere, a graphics driver in the process.
Tests build/tests/spawn-vfork. Kill switch NEUTRON_SPAWN_VFORK=0.
Files: ntdll/unix/{loader.c,process.c,unix_private.h}. Modules: ntdll.so, x86_64 and i386.

### `...d22-hfree.mypatch` (2026-12-25) — ntdll: the search for a free heap block does not walk a long list to its end (heap-free-walk) — lab wz274 — for runtime 274, not built into a release yet
Contributed by Willian Zanella (willzmkv), pull request 29; our change is the switch. In a fragmented heap the first free list holds thousands of blocks that
are too small; 59 % of the main thread's samples in Premiere Pro 2027 were in that loop, 0.12 % after (contributor's measurement). After 16 rejected blocks the
search goes on with the larger lists, and finishes the first one before the heap grows.
Lab, no card, median of an allocation 273 / this: 1,000 small blocks 8.0 / 1.4 us, 5,000 63 / 1.4, 20,000 379 / 1.4, none 1.4 / 1.4. Peak memory in random work,
one thread: at most 0.7 % above 273; with a limit of 4 up to 2.6 %. Contents, HeapValidate, HeapWalk: 0 errors, 64-bit and 32-bit.
Not tested: Premiere or another real application with this build.
Tests build/tests/heap-long-list. Kill switch NEUTRON_HEAP_FREE_WALK=0 (another number = that limit).
Files: ntdll/heap.c. Modules: ntdll.dll, x86_64 and i386.

### `...d23-clshr.mypatch` + `external/patches/dxvk/0017-neutron-linear-share.patch` (2026-12-26) — opencl + d3d11: D3D11 objects reach ROCm without going through host memory (OFF by default) — for runtime 275, not built into a release yet
Contributed by Willian Zanella (willzmkv), pull requests 32 and 31, unchanged except for the patch's file name. AMD only: DXVK copies the D3D11 resource
on the GPU into a linear buffer in exportable Vulkan memory, ROCr maps that buffer, and an HSA copy moves it to or from the shared OpenCL object. A copy that
fails, or is not done after 5 seconds, puts the object back on the copies through host memory. 0017 also takes the allocator's lock around DXVK's allocation
pool in importBufferResource() and importImageResource(); that part is active for everyone.
Contributor's measurements (RX 7700 XT / 7800 XT): acquire + release of a 4K RGBA8 texture 12.3 -> 2.9 ms; 84 forced failures all fell back with the right contents;
Premiere Pro 2027 played one project for about 12 minutes without a problem, with the ROCm fix from ROCm/rocm-systems#19207 and iommu=pt.
Our lab, first version, no AMD card (stand-ins for OpenCL and HSA): right contents in 12 of 12 kinds; without the lock 5 of 6 runs with 2,400 imports from 4 threads were wrong, with it 0 of 6.
32-bit apps never use it (their d3d11 has no 0017). Not tested by us: a real AMD card.
Switch NEUTRON_CL_D3D11_LINEAR_SHARE=1 (off when unset).
Files: opencl/{make_opencl,pe_d3d11.c,unix_private.h,unix_thunks.c,unix_wrappers.c,unixlib.h}; dxvk src/d3d11, src/dxvk/dxvk_memory.cpp. Modules: opencl.dll, opencl.so, d3d11.dll (64-bit DXVK).

### `...d24-d3dgl.mypatch` + `external/patches/dxvk-stock/0007-neutron-d3d9-create-no-throw.patch` (2026-12-26) — ntdll + d3d9/d3d8: Direct3D programs on a machine without Vulkan — for a later runtime, not built into a release yet
A 32-bit Direct3D 9 program ended when it showed a layout, on a GPU without a Vulkan driver and without a 32-bit libvulkan.so.1. Cause: DXVK's
Direct3DCreate9 let a C++ exception leave a C entry point. d24: with `NEUTRON_D3D_FALLBACK=1` (the CLI sets it for programs, never for the Adobe apps) a
process without a Vulkan 1.3 device gets Wine's own d3d8, d3d9, d3d10core, d3d11 and dxgi (OpenGL). 0007: without a usable device Direct3DCreate9
answers NULL (kill switch `NEUTRON_D3D9_CREATE_CATCH=0`). Needs the CLI commit "programs: Direct3D without Vulkan". Tested without a graphics card only.

### `...d25-xread.mypatch` (2026-12-26) — winex11 + dcomp: WebView2 pages and CEP panels show on X11 (x11-dcomp-reader) — lab x11rd — for a runtime after 275, not built into a release yet
On X11 a WebView2 page was an empty area and its drop-down lists black boxes: dcomp hands the frames of a browser process over in shared memory, and only winewayland.drv
had the thread that draws them. winex11.drv has its own one now (neutron_dcomp.c), in every process. It sleeps on an event until dcomp has a frame; winewayland's reader is untouched.
The list of windows (64 places) is reused on X11 when it is full; before, the 63rd drop-down list of a session was black. Wayland still has that limit.
Lab, no card, Xwayland + Muffin: 47 of 47 checks at 100 % (5 runs) and 46 of 46 at 200 % (4 runs), 27 wrong without; a stand-in for a CEP panel right in 7 of 7, white without.
CPU of the program: still page 0.1 -> 0.3 % of a core, 60 frames a second 0.1 -> 3.8 % (Wayland 3.6 %). Wayland: the same checks and numbers.
Not tested: a real Adobe panel, a real graphics card, other window managers.
Tests build/tests/x11-dcomp-reader. Kill switch NEUTRON_X11_DCOMP_READER=0.
Files: dcomp/device.c; winex11.drv/{Makefile.in,dllmain.c,neutron_dcomp.c}. Modules: dcomp.dll, winex11.drv, x86_64 and i386.

### `...d26-xgred.mypatch` (2026-12-26) — win32u + winex11: a child window that presents keeps its last frame on X11 (x11-gpu-child-redraw) — lab x11rd — for a runtime after 275, not built into a release yet
A child window that drew one Direct3D frame was black after minimize and restore, and a closed window that had covered it stayed visible, until its next frame. winex11 now copies the
last frame again when a window in the top-level window is shown, hidden, moved or restacked, and after an Expose event. Lab, no card: right in every step, 3 of 3; 275 wrong 2 of 2.
Not covered: a swap chain in another process's top-level window. Not tested: a real graphics card, a real program.
win32u.so, winex11.so and winewayland.so must come from the same build (struct client_surface_funcs has one more member; winewayland's code is unchanged).
Tests build/tests/x11-dcomp-reader/gpuc.c. Kill switch NEUTRON_X11_GPU_REDRAW=0.
Files: win32u/window.c; winex11.drv/{event.c,init.c}; include/wine/gdi_driver.h. Modules: win32u.so, winex11.so, winewayland.so, x86_64 and i386.

### `...d27-wvpop.mypatch` (2026-12-26) — winewayland: a popup of another process's window does not take the keyboard and stands where the program put it (foreign-popup) — lab wvdrop — for runtime 276, not built into a release yet
Every dropdown of a WebView2 page inside a program's window closed the moment it opened (mouse, Space, Alt+Down; KWin and GNOME 51), and so did the page's context menu, date
picker and suggestions. The popups belong to the browser process and are owned by the program's window. A Wayland parent has to be on the same connection, so the driver made them
xdg_toplevels; the compositor gave them the keyboard, the program was deactivated, the page got blur and the browser closed them.
An unmanaged popup with a visible owner in another process is now a layer surface at its Win32 position without keyboard interactivity (wlr-layer-shell, tray-popup-layer's code).
Mutter has none: there it stays a toplevel, the owner keeps the foreground, and keys go to the foreground window. Decided by style, show command and owner.
Nested desktops, this / 275: page popups, 33 checks: KWin 100 % 0 bad in 3 / 25 in 2; 200 % 0 in 3 / 25 in 1; GNOME 51 2, 1, 1 (test expects the place) / 25 in 2. Switch off: 25.
Win32 popups from another process, 39 checks, KWin 0 in 2, 32-bit 0 / 12 in 2. Wine's user32 win, input, combo and comctl32 tooltips: no new failure.
Not covered: on GNOME the popup stands in the middle of the screen; hidden while another program is active; the suggestion list's transparent margin is black. Not tested: graphics card,
real applications, sway, Hyprland, niri, two screens, WebView2 in a 32-bit program.
Tests build/tests/foreign-popup. Needs tray-popup-layer. Kill switch NEUTRON_FOREIGN_POPUP=0.
Files: winewayland.drv/{waylanddrv.h,wayland_keyboard.c,wayland_surface.c,window.c}. Modules: winewayland.so, x86_64 and i386.

### `...d28-wvreg.mypatch` (2026-12-26) — dcomp + winewayland: a page's 64th drop-down list is not black, and closed lists give their memory back (dcomp-registry-reuse) — lab wvdrop — for runtime 276, not built into a release yet
dcomp's list of windows whose frames another process shows has 64 places, never given back on Wayland; every list, menu and tooltip of a page is a new window. winewayland's
reader kept a 72 MB view for each of them for good: a 32-bit process had no address space left after 51, and a window with a reused handle showed the older window's last frame.
A new window now takes the place of one that is gone (as d25 does on X11), and the reader closes the view and section of a window that no longer exists.
80 lists one after the other, this / without: KWin all right in 4 runs / black from the 64th in 2 (switch off: 1); GNOME 51 right in 1. Views at the 80th: browser 1 / 63, GPU process 5 / 66.
Not covered: 64 windows with frames at the same time (now a line in the log). Not tested: real applications, a graphics card, a 32-bit browser.
Tests build/tests/dcomp-registry. Needs d25. Kill switch NEUTRON_DCOMP_REGISTRY_REUSE=0.
Files: dcomp/device.c, winewayland.drv/dllmain.c. Modules: dcomp.dll, winewayland.drv, x86_64 and i386.

### `...d29-wvalp.mypatch` (2026-12-26) — dcomp + winewayland: what is transparent in a page's popup shows what is behind it (dcomp-popup-alpha) — lab wvdrop — for runtime 276, not built into a release yet
The suggestion list of a page's text field had a black strip at its top and a black border: the frame has alpha, the Wayland buffer of the window had none. A popup without a
frame that has WS_EX_NOREDIRECTIONBITMAP, and whose swap chain was made with premultiplied alpha, is now composited with its pixels' alpha (flag of dwm-alpha), as on Windows.
The program's window and the page in it stay opaque. Drop-down list, context menu, date picker and tooltip have no transparent pixels: unchanged.
Black rows, this / without / switch off: GNOME 51 0 / 8 / 8, KWin 100 % 0 / 8 / 8, KWin 200 % 0 / 17 / 17 (2, 2 and 1 runs each). Not covered: a popup a program composes in its own process.
Not tested: real applications, a graphics card. Needs d28. Kill switch NEUTRON_DCOMP_POPUP_ALPHA=0.
Files: dcomp/device.c, winewayland.drv/dllmain.c. Modules: dcomp.dll, winewayland.drv, x86_64 and i386.

### `...d30-syscl.mypatch` (2026-12-26) — win32u: a program can have Windows' own system colors in a prefix with another palette (app-system-colors) — lab wvdrop — for runtime 276, not built into a release yet
Text in form fields without a color of their own was 224 224 224 on white in WebView2 pages: Chromium passes GetSysColor(WindowText) on as FieldText and paints the field itself, white. On
Windows the dark mode never changes GetSysColor. HKCU\Software\Wine\AppDefaults\<program.exe>, "SystemColors"="default" gives that program win32u's built-in table (Windows' defaults).
**Needs the CLI part** (branch wvcol-cli, "browser system colors"), which writes the value for msedgewebview2.exe; without it nothing changes.
Unstyled select lists and date pickers in WebView2 turn from dark to white, as on Windows. Adobe's panels (CEPHtmlEngine.exe) are left out: they would change visibly too (inferred).
Lab: black in 3 runs on GNOME 51 and 1 on KWin at 200 % / pale on 275 and with the switch off. Not tested: real applications.
Kill switch NEUTRON_APP_SYSTEM_COLORS=0. Files: win32u/sysparams.c. Modules: win32u.so, x86_64 and i386.

### `...d31-hostp.mypatch` (2026-12-26) — winewayland: a popup of a page engine that has no owner, or a sizing frame, is still a popup of the program's window (hosted-popup) — lab wvdrop — for the runtime after 276 e9bb3e3
In a CEP panel (Chrome 99 windows of another process in the program's window) every dropdown closed as it opened, the tooltip never appeared and Escape did not close the context menu.
d27 asks for an owner in another process and for no sizing frame; the engine's list and tooltip have no owner, its menu a hidden one of its own, and the list has WS_THICKFRAME.
The popup now belongs to the top-level window its thread works in: the root of its owner if that is embedded, else of the thread's capture, focus or active window. Only when that is a
visible window of ANOTHER process it is a foreign popup, and only then a captionless WS_EX_NOACTIVATE popup with a sizing frame is not managed. A program's own panels never match.
Nested KWin, no card, Premiere 2027 with a test panel: 276 wrong in 2 runs, this right in 3, switch off wrong. Tests build/tests/hosted-popup: 276 9 of 12 wrong / 0, 2 runs each; 32-bit 0.
WebView2 popups 33/33, reader 47/47, 80 lists, foreign-popup 39/39, twice each.
Not covered: the tooltip is an empty dark box (painted with GDI by another process, which reaches no Wayland surface); on GNOME popups stay in the middle of the screen
(stand-in 11 of 12 wrong / 3, the place; Premiere's panel the same as before).
Not tested: a graphics card, a commercial panel. Needs d27. Applies before or after d32. Kill switch NEUTRON_HOSTED_POPUP=0.
Files: winewayland.drv/window.c. Modules: winewayland.so, x86_64 and i386.

### `...d33-x11hp.mypatch` (2026-12-26) — winex11: the dropdown of a page engine in another process's window is on top, not behind the program (hosted-popup-x11) — lab wvdrop — for the runtime after 276 e9bb3e3
The same list was open and took the keys on X11, but lay below the program: with a sizing frame it went to the window manager as a window without focus, and Muffin puts it below the focused one.
It is now override-redirect under the same condition as in d31. Nested Xwayland with Muffin, no card: Premiere's test panel 276 wrong in 2 runs / right in 2, switch off wrong; stand-in 2 / 2.
Not tested: a graphics card, a commercial panel, other window managers. Kill switch NEUTRON_HOSTED_POPUP=0 (one for both).
Files: winex11.drv/window.c. Modules: winex11.so, x86_64 and i386.
### `...d32-maxrq.mypatch` (2026-12-26) — winewayland: a window that is un-maximized and maximized again at once stays maximized (max-request) — lab pr25 — on top of 276, not built into a release yet
Premiere Pro restores a window that was closed maximized with SetWindowPlacement SW_SHOWNORMAL and SW_SHOWMAXIMIZED, one right after the other. winewayland compared with the last ACKED configure, still
"maximized", so it sent unset_maximized and never set_maximized: the window opened normal, about 29 logical pixels too low, and was saved like that. On Windows the last call counts.
Now the state (maximized, fullscreen) is what the last request asked for until the compositor has answered it; a contradicting configure sent before the compositor saw the request is not applied.
**A place that was already saved as "not maximized" stays so** until the user maximizes the window once: that is the program's own setting, as on Windows.
Same calls in a small program, maximized with this / without: KWin 175 % 6 of 6 / 0 of 6, 100 % 3 of 3 / 0 of 3, GNOME 5 of 5 / 0 of 5. 31 steps in quick succession, wrong with this / 276: KWin 0 / 7, GNOME 0 / 8
(beside 7 that are the same in both). sway: unchanged. user32 win tests: no new failures. Tests build/tests/max-request. Not tested: the real program, a graphics card.
Kill switch NEUTRON_MAX_REQUEST=0. Files: winewayland.drv/{window.c,wayland_surface.c,waylanddrv.h}. Modules: winewayland.so, x86_64 and i386.
### `...d38-unlnk.mypatch` (2026-12-27) — server: FindWindowEx from a window that is being created or destroyed no longer stops the whole prefix (unlinked-sibling) — for the runtime after 276
wineserver looped for ever at 100 % of one core; only kill -9 ended it. A window that is not linked yet (or any more) now has no next sibling. In upstream Wine too.
276 hangs in 4 of 4 runs, this right in 2 of 2, no screen, no card. Tests build/tests/unlinked-sibling. Files: server/window.c. Module: wineserver.
### `...d34-whlwn.mypatch` (2026-12-27) — win32u, winewayland: a window larger than the desktop is drawn in full, not stretched from the part on the desktop (whole-window-surface) — lab psbar — on top of 276 + d31..d33, not built into a release yet
Photoshop 2026, un-maximized to a window larger than the monitor: a second scroll bar stayed beside the real one. win32u cuts the surface of a window that is wider or higher than the
virtual screen to the part on the screen; winewayland showed that part over the whole window, so all GDI content was stretched (2.8 % / 5.7 % in the lab) beside a GPU canvas that was right.
Any program with a window wider or higher than the desktop is concerned; smaller windows were never cut. Windows gives a window a surface of its full size; so does winewayland now, within bounds (else as before): 16384 pixels a side,
8192 x 8192 pixels in all, and not for a window wholly off the desktop (without the bounds a 16000x16000 helper window there took 3.9 GB and a second to create).
Nested KWin, no card: 100 pixel grid 102.4 / 104.8 in 276 and with the switch off, 100 with this, at 100 % and 175 %. Photoshop with its GPU canvas on software Vulkan, 3 sessions each: one bar / two.
user32 win tests: same failures as 276. Tests build/tests/whole-window-surface. Two monitors (KWin 100/100, 100/175 %, GNOME 100 %), layered/shaped/popup windows, 32-bit: right; winex11 unchanged. Not tested: a graphics card. Kill switch NEUTRON_WHOLE_WINDOW_SURFACE=0.
Files: include/wine/gdi_driver.h, win32u/window.c, winewayland.drv/waylanddrv_main.c. Modules: win32u.so, winewayland.so (one build, with winex11.so), x86_64 and i386.
### `...d36-cropd.mypatch` (2026-12-27) — winewayland: a large window is not squeezed after an un-maximize (crop-dest) — lab d34chk — on top of 276 + d34, not built into a release yet
A 2600x900 or 4200x1100 window un-maximized on a smaller monitor was shown 79 or 49 pixels wide for 100 until its next paint, the mouse beside the picture: the viewport destination was still limited
to the maximized buffer while the source was already the new one's. In 276 for windows up to the desktop's size, with d34 for larger ones too. KWin at 100 % and 175 % 3 of 3 right (before 0 of 3), GNOME 2 of 2 (0 of 2).
Not tested: a graphics card. Kill switch NEUTRON_CROP_DEST=0. Files: winewayland.drv/wayland_surface.c. Modules: winewayland.so, x86_64 and i386.
### `...d37-fullr.mypatch` (2026-12-27) — winewayland: a window the compositor put into full screen gets its old size back (full-restore) — lab d34chk — on top of 276, not built into a release yet
KWin's or GNOME's own full screen on a normal window and out again left it at the monitor's size, and notepad saved that. The normal placement is now kept and given back as for maximize and tiles.
A program's own full screen, and a window the program sized meanwhile, are left alone. KWin 100 % 6 of 6, 175 % 6 of 6, GNOME 3 of 3, notepad 2 of 2; 276: 0 in each. A size saved wrongly before stays until the user changes it.
Not tested: a graphics card, the real shortcut key. Kill switch NEUTRON_FULL_RESTORE=0. Files: winewayland.drv/{window.c,waylanddrv.h}. Modules: winewayland.so, x86_64 and i386.
### `...d35-fogdi.mypatch` (2026-12-27) — win32u, winewayland: what a process draws with GDI into a window of another process appears (foreign-gdi) — lab xgdi — on top of 276 + d31..d33, not built into a release yet
On Wayland such drawing "succeeded" and nothing was to be seen: the window's picture is memory of the process that owns it. Seen as an empty dark box in place of tooltips in CEP panels.
The owner now moves that memory into a section the first time another process asks, and both draw into the same pixels; the thread that shows composition frames does the owner's part, not the window thread.
Windows nobody else draws into are as before. winex11 does not use it. **struct window_surface has a new member: win32u, winewayland.drv and winex11.drv must come from ONE build.**
Nested KWin, no card: two-process test, 11 places on the screen, wrong with this 0 in 16 runs (64 and 32 bit, all four pairs) / 276 7 in 3; Premiere 2027's test panel: tooltip with text in 6 runs / empty in 3 of 276.
**Does not bring up WebView2 without Vulkan**: that needs CreateSwapChainForComposition in Wine's own dxgi. Not covered: UpdateLayeredWindow windows. Not tested: a graphics card, GNOME, sway, a commercial panel.
Tests build/tests/foreign-gdi. Kill switch NEUTRON_FOREIGN_GDI=0. Files: win32u/{dce.c,gdiobj.c,sysparams.c,win32u_private.h}, winewayland.drv/dllmain.c, include/{ntuser.h,wine/gdi_driver.h}.
Modules: win32u.so, winewayland.so, winewayland.drv, winex11.so, x86_64 and i386.
### `...d39-rbout.mypatch` (2026-12-27) — winewayland: Win32 gets the right monitor for a window that lies across two (readback-output) — lab mon2 — in 11.10-277
GNOME and other desktops that are not KDE: a window across both monitors was one monitor's width too far right for Win32, the mouse beside the picture; the second monitor's maximize area was stored wrong, after which a
maximize there passed for a tile and SW_RESTORE did nothing. The popup probe's answer names no monitor and the entered outputs are a frame old; now the layout and a probe on the window's other part decide. Areas are stored in a new file (.neutron-popup-area-2).
Nested Mutter 51, no card: un-maximize at places all over both monitors right in 64 of 64 (277 20 of 30), maximize and SW_RESTORE 3 of 3 (277 0 of 6). Tiles, full screen, notepad, one monitor: as with 277. KWin does not use this path.
Not tested: a graphics card, monitors above each other or with different scales on GNOME, sway, Hyprland. Test build/tests/two-monitor-place. Kill switch NEUTRON_READBACK_OUTPUT=0. Files: winewayland.drv/{window.c,wayland_surface.c,waylanddrv.h}. Modules: winewayland.so, x86_64 and i386.
### `...d40-ackfs.mypatch` (2026-12-27) — winewayland: a borderless full-screen window that the program moves goes there at once (ack-unfull) — lab mon2 — in 11.10-277
It stayed full screen at the old place until its next paint: the compositor's answer to unset_fullscreen was acked only with new content, though none was due. Nested KWin 9 of 9 at once, without it 0 of 5.
Not tested: a graphics card, a real program. Kill switch NEUTRON_ACK_UNFULL=0. Files: winewayland.drv/window.c. Modules: winewayland.so, x86_64 and i386.
### `...d41-rfram.mypatch` (2026-12-27) — winewayland: a window larger than its monitor gets its own frame back after an un-maximize (restore-frame) — lab mon2 — in 11.10-277
The crop was asked for while the window still counted as maximized and became the frame of the restored window: 2000x1100 was 1992x1068 or 1920x1080 for the compositor until its next paint. It is asked for again after the ack.
Nested Mutter 15 of 15, switch off wrong in 2 of 2; KWin as with 277. Not tested: a graphics card. Kill switch NEUTRON_RESTORE_FRAME=0. Files: winewayland.drv/wayland_surface.c. Modules: winewayland.so, x86_64 and i386.

### `...d42-fgdre.mypatch` (2026-12-27) — win32u: a DC held on a window of another process draws again after the window was hidden and shown (foreign-gdi) — lab chk277 — in 11.10-277
A process that keeps one DC of another process's window drew into nothing for good after the owner hid and showed the window. update_dc now looks for the surface again, at most once in 100 ms for each DC and only while the program draws.
Also: a window destroyed while the DC is held no longer costs one server request for every GDI call; the pause after an owner that does not answer no longer fails when the stored time lies 1 ms ahead, and grows 1, 2, 4, 8 s.
Known limit: that pause is one value for the process, so while one owner is frozen a DC on a healthy owner's window that needs a new surface can wait up to 8 s.
Nested KWin and GNOME, no card: held DC through 14 window states right in 4 runs on KWin and 1 on GNOME / 277 stops in all; foreign-gdi 0 of 11 wrong; Wine's dce tests the same. Not tested: a graphics card.
Kill switch NEUTRON_FOREIGN_GDI=0. File: win32u/dce.c. Modules: win32u.so, x86_64 and i386.

### `...d43-monck.mypatch` (2026-12-27) — winewayland: programs started after a change of the monitors' scale or layout see the new one (monitor-list-check) — lab scale278 — for 11.10-278
The scale or the layout changed while no window of the prefix was open but its wineserver still ran: the next programs got the old dpi and places for as long as that wineserver lived. The monitor list now carries a note of the outputs it was made from; a new desktop process compares it once and builds the list anew only when it differs, before the first window of the program.
Nested KWin: dpi right at the first window in 26 of 26 starts after a change (277 0 of 8), no rebuild in 11 starts without one, 0.07 s more for a start with a rebuild. Nested GNOME: scale 5 of 5 (277 0 of 5), monitors side by side to above each other and back 8 of 8 (277 0 of 2 away from the old layout).
Not covered: only the panel's size changed. Not tested: a graphics card. Kill switch NEUTRON_MONITOR_LIST_CHECK=0. Files: winewayland.drv/{display.c,waylanddrv.h,waylanddrv_main.c,window.c}. Modules: winewayland.so, x86_64 and i386.
### `...d44-fsetl.mypatch` (2026-12-27) — winewayland, win32u: a window that keeps its pixel size gets the right size on a monitor of another scale and stops flipping between two (follow-commit, follow-settle) — lab scale278 — for 11.10-278
KDE: a program that ignores WM_DPICHANGED kept the size of the monitor it came from in about 1 drag of 6, and changed monitor thousands of times a second while it lay across the border, also at rest. The new size is now committed after a follow when the program kept its pixels, and the way straight back is held for 0.5 s and tried again up to three times and at the end of the drag.
Nested KWin 100/175 %: 104 of 104 drags right (277 75 of 88), 1 dpi change in a drag (277 medians 175 to 551); programs that resize themselves 48 of 48 with the same single size change as 277, one that does it 150 ms late 3 sizes in a drag (277 over 59). GNOME: right with and without it, no flipping there.
Known limit: a window left lying across the border can keep the scale of the monitor with its smaller part. Not tested: a graphics card, three monitors. Kill switches NEUTRON_FOLLOW_COMMIT=0, NEUTRON_FOLLOW_SETTLE=0. Files: winewayland.drv/{waylanddrv.h,window.c}, win32u/{message.c,ntuser_private.h}. Modules: winewayland.so and win32u.so from ONE build, x86_64 and i386.
### `...d45-lvscl.mypatch` (2026-12-27) — winewayland, win32u: a scale change of the monitor a window is on reaches the window (live-scale) — lab scale278 — for 11.10-278
Open windows got no WM_DPICHANGED and kept their old size with the mouse beside the picture; a maximized one became as many pixels as the desktop has points. The desktop process now posts the dpi difference to each visible window, whose thread sends the same messages as for a move to a monitor of another dpi; for a maximized window the last configure is read again with the new dpi.
Nested KWin 100, 175, 125, 100 % and GNOME 100, 200, 100 %: dpi, size, picture and mouse right for programs that obey, ignore and are maximized (277 wrong). A window on the other monitor gets nothing. System-aware programs as before.
Not tested: a minimized window, a graphics card, Windows side by side. Needs d44. Kill switch NEUTRON_LIVE_SCALE=0. Files: winewayland.drv/{waylanddrv.h,window.c}, win32u/window.c, include/ntuser.h. Modules: winewayland.so and win32u.so from ONE build, x86_64 and i386.

### `...d46-icbmp.mypatch` (2026-12-27) — winewayland: the icon bitmaps of a window are deleted (icon-bitmaps) — lab leak278 — for 11.10-278
Every top-level window shown and every WM_SETICON left two to four GDI bitmaps behind, 4.4 to 5.8 kB. After 16000 icon changes or 16000 to 32000 windows the program has no GDI handles left and can draw nothing more. winex11 deletes them, winewayland did not (upstream 11.10 too).
Nested KWin, no card, 700 windows a minute, private memory: 277 2.9 to 4.5 MB a minute / with d46 to d49 0 to 0.02, 64 and 32 bit, 2 runs each, one of them with the final d46 to d49, the other with a lab build that had the same d46. GDI handles after 36000 icon changes: 4 left / 65438. Not tested: a real program, a graphics card.
No kill switch. Test build/tests/window-leak. Files: winewayland.drv/window.c. Modules: winewayland.so, x86_64 and i386.
### `...d47-imupd.mypatch` (2026-12-27) — win32u: the input method update for a window that is gone is freed (ime-update) — lab leak278 — for 11.10-278
About 64 bytes for each window destroyed while it had the keyboard focus, in a list that is searched for every key an input method handles. Counted per malloc: 703 in a minute with 277, none with this. imm32 tests as with 277 (42 runs each).
No kill switch. Files: win32u/{imm.c,window.c,win32u_private.h}. Modules: win32u.so, x86_64 and i386.
### `...d48-hndgn.mypatch` (2026-12-27) — server: a window has one handle value in a 64-bit program, however many were made before (handle-generation) — lab leak278 — for 11.10-278
From 32768 uses of one handle slot on (windows, menus, icons, of all programs of the prefix) a 64-bit program saw two values for one window: GetParent( child ) was not the parent's handle any more, and winewayland leaked 3.9 kB and a surface for each window made.
The counter in the handle now starts again before its top bit is set. 277 wrong in 7233 of 7233 windows from the 32768th on, this in 0 of 70000. 32 bit was right. Upstream 11.10 too. Not tested: a real program.
No kill switch. Files: server/user.c. Module: wineserver.
### `...d49-prpth.mypatch` (2026-12-27) — win32u: the property copy of a window goes with the thread that made the window (prop-cache-thread) — lab leak278 — for 11.10-278
A slip in server-prop-cache: a window still there when its thread ends left its property copy behind, 1.1 kB with 8 named properties. 277 10.5 MB a minute at 9300 such threads, this 0; one run each, 64 bit. No kill switch. Files: win32u/window.c. Modules: win32u.so, x86_64 and i386.
**Known and left** (d46 to d49): the frame callback of a window destroyed before the compositor answered stays, 96 bytes, about every second window that is drawn all the time (neutron_wsp_cb); an explorer.exe started for a second desktop that is used only for a moment stays for good in about 7 of 100 cases, 277 the same.

### `...d50-scfix.mypatch` (2026-12-27) — winewayland, win32u: the first window after a scale change, slow maximized programs and quick scale changes (scale-followup) — lab scale278 — for 11.10-278
Repairs d43 and d45. (1) The desktop process checks its monitor list at once when it sets its desktop window; the posted check could run after the waiting program went on, whose first window then had the old scale or the wrong monitor. (2) A slow maximized program kept its size times the old scale (3840x2128 as 6720x3724): the size is now worked out with the monitor's present dpi, and the repair reads the configure in work and needs no maxfollow record. (3) win32u remembers the dpi each visible window was told last and scales from that, so many changes a second no longer double a window.
Nested KWin and GNOME, right with / without: first window after a scale change 12 of 12 / 0 of 12, after a primary switch 12 of 12 / 0 of 12, slow maximized system-aware program under a panel 8 of 8 / 1 of 11, 20 changes on GNOME 25 of 26 / 17 of 20. user32 win tests 64 and 32 bit as with 278.
Known and left: 1 of 26 on GNOME (a program that applies the suggested size while it lands on the other monitor); a window already made is not moved when only its monitor's place changed. Not tested: Premiere itself, a graphics card, a real desk. Needs d43 to d45. Kill switches NEUTRON_MONITOR_LIST_CHECK=0, NEUTRON_LIVE_SCALE=0. Files: winewayland.drv/{display.c,waylanddrv.h,window.c}, win32u/{ntuser_private.h,window.c}. Modules: winewayland.so and win32u.so from ONE build, x86_64 and i386.

### `...d51-ownck.mypatch` (2026-12-28) — winewayland: only the thread that owns the desktop window makes the start check of the monitor list (scale-followup) — lab d51 — for 11.10-278
Repairs d50. Explorer's clipboard thread could ask for the desktop window first, use up the one check and post it; a posted message is answered after the message the starting program waits for. About 2 starts in 100 on a busy computer had the right dpi and the size of the old scale. Now only the owner's thread uses up the check, never posted.
Nested KWin, overloaded, one program: 161 of 161 right (without 157 of 160); 5 at once 16 of 16, 40 ms apart 20 of 20. Not tested: GNOME, a real desk. Kill switch as before: NEUTRON_MONITOR_LIST_CHECK=0. Needs d50. File: winewayland.drv/display.c. Module: winewayland.so, x86_64 and i386.

### `...d52-kpmax.mypatch` (2026-12-28) — win32u, winewayland: a maximized window placed by its program at the rect suggested for a new scale stays maximized (scale-followup) — lab scale279 — for 11.10-278
Follow-up of d45. After Effects 2027 answers WM_DPICHANGED by placing its window at the suggested rect, and places a maximized window with SetWindowPlacement(SW_RESTORE): it took its own maximized state away at the first live scale change and was a third of the screen after the way back. Inside a live WM_DPICHANGED of a maximized window, a placement at exactly the suggested rect now leaves it maximized. An open dialog (owned subsurface) is placed again after its owner's change. Not measured on Windows.
Nested KWin, a small program that answers like After Effects: maximized after 3 of 3 changes (278: 0 of 3). After Effects itself, software rendering: 4 of 4 (278 loses it at the first). Not tested: a graphics card. Kill switch NEUTRON_LIVE_SCALE_KEEPMAX=0. Needs d45, d50. Files: win32u/window.c, winewayland.drv/{wayland_surface,window}.c, waylanddrv.h. Modules: win32u.so and winewayland.so, x86_64 and i386.

### `...d53-systr.mypatch` (2026-12-28) — win32u, winewayland: windows that are not per-monitor-aware follow a change of their monitor's scale (scale-followup) — lab scale279 — for 11.10-278
Premiere 2027 (system-aware), un-maximized while the scale changes: broken or cropped picture, clicks in floating and web panels beside the mark, cured only by maximizing or a restart (old, also 277). WM_DISPLAYCHANGE updated the windows' raw sizes only when the desktop's rect in pixels changed, so a scale change alone left them one change behind. Now they are updated, with caption, owned windows and place.
Nested KWin, small program 6 of 6 on either monitor (278: 1 of 4); Premiere, software rendering, both directions, 5 runs: 23 of 23 states right, clicks 6 of 6 in each (278: 2 of 6 after the change). Regression set and user32 win tests as 278. Not tested: a graphics card, a real desk. Kill switch NEUTRON_SCALE_STATE=0. Needs d45, d50, d52. Files: win32u/{dce,defwnd,sysparams,window}.c, win32u_private.h, winewayland.drv/window.c. Modules: win32u.so, winewayland.so, x86_64 and i386.

### `...d54-laypx.mypatch` (2026-12-28) — win32u: windows with per-pixel alpha or a window region keep them when their monitor's scale changes (scale-followup) — lab scale279 — for 11.10-278
Repairs d53: an UpdateLayeredWindow window of a program that is not per-monitor-aware had its transparent parts opaque black after a live scale change (the new surface got the pixels, not the mark that they carry alpha); the hole of a window region was gray at 175 -> 125 % (a new target never got the shape). Picture, alpha mark and shape now go to the new surface.
Nested KWin, small program with ten windows (per-pixel alpha, constant alpha, color key, region, plain; owned and un-owned), 64 and 32 bit: 40 of 40 right on the first monitor (278: 32 of 40). d53's rows and user32 win tests as before. Not tested: a graphics card, a real desk, Premiere. Kill switch NEUTRON_SCALE_LAYERED=0. Needs d53. Files: win32u/{dce,window}.c, win32u_private.h. Modules: win32u.so, x86_64 and i386.

### `...d55-group.mypatch` (2026-12-28) — win32u, winewayland: a changed scale is announced as Windows does; a window that cannot follow its monitor stays in sight with its owned windows (scale-followup) — lab scale279 — for 11.10-278
Repairs d53/d45: (1) WM_DISPLAYCHANGE goes to all top-level windows on a live scale change, not to the desktop window only: Photoshop 2026 un-maximized now scales its bars and sizes itself (278: 1975x1082 px shown as 1129x618 points at 175 %). (2) A small system-aware window near the edge of a second monitor whose new place would count as the first monitor's: frame not moved, true place remembered, all windows of one owner go or none (278: 823 points off after 100 -> 175 -> 100 %). (3) A message for an older scale places no frame. (4) No second WM_DPICHANGED for the same dpis while one is answered (67 -> 2).
Nested KWin, software: Photoshop 3 round trips each from 100 and 175 %, Premiere 2027 the same, all right; 40 random changes and 60 bursts 0 wrong. Known: the mouse is off in a refused window. Not tested: a graphics card, a real desk. Kill switches NEUTRON_SCALE_DISPLAYCHANGE=0, NEUTRON_SCALE_STATE=0, NEUTRON_DPICHG_NEST=0. Needs d53, d54. Files: win32u/window.c, winewayland.drv/{window.c,waylanddrv.h}. Modules: win32u.so, winewayland.so, x86_64 and i386.

### `...d56-dplim.mypatch` (2026-12-28) — win32u, winewayland: the limit for nested WM_DPICHANGED heals by itself; a window's place after a scale change is judged when it is carried out (scale-followup) — lab scale279 — for 11.10-278
Repairs d55: (1) the nested limit was a chain of stack entries: lost real changes in a handler with its own message loop, and dangled after longjmp or an exception; now a count per thread (more than 8 move-caused messages of a window less than 100 ms apart are not sent, live changes always are). (2) A system-aware program that sizes its window in WM_DISPLAYCHANGE no longer lands on the other monitor. (3) A busy program that carries out several moves late comes home. (4) A size commit places no frame before the window was told of the new scale.
Nested KWin, small programs, 40 single and 60 burst changes 0 wrong, also with busy loops; Photoshop one round trip right; regression set right, user32 win tests as 277/278. Stays, worse than 277: a system-aware or unaware program that makes its own window smaller at 175 % on a right-hand monitor ends on the first monitor's coordinates (corner5.py). Not tested: a graphics card, a real desk, GNOME. Kill switches as d55 (NEUTRON_DPICHG_NEST=0, NEUTRON_SCALE_STATE=0). Needs d55. Files: win32u/window.c, winewayland.drv/{window.c,waylanddrv.h}. Modules: win32u.so, winewayland.so, x86_64 and i386.

### `...d57-karea.mypatch` (2026-12-28) — winewayland: the measured place of an output's placement area moves with the output (place-area-corner) — lab scale279 — applies on 11.10-278 by itself
Second monitor on the LEFT switched on, or its scale changed, while a program runs: the next drag of a window gave Win32 a place off by the outputs' shift (823 or 1920 px); dialogs beside the window opened that far away, an un-maximize made it jump; clicks and menus right. Older than this series: 256, 277 and 278 have it.
Nested KWin, 6 of 6 runs right. Not tested: a graphics card, a real desk. No kill switch. File: winewayland.drv/window.c. Module: winewayland.so, x86_64 and i386.

### `...d58-dmove.mypatch` (2026-12-28) — winewayland: a window's place is known after a move the desktop made (Meta + drag), after a resize at another scale, and not undone by KWin's own restore (desktop-move, scale-group, setup-restore) — lab scale279 — for a runtime after d57
Win32 kept the old place after Meta + drag, and the next scale change put the window back; a system-aware program that made itself smaller at 175 % right of monitor 1 lost its monitor; a window its program had moved to monitor 1 leapt back when monitor 2's scale changed. Not covered: moves without the pointer (KWin scripts, shortcuts).
Nested KWin, small programs, regression set as 278. Kill switches NEUTRON_DESKTOP_MOVE=0, NEUTRON_SETUP_RESTORE=0, NEUTRON_SCALE_STATE=0. Modules: winewayland.so, x86_64 and i386.

### `...d59-dlate.mypatch` (2026-12-28) — win32u, winewayland: after a live scale change the mouse finds every window, and a program is told the dpi its window ended on (live-scale-mouse, dpichg-limit) — lab scale279 — for a runtime after d58
wineserver kept the old monitor dpi of a per-monitor-aware window that did not move at WM_DPICHANGED: all its mouse messages were dropped until the next SetWindowPos. The limit of eight nested messages (d55, d56) could swallow the last one: a timer sends it. Corrects d52: MEASURED on Windows 12-28, After Effects un-maximizes at a live scale change there too, so d52 is a deliberate improvement over Windows, not parity.
Nested KWin, small programs, regression set as 278. Kill switches NEUTRON_SCALE_STATE=0, NEUTRON_DPICHG_NEST=0. Modules: win32u.so, winewayland.so, x86_64 and i386.

### `...d60-mplug.mypatch` (2026-12-28) — winewayland: windows are where KWin puts them after a monitor was switched off and on again (monitor-plug) — lab scale279 — for a runtime after d58
KWin restores the windows before Win32's monitor list has the monitor: Win32 kept them on the other one, and the program's own moves were not carried out. 278 has it.
Nested KWin, small program. Not tested: a real monitor or dock. Kill switch NEUTRON_MONITOR_PLUG=0. Module: winewayland.so, x86_64 and i386.

### `...d61-dansw.mypatch` (2026-12-29) — winewayland: a window that has not answered a scale change yet is told where it is, not asked, and is not cut to size (dpi-answer) — lab card279 — for a runtime after d60; d60 must not ship without it
A monitor switched off with Photoshop's window on it: d60's read-back asked Photoshop in the middle of its scale change, it answered with a place off the screen and was gone (278 does not have this). After the same read-back the first menu click missed, because the window had moved under a still pointer (d58). Photoshop came back from the monitor switched on again as 1920x1080 instead of 1400x801.
NVIDIA card, nested KWin, Photoshop 12 of 12 switch-offs in 3 starts right; 278f (d57-d60) lost the window in 4 of 5 starts. Not tested: a real monitor or dock, GNOME, After Effects, Illustrator, Premiere. Kill switch NEUTRON_DPI_ANSWER=0. Module: winewayland.so, x86_64 and i386.

### `...d62-fdpic.mypatch` (2026-12-29) — shell32, comdlg32: the file dialog can show the files as pictures, and a file dropped on it is selected (fd-thumbs, fd-drop) — lab filedlg1 — for the runtime after 11.10-278
(1) A button at the right end of the dialog's top band switches between details (default) and pictures; one choice per prefix (HKCU\Software\Wine\Neutron\FileDialog, Thumbnails). Pictures from the desktop's thumbnail cache (read only), else png/jpg/gif/bmp/tif through WIC on worker threads with limits (64 MB per file, 83 megapixels, 32 bit 25), else the icon. (2) The dialog window takes dropped files: open = go there and select, folder = open it, save = only go to the folder, folder picker = select the folder. Nothing on disk is touched. Also in the old dialog, which gets no button; not when the program brings a hook or template.
Nested KWin, software, 64 and 32 bit: 11 kinds of dialog same results, events and pixels as 278 but for the button; 600 damaged files, 101 folder changes and 110 open/close while loading, no growth; 5,000 files open as fast as on 278 (10-12 s on both, desktop.ini is looked up 8 times per file); 100/175 % and moves between them; real drags from Dolphin, checksums unchanged. Not tested: a graphics card, GNOME's file manager, a real desk, real programs. Known: a drag inside the dialog's own list no longer moves a file into a folder. Kill switches NEUTRON_FD_THUMBS=0, NEUTRON_FD_DROP=0. New files: comdlg32/neutron_fddrop.{c,h}, shell32/neutron_thumbs.{c,h}, include/wine/neutronfd.h. Modules: shell32.dll, comdlg32.dll, x86_64 and i386.

### `...d63-fdspd.mypatch` (2026-12-29) — comdlg32: the file dialog opens a folder with thousands of files at once (fd-include) — lab fdspeed1 — for the runtime after 11.10-278
IFileDialog asked a new shell item for every file (folder or link? name?) when the program gives file types or picks a folder; each question bound the whole path again and looked for desktop.ini in every folder of it, and a missing name costs a reading of the whole Unix folder: the time grew with the square of the number of files. Now the folder that the view has open is asked, with the same two calls the shell item ends in, as the old dialog always did. Nothing is cached.
Nested KWin, software, warm cache, 5 runs each, 278 / now: 500 files 0.19 / 0.04 s, 1,000 0.52 / 0.04, 2,500 2.5 / 0.05, 5,000 9.3 / 0.07, 10,000 36.2 / 0.12. 22 dialogs in 64 and 32 bit: 42,552 rows, 186 events and results the same as 278. Not tested: a cold cache, a network drive, a graphics card, a real desk, real programs. Open, on 278 too: selecting many files in this dialog (Shift+End over 500: 42 s; an earlier text said Ctrl+A, which did nothing there) reads the whole selection again after every file. Kill switch NEUTRON_FD_FASTFILTER=0. On top of d62 (same file). File: comdlg32/itemdlg.c. Module: comdlg32.dll, x86_64 and i386.

### `...d64-fdsel.mypatch` (2026-12-29) — shell32, comdlg32, comctl32: selecting a range of files in the file dialogs (fd-select) — lab fdspeed1 — for the runtime after 11.10-278
The list reports every row that changes, and for each report the dialog read the whole selection and wrote all names into its name field: n * n names. Now the view (subclassed list, only in our two dialogs) reports the first 4 changes of one message to the list as before and the rest once, before the list returns and before anything else it says is passed on; the new dialog asks the open folder for the names. A rubber band that scrolls does its steps through a private message (LVM_NEUTRON_BANDSTEP). Also: no random date for a file added while the dialog is open.
Nested KWin, software, real input: Shift+End over 500 files 41.6 s (new dialog) / 3.7 s (old) -> 0.02 s, 5,000: 1.2 s, with d65 0.16 s. Events for single files the same as 278; for a range at most 5 per message, the last one with the final selection. What Windows sends is not known. Not tested: a network drive, a graphics card, a real desk, real programs. Open: after Open the new dialog still needs seconds for thousands of files. Kill switch NEUTRON_FD_FASTSELECT=0. On top of d62, d63. Files: comctl32/listview.c, comdlg32/{filedlgbrowser,itemdlg}.c, shell32/{pidl,shlview}.c, include/wine/neutronui.h. Modules: shell32, comdlg32, comctl32, comctl32_v6, x86_64 and i386.

### `...d65-txpos.mypatch` (2026-12-29) — gdi32: drawing a long string of many runs (text-pos) — lab fdspeed1 — for the runtime after 11.10-278 — REACHES EVERY PROGRAM THAT DRAWS TEXT
ScriptStringCPtoX() added up the widths of all runs before the wanted one, and ScriptStringOut() calls it twice for every run: n * n. The widths are now added up once per analysis, in the same order, and the run is found by bisection. Same sum, same last call, same answer.
Painting the name field with 5,000 names: 1.2 s -> 0.1 s. 1,404 strings, 1.5 million position answers and the pixels are the same as 278, 64 and 32 bit; Wine's usp10 tests 27,831, 0 failures before and after. Not tested: real programs, a graphics card. Kill switch NEUTRON_TEXT_FASTPOS=0. Independent of d62-d64. File: gdi32/uniscribe/usp10.c. Module: gdi32.dll, x86_64 and i386.

### `...d66-fdcta.mypatch` (2026-12-29) — shell32, comdlg32: Ctrl+A in the list of a file dialog that opens several files (fd-ctrla) — lab fdspeed1 — for the runtime after 11.10-278
Selects all files if the list has the focus; nothing in dialogs for one file, for saving and for folders; the name field keeps its own Ctrl+A. Folders are left out, because Open returns only the files of a mixed selection. One report to the program.
5,000 files 0.15 s. Not tested: a program with its own accelerator or message hook for the key. Kill switch NEUTRON_FD_CTRLA=0. On top of d64. Files: comdlg32/{filedlgbrowser,itemdlg}.c, shell32/shlview.c, include/wine/neutronfd.h. Modules: shell32, comdlg32, x86_64 and i386.

### `...d67-dropf.mypatch` (2026-12-29) — user32: files dragged from the desktop come without the text some file managers add (GNOME Files) — lab fdrop1 — for the runtime after 11.10-278
GNOME Files offers dragged files also as text/plain (the paths); it was passed on as CF_UNICODETEXT before CF_HDROP. Files from Windows' Explorer come without text. Filmora's media panel looks for text first at the drop and imported nothing. A drag that has files now carries no text formats; text alone and the clipboard are as before.
Nested GNOME 51.1 and KWin, software, Filmora 16.0.12 by pictures: GNOME 278 0 of 3, patch 4 of 4, kill switch 0 of 2; KWin 2 of 2 before and after. Own OLE and DragAcceptFiles programs, 64 and 32 bit: 14 of 14. Filmora answers effect 0 also to drops it imports: "REFUSED BY THE APP" in the log is no failure there. Not tested: a real desk, other GNOME versions and file managers, X11, dragged links; Explorer's formats not measured here. Kill switch NEUTRON_DND_FILES_ONLY=0. Needs nothing after 278. Files: user32/clipboard.c. Modules: user32.dll, x86_64 and i386.

### `...d68-numa.mypatch` (2026-12-29) — kernelbase, kernel32: the NUMA functions answer from the processor list instead of failing (numa-api) — lab numa1 — for the runtime after 11.10-278
Intel's OpenMP library stopped a helper process with "Error #179: GetNumaNodeProcessorMaskEx() failed, System error #120": the function was a stub. GetNumaHighestNodeNumber, GetNumaNodeProcessorMask(Ex), GetNumaProcessorNode(Ex), GetNumaAvailableMemoryNode(Ex), GetNumaProximityNode(Ex) now answer from the list of GetLogicalProcessorInformationEx, so that they cannot disagree with it. One processor group as before.
Sandbox without a graphics card: all answers compared with each other, the list and GetSystemCpuSetInformation, 64 and 32 bit, on this machine and ten simulated ones (2 and 4 nodes, gaps, a node without processors, 64 to 128 processors): 0 differences; 278 fails every call but two. Three real Intel libraries (2021, 2022) as on 278; Wine's kernel32 process/virtual/sync and ntdll info tests as on 278. Not tested: the library version that shows the error and the program itself (a stand-in with the same calls stops on 278 and runs now), a real machine with several nodes. Kill switch NEUTRON_NUMA_API=0. Files: kernelbase/memory.c, kernel32/process.c. Modules: kernelbase.dll, kernel32.dll, x86_64 and i386.

### `...d69-lvedt.mypatch` (2026-12-29) — comctl32: a click on one item of a selection of several no longer opens the rename box (lv-edit) — lab fdspeed1 — for the runtime after 11.10-278
In lists with editable labels a plain click on any selected item started the rename timer; in a file dialog Ctrl+A, a click on one file and the next keys + Enter renamed it on disk. Now only a click on the item that was the only selected one starts it, and the note of an earlier click (drag, double click) is dropped at the next one. Lists with multiple selection only; single selection, F2, drag and double click as before. Windows not measured.
Nested KWin, real input, files on disk checked: new and old dialog, list and pictures, 64 and 32 bit; own list program with comctl32 5 and 6; Wine's listview tests 11,533, 0 failures before and after. Not tested: a real desk, real programs. Kill switch NEUTRON_LV_EDIT_ONE=0. On top of d64 (same file). File: comctl32/listview.c. Modules: comctl32, comctl32_v6, x86_64 and i386.

### `...d70-fdevt.mypatch` (2026-12-29) — shell32, comdlg32: files dragged inside the list of a file dialog are not a drop for that dialog (fd-drop) — lab fdspeed1 — for the runtime after 11.10-278
Since d62 the dialog took its own files back when a drag (or a rubber band that begins on a row) ended in it, and selected them again: two more OnSelectionChange, same selection. The view now marks its dialog while it drags, and the drop target refuses.
Nested KWin, 60 actions in 64 and 32 bit: the counts of 278 again. Dragging to other windows works. No own kill switch (NEUTRON_FD_DROP=0 switches the whole drop target off). On top of d62, d64, d66. Files: comdlg32/neutron_fddrop.c, shell32/shlview.c, include/wine/neutronfd.h. Modules: shell32, comdlg32, x86_64 and i386.

### `...d71-lgclr.mypatch` (2026-12-29) — ntdll: a large block from the retention cache is always cleared before it is handed out again (large-clear) — lab speech1 — for the runtime after 11.10-278
Premiere 2027's speech to text gave an empty transcript although the language pack was installed. Premiere passes its model a 1.6 MB start state that it does not fill; on Windows and in unpatched Wine a block of that size is new from the system and zero. neutron-heap-large-cache gave it an old block, the first result was NaN throughout, and the state is carried on. Now a block from the cache is cleared over its whole length (it can grow in place later).
Reach: only programs with NEUTRON_HEAP_LARGE_CACHE=1, in our launcher Premiere. Premiere 27.0 with the English pack, model through DirectML on a software renderer, a new clip for each run: 278 empty 2 of 2, with NEUTRON_HEAP_LARGE_CACHE=0 right 2 of 2; 279 with this patch right 5 of 5, with its switch off empty 2 of 2. Own heap program, 64 and 32 bit: old bytes in reused and grown blocks before, none after. Allocate + copy + free of 1.4 MB: 30 GB/s before, 17 now, 4.8 without the cache; 14 MB: 26, 15, 9. Wine's kernel32 heap test with the cache on: 16 (64 bit) and 27 (32 bit) failures before, all but 3 about the zeros expected behind a large block's data; 0 and 3 now, the 3 are memory size figures and there without the cache too. msvcrt heap, ntdll rtl and virtual, kernel32 virtual: the same before and after. Not tested: this patch on a graphics card, the speed of Premiere's timeline with it, other languages, Premiere 2026. Kill switch NEUTRON_HEAP_LARGE_CLEAR=0. On top of neutron-heap-large-cache. Files: ntdll/heap.c. Module: ntdll.dll, x86_64 and i386.

### `...d72-fdopn.mypatch` (2026-12-30) — comdlg32: Open in the new file dialog no longer takes seconds with thousands of files (fd-open) — lab fd280 — for the runtime after 11.10-279
Between the click on Open and the return of Show() each selected file was checked from the desktop down, and shell32 looks for a desktop.ini in every folder it binds; a miss reads the whole Unix folder: n * n. Now the open folder's path and folder object are kept from one file to the next; for a file in the same folder only the last step, the same call, is done. The 279 notes say that the NEXT dialog appears late: measured it does not (14 ms after 5,000 files), the seconds are here and in reading the results (d73).
Also a crash, older than our patches and without a switch: if a name of several cannot be opened ("f1" "f2" without the ending, a folder before a file), the cleanup freed list entries that were never set, and the program ended.
Nested KWin, software, median of 5: 5,000 files 10.9 s -> 0.18 s, 1,000 0.80 -> 0.04 s, one file 2 ms on both; opening a folder and the old dialog unchanged. 43 ways to press Open, 64 and 32 bit: messages, results and ID lists as on 279, but for the crash. Wine's itemdlg and filedlg tests: 0 failures before and after. Not tested: a network drive, a graphics card, a real desk, real programs. Test build/tests/open-many-files. Kill switch NEUTRON_FD_FASTOPEN=0. On top of d62-d70 (same files). Files: comdlg32/{cdlg.h,filedlg.c,itemdlg.c}. Module: comdlg32.dll, x86_64 and i386.

### `...d73-itprt.mypatch` (2026-12-30) — shell32: the items of an IShellItemArray that lie in one folder share their parent folder (item-parent) — lab fd280 — for the runtime after 11.10-279 — REACHES EVERY PROGRAM THAT USES ITEM ARRAYS
A shell item bound every folder of its path again for each question (name, path, attributes), each with a look for desktop.ini. A program that read the paths of 5,000 files from the dialog waited 9 s more. Neighbours with the same parent in their ID lists now share one folder object, bound at the first question; only plain file system folders, others as before. On Windows an item keeps its parent too (IParentAndItem). Single items, SHGetPathFromIDList() and SHGetNameFromIDList() are not changed.
Median of 5: reading 5,000 paths 9.3 s -> 0.02 s. 9,880 comparisons with single items (virtual folders, desktop.ini, renamed and deleted folders, SetIDList), 64 and 32 bit: 0 different, a wrong build is caught; 360 threads, no wrong answer, no growth. Wine's shlfolder, shlview, ebrowser, shlfileop, shelllink, shellpath tests: the same 36 failures in our room before and after. Not tested: real programs, a network drive, a graphics card, a real shell extension. Test build/tests/open-many-files. Kill switch NEUTRON_SHELL_ITEM_PARENT=0. Independent of d72. Files: shell32/{pidl.c,pidl.h,shellitem.c}. Module: shell32.dll, x86_64 and i386.
### `...d74-scfit.mypatch` (2026-12-30) — winewayland: after a change of the monitor's scale the windows of programs that are not per-monitor-aware go where Windows puts them, and one that is too large then is limited to the work area until the scale is back (scale-fit) — lab home280 — for the runtime after 11.10-279
Premiere's Home window, as large as the monitor, reached over the second monitor after 175 -> 200 %. Measured on Windows (one run, system-aware program, 225 -> 250 -> 225 %): a window's corner keeps its place in real pixels, its size stays in the program's pixels, one larger than the work area is put into it with 1 pixel on each side and comes back with the scale. d53 had kept the place in points and no size changed.
The Windows program on nested KWin, 3840x2160 with and without a 1920x1080 monitor beside, 175 -> 200 -> 175 and 100 -> 125 -> 100: 279 3840x2059 stays that large (2185 points on 1920, over the second monitor), now 3358x1832 at 1,1 in 3360x1834 and back exactly; small window 3225,1684 -> 2822,1474 -> 3225,1684, on 279 it ended on the second monitor.
Nested KWin and GNOME, software, 64 and 32 bit: 14 shapes of windows, second monitor right and left, chains to 250 %, a busy program: inside the monitor and back. The checks of d53-d61 as before with the new places, Quick random changes (four within 0.6 s) on an overloaded machine: 1 of 280 wrong, KWin's frame beside Win32's place until the next change. A monitor switched off and on is no change of the scale, nothing is converted (an earlier build did: 1745,263 for 1440,450): second monitor as 279; the first one off and on: the window comes back as on 279, Win32's place after it was wrong 6 of 6 on 279, now 2 of 4. Wine's user32 tests win and msg fail in the same lines as on 279 (some flip on both); monitor and sysparams fail in other lines from run to run on both and often do not finish, so they prove nothing either way. These tests ran with builds before the last corrections (monitors switched off and on, quick changes).
Not measured on Windows, a guess: too large in one direction only, hanging over an edge by more than the frame, two monitors, too large without a frame. Known: with the changed monitor on the left KWin can move a window that touches the main one over before Win32's list is new (279 6 of 7). Not tested: Premiere itself, a real monitor, Hyprland and other wlroots desktops; X11 has another module, unchanged. Kill switch NEUTRON_SCALE_FIT=0 (then as d61). On top of d53-d61. Files: winewayland.drv/window.c, wayland_surface.c, waylanddrv.h. Module: winewayland.so, x86_64 and i386.
