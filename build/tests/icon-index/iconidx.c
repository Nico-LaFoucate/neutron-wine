/* iconidx.c -- icon-index (d88): the number in a class's DefaultIcon, and what shell32 does to other handles while it reads it.
 * Own classes ".nidxNN" / "nidx.NN" below HKCU\Software\Classes, removed at the end. No window, no picture.
 * x86_64-w64-mingw32-gcc -O1 -s -o iconidx64.exe iconidx.c -lole32 -lshell32 -luuid -ladvapi32 -lshlwapi   (i686: iconidx32.exe)
 * Prints one line per class and "END wrong N, handles closed N, keys left open N". Good: all 0. */
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <stdio.h>
/* mingw's C declaration of this one lacks the IUnknown part */
typedef struct { struct { void *qi, *addref, *release; HRESULT (WINAPI *GetIconLocation)(void *, UINT, WCHAR *, UINT, int *, UINT *); } *lpVtbl; } EI;
typedef DWORD (WINAPI *PF)(LPCVOID, DWORD, LPVOID, DWORD);
static const struct { const char *val; DWORD type; int size; const char *path; int idx; } T[] = {
 {"C:\\nx\\i.dll,7",REG_SZ,-1,"C:\\nx\\i.dll",7}, {"C:\\nx\\i.dll,12",REG_SZ,-1,"C:\\nx\\i.dll",12}, {"C:\\nx\\i.dll,123",REG_SZ,-1,"C:\\nx\\i.dll",123},
 {"C:\\nx\\i.dll,1234",REG_SZ,-1,"C:\\nx\\i.dll",1234}, {"C:\\nx\\i.dll,12345",REG_SZ,-1,"C:\\nx\\i.dll",12345}, {"C:\\nx\\i.dll,123456",REG_SZ,-1,"C:\\nx\\i.dll",123456},
 {"C:\\nx\\i.dll,1234567",REG_SZ,-1,"C:\\nx\\i.dll",1234567}, {"C:\\nx\\i.dll,12345678",REG_SZ,-1,"C:\\nx\\i.dll",12345678}, {"C:\\nx\\i.dll,123456789",REG_SZ,-1,"C:\\nx\\i.dll",123456789},
 {"C:\\nx\\i.dll,4294967106",REG_SZ,-1,"C:\\nx\\i.dll",-190}, {"C:\\nx\\i.dll,42949671060",REG_SZ,-1,"C:\\nx\\i.dll",-1900}, {"C:\\nx\\i.dll,-190",REG_SZ,-1,"C:\\nx\\i.dll",-190},
 {"C:\\nx\\i.dll,-1",REG_SZ,-1,"C:\\nx\\i.dll",-1}, {"C:\\nx\\i.dll,-1234",REG_SZ,-1,"C:\\nx\\i.dll",-1234}, {"C:\\nx\\i.dll,-12345",REG_SZ,-1,"C:\\nx\\i.dll",-12345},
 {"C:\\nx\\i.dll,-2147483647",REG_SZ,-1,"C:\\nx\\i.dll",-2147483647}, {"\"C:\\nx\\a b.exe\",-1014",REG_SZ,-1,"C:\\nx\\a b.exe",-1014}, {"\"C:\\nx\\a b.exe\"",REG_SZ,-1,"C:\\nx\\a b.exe",0},
 {"C:\\nx\\plain.ico",REG_SZ,-1,"C:\\nx\\plain.ico",0}, {"C:\\nx\\i.dll,",REG_SZ,-1,"C:\\nx\\i.dll",0}, {"C:\\nx\\i.dll, -25",REG_SZ,-1,"C:\\nx\\i.dll",-25}, {"C:\\nx\\i.dll,0",REG_SZ,-1,"C:\\nx\\i.dll",0},
 {"C:\\nx\\noend.ico",REG_SZ,15,"C:\\nx\\noend.ico",0}, {"C:\\nx\\i.dll,-12345",REG_SZ,19,"C:\\nx\\i.dll",-12345},
 {"%NIDX%\\i.dll,-12345",REG_EXPAND_SZ,-1,"C:\\nx\\a longer folder name\\i.dll",-12345}, {"%NIDX%\\e.ico",REG_EXPAND_SZ,-1,"C:\\nx\\a longer folder name\\e.ico",0} };
