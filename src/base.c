#include "base.h"


int _fltused = 0;
const WCHAR *const cc_labels[CC_VALUES] = {L"电脑名称",L"CPU",L"主板",L"内存",L"显卡",L"硬盘",L"网卡",L"备注",
L"内核数",L"Performance-core（性能核）数",L"Efficient-core（能效核）数",L"低功耗高效内核数量",L"总线程数",L"最大睿频频率",L"英特尔® 睿频加速 Max 技术 3.0 频率 ‡",L"Performance-core（性能核）最大睿频频率",L"Efficient-core（能效核）最大睿频频率",L"Performance-core（性能核）基本频率",L"Efficient-core（能效核）基本频率"};
const char *const cc_columns[CC_VALUES] = {"name","cpu","board","memory","gpu","disk","network","notes","cpu_cores","cpu_pcores","cpu_ecores","cpu_lpcores","cpu_threads","cpu_turbo","cpu_max3","cpu_pturbo","cpu_eturbo","cpu_pbase","cpu_ebase"};
void *cc_alloc(size_t n) { return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, n ? n : 1); }
void cc_free(void *p) { if(p) HeapFree(GetProcessHeap(), 0, p); }
WCHAR *cc_wdup(const WCHAR *s) {
    size_t n = s ? (size_t)lstrlenW(s) : 0;
    WCHAR *p = cc_alloc((n+1)*sizeof(WCHAR));
    if(p && n) memcpy(p,s,n*sizeof(WCHAR));
    return p;
}
BOOL cc_copy(WCHAR *dst, size_t cap, const WCHAR *s) {
    size_t n = (size_t)lstrlenW(s);
    if(n>=cap) return FALSE;
    memcpy(dst,s,(n+1)*sizeof(WCHAR)); return TRUE;
}
BOOL cc_cat(WCHAR *dst, size_t cap, const WCHAR *s) {
    size_t n=(size_t)lstrlenW(dst);
    return n<cap && cc_copy(dst+n,cap-n,s);
}
char *cc_utf8(const WCHAR *s) {
    int n=WideCharToMultiByte(CP_UTF8,0,s,-1,NULL,0,NULL,NULL);
    char *p;
    if(!n) return NULL;
    p=cc_alloc((size_t)n);
    if(p && !WideCharToMultiByte(CP_UTF8,0,s,-1,p,n,NULL,NULL)) {cc_free(p);p=NULL;}
    return p;
}
WCHAR *cc_wide(const char *s, int bytes) {
    int n; WCHAR *p;
    if(!bytes) return cc_wdup(L"");
    n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,bytes,NULL,0);
    if(!n) return NULL;
    p=cc_alloc(((size_t)n+1)*sizeof(WCHAR));
    if(p && !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,bytes,p,n)) {cc_free(p);p=NULL;}
    return p;
}
void cc_error(WCHAR *out, const WCHAR *text) { lstrcpynW(out,text,CC_ERROR); }
void cc_syserror(WCHAR *out, const WCHAR *context) {
    DWORD code=GetLastError(); WCHAR message[512];
    cc_logf("ERROR Win32 code=%lu",(unsigned long)code);
    message[0]=0; FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,NULL,code,0,message,CC_COUNT(message),NULL);
    cc_error(out,context); cc_cat(out,CC_ERROR,L"\r\n"); cc_cat(out,CC_ERROR,message);
}
void cc_number(WCHAR *out, size_t cap, sqlite3_int64 n) {
    char *p=sqlite3_mprintf("%lld",n); WCHAR *w=p?cc_wide(p,-1):NULL;
    if(w) {cc_copy(out,cap,w);cc_free(w);} else if(cap) out[0]=0;
    sqlite3_free(p);
}
void cc_now(char out[32]) {
    SYSTEMTIME st; GetSystemTime(&st);
    sqlite3_snprintf(32,out,"%04u-%02u-%02uT%02u:%02u:%02uZ",(unsigned)st.wYear,(unsigned)st.wMonth,(unsigned)st.wDay,(unsigned)st.wHour,(unsigned)st.wMinute,(unsigned)st.wSecond);
}
void card_clear(Card *card) {
    unsigned i; for(i=0;i<CC_VALUES;i++) cc_free(card->v[i]); memset(card,0,sizeof(*card));
}
BOOL card_set(Card *card, unsigned field, const WCHAR *value) {
    WCHAR *p;
    if(field>=CC_VALUES || lstrlenW(value)>CC_MAX_TEXT) return FALSE;
    p=cc_wdup(value); if(!p) return FALSE;
    cc_free(card->v[field]); card->v[field]=p; return TRUE;
}
void cardlist_clear(CardList *list) {
    size_t i; for(i=0;i<list->count;i++) card_clear(&list->items[i]); cc_free(list->items); memset(list,0,sizeof(*list));
}
BOOL cardlist_push(CardList *list, Card *card) {
    if(list->count==list->capacity) {
        size_t next=list->capacity?list->capacity*2:64;
        Card *p=cc_alloc(next*sizeof(Card));
        if(!p) return FALSE;
        if(list->count) memcpy(p,list->items,list->count*sizeof(Card));
        cc_free(list->items);list->items=p;list->capacity=next;
    }
    list->items[list->count++]=*card;memset(card,0,sizeof(*card));return TRUE;
}
BOOL cc_exe_dir(WCHAR *out) {
    DWORD n=GetModuleFileNameW(NULL,out,CC_PATH); size_t i;
    if(!n || n>=CC_PATH) return FALSE;
    for(i=n;i>0;i--) if(out[i-1]==L'\\') {out[i-1]=0;return TRUE;}
    return FALSE;
}
BOOL cc_join(WCHAR *out, const WCHAR *dir, const WCHAR *name) {
    return cc_copy(out,CC_PATH,dir) && cc_cat(out,CC_PATH,L"\\") && cc_cat(out,CC_PATH,name);
}
BOOL cc_read_file(const WCHAR *path, char **out, size_t *size, WCHAR *err) {
    HANDLE h; LARGE_INTEGER n; DWORD done; char *p;
    *out=NULL;*size=0;
    h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(h==INVALID_HANDLE_VALUE) {cc_syserror(err,L"无法读取文件。");return FALSE;}
    if(!GetFileSizeEx(h,&n) || n.QuadPart>64*1024*1024 || n.QuadPart<0) {cc_error(err,L"文件过大（上限 64 MB）或大小无效。");CloseHandle(h);return FALSE;}
    p=cc_alloc((size_t)n.QuadPart+1);
    if(!p) {cc_error(err,L"内存不足。");CloseHandle(h);return FALSE;}
    if(!ReadFile(h,p,(DWORD)n.QuadPart,&done,NULL) || done!=(DWORD)n.QuadPart) {cc_syserror(err,L"读取文件失败。");cc_free(p);CloseHandle(h);return FALSE;}
    CloseHandle(h);*out=p;*size=(size_t)n.QuadPart;return TRUE;
}
BOOL cc_write_file(const WCHAR *path, const void *data, size_t size, WCHAR *err) {
    HANDLE h; DWORD done; BOOL ok;
    if(size>MAXDWORD) {cc_error(err,L"文件过大。");return FALSE;}
    h=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if(h==INVALID_HANDLE_VALUE) {cc_syserror(err,L"无法创建文件。");return FALSE;}
    ok=WriteFile(h,data,(DWORD)size,&done,NULL) && done==(DWORD)size && FlushFileBuffers(h);
    if(!ok) cc_syserror(err,L"写入文件失败。");
    CloseHandle(h);if(!ok) DeleteFileW(path);return ok;
}
BOOL cc_replace_file(const WCHAR *path, const void *data, size_t size, WCHAR *err) {
    WCHAR destination[CC_PATH],temp[CC_PATH],suffix[48];
    WCHAR *filename=NULL;
    GUID id;
    DWORD length=GetFullPathNameW(path,CC_COUNT(destination),destination,&filename);
    if(!length||length>=CC_COUNT(destination)||!filename||!*filename){
        cc_error(err,L"目标文件路径无效或过长。");return FALSE;
    }
    if(FAILED(CoCreateGuid(&id))||!StringFromGUID2(&id,suffix,CC_COUNT(suffix))){
        cc_error(err,L"无法生成临时文件名。");return FALSE;
    }
    {
        size_t directory=(size_t)(filename-destination);
        memcpy(temp,destination,directory*sizeof(*temp));
        temp[directory]=0;
    }
    if(!cc_cat(temp,CC_COUNT(temp),suffix)||!cc_cat(temp,CC_COUNT(temp),L".tmp")){
        cc_error(err,L"临时文件路径过长。");return FALSE;
    }
    if(!cc_write_file(temp,data,size,err))return FALSE;
    if(MoveFileExW(temp,destination,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return TRUE;
    cc_syserror(err,L"无法替换目标文件。请检查文件权限或关闭正在占用该文件的程序。");
    DeleteFileW(temp);
    return FALSE;
}
BOOL cc_same_path(const WCHAR *a, const WCHAR *b) {
    WCHAR aa[CC_PATH],bb[CC_PATH];DWORD na,nb;HANDLE ha,hb;BY_HANDLE_FILE_INFORMATION ia,ib;BOOL same=FALSE;
    na=GetFullPathNameW(a,CC_PATH,aa,NULL);nb=GetFullPathNameW(b,CC_PATH,bb,NULL);
    if(!na||!nb||na>=CC_PATH||nb>=CC_PATH)return TRUE;
    if(lstrcmpiW(aa,bb)==0)return TRUE;
    ha=CreateFileW(a,0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    hb=CreateFileW(b,0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(ha!=INVALID_HANDLE_VALUE&&hb!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(ha,&ia)&&GetFileInformationByHandle(hb,&ib))
        same=ia.dwVolumeSerialNumber==ib.dwVolumeSerialNumber&&ia.nFileIndexHigh==ib.nFileIndexHigh&&ia.nFileIndexLow==ib.nFileIndexLow;
    if(ha!=INVALID_HANDLE_VALUE)CloseHandle(ha);if(hb!=INVALID_HANDLE_VALUE)CloseHandle(hb);return same;
}


/* Native multiline Edit expects CRLF even when imported records use LF or CR.
   Normalize only the control text; keep the database snapshot unchanged. */
WCHAR *cc_crlf(const WCHAR *s) {
    size_t i,n=s?(size_t)lstrlenW(s):0,extra=0,at=0;WCHAR *out;
    for(i=0;i<n;i++)if(s[i]==L'\r'){if(i+1<n&&s[i+1]==L'\n')i++;else extra++;}else if(s[i]==L'\n')extra++;
    out=cc_alloc((n+extra+1)*sizeof(WCHAR));if(!out)return NULL;
    for(i=0;i<n;i++){
        if(s[i]==L'\r'||s[i]==L'\n'){
            if(s[i]==L'\r'&&i+1<n&&s[i+1]==L'\n')i++;
            out[at++]=L'\r';out[at++]=L'\n';
        }else out[at++]=s[i];
    }
    return out;
}
BOOL cc_set_edit_text(HWND edit,const WCHAR *text) {
    WCHAR *native=cc_crlf(text);BOOL ok;
    if(!native){cc_log("ERROR ui.edit.newline_allocation");return FALSE;}
    ok=SetWindowTextW(edit,native);cc_free(native);
    if(!ok)cc_logf("ERROR ui.edit.set_text win32=%lu",(unsigned long)GetLastError());return ok;
}