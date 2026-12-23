/* mme-instance-id-size.c: how many bytes does DRV_QUERYFUNCTIONINSTANCEIDSIZE write? (Neutron#83)
 *
 * waveOutMessage/waveInMessage(device, DRV_QUERYFUNCTIONINSTANCEIDSIZE, &size, 0) stores the length of a device's endpoint
 * ID. Programs that pass a 32-bit variable lose the 4 bytes behind it when 8 bytes are stored. Part 1 measures the store;
 * part 2 lists the devices the way such a program does (size, loop counter and count next to each other in memory) and
 * gives up after CAP rounds. It opens no device and plays nothing. Runs on Windows too.
 *
 * x86_64-w64-mingw32-gcc -O2 -static -o mme-instance-id-size.exe mme-instance-id-size.c -lwinmm
 * Exit code: 0 = PASSED, 1 = FAILED. */
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>

#ifndef DRV_QUERYFUNCTIONINSTANCEID
#define DRV_QUERYFUNCTIONINSTANCEID     (DRV_RESERVED + 17)
#define DRV_QUERYFUNCTIONINSTANCEIDSIZE (DRV_RESERVED + 18)
#endif
#define CAP 1000

static MMRESULT message(BOOL in, UINT dev, UINT msg, DWORD_PTR p1, DWORD_PTR p2)
{
    return in ? waveInMessage((HWAVEIN)(UINT_PTR)dev, msg, p1, p2) : waveOutMessage((HWAVEOUT)(UINT_PTR)dev, msg, p1, p2);
}

static UINT count_devices(BOOL in) { return in ? waveInGetNumDevs() : waveOutGetNumDevs(); }

/* number of bytes changed from the start of a buffer, whatever it held before; -1 = the call failed */
static int bytes_written(BOOL in, UINT dev, ULONG *value)
{
    BYTE a[16], b[16];
    int i, last = 0;

    memset(a, 0xcc, sizeof(a));
    memset(b, 0x33, sizeof(b));
    if (message(in, dev, DRV_QUERYFUNCTIONINSTANCEIDSIZE, (DWORD_PTR)a, 0)) return -1;
    if (message(in, dev, DRV_QUERYFUNCTIONINSTANCEIDSIZE, (DWORD_PTR)b, 0)) return -1;
    for (i = 0; i < 16; i++) if (a[i] != 0xcc || b[i] != 0x33) last = i + 1;
    memcpy(value, a, sizeof(*value));
    return last;
}

int main(void)
{
    int in, failed = 0;

    setvbuf(stdout, NULL, _IONBF, 0);
    printf("%d-bit program\n", (int)sizeof(void *) * 8);
    for (in = 0; in < 2; in++)
    {
        const char *kind = in ? "input" : "output";
        struct { volatile ULONG size, i, n; } v;
        UINT n = count_devices(in), dev;
        int rounds = 0, found = 0;

        printf("%s devices: %u\n", kind, n);
        for (dev = 0; dev < n; dev++)
        {
            WCHAR name[MAXPNAMELEN] = {0}, id[512] = {0};
            char utf8[MAXPNAMELEN * 4] = "";
            ULONG size = 0;
            int bytes = bytes_written(in, dev, &size);
            MMRESULT mr;

            if (in) { WAVEINCAPSW c; memset(&c, 0, sizeof(c)); waveInGetDevCapsW(dev, &c, sizeof(c)); lstrcpynW(name, c.szPname, MAXPNAMELEN); }
            else { WAVEOUTCAPSW c; memset(&c, 0, sizeof(c)); waveOutGetDevCapsW(dev, &c, sizeof(c)); lstrcpynW(name, c.szPname, MAXPNAMELEN); }
            WideCharToMultiByte(CP_UTF8, 0, name, -1, utf8, sizeof(utf8), NULL, NULL);
            mr = message(in, dev, DRV_QUERYFUNCTIONINSTANCEID, (DWORD_PTR)id, sizeof(id));
            printf("  %s %u \"%s\": size query stores %d bytes, value %lu, ID has %u bytes (result %u)\n",
                   kind, dev, utf8, bytes, size, (unsigned)(lstrlenW(id) + 1) * 2, mr);
            if (bytes != 4 || size != (lstrlenW(id) + 1) * sizeof(WCHAR)) failed = 1;
        }

        v.n = n;
        for (v.i = 0; v.i < v.n; v.i++)
        {
            WCHAR *id;

            if (++rounds > CAP) break;
            if (message(in, v.i, DRV_QUERYFUNCTIONINSTANCEIDSIZE, (DWORD_PTR)&v.size, 0)) continue;
            if (!(id = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)v.size * 2 + 2))) continue;
            if (!message(in, v.i, DRV_QUERYFUNCTIONINSTANCEID, (DWORD_PTR)id, v.size)) { CharUpperW(id); found++; }
            HeapFree(GetProcessHeap(), 0, id);
        }
        if (rounds > CAP) { printf("  listing the %ss: NEVER ENDS (stopped after %d rounds)\n", kind, CAP); failed = 1; }
        else printf("  listing the %ss: ended after %d rounds, %d IDs\n", kind, rounds, found);
    }
    printf("%s\n", failed ? "FAILED" : "PASSED");
    return failed;
}
