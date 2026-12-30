/* Opening thousands of files with the new file dialog (IFileOpenDialog), patches fd-open (comdlg32) and item-parent (shell32).
 *
 * open-many-files.exe : makes folders with files in %TEMP% and removes them again.
 * 1. The items of an array answer exactly like items made one by one from the same ID list (names, paths, attributes).
 * 2. Several threads ask the same items; the last one frees them.
 * 3. Reading the paths of 4,000 items must not grow with the square.
 * 4. The dialog: 4,000 names in the name field, Open; the time until Show() returns and the files that come back.
 * Before the patches 3 and 4 fail (seconds); 1, 2 and the files must be right before and after.
 */
#define COBJMACROS
#define _WIN32_WINNT 0x0a00
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <stdio.h>

#define COUNT 4000

static WCHAR root[MAX_PATH], big[MAX_PATH], small[MAX_PATH];
static LONG bad;
static LARGE_INTEGER freq;

static double now(void)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart * 1000.0 / freq.QuadPart;
}

static void check(BOOL ok, const char *what)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    fflush(stdout);
    if (!ok) InterlockedIncrement(&bad);
}

static void fill(const WCHAR *dir, int count)
{
    WCHAR path[MAX_PATH];
    HANDLE file;
    int i;

    CreateDirectoryW(dir, NULL);
    for (i = 0; i < count; i++)
    {
        swprintf(path, MAX_PATH, L"%ls\\f%04d.png", dir, i);
        file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        CloseHandle(file);
    }
}

static void clear(const WCHAR *dir, int count)
{
    WCHAR path[MAX_PATH];
    int i;

    for (i = 0; i < count; i++)
    {
        swprintf(path, MAX_PATH, L"%ls\\f%04d.png", dir, i);
        DeleteFileW(path);
    }
    RemoveDirectoryW(dir);
}

static ITEMIDLIST *parse(const WCHAR *path)
{
    ITEMIDLIST *pidl = NULL;
    SHParseDisplayName(path, NULL, &pidl, 0, NULL);
    return pidl;
}

static BOOL same_answers(IShellItem *a, IShellItem *b)
{
    static const SIGDN names[] = { SIGDN_NORMALDISPLAY, SIGDN_PARENTRELATIVEPARSING, SIGDN_DESKTOPABSOLUTEPARSING, SIGDN_PARENTRELATIVEEDITING,
                                   SIGDN_DESKTOPABSOLUTEEDITING, SIGDN_FILESYSPATH, SIGDN_PARENTRELATIVEFORADDRESSBAR, SIGDN_PARENTRELATIVE };
    static const SFGAOF masks[] = { 0xffffffff & ~SFGAO_VALIDATE, SFGAO_FOLDER, SFGAO_FILESYSTEM | SFGAO_STREAM };
    BOOL ok = TRUE;
    int i;

    for (i = 0; i < ARRAYSIZE(names); i++)
    {
        WCHAR *p = NULL, *q = NULL;
        HRESULT h1 = IShellItem_GetDisplayName(a, names[i], &p), h2 = IShellItem_GetDisplayName(b, names[i], &q);
        if (h1 != h2 || (SUCCEEDED(h1) && wcscmp(p, q))) ok = FALSE;
        if (SUCCEEDED(h1)) CoTaskMemFree(p);
        if (SUCCEEDED(h2)) CoTaskMemFree(q);
    }
    for (i = 0; i < ARRAYSIZE(masks); i++)
    {
        SFGAOF x = 0, y = 0;
        HRESULT h1 = IShellItem_GetAttributes(a, masks[i], &x), h2 = IShellItem_GetAttributes(b, masks[i], &y);
        if (h1 != h2 || x != y) ok = FALSE;
    }
    return ok;
}

static BOOL array_ok(IShellItemArray *array)
{
    DWORD count = 0, i;
    BOOL ok = TRUE;

    IShellItemArray_GetCount(array, &count);
    for (i = 0; i < count; i++)
    {
        IShellItem *item, *single;
        ITEMIDLIST *pidl;

        IShellItemArray_GetItemAt(array, i, &item);
        SHGetIDListFromObject((IUnknown *)item, &pidl);
        SHCreateItemFromIDList(pidl, &IID_IShellItem, (void **)&single);
        if (!same_answers(item, single)) { printf("      item %lu differs\n", i); ok = FALSE; }
        IShellItem_Release(single);
        IShellItem_Release(item);
        ILFree(pidl);
    }
    return ok && count;
}

