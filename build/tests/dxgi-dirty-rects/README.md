# dxgi-dirty-rects

`dirty.cpp`: Present1 with dirty rects and a scroll rect on swap chains with several buffers. Every presented frame, and what the
window shows, is compared with the program's own model of the frame. Build line and usage: top of the file.

Good: `0 failed`. 11.10-272 (and the same build with `NEUTRON_DXVK_COMPLETE_FRAME=0`) fails comp-2, comp-3, scroll-2, scroll-3,
present-test, resize and minimized. Runs on software Vulkan; needs a prefix with Neutron's DXVK (a prefix keeps its own copies) and
`dxgi.enableDummyCompositionSwapchain = True`. It should also run on Windows (not done yet).

`host.c` + `page.html`: a small WebView2 host and a page with layers, canvas and WebGL. Resize or maximize it, then change one line of
the page: everything around that line must stay.
