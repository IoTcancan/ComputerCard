#include "base.h"
#include <stdarg.h>

#define CC_LOG_LIMIT 60 /* Persistent history and pending queue are both bounded. */
#define CC_LOG_MAX_EVENT 8192
#define CC_LOG_READ_LIMIT (512*1024)
#define CC_LOG_BATCH_WAIT_MS 120 /* Coalesce bursts without delaying shutdown. */

typedef struct LogEntry { struct LogEntry *next;DWORD bytes;char text[1]; } LogEntry;
typedef struct Logger {
    HANDLE file,wake,thread;CRITICAL_SECTION mutex;WCHAR directory[CC_PATH];
    LogEntry *head,*tail,*history[CC_LOG_LIMIT];unsigned queued,count;
    BOOL stopping,failed,ready;
} Logger;
/* A process service owns these handles; the writer alone owns the history. */
static Logger logger;

static BOOL log_level_enabled(const char *event) {
    if(!event)return FALSE;
#ifdef CC_DIAGNOSTICS
    return TRUE;
#else
    return strncmp(event,"INFO ",5)==0||strncmp(event,"WARN ",5)==0||
           strncmp(event,"ERROR ",6)==0||strncmp(event,"FATAL ",6)==0;
#endif
}
#ifndef CC_DIAGNOSTICS
static BOOL log_keep_previous(const char *line,size_t length) {
    const char *event;
    if(length<=24)return FALSE;
    event=line+24;
    if(strncmp(event,"pid=",4)==0){
        event=strchr(event,' ');if(!event||strncmp(++event,"tid=",4)!=0)return FALSE;
        event=strchr(event,' ');if(!event)return FALSE;
        event++;
    }
    static const char *const noisy[]={
        "INFO database.query.","INFO ui.list.applied ","INFO ui.card.display ",
        "INFO ui.editor.layout ","INFO ui.editor.name_visible ","INFO ui.editor.open ",
        "INFO ui.editor.close ","INFO ui.inline.","INFO ui.context.","INFO ui.hardware.copy ",
        "INFO worker.job.start ","INFO worker.job.complete ","ERROR worker.job.complete ",
        "INFO worker.start ","INFO ui.theme ","INFO hardware.native.publish ",
        "INFO hardware.cpuid ","INFO hardware.pnp.complete ","INFO hardware.disk.descriptor ",
        "INFO hardware.smbios version=","INFO hardware.smbios.complete ","INFO hardware.cpu.crosscheck "
    };
    if(!log_level_enabled(event))return FALSE;
    for(unsigned i=0;i<CC_COUNT(noisy);i++)if(strncmp(event,noisy[i],strlen(noisy[i]))==0)return FALSE;
    return TRUE;
}
#endif

