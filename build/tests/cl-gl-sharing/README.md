# cl-gl-sharing: OpenCL with OpenGL, event callbacks, shared fences (d02-clgl, d03-clev, d04-glsh)

Build with x86_64-w64-mingw32-gcc or i686-w64-mingw32-gcc: `-O1 -w -o X.exe X.c -lopengl32 -lgdi32 -ld3d11`

| program | what it checks | before | with the patches |
|---|---|---|---|
| clgl2 | sharing: 16 formats, all texture targets, buffers, renderbuffers, other threads, GL state, errors, threads freed, speed | "RESULT no sharing", error -59 | 182 checks, 0 failed |
| clev | 2000 read backs with a callback each, a user event set to an error | clSetEventCallback -59 | 2001 of 2001 |
| combo | GL and D3D11 properties in one context, GL texture copied to a D3D11 texture; 60000 fences used and deleted by another thread | no context | pixels equal, bad 0 |
| fence | when a fence is seen as signaled from another context that shares | never, 12 of 12 | 12 of 12 signaled |

The OpenCL parts need a GPU device. A 32-bit program finds none on a host without a working 32-bit OpenCL driver.
