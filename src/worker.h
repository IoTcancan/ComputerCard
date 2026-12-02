#ifndef CC_WORKER_H
#define CC_WORKER_H
#include "store.h"
#define WM_CC_WORK (WM_APP+20)
typedef enum WorkKind { WORK_READY,WORK_QUERY,WORK_SAVE,WORK_DELETE,WORK_ORDER,WORK_IMPORT,WORK_EXPORT,WORK_BACKUP,WORK_RESTORE } WorkKind;
typedef struct Work {
    struct Work *next;
    WorkKind kind;unsigned token;BOOL ok;DWORD thread_id,elapsed;
    WCHAR path[CC_PATH],filter[512],error[CC_ERROR];
    sqlite3_int64 computer,select_id;
    unsigned sort;BOOL desc,json;
    sqlite3_int64 *ids;size_t count;
    Card card;CardList rows;
    int width,height,dpi;
} Work;
typedef struct Worker Worker;
Work *work_new(WorkKind kind);
void work_free(Work *work);
Worker *worker_start(HWND notify,const WCHAR *database,const WCHAR *data,WCHAR *err);
/* submit transfers ownership on success only; take transfers ownership to caller. */
BOOL worker_submit(Worker *worker,Work *work);
Work *worker_take(Worker *worker);
void worker_stop(Worker *worker,int width,int height,int dpi);
BOOL worker_stopped(Worker *worker);
/* Destroy only after stopped: no blocking join on the UI thread. */
void worker_destroy(Worker *worker);
int worker_selftest(const WCHAR *directory,const WCHAR *sample);
#endif