static void log_keep(Logger *log,LogEntry *entry) {
    if(log->count==CC_LOG_LIMIT){
        cc_free(log->history[0]);
        memmove(log->history,log->history+1,(CC_LOG_LIMIT-1)*sizeof(log->history[0]));log->count--;
    }
    log->history[log->count++]=entry;
}
static BOOL log_load(Logger *log) {
    LARGE_INTEGER size,start;DWORD bytes=0;char *text,*at,*end;
    if(!GetFileSizeEx(log->file,&size)||size.QuadPart<0)return FALSE;
    start.QuadPart=size.QuadPart>CC_LOG_READ_LIMIT?size.QuadPart-CC_LOG_READ_LIMIT:0;
    if(!SetFilePointerEx(log->file,start,NULL,FILE_BEGIN))return FALSE;
    text=cc_alloc((size_t)(size.QuadPart-start.QuadPart)+1);if(!text)return FALSE;
    if(!ReadFile(log->file,text,(DWORD)(size.QuadPart-start.QuadPart),&bytes,NULL)){cc_free(text);return FALSE;}
    at=text;end=text+bytes;
    /* A seek may land in an old UTF-8 event. Discard its incomplete first line. */
    if(start.QuadPart){while(at<end&&*at!='\n')at++;if(at<end)at++;}
    while(at<end){
        char *line=at;size_t length;LogEntry *entry;
        while(at<end&&*at!='\n')at++;
        length=(size_t)(at-line);if(at<end)at++;else break;
        if(length&&line[length-1]=='\r')length--;
        if(!length||length>CC_LOG_MAX_EVENT+128)continue;
#ifndef CC_DIAGNOSTICS
        {char saved=line[length];BOOL keep;line[length]='\0';keep=log_keep_previous(line,length);line[length]=saved;if(!keep)continue;}
#endif
        {WCHAR *wide=cc_wide(line,(int)length);if(!wide)continue;cc_free(wide);}
        entry=cc_alloc(sizeof(*entry)+length+2);if(!entry){cc_free(text);return FALSE;}
        memcpy(entry->text,line,length);memcpy(entry->text+length,"\r\n",2);entry->bytes=(DWORD)length+2;log_keep(log,entry);
    }
    cc_free(text);return TRUE;
}
static BOOL log_persist(Logger *log) {
    LARGE_INTEGER zero;unsigned i;DWORD written;zero.QuadPart=0;
    if(!SetFilePointerEx(log->file,zero,NULL,FILE_BEGIN))return FALSE;
    for(i=0;i<log->count;i++){
        LogEntry *entry=log->history[i];
        if(!WriteFile(log->file,entry->text,entry->bytes,&written,NULL)||written!=entry->bytes)return FALSE;
    }
    return SetEndOfFile(log->file)&&FlushFileBuffers(log->file);
}
static void log_remove_legacy(Logger *log) {
    WCHAR pattern[CC_PATH],path[CC_PATH];WIN32_FIND_DATAW item;HANDLE find;
    if(!cc_join(pattern,log->directory,L"runtime-????????.log"))return;
    find=FindFirstFileW(pattern,&item);if(find==INVALID_HANDLE_VALUE)return;
    do{
        unsigned i;BOOL daily=lstrlenW(item.cFileName)==20;
        for(i=8;i<16&&daily;i++)if(item.cFileName[i]<L'0'||item.cFileName[i]>L'9')daily=FALSE;
        if(daily&&!(item.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&cc_join(path,log->directory,item.cFileName)){
            if(!DeleteFileW(path))OutputDebugStringW(L"ComputerCard: legacy log cleanup failed.\r\n");
        }
    }while(FindNextFileW(find,&item));FindClose(find);
}
static DWORD WINAPI log_main(void *context) {
    Logger *log=context;BOOL legacy_removed=FALSE;
    if(!log_load(log)){log->failed=TRUE;OutputDebugStringW(L"ComputerCard: log history read failed.\r\n");}
    for(;;){
        LogEntry *entry;BOOL stopping,had_entries=FALSE;DWORD wait=WaitForSingleObject(log->wake,CC_LOG_BATCH_WAIT_MS);
        if(wait!=WAIT_OBJECT_0&&wait!=WAIT_TIMEOUT){OutputDebugStringW(L"ComputerCard: log thread wait failed.\r\n");return 1;}
        for(;;){
            EnterCriticalSection(&log->mutex);entry=log->head;stopping=log->stopping;
            if(entry){log->head=entry->next;if(!log->head)log->tail=NULL;log->queued--;}
            LeaveCriticalSection(&log->mutex);
            if(!entry)break;log_keep(log,entry);
            had_entries=TRUE;
        }
        /* Persist a burst once instead of rewriting and flushing the file for
           every event. The bounded history remains in memory and is flushed
           again during shutdown. */
        if(!log->failed&&(had_entries||stopping)&&!log_persist(log)){
            log->failed=TRUE;OutputDebugStringW(L"ComputerCard: log write failed; inspect disk capacity and permissions.\r\n");
        }
        if(!log->failed&&!legacy_removed){log_remove_legacy(log);legacy_removed=TRUE;}
        if(stopping)return log->failed?1:0;
    }
}
BOOL cc_log_init(const WCHAR *data_dir) {
    WCHAR dir[CC_PATH],path[CC_PATH];DWORD attributes;
    if(logger.ready)return FALSE;
    memset(&logger,0,sizeof(logger));logger.file=INVALID_HANDLE_VALUE;
    if(!cc_join(dir,data_dir,L"logs")||(!CreateDirectoryW(dir,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS))return FALSE;
    attributes=GetFileAttributesW(dir);
    if(attributes==INVALID_FILE_ATTRIBUTES||!(attributes&FILE_ATTRIBUTE_DIRECTORY)||(attributes&FILE_ATTRIBUTE_REPARSE_POINT))return FALSE;
    if(!cc_copy(logger.directory,CC_PATH,dir)||!cc_join(path,dir,L"runtime.log"))return FALSE;
    attributes=GetFileAttributesW(path);
    if(attributes!=INVALID_FILE_ATTRIBUTES&&(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return FALSE;
    /* Deny other writers. A reader may inspect the current bounded history. */
    logger.file=CreateFileW(path,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,NULL,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if(logger.file==INVALID_HANDLE_VALUE)return FALSE;
    {BY_HANDLE_FILE_INFORMATION info;if(!GetFileInformationByHandle(logger.file,&info)||(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)||info.nNumberOfLinks!=1){CloseHandle(logger.file);return FALSE;}}
    if(!InitializeCriticalSectionAndSpinCount(&logger.mutex,0)){CloseHandle(logger.file);return FALSE;}
    logger.wake=CreateEventW(NULL,FALSE,FALSE,NULL);
    if(logger.wake)logger.thread=CreateThread(NULL,0,log_main,&logger,0,NULL);
    if(!logger.wake||!logger.thread){if(logger.wake)CloseHandle(logger.wake);CloseHandle(logger.file);DeleteCriticalSection(&logger.mutex);return FALSE;}
    logger.ready=TRUE;return TRUE;
}
void cc_log(const char *event) {
    SYSTEMTIME time;char prefix[128];size_t prefix_bytes,event_bytes,i;LogEntry *entry;WCHAR *debug;
    if(!logger.ready||!log_level_enabled(event))return;
    GetLocalTime(&time);
    sqlite3_snprintf(sizeof(prefix),prefix,"%04u-%02u-%02u %02u:%02u:%02u.%03u ",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,time.wMilliseconds);
    event_bytes=strlen(event);
    if(event_bytes>CC_LOG_MAX_EVENT){event_bytes=CC_LOG_MAX_EVENT;while(event_bytes&&((unsigned char)event[event_bytes]&0xc0)==0x80)event_bytes--;}
    prefix_bytes=strlen(prefix);entry=cc_alloc(sizeof(*entry)+prefix_bytes+event_bytes+2);
    if(!entry){OutputDebugStringW(L"ComputerCard: log entry allocation failed.\r\n");return;}
    entry->bytes=(DWORD)(prefix_bytes+event_bytes+2);memcpy(entry->text,prefix,prefix_bytes);
    /* Untrusted line breaks cannot forge additional persistent log records. */
    for(i=0;i<event_bytes;i++)entry->text[prefix_bytes+i]=(unsigned char)event[i]<32?' ':event[i];
    memcpy(entry->text+prefix_bytes+event_bytes,"\r\n",2);
    EnterCriticalSection(&logger.mutex);
    if(logger.stopping){LeaveCriticalSection(&logger.mutex);cc_free(entry);return;}
    if(logger.queued==CC_LOG_LIMIT){LogEntry *old=logger.head;logger.head=old->next;logger.queued--;cc_free(old);}
    if(logger.tail)logger.tail->next=entry;else logger.head=entry;logger.tail=entry;logger.queued++;
    if(!SetEvent(logger.wake))OutputDebugStringW(L"ComputerCard: log notification failed.\r\n");
    LeaveCriticalSection(&logger.mutex);
    if(IsDebuggerPresent()){
        debug=cc_wide(event,(int)event_bytes);if(debug){OutputDebugStringW(debug);OutputDebugStringW(L"\r\n");cc_free(debug);}
    }
}
void cc_logf(const char *format,...) {
    va_list args;char *text;if(!logger.ready)return;
#ifndef CC_DIAGNOSTICS
    if(strncmp(format,"DEBUG ",6)==0)return;
#endif
    va_start(args,format);text=sqlite3_vmprintf(format,args);va_end(args);
    if(text){cc_log(text);sqlite3_free(text);}
}
void cc_log_close(void) {
    unsigned i;LogEntry *entry;if(!logger.ready)return;
    /* All producer threads have ended before this process service is closed. */
    EnterCriticalSection(&logger.mutex);logger.stopping=TRUE;SetEvent(logger.wake);LeaveCriticalSection(&logger.mutex);
    if(WaitForSingleObject(logger.thread,INFINITE)!=WAIT_OBJECT_0)OutputDebugStringW(L"ComputerCard: log shutdown failed.\r\n");
    while((entry=logger.head)!=NULL){logger.head=entry->next;cc_free(entry);}
    for(i=0;i<logger.count;i++)cc_free(logger.history[i]);
    CloseHandle(logger.thread);CloseHandle(logger.wake);CloseHandle(logger.file);DeleteCriticalSection(&logger.mutex);logger.ready=FALSE;
}
#ifdef CC_DIAGNOSTICS
static DWORD WINAPI log_test_producer(void *context) {
    unsigned i;for(i=0;i<150;i++)cc_logf("TEST concurrent producer=%llu event=%u",(unsigned long long)(UINT_PTR)context,i);return 0;
}
static BOOL log_test_read(const WCHAR *path,const char *first,const char *last) {
    char *text=NULL;size_t bytes=0,i;unsigned lines=0;WCHAR err[CC_ERROR];BOOL ok;
    if(!cc_read_file(path,&text,&bytes,err))return FALSE;
    for(i=0;i<bytes;i++)if(text[i]=='\n')lines++;
    {WCHAR *wide=cc_wide(text,(int)bytes);ok=wide!=NULL;cc_free(wide);}
    ok=ok&&lines==60&&(!first||strstr(text,first)!=NULL)&&(!last||strstr(text,last)!=NULL);cc_free(text);return ok;
}
int cc_log_selftest(const WCHAR *directory) {
    WCHAR path[CC_PATH],logs[CC_PATH],err[CC_ERROR];unsigned i;HANDLE threads[4]={0};BOOL ok=TRUE;char *longtext;
    if(!CreateDirectoryW(directory,NULL)||!cc_join(logs,directory,L"logs")||!cc_join(path,logs,L"runtime.log")||!cc_log_init(directory))return 2;
    for(i=0;i<205;i++)cc_logf("TEST rotate index=%03u",i);
    cc_log_close();ok=log_test_read(path,"index=145","index=204");
    if(!cc_log_init(directory))return 2;
    for(i=205;i<210;i++)cc_logf("TEST rotate index=%03u",i);
    cc_log_close();ok=log_test_read(path,"index=150","index=209")&&ok;
    if(!cc_log_init(directory))return 2;
    for(i=0;i<4;i++){threads[i]=CreateThread(NULL,0,log_test_producer,(void *)(UINT_PTR)i,0,NULL);if(!threads[i])ok=FALSE;}
    for(i=0;i<4;i++)if(threads[i]){if(WaitForSingleObject(threads[i],INFINITE)!=WAIT_OBJECT_0)ok=FALSE;CloseHandle(threads[i]);}
    cc_log("TEST newline\r\nFORGED\t中文");
    longtext=cc_alloc(9001);if(longtext){memset(longtext,'x',8191);memcpy(longtext+8191,"中文",6);cc_log(longtext);cc_free(longtext);}else ok=FALSE;
    cc_log("TEST final 中文 marker");cc_log_close();ok=log_test_read(path,"TEST newline  FORGED 中文","TEST final 中文 marker")&&ok;
    {const char *report=ok?"PASS log ring: 60 records; overwrite; reopen; four producers; newline sanitization; UTF-8 truncation\r\n":"FAIL log ring\r\n";
    if(!cc_join(path,directory,L"log-test.txt")||!cc_write_file(path,report,strlen(report),err))return 2;}
    return ok?0:1;
}
#endif
