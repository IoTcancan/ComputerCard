#include "worker.h"
#include "csv.h"
#include "json.h"
#include <ole2.h>
struct Worker {
    CRITICAL_SECTION mutex;HANDLE wake,thread;HWND notify;
    Work *head,*tail,*done_head,*done_tail,*initial;
    WCHAR database[CC_PATH],data[CC_PATH];
    BOOL stopping;int width,height,dpi;
};
Work *work_new(WorkKind kind) {Work *w=cc_alloc(sizeof(*w));if(w)w->kind=kind;return w;}
void work_free(Work *w) {if(!w)return;card_clear(&w->card);cardlist_clear(&w->rows);cc_free(w->ids);cc_free(w);}
static void worker_deliver(Worker *worker,Work *w) {
    w->next=NULL;EnterCriticalSection(&worker->mutex);
    if(worker->done_tail)worker->done_tail->next=w;else worker->done_head=w;worker->done_tail=w;
    LeaveCriticalSection(&worker->mutex);
    if(worker->notify&&!PostMessageW(worker->notify,WM_CC_WORK,0,0))cc_logf("ERROR worker.notify win32=%lu retained_in_mailbox=1",(unsigned long)GetLastError());
}
static BOOL worker_backup(Store *store,Worker *worker,const WCHAR *kind,WCHAR *err) {
    WCHAR dir[CC_PATH],path[CC_PATH],name[128];SYSTEMTIME t;
    if(!cc_join(dir,worker->data,L"backups")){cc_error(err,L"备份目录路径过长。");return FALSE;}
    if(!CreateDirectoryW(dir,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS){cc_syserror(err,L"无法创建自动备份目录。");return FALSE;}
    GetLocalTime(&t);wsprintfW(name,L"before-%s-%04u%02u%02u-%02u%02u%02u-%lu.db",kind,t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,GetTickCount());
    if(!cc_join(path,dir,name)){cc_error(err,L"备份路径过长。");return FALSE;}
    return store_backup(store,path,err);
}
static void worker_run(Worker *worker,Store *store,Work *w) {
    DWORD start=GetTickCount();w->thread_id=GetCurrentThreadId();
    const char *event=NULL;
    switch(w->kind){
    case WORK_QUERY:w->ok=store_query(store,w->filter,w->sort,w->desc,&w->rows,w->error);break;
    case WORK_SAVE:
        event="card.save";
        w->ok=store_exec(store,"BEGIN IMMEDIATE",w->error)&&store_save(store,&w->card,w->error)&&store_exec(store,"COMMIT",w->error);
        if(!w->ok)store_rollback(store);
        w->computer=w->card.id;break;
    case WORK_DELETE:
        event="card.delete";w->ok=worker_backup(store,worker,L"delete",w->error)&&store_delete(store,w->ids,w->count,w->error);break;
    case WORK_ORDER:w->ok=store_computer_order(store,w->ids,w->count,w->error);break;
    case WORK_IMPORT:
        event="card.import";
        w->ok=worker_backup(store,worker,L"import",w->error)&&(w->json?
            card_json_import(store,w->path,&w->count,w->error):csv_import(store,w->path,&w->count,w->error));
        break;
    case WORK_EXPORT:
        event="card.export";
        if(cc_same_path(w->path,store->path)){cc_error(w->error,L"导出不能覆盖当前数据库。");break;}
        w->ok=store_query(store,w->filter,w->sort,w->desc,&w->rows,w->error)&&(w->json?
            card_json_export(store,&w->rows,w->path,w->error):csv_export(&w->rows,w->path,w->error));
        w->count=w->rows.count;break;
    case WORK_BACKUP:w->ok=store_backup(store,w->path,w->error);break;
    case WORK_RESTORE:w->ok=worker_backup(store,worker,L"restore",w->error)&&store_restore(store,w->path,w->error);break;
    default:cc_error(w->error,L"无效的后台任务。");break;
    }
    w->elapsed=GetTickCount()-start;
    if(event)cc_logf("%s %s.complete success=%d elapsed_ms=%lu",
        w->ok?"INFO":"ERROR",event,w->ok,(unsigned long)w->elapsed);
}
static DWORD WINAPI worker_main(void *context) {
    Worker *worker=context;Store store={0};Work *ready=worker->initial;worker->initial=NULL;BOOL stopping;HRESULT com=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
    if(!ready){cc_log("ERROR worker.ready.allocate");if(SUCCEEDED(com))CoUninitialize();return 1;}
    ready->thread_id=GetCurrentThreadId();ready->ok=store_open(&store,worker->database,ready->error);
    if(ready->ok){
        store_setting(&store,"window.width",&ready->width,FALSE);store_setting(&store,"window.height",&ready->height,FALSE);store_setting(&store,"window.dpi",&ready->dpi,FALSE);
    }
    stopping=!ready->ok;worker_deliver(worker,ready);
    while(!stopping){
        Work *w;EnterCriticalSection(&worker->mutex);w=worker->head;
        if(w){worker->head=w->next;if(!worker->head)worker->tail=NULL;}
        stopping=worker->stopping&&!w;LeaveCriticalSection(&worker->mutex);
        if(w){worker_run(worker,&store,w);worker_deliver(worker,w);}
        else if(!stopping){DWORD wait=WaitForSingleObject(worker->wake,INFINITE);if(wait!=WAIT_OBJECT_0){cc_logf("ERROR worker.wait win32=%lu",(unsigned long)GetLastError());break;}}
    }
    if(store.db&&worker->stopping){
        WCHAR error[CC_ERROR];int width=worker->width,height=worker->height,dpi=worker->dpi;
        if(store_exec(&store,"BEGIN IMMEDIATE",error)){
            BOOL ok=store_setting(&store,"window.width",&width,TRUE)&&store_setting(&store,"window.height",&height,TRUE)&&store_setting(&store,"window.dpi",&dpi,TRUE);
            if(ok)ok=store_exec(&store,"COMMIT",error);if(!ok)store_rollback(&store);
            cc_logf("%s configuration.save.complete setting=window",ok?"INFO":"ERROR");
        }
    }
    store_close(&store);if(SUCCEEDED(com))CoUninitialize();
    return 0;
}
Worker *worker_start(HWND notify,const WCHAR *database,const WCHAR *data,WCHAR *err) {
    Worker *worker=cc_alloc(sizeof(*worker));if(!worker){cc_error(err,L"内存不足。");return NULL;}
    if(!cc_copy(worker->database,CC_PATH,database)||!cc_copy(worker->data,CC_PATH,data)){cc_free(worker);cc_error(err,L"数据路径过长。");return NULL;}
    worker->initial=work_new(WORK_READY);if(!worker->initial){cc_free(worker);cc_error(err,L"内存不足，无法初始化后台服务。");return NULL;}
    InitializeCriticalSection(&worker->mutex);worker->notify=notify;worker->wake=CreateEventW(NULL,FALSE,FALSE,NULL);
    if(worker->wake)worker->thread=CreateThread(NULL,0,worker_main,worker,0,NULL);
    if(!worker->wake||!worker->thread){cc_syserror(err,L"无法创建数据库工作线程。");if(worker->wake)CloseHandle(worker->wake);DeleteCriticalSection(&worker->mutex);work_free(worker->initial);cc_free(worker);return NULL;}
    return worker;
}
BOOL worker_submit(Worker *worker,Work *w) {
    Work *p,*previous=NULL;BOOL accepted=FALSE;
    if(!worker||!w)return FALSE;EnterCriticalSection(&worker->mutex);
    if(!worker->stopping&&WaitForSingleObject(worker->thread,0)==WAIT_TIMEOUT){
        /* Only pending read requests may be coalesced; writes keep FIFO order. */
        if(w->kind==WORK_QUERY){
            p=worker->head;while(p){Work *next=p->next;if(p->kind==w->kind){if(previous)previous->next=next;else worker->head=next;if(worker->tail==p)worker->tail=previous;work_free(p);}else previous=p;p=next;}
        }
        w->next=NULL;if(worker->tail)worker->tail->next=w;else worker->head=w;worker->tail=w;accepted=TRUE;SetEvent(worker->wake);
    }
    LeaveCriticalSection(&worker->mutex);return accepted;
}
Work *worker_take(Worker *worker) {
    Work *w;if(!worker)return NULL;EnterCriticalSection(&worker->mutex);w=worker->done_head;
    if(w){worker->done_head=w->next;if(!worker->done_head)worker->done_tail=NULL;w->next=NULL;}LeaveCriticalSection(&worker->mutex);return w;
}
void worker_stop(Worker *worker,int width,int height,int dpi) {
    if(!worker)return;EnterCriticalSection(&worker->mutex);if(!worker->stopping){worker->width=width;worker->height=height;worker->dpi=dpi;worker->stopping=TRUE;}SetEvent(worker->wake);LeaveCriticalSection(&worker->mutex);
}
BOOL worker_stopped(Worker *worker) {return !worker||WaitForSingleObject(worker->thread,0)==WAIT_OBJECT_0;}
void worker_destroy(Worker *worker) {
    Work *w;if(!worker)return;
    /* Teardown is called after the UI loop, never inside WndProc. */
    if(!worker_stopped(worker)){
        worker_stop(worker,0,0,96);
        if(WaitForSingleObject(worker->thread,INFINITE)!=WAIT_OBJECT_0){cc_logf("ERROR worker.join win32=%lu",(unsigned long)GetLastError());return;}
    }
    while((w=worker->head)!=NULL){worker->head=w->next;work_free(w);}while((w=worker_take(worker))!=NULL)work_free(w);
    CloseHandle(worker->thread);CloseHandle(worker->wake);DeleteCriticalSection(&worker->mutex);cc_free(worker);
}