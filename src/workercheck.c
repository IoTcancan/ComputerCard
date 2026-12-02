#include "worker.h"
static unsigned wt_pass,wt_fail,wt_token;
static void wt_check(BOOL ok,const char *name) {if(ok)wt_pass++;else wt_fail++;cc_logf("TEST worker.%s %s",ok?"PASS":"FAIL",name);}
static Work *wt_wait(Worker *worker) {
    DWORD start=GetTickCount();Work *w;
    do{w=worker_take(worker);if(w)return w;Sleep(10);}while(GetTickCount()-start<15000&&!worker_stopped(worker));
    return worker_take(worker);
}
static Work *wt_call(Worker *worker,Work *w) {
    if(!w)return NULL;w->token=++wt_token;if(!worker_submit(worker,w)){work_free(w);return NULL;}return wt_wait(worker);
}
static BOOL wt_stop(Worker *worker) {
    DWORD start=GetTickCount();worker_stop(worker,1180,780,96);
    while(!worker_stopped(worker)&&GetTickCount()-start<15000)Sleep(10);return worker_stopped(worker);
}
int worker_selftest(const WCHAR *directory,const WCHAR *sample) {
    WCHAR root[CC_PATH],path[CC_PATH],backup[CC_PATH],error[CC_ERROR];
    Worker *worker=NULL;Work *w=NULL;Card fixture={0};sqlite3_int64 ids[3]={0},copy=0;unsigned i;DWORD ui=GetCurrentThreadId();Store locker={0};BOOL ok;
    DWORD length=GetFullPathNameW(directory,CC_PATH,root,NULL);
    if(!length||length>=CC_PATH||!CreateDirectoryW(root,NULL))return 2;
    if(!cc_log_init(root)||!cc_join(path,root,L"computers.db"))return 2;
    cc_join(backup,root,L"state.db");worker=worker_start(NULL,path,root,error);if(!worker){wt_check(FALSE,"worker startup succeeds");goto finish;}
    w=wt_wait(worker);wt_check(w&&w->ok&&w->kind==WORK_READY&&w->thread_id!=ui,"connection initialized on distinct worker thread");work_free(w);
    w=work_new(WORK_IMPORT);if(w)cc_copy(w->path,CC_PATH,sample);w=wt_call(worker,w);
    wt_check(w&&w->ok&&w->count==3&&w->thread_id!=ui,"three computer import and backup run in worker");work_free(w);
    w=work_new(WORK_QUERY);if(w)w->sort=CC_FIELDS;w=wt_call(worker,w);
    ok=w&&w->ok&&w->rows.count==3;
    if(ok){for(i=0;i<3;i++)ids[i]=w->rows.items[i].id;fixture.id=ids[0];for(i=0;i<CC_VALUES&&ok;i++)ok=card_set(&fixture,i,w->rows.items[0].v[i]);}
    wt_check(ok,"query returns copied owned card data without connection handles");work_free(w);if(!ok)goto finish;
    w=work_new(WORK_ORDER);if(w){w->count=3;w->ids=cc_alloc(3*sizeof(*w->ids));if(w->ids){w->ids[0]=ids[2];w->ids[1]=ids[0];w->ids[2]=ids[1];}else{work_free(w);w=NULL;}}
    w=wt_call(worker,w);wt_check(w&&w->ok,"reorder stores stable computer IDs in transaction");work_free(w);
    wt_check(wt_stop(worker),"idle worker closes connection before exit");worker_destroy(worker);worker=worker_start(NULL,path,root,error);w=wt_wait(worker);wt_check(w&&w->ok,"worker reopens same portable database");work_free(w);
    w=work_new(WORK_QUERY);if(w)w->sort=CC_FIELDS;w=wt_call(worker,w);
    wt_check(w&&w->ok&&w->rows.count==3&&w->rows.items[0].id==ids[2]&&w->rows.items[1].id==ids[0]&&lstrcmpW(w->rows.items[1].v[1],fixture.v[1])==0,"saved order and hardware identity survive worker restart");work_free(w);
    w=work_new(WORK_SAVE);if(w){for(i=0;i<CC_VALUES;i++)if(!card_set(&w->card,i,fixture.v[i]))break;if(i!=CC_VALUES){work_free(w);w=NULL;}else card_set(&w->card,0,L"异步复制测试电脑");}
    w=wt_call(worker,w);if(w&&w->ok)copy=w->computer;wt_check(copy!=0,"copy card saves on the owning worker");work_free(w);
    w=work_new(WORK_SAVE);if(w){w->card.id=copy;card_set(&w->card,0,L"   ");}w=wt_call(worker,w);wt_check(w&&!w->ok&&w->error[0],"invalid name returns actionable failure without losing worker");work_free(w);
    /* A different connection is owned exclusively by this test thread. */
    ok=store_open(&locker,path,error)&&store_exec(&locker,"BEGIN EXCLUSIVE",error);wt_check(ok,"external writer lock fixture acquired");
    if(ok){
        unsigned polls=0;DWORD start=GetTickCount();w=work_new(WORK_QUERY);if(w){w->token=++wt_token;ok=worker_submit(worker,w);if(!ok)work_free(w);}
        while(ok&&GetTickCount()-start<180){polls++;Sleep(10);}store_rollback(&locker);store_close(&locker);
        w=ok?wt_wait(worker):NULL;wt_check(w&&w->ok&&polls>=5&&w->elapsed>=100,"busy timeout retries on worker while caller remains responsive");work_free(w);
    }else store_close(&locker);
    w=work_new(WORK_BACKUP);if(w)cc_copy(w->path,CC_PATH,backup);w=wt_call(worker,w);wt_check(w&&w->ok,"text database backup runs off caller thread");work_free(w);
    w=work_new(WORK_RESTORE);if(w)cc_copy(w->path,CC_PATH,backup);w=wt_call(worker,w);wt_check(w&&w->ok,"restore commits card text and settings atomically");work_free(w);
    w=work_new(WORK_SAVE);if(w)card_set(&w->card,0,L"关闭前排队保存");if(w){w->token=++wt_token;ok=worker_submit(worker,w);if(!ok)work_free(w);}else ok=FALSE;
    worker_stop(worker,1180,780,96);w=work_new(WORK_QUERY);if(w){BOOL rejected=!worker_submit(worker,w);wt_check(rejected,"closing worker rejects further requests");if(rejected)work_free(w);}
    wt_check(ok&&wt_stop(worker),"shutdown drains accepted writes before closing database");worker_destroy(worker);worker=NULL;
    ok=store_open(&locker,path,error);
    {CardList rows={0};ok=ok&&store_query(&locker,L"关闭前排队保存",CC_FIELDS,FALSE,&rows,error)&&rows.count==1;wt_check(ok,"accepted write persists after shutdown and reopen");cardlist_clear(&rows);}store_close(&locker);
finish:
    if(worker){if(wt_stop(worker))worker_destroy(worker);else{cc_log("TEST worker.FAIL shutdown timeout");wt_fail++;}}
    card_clear(&fixture);cc_logf("TEST worker.summary passed=%u failed=%u",wt_pass,wt_fail);cc_log_close();return wt_fail?1:0;
}