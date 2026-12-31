/* cloud-file: what cldapi.dll says about ordinary files. Each function runs in a process of its own with a limit of 10 s:
 * a function that is only a stub ends the process. Usage: cloudfile (all) | cloudfile N (one). Asks only, changes nothing. */
#include <windows.h>
#include <stdio.h>
typedef HRESULT (WINAPI *info_t)(HANDLE,int,void*,DWORD,DWORD*);
typedef HRESULT (WINAPI *path_t)(const WCHAR*,int,void*,DWORD,DWORD*);
typedef HRESULT (WINAPI *range_t)(HANDLE,int,LARGE_INTEGER,LARGE_INTEGER,void*,DWORD,DWORD*);
typedef DWORD (WINAPI *tag_t)(DWORD,DWORD);
typedef DWORD (WINAPI *finfo_t)(const void*,int);
typedef DWORD (WINAPI *find_t)(const WIN32_FIND_DATAW*);
static const char *name[]={"info class 1 (as Photoshop asks)","info class 0","info, folder","info, closed handle","info, handle 0",
 "state from tag 0","state from archive","state from find data","state from tag info","state from basic info class","sync root by path (Windows folder)",
 "sync root by path, no such file","sync root by handle","range info","state from a cloud tag","sync root by path, NULL"};
#define N 16
static int one(int n)
{
    static BYTE buf[0x200]; DWORD ret=0xdead; HRESULT hr=0; WCHAR dir[MAX_PATH],file[MAX_PATH]; HANDLE h,d; LARGE_INTEGER z={0},l; WIN32_FIND_DATAW fd={0};
    HMODULE m=LoadLibraryA("cldapi.dll"); l.QuadPart=-1;
    if(!m){ printf("no cldapi.dll %lu\n",GetLastError()); return 0; }
    GetWindowsDirectoryW(dir,MAX_PATH); lstrcpyW(file,dir); lstrcatW(file,L"\\win.ini");
    h=CreateFileW(file,0x80,7,NULL,3,0x200000,NULL); d=CreateFileW(dir,0x80,7,NULL,3,0x2200000,NULL);
    if(h==INVALID_HANDLE_VALUE||d==INVALID_HANDLE_VALUE){ printf("no file %lu\n",GetLastError()); return 0; }
#define P(t,x) t p=(t)(void*)GetProcAddress(m,x); if(!p){ printf("not there\n"); return 0; }
    switch(n){
    case 0: case 1: case 2: case 3: case 4: { P(info_t,"CfGetPlaceholderInfo"); if(n==3) CloseHandle(h);
        hr=p(n==2?d:n==4?NULL:h,n!=1,buf,sizeof(buf),&ret); break; }
    case 5: { P(tag_t,"CfGetPlaceholderStateFromAttributeTag"); hr=p(0x80,0); break; }
    case 6: { P(tag_t,"CfGetPlaceholderStateFromAttributeTag"); hr=p(0x20,0); break; }
    case 14: { P(tag_t,"CfGetPlaceholderStateFromAttributeTag"); hr=p(0x420,0x9000001a); break; }
    case 7: { P(find_t,"CfGetPlaceholderStateFromFindData"); FindClose(FindFirstFileW(file,&fd)); hr=p(&fd); break; }
    case 8: { P(finfo_t,"CfGetPlaceholderStateFromFileInfo"); FILE_ATTRIBUTE_TAG_INFO t={0x20,0}; hr=p(&t,FileAttributeTagInfo); break; }
    case 9: { P(finfo_t,"CfGetPlaceholderStateFromFileInfo"); FILE_BASIC_INFO b={{{0}}}; b.FileAttributes=0x20; hr=p(&b,FileBasicInfo); break; }
    case 10: case 11: case 15: { P(path_t,"CfGetSyncRootInfoByPath"); hr=p(n==10?dir:n==15?NULL:L"C:\\no such file here",0,buf,sizeof(buf),&ret); break; }
    case 12: { P(info_t,"CfGetSyncRootInfoByHandle"); hr=p(d,0,buf,sizeof(buf),&ret); break; }
    case 13: { P(range_t,"CfGetPlaceholderRangeInfo"); hr=p(h,1,z,l,buf,sizeof(buf),&ret); break; }
    }
    printf("0x%08lx size %lx\n",(unsigned long)hr,ret); return 0;
}
int main(int c,char **v)
{
    int i; char exe[MAX_PATH],cmd[MAX_PATH+20]; setvbuf(stdout,NULL,_IONBF,0); SetErrorMode(3);
    if(c>1) return one(atoi(v[1]));
    GetModuleFileNameA(NULL,exe,MAX_PATH);
    for(i=0;i<N;i++){ STARTUPINFOA s={sizeof(s)}; PROCESS_INFORMATION p; DWORD rc=0;
        printf("%-38s ",name[i]); sprintf(cmd,"\"%s\" %d",exe,i);
        if(!CreateProcessA(NULL,cmd,NULL,NULL,TRUE,0,NULL,NULL,&s,&p)){ printf("not started\n"); continue; }
        if(WaitForSingleObject(p.hProcess,10000)){ TerminateProcess(p.hProcess,9); printf("TIME LIMIT\n"); }
        GetExitCodeProcess(p.hProcess,&rc); if(rc) printf("ENDED 0x%lx\n",rc); CloseHandle(p.hProcess); CloseHandle(p.hThread); }
    return 0;
}
