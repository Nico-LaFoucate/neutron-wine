x86_64-w64-mingw32-g++ -O2 -static -o scprobe.exe scprobe.cpp -ld3d12 -ld3d11 -ldxgi -ldxguid -lgdi32 -luser32
# scprobe.exe 12|11 SCALING [unaware|clip|grab]   (12 = D3D12, 11 = D3D11; SCALING 0 = STRETCH, 1 = NONE, 2 = ASPECT_RATIO_STRETCH)
# A 600x400 child window; the frame is green with a 40 px red bar at its bottom and a 40 px blue bar at its right edge, the parent is magenta.
# It stops 2.6 s at each HOLD line. Take a picture of the screen and count along x = 100 and y = 100 of the child window. SCALING 1 must give:
#   same     red 40, blue 40                         small    260 green, 40 red, 100 orange down; 360, 40, 200 across
#   setonly  no orange yet (counts from the next Present)
#   shrink   300 green down, 500 across, no red or blue (a squeezed picture shows both)
#   aeorder  260 green, 40 red, nothing below (squeezed: 195, 30 and 75 of background = After Effects' strip)
#   color2   cyan below the frame
#   grow     Windows: 1:1 and orange beside it. Known gap: the old size stays until the next present, in every SCALING
# "unaware" at a 175% monitor: the same picture, all lengths times 1.75. "clip": the parent cuts the child off at the right and bottom.
# "grab" (for a run on Windows): the program reads the screen itself and prints the counts.
# NEUTRON_SCALING_NONE=0 must give the pictures of the runtime before the patch (black, no orange; aeorder 195 + 30 + 75).