static DWORD WINAPI reader(void *arg)
{
    IShellItemArray *array = arg;
    DWORD count, i, r;

    CoInitializeEx(NULL, GetCurrentThreadId() & 4 ? COINIT_APARTMENTTHREADED : COINIT_MULTITHREADED);
    IShellItemArray_GetCount(array, &count);
    for (r = 0; r < 5; r++) for (i = 0; i < count; i++)
    {
        WCHAR *path = NULL, name[20];
        IShellItem *item;

        swprintf(name, 20, L"\\f%04lu.png", i);
        IShellItemArray_GetItemAt(array, i, &item);
        if (FAILED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &path)) || !wcsstr(path, name)) InterlockedIncrement(&bad);
        CoTaskMemFree(path);
        IShellItem_Release(item);
    }
    IShellItemArray_Release(array);
    CoUninitialize();
    return 0;
}

/* a selection as a file dialog gives it out */
static IShellItemArray *folder_array(const WCHAR *dir, UINT max)
{
    ITEMIDLIST *parent = parse(dir), **children = calloc(max, sizeof(*children));
    IShellItemArray *array = NULL;
    IShellFolder *folder = NULL;
    IEnumIDList *list = NULL;
    UINT count = 0, i;

    SHBindToObject(NULL, parent, NULL, &IID_IShellFolder, (void **)&folder);
    IShellFolder_EnumObjects(folder, NULL, SHCONTF_NONFOLDERS, &list);
    while (count < max && IEnumIDList_Next(list, 1, &children[count], NULL) == S_OK) count++;
    SHCreateShellItemArray(parent, NULL, count, (const ITEMIDLIST **)children, &array);
    for (i = 0; i < count; i++) ILFree(children[i]);
    free(children);
    ILFree(parent);
    IEnumIDList_Release(list);
    IShellFolder_Release(folder);
    return array;
}

static volatile double pressed;

static BOOL CALLBACK find_dialog(HWND hwnd, LPARAM lparam)
{
    WCHAR name[32];
    DWORD pid;

    GetWindowThreadProcessId(hwnd, &pid);
    GetClassNameW(hwnd, name, ARRAYSIZE(name));
    if (pid != GetCurrentProcessId() || wcscmp(name, L"#32770") || !IsWindowVisible(hwnd)) return TRUE;
    *(HWND *)lparam = hwnd;
    return FALSE;
}

static DWORD WINAPI press_open(void *arg)
{
    HWND hwnd = NULL;
    int i;

    for (i = 0; i < 500 && !hwnd; i++) { Sleep(20); EnumWindows(find_dialog, (LPARAM)&hwnd); }
    Sleep(1000);
    SendMessageW(hwnd, WM_NULL, 0, 0);
    pressed = now();
    PostMessageW(hwnd, WM_COMMAND, IDOK, (LPARAM)GetDlgItem(hwnd, IDOK));
    return 0;
}

static void dialog(void)
{
    WCHAR *names = malloc(COUNT * 12 * sizeof(WCHAR) + 2), *p = names;
    IShellItemArray *results = NULL;
    IFileOpenDialog *fd;
    IShellItem *folder;
    DWORD count = 0;
    double shown = 0;
    HRESULT hr;
    int i;

    for (i = 0; i < COUNT; i++) p += swprintf(p, 13, L"\"f%04d.png\" ", i);
    SHCreateItemFromParsingName(big, NULL, &IID_IShellItem, (void **)&folder);
    CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_ALL, &IID_IFileOpenDialog, (void **)&fd);
    IFileOpenDialog_SetOptions(fd, FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST);
    IFileOpenDialog_SetFolder(fd, folder);
    IFileOpenDialog_SetFileName(fd, names);
    CloseHandle(CreateThread(NULL, 0, press_open, NULL, 0, NULL));
    hr = IFileOpenDialog_Show(fd, NULL);
    shown = now() - pressed;
    if (SUCCEEDED(hr)) hr = IFileOpenDialog_GetResults(fd, &results);
    if (SUCCEEDED(hr)) IShellItemArray_GetCount(results, &count);
    printf("      Open with %lu files: %.0f ms\n", count, shown);
    check(SUCCEEDED(hr) && count == COUNT, "the dialog returns all files");
    check(shown < 1000, "Open takes less than a second");
    if (results)
    {
        BOOL ok = TRUE;
        DWORD n;

        for (n = 0; n < count; n += 397)
        {
            WCHAR *path = NULL, want[MAX_PATH];
            IShellItem *item;

            swprintf(want, MAX_PATH, L"%ls\\f%04lu.png", big, n);
            IShellItemArray_GetItemAt(results, n, &item);
            if (FAILED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &path)) || wcsicmp(path, want)) ok = FALSE;
            CoTaskMemFree(path);
            IShellItem_Release(item);
        }
        check(ok, "in their order, with the right paths");
        IShellItemArray_Release(results);
    }
    IFileOpenDialog_Release(fd);
    IShellItem_Release(folder);
    free(names);
}