static HANDLE H[4200]; static int closed;
/* all free numbers taken, and up to a number like xx80: the next key gets one behind it, so that xx00 is ours */
static void fill(void)
{
    int i; for (i = 0; i < 4200; i++) { if (!H[i]) H[i] = CreateSemaphoreW(NULL, 0, 1, NULL); if (i > 4000 && ((ULONG_PTR)H[i] & 0xff) == 0x80) break; }
}
static int look(void) { int i, n = 0; DWORD f; for (i = 0; i < 4200; i++) if (H[i] && !GetHandleInformation(H[i], &f)) { if (!n) printf("  closed: handle %x\n", (int)(LONG_PTR)H[i]); n++; H[i] = 0; } return n; }
int main(void)
{
    int i, wrong = 0, left = 0; IShellFolder *desk; PF pf = (PF)GetProcAddress(GetModuleHandleA("shell32.dll"), (LPCSTR)58);
    setvbuf(stdout, NULL, _IONBF, 0); SetEnvironmentVariableA("NIDX", "C:\\nx\\a longer folder name"); OleInitialize(NULL); SHGetDesktopFolder(&desk);
    fill();
    for (i = 0; i < ARRAYSIZE(T); i++)
    {
        char k[99], c[99]; WCHAR name[99], out[MAX_PATH] = {0}; ITEMIDLIST *pidl, *dir; IShellFolder *f = NULL; EI *ei; HKEY key; int idx = -99999, n, bad; UINT fl = 0; DWORD h0, h1; HRESULT hr;
        WIN32_FIND_DATAW fd = {0};
        sprintf(k, "Software\\Classes\\.nidx%d", i); sprintf(c, "nidx.%d", i); RegSetValueA(HKEY_CURRENT_USER, k, REG_SZ, c, 0);
        sprintf(k, "Software\\Classes\\nidx.%d\\DefaultIcon", i); RegCreateKeyA(HKEY_CURRENT_USER, k, &key); RegSetValueExA(key, NULL, 0, T[i].type, (BYTE *)T[i].val, T[i].size < 0 ? strlen(T[i].val) + 1 : T[i].size); RegCloseKey(key);
        CreateDirectoryA("C:\\nx", NULL); swprintf(name, 99, L"C:\\nx\\f.nidx%d", i); CloseHandle(CreateFileW(name, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, 0));
        hr = SHParseDisplayName(name, NULL, &pidl, 0, NULL); if (FAILED(hr)) { printf("parse %lx\n", hr); wrong++; continue; }
        dir = ILClone(pidl); ILRemoveLastID(dir); IShellFolder_BindToObject(desk, dir, NULL, &IID_IShellFolder, (void **)&f); if (!f) { printf("no folder\n"); return 99; } { LPCITEMIDLIST ch = ILFindLastID(pidl);
        ei = NULL; hr = IShellFolder_GetUIObjectOf(f, NULL, 1, &ch, &IID_IExtractIconW, NULL, (void **)&ei); if (FAILED(hr) || !ei) { printf("no icon object %lx\n", hr); return 98; } }
        ei->lpVtbl->GetIconLocation(ei, 0, out, MAX_PATH, &idx, &fl); look(); fill();
        GetProcessHandleCount(GetCurrentProcess(), &h0); for (n = 0; n < 20; n++) ei->lpVtbl->GetIconLocation(ei, 0, out, MAX_PATH, &idx, &fl); n = look(); fill(); GetProcessHandleCount(GetCurrentProcess(), &h1);
        { char o[MAX_PATH]; WideCharToMultiByte(CP_ACP, 0, out, -1, o, MAX_PATH, NULL, NULL); bad = strcmp(o, T[i].path) || idx != T[i].idx;
        printf("%-7s %-28s -> %s , %d  handles closed %d, left open %d\n", bad ? "WRONG" : "ok", T[i].val, o, idx, n, (int)(h1 - h0)); }
        wrong += bad; closed += n; left += h1 - h0;
        IUnknown_Release((IUnknown *)ei); IShellFolder_Release(f); ILFree(pidl); ILFree(dir); DeleteFileW(name); sprintf(k, "Software\\Classes\\.nidx%d", i); SHDeleteKeyA(HKEY_CURRENT_USER, k); sprintf(k, "Software\\Classes\\nidx.%d", i); SHDeleteKeyA(HKEY_CURRENT_USER, k);
    }
    /* ordinal 58: at most len characters with the final 0 */
    if (pf) for (i = 1; i < 14; i++) { WCHAR w[20]; int j, over = 0; memset(w, 0x55, sizeof(w)); pf(L"path,4294967106", 2, w, i); for (j = i; j < 20; j++) if (w[j] != 0x5555) over++; if (over) { printf("ParseField len %d wrote %d behind\n", i, over); wrong++; } else if (lstrlenW(w) != min(i - 1, 10)) { printf("ParseField len %d gives %d\n", i, lstrlenW(w)); wrong++; } }
    RemoveDirectoryA("C:\\nx"); printf("END wrong %d, handles closed %d, keys left open %d\n", wrong, closed, left); return wrong || closed || left;
}