int main(void)
{
    ITEMIDLIST *list[12];
    IShellItemArray *array;
    WCHAR path[MAX_PATH];
    HANDLE threads[8];
    int i, n = 0, round;
    LONG before;
    double t;

    OleInitialize(NULL);
    QueryPerformanceFrequency(&freq);
    GetTempPathW(MAX_PATH, path);
    GetLongPathNameW(path, path, MAX_PATH);
    swprintf(root, MAX_PATH, L"%lsopen-many-files", path);
    swprintf(big, MAX_PATH, L"%ls\\big", root);
    swprintf(small, MAX_PATH, L"%ls\\small", root);
    CreateDirectoryW(root, NULL);
    fill(big, COUNT);
    fill(small, 30);

    for (i = 0; i < 3; i++) { swprintf(path, MAX_PATH, L"%ls\\f%04d.png", small, i); list[n++] = parse(path); }
    for (i = 0; i < 3; i++) { swprintf(path, MAX_PATH, L"%ls\\f%04d.png", big, i); list[n++] = parse(path); }
    list[n++] = parse(big);
    list[n++] = parse(L"C:\\");
    list[n++] = parse(L"C:\\windows");
    list[n++] = parse(L"C:\\windows\\system32");
    list[n++] = parse(L"::{20D04FE0-3AEA-1069-A2D8-08002B30309D}");
    if (SUCCEEDED(SHCreateShellItemArrayFromIDLists(n, (const ITEMIDLIST **)list, &array)))
    {
        check(array_ok(array), "items from several folders answer like single items");
        IShellItemArray_Release(array);
    }
    else check(FALSE, "SHCreateShellItemArrayFromIDLists");
    for (i = 0; i < n; i++) ILFree(list[i]);
    array = folder_array(small, 30);
    check(array_ok(array), "items of one folder answer like single items");
    IShellItemArray_Release(array);

    before = bad;
    for (round = 0; round < 20; round++)
    {
        ITEMIDLIST *pidls[30];
        for (i = 0; i < 30; i++) { swprintf(path, MAX_PATH, L"%ls\\f%04d.png", small, i); pidls[i] = parse(path); }
        SHCreateShellItemArrayFromIDLists(30, (const ITEMIDLIST **)pidls, &array);
        for (i = 0; i < 30; i++) ILFree(pidls[i]);
        for (i = 0; i < 8; i++) { IShellItemArray_AddRef(array); threads[i] = CreateThread(NULL, 0, reader, array, 0, NULL); }
        IShellItemArray_Release(array);
        WaitForMultipleObjects(8, threads, TRUE, 60000);
        for (i = 0; i < 8; i++) CloseHandle(threads[i]);
    }
    check(bad == before, "eight threads read the same items");

    array = folder_array(big, COUNT);
    t = now();
    for (i = 0; i < COUNT; i++)
    {
        WCHAR *name = NULL;
        IShellItem *item;

        if (FAILED(IShellItemArray_GetItemAt(array, i, &item))) break;
        IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &name);
        CoTaskMemFree(name);
        IShellItem_Release(item);
    }
    t = now() - t;
    printf("      the paths of %d items: %.0f ms\n", i, t);
    check(i == COUNT && t < 1000, "reading the paths takes less than a second");
    IShellItemArray_Release(array);

    dialog();
    clear(big, COUNT);
    clear(small, 30);
    RemoveDirectoryW(root);
    printf("%s\n", bad ? "FAILED" : "PASSED");
    return bad != 0;
}
