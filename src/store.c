#include "store.h"
/* All dynamic values enter SQLite as explicit-length UTF-8. */
int store_bind_text(sqlite3_stmt *st,int index,const WCHAR *text) {
    char *utf=cc_utf8(text?text:L"");int rc=utf?sqlite3_bind_text(st,index,utf,(int)strlen(utf),SQLITE_TRANSIENT):SQLITE_NOMEM;cc_free(utf);return rc;
}
int store_reset(sqlite3_stmt *st) {int rc=sqlite3_reset(st);if(rc==SQLITE_OK)rc=sqlite3_clear_bindings(st);return rc;}
int store_finish(sqlite3_stmt *st,int rc) {int done=sqlite3_finalize(st);if(done!=SQLITE_OK){cc_logf("ERROR database.finalize code=%d message=%s",done,sqlite3_errstr(done));if(rc==SQLITE_OK||rc==SQLITE_DONE||rc==SQLITE_ROW)rc=done;}return rc;}
void store_rollback(Store *s) {
    if(s->db&&!sqlite3_get_autocommit(s->db)){
        int rc=sqlite3_exec(s->db,"ROLLBACK",NULL,NULL,NULL);
        if(rc==SQLITE_OK)cc_log("INFO database.transaction.rollback");
        else cc_logf("ERROR database.transaction.rollback sqlite_code=%d",rc);
    }
}

static void db_error(sqlite3 *db,WCHAR *err) {
    const char *message=db?sqlite3_errmsg(db):sqlite3_errstr(SQLITE_NOMEM);WCHAR *text=cc_wide(message,-1);
    cc_error(err,L"数据库操作失败：\r\n");cc_cat(err,CC_ERROR,text?text:L"内存不足。");cc_free(text);
    int code=db?sqlite3_errcode(db):SQLITE_NOMEM;
    cc_logf("%s database.operation.failed sqlite_code=%d extended_code=%d",
        code==SQLITE_CORRUPT||code==SQLITE_NOTADB?"FATAL":"ERROR",code,
        db?sqlite3_extended_errcode(db):SQLITE_NOMEM);
}
WCHAR *store_column_text(sqlite3_stmt *st,int column) {
    const char *text=(const char *)sqlite3_column_text(st,column);int bytes=sqlite3_column_bytes(st,column),i;
    if(!text||bytes<0||bytes>CC_MAX_TEXT*4)return NULL;
    for(i=0;i<bytes;i++)if(!text[i])return NULL;
    return cc_wide(text,bytes);
}
static int db_int(sqlite3 *db,const char *sql,int fallback) {
    sqlite3_stmt *st=NULL;int result=fallback,rc=sqlite3_prepare_v2(db,sql,-1,&st,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_step(st);
    if(rc==SQLITE_ROW)result=sqlite3_column_int(st,0);
    rc=store_finish(st,rc);
    if(rc!=SQLITE_ROW&&rc!=SQLITE_DONE){cc_logf("%s database.scalar sqlite_code=%d",((rc&0xff)==SQLITE_CORRUPT||(rc&0xff)==SQLITE_NOTADB)?"FATAL":"ERROR",rc);result=fallback;}
    return result;
}
static BOOL db_close_local(sqlite3 *db) {
    int rc=sqlite3_close(db);
    if(rc==SQLITE_BUSY){sqlite3_stmt *st;cc_log("ERROR database.local_close outstanding_statements=1");while((st=sqlite3_next_stmt(db,NULL))!=NULL)store_finish(st,SQLITE_OK);rc=sqlite3_close(db);}
    cc_logf("%s database.close scope=auxiliary sqlite_code=%d",rc==SQLITE_OK?"INFO":"ERROR",rc);return rc==SQLITE_OK;
}
BOOL store_exec(Store *s, const char *sql, WCHAR *err) {
    BOOL was_active=!sqlite3_get_autocommit(s->db);
    int rc=sqlite3_exec(s->db,sql,NULL,NULL,NULL);
    BOOL active=!sqlite3_get_autocommit(s->db);
    if(!was_active&&active)cc_log("INFO database.transaction.begin");
    if(was_active&&!active){
        if(rc==SQLITE_OK)cc_log("INFO database.transaction.commit");
        else cc_log("INFO database.transaction.rollback reason=sqlite");
    }
    if(rc==SQLITE_OK)return TRUE;
    db_error(s->db,err);return FALSE;
}
BOOL store_validate(sqlite3 *db, WCHAR *err) {
    sqlite3_stmt *st=NULL;int rc;
    if(db_int(db,"PRAGMA application_id",0)!=CC_APP_ID || (db_int(db,"PRAGMA user_version",0)<1 || db_int(db,"PRAGMA user_version",0)>CC_SCHEMA)) {
        cc_error(err,L"这不是本软件的数据文件，或数据库版本不受支持。");return FALSE;
    }
    /* This format has no programmable schema. Legacy photo trigger is removed
       during migration before any asset writes; all other triggers are refused. */
    if(db_int(db,"SELECT count(*) FROM sqlite_master WHERE type='view' OR (type='trigger' AND NOT(name='computer_photo_owner' AND (SELECT user_version FROM pragma_user_version)<4))",-1)!=0){
        cc_error(err,L"数据库含不支持的视图或触发器，请使用本软件生成的数据文件。");return FALSE;
    }
    rc=sqlite3_prepare_v2(db,"PRAGMA quick_check",-1,&st,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_step(st);
    if(rc!=SQLITE_ROW || !sqlite3_column_text(st,0) || strcmp((const char *)sqlite3_column_text(st,0),"ok")!=0) {
        cc_logf("%s database.integrity.failed sqlite_code=%d",rc==SQLITE_ROW||(rc&0xff)==SQLITE_CORRUPT?"FATAL":"ERROR",rc);
        cc_error(err,L"数据库完整性检查失败。");store_finish(st,rc);return FALSE;
    }
    rc=store_finish(st,rc);st=NULL;
    rc=sqlite3_prepare_v2(db,"SELECT id,name,cpu,board,memory,gpu,disk,network,notes,created_at,updated_at FROM computers LIMIT 0",-1,&st,NULL);
    rc=store_finish(st,rc);
    if(rc!=SQLITE_OK || db_int(db,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name IN ('computers','settings')",0)!=2) {
        cc_error(err,L"数据库表结构不符合电脑名片格式。");return FALSE;
    }
    if(db_int(db,"PRAGMA user_version",0)>=2) {
        rc=sqlite3_prepare_v2(db,"SELECT cpu_cores,cpu_pcores,cpu_ecores,cpu_lpcores,cpu_threads,cpu_turbo,cpu_max3,cpu_pturbo,cpu_eturbo,cpu_pbase,cpu_ebase FROM computers LIMIT 0",-1,&st,NULL);rc=store_finish(st,rc);st=NULL;
        if(rc!=SQLITE_OK){cc_error(err,L"CPU 参数表结构不完整。");return FALSE;}
        rc=sqlite3_prepare_v2(db,"SELECT position,title,target FROM navigation LIMIT 0",-1,&st,NULL);rc=store_finish(st,rc);
        if(rc!=SQLITE_OK||db_int(db,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='navigation'",0)!=1){cc_error(err,L"导航表结构不完整。");return FALSE;}
    }
    return TRUE;
}
static BOOL migrate(Store *s, WCHAR *err) {
    unsigned i;int version=db_int(s->db,"PRAGMA user_version",0);BOOL ok=FALSE;
    if(version==CC_SCHEMA)return TRUE;
    cc_logf("INFO database.migration.start from=%d to=%d",version,CC_SCHEMA);
    if(!store_exec(s,"BEGIN IMMEDIATE",err))return FALSE;
    if(version==1){
        static const char *const changes[]={
            "ALTER TABLE computers ADD COLUMN cpu_cores TEXT NOT NULL DEFAULT ''","ALTER TABLE computers ADD COLUMN cpu_pcores TEXT NOT NULL DEFAULT ''",
            "ALTER TABLE computers ADD COLUMN cpu_ecores TEXT NOT NULL DEFAULT ''","ALTER TABLE computers ADD COLUMN cpu_lpcores TEXT NOT NULL DEFAULT ''",
            "ALTER TABLE computers ADD COLUMN cpu_threads TEXT NOT NULL DEFAULT ''","ALTER TABLE computers ADD COLUMN cpu_turbo TEXT NOT NULL DEFAULT ''",
            "ALTER TABLE computers ADD COLUMN cpu_max3 TEXT NOT NULL DEFAULT ''","ALTER TABLE computers ADD COLUMN cpu_pturbo TEXT NOT NULL DEFAULT ''",
            "ALTER TABLE computers ADD COLUMN cpu_eturbo TEXT NOT NULL DEFAULT ''","ALTER TABLE computers ADD COLUMN cpu_pbase TEXT NOT NULL DEFAULT ''",
            "ALTER TABLE computers ADD COLUMN cpu_ebase TEXT NOT NULL DEFAULT ''"};
        for(i=0;i<CC_COUNT(changes);i++)if(!store_exec(s,changes[i],err))goto done;
    }
    if(version==1)ok=store_exec(s,"CREATE TABLE navigation(position INTEGER PRIMARY KEY,title TEXT NOT NULL,target INTEGER NOT NULL CHECK(target BETWEEN 0 AND 8));"
        "INSERT INTO navigation VALUES(0,'电脑名称',0),(1,'处理器CPU',1),(2,'CPU 详细参数',8),(3,'主板',2),(4,'内存',3),(5,'显卡',4),(6,'硬盘',5),(7,'网卡',6),(8,'备注',7);"
        "PRAGMA user_version=2;",err);
    if(version==1&&!ok)goto done;
    ok=store_exec(s,"DROP TRIGGER IF EXISTS computer_photo_owner;DROP TABLE IF EXISTS photo_owners;DROP TABLE IF EXISTS photo_snapshot;DROP TABLE IF EXISTS photo_backup_info;PRAGMA user_version=4;COMMIT;",err);
done:
    if(!ok)store_rollback(s);
    cc_logf("%s database.migration.complete schema=%d sqlite_code=%d",ok?"INFO":"ERROR",db_int(s->db,"PRAGMA user_version",0),sqlite3_extended_errcode(s->db));return ok;
}
BOOL store_open(Store *s, const WCHAR *path, WCHAR *err) {
    char *utf; int rc;memset(s,0,sizeof(*s));
    {DWORD attributes=GetFileAttributesW(path);
    if(attributes!=INVALID_FILE_ATTRIBUTES){
        HANDLE file;BY_HANDLE_FILE_INFORMATION info;BOOL ordinary;
        if(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)){cc_error(err,L"数据库必须是普通文件，不能是目录或链接。");return FALSE;}
        file=CreateFileW(path,0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
        if(file==INVALID_HANDLE_VALUE){cc_syserror(err,L"无法检查数据库文件。");return FALSE;}
        ordinary=GetFileInformationByHandle(file,&info)&&!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&info.nNumberOfLinks==1;
        CloseHandle(file);if(!ordinary){cc_error(err,L"数据库文件不可验证或存在硬链接，请复制为独立文件后打开。");return FALSE;}
    }}
    if(!cc_copy(s->path,CC_PATH,path) || !(utf=cc_utf8(path))) {cc_error(err,L"数据库路径无效或过长。");return FALSE;}
    rc=sqlite3_open_v2(utf,&s->db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,NULL);cc_free(utf);
    if(rc!=SQLITE_OK) {db_error(s->db,err);store_close(s);return FALSE;}
    /* Apply defensive settings before inspecting any external schema. */
    rc=sqlite3_db_config(s->db,SQLITE_DBCONFIG_TRUSTED_SCHEMA,0,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_db_config(s->db,SQLITE_DBCONFIG_DEFENSIVE,1,NULL);
    if(rc!=SQLITE_OK){db_error(s->db,err);store_close(s);return FALSE;}
    sqlite3_limit(s->db,SQLITE_LIMIT_LENGTH,4*1024*1024);
    sqlite3_limit(s->db,SQLITE_LIMIT_SQL_LENGTH,64*1024);
    rc=sqlite3_busy_timeout(s->db,3000);if(rc!=SQLITE_OK){db_error(s->db,err);store_close(s);return FALSE;}
    if(db_int(s->db,"PRAGMA application_id",-1)==0 && db_int(s->db,"SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'",-1)==0) {
        if(!store_exec(s,"BEGIN IMMEDIATE",err)||!store_exec(s,
            "CREATE TABLE computers(id INTEGER PRIMARY KEY,name TEXT NOT NULL,cpu TEXT NOT NULL DEFAULT '',board TEXT NOT NULL DEFAULT '',memory TEXT NOT NULL DEFAULT '',gpu TEXT NOT NULL DEFAULT '',disk TEXT NOT NULL DEFAULT '',network TEXT NOT NULL DEFAULT '',notes TEXT NOT NULL DEFAULT '',created_at TEXT NOT NULL,updated_at TEXT NOT NULL);"
            "CREATE INDEX computers_name ON computers(name COLLATE NOCASE);"
            "CREATE TABLE settings(key TEXT PRIMARY KEY,value INTEGER NOT NULL);"
            "PRAGMA application_id=1128481106;PRAGMA user_version=1;",err)||
           !store_exec(s,"COMMIT",err)){store_close(s);return FALSE;}
    }
    if(!store_validate(s->db,err) || !migrate(s,err) || !store_validate(s->db,err) || !store_exec(s,"PRAGMA journal_mode=DELETE;PRAGMA synchronous=FULL;PRAGMA temp_store=MEMORY;PRAGMA foreign_keys=ON;PRAGMA trusted_schema=OFF;",err)) {store_close(s);return FALSE;}
    rc=sqlite3_db_config(s->db,SQLITE_DBCONFIG_DEFENSIVE,1,NULL);if(rc!=SQLITE_OK){db_error(s->db,err);store_close(s);return FALSE;}
    cc_logf("INFO database.open.complete schema=%d",CC_SCHEMA);
    return TRUE;
}
void store_close(Store *s) {
    int rc;if(!s->db)return;store_rollback(s);rc=sqlite3_close(s->db);
    if(rc==SQLITE_BUSY){sqlite3_stmt *st;cc_log("ERROR database.close outstanding_statements=1");while((st=sqlite3_next_stmt(s->db,NULL))!=NULL)store_finish(st,SQLITE_OK);rc=sqlite3_close(s->db);}
    cc_logf("%s database.close sqlite_code=%d",rc==SQLITE_OK?"INFO":"ERROR",rc);if(rc==SQLITE_OK)s->db=NULL;
}
static BOOL valid_card(const Card *card, WCHAR *err) {
    unsigned i;const WCHAR *p=card->v[0];BOOL name=FALSE;
    if(p) while(*p) {if(*p!=L' ' && *p!=L'\t' && *p!=L'\r' && *p!=L'\n' && *p!=0x3000) name=TRUE;p++;}
    if(!name) {cc_error(err,L"请输入电脑名称。");return FALSE;}
    for(i=0;i<CC_VALUES;i++) if(card->v[i] && lstrlenW(card->v[i])>CC_MAX_TEXT) {cc_error(err,L"单个字段不能超过 32767 个字符。");return FALSE;}
    return TRUE;
}
#define CC_SQL_COLS "name,cpu,board,memory,gpu,disk,network,notes,cpu_cores,cpu_pcores,cpu_ecores,cpu_lpcores,cpu_threads,cpu_turbo,cpu_max3,cpu_pturbo,cpu_eturbo,cpu_pbase,cpu_ebase"
BOOL store_save(Store *s,Card *card,WCHAR *err) {
    static const char insert_sql[]="INSERT INTO computers(" CC_SQL_COLS ",created_at,updated_at) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17,?18,?19,?20,?20)";
    static const char update_sql[]="UPDATE computers SET name=?1,cpu=?2,board=?3,memory=?4,gpu=?5,disk=?6,network=?7,notes=?8,cpu_cores=?9,cpu_pcores=?10,cpu_ecores=?11,cpu_lpcores=?12,cpu_threads=?13,cpu_turbo=?14,cpu_max3=?15,cpu_pturbo=?16,cpu_eturbo=?17,cpu_pbase=?18,cpu_ebase=?19,updated_at=?20 WHERE id=?21";
    sqlite3_stmt *st=NULL;char now[32];unsigned i;int rc;
    if(!valid_card(card,err))return FALSE;
    rc=sqlite3_prepare_v2(s->db,card->id?update_sql:insert_sql,-1,&st,NULL);
    for(i=0;i<CC_VALUES&&rc==SQLITE_OK;i++)rc=store_bind_text(st,(int)i+1,card->v[i]);
    cc_now(now);if(rc==SQLITE_OK)rc=sqlite3_bind_text(st,20,now,(int)strlen(now),SQLITE_TRANSIENT);
    if(rc==SQLITE_OK&&card->id)rc=sqlite3_bind_int64(st,21,card->id);
    if(rc==SQLITE_OK)rc=sqlite3_step(st);rc=store_finish(st,rc);
    if(rc!=SQLITE_DONE){db_error(s->db,err);return FALSE;}
    if(card->id&&sqlite3_changes(s->db)!=1){cc_error(err,L"该名片已不存在，请刷新列表。");return FALSE;}
    if(!card->id)card->id=sqlite3_last_insert_rowid(s->db);return TRUE;
}
BOOL store_query(Store *s, const WCHAR *filter, unsigned sort, BOOL desc, CardList *out, WCHAR *err) {
    static const char query_sql[]="SELECT id," CC_SQL_COLS " FROM computers WHERE ?1='' OR instr(lower(name),lower(?1)) OR instr(lower(cpu),lower(?1)) OR instr(lower(board),lower(?1)) OR instr(lower(memory),lower(?1)) OR instr(lower(gpu),lower(?1)) OR instr(lower(disk),lower(?1)) OR instr(lower(network),lower(?1)) OR instr(lower(notes),lower(?1)) OR instr(lower(cpu_cores),lower(?1)) OR instr(lower(cpu_pcores),lower(?1)) OR instr(lower(cpu_ecores),lower(?1)) OR instr(lower(cpu_lpcores),lower(?1)) OR instr(lower(cpu_threads),lower(?1)) OR instr(lower(cpu_turbo),lower(?1)) OR instr(lower(cpu_max3),lower(?1)) OR instr(lower(cpu_pturbo),lower(?1)) OR instr(lower(cpu_eturbo),lower(?1)) OR instr(lower(cpu_pbase),lower(?1)) OR instr(lower(cpu_ebase),lower(?1)) ORDER BY CASE WHEN ?2=8 THEN COALESCE((SELECT value FROM settings WHERE key='computer.order.'||computers.id),9223372036854775807) END, CASE WHEN ?2<8 AND ?3=0 THEN CASE ?2 WHEN 0 THEN name WHEN 1 THEN cpu WHEN 2 THEN board WHEN 3 THEN memory WHEN 4 THEN gpu WHEN 5 THEN disk WHEN 6 THEN network ELSE notes END END COLLATE NOCASE ASC, CASE WHEN ?2<8 AND ?3<>0 THEN CASE ?2 WHEN 0 THEN name WHEN 1 THEN cpu WHEN 2 THEN board WHEN 3 THEN memory WHEN 4 THEN gpu WHEN 5 THEN disk WHEN 6 THEN network ELSE notes END END COLLATE NOCASE DESC, id";
    sqlite3_stmt *st=NULL;CardList list={0};int rc;
    if(sort>CC_FIELDS)sort=CC_FIELDS;
    rc=sqlite3_prepare_v2(s->db,query_sql,-1,&st,NULL);
    if(rc==SQLITE_OK)rc=store_bind_text(st,1,filter);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int(st,2,(int)sort);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int(st,3,desc);
    if(rc!=SQLITE_OK){db_error(s->db,err);store_finish(st,rc);return FALSE;}
    while((rc=sqlite3_step(st))==SQLITE_ROW) {
        Card card={0};unsigned i;card.id=sqlite3_column_int64(st,0);
        for(i=0;i<CC_VALUES;i++) {
            WCHAR *text=store_column_text(st,(int)i+1);card.v[i]=text;
            if(!text || lstrlenW(text)>CC_MAX_TEXT) {card_clear(&card);cc_error(err,L"记录字段无效、过长或内存不足。");rc=store_finish(st,rc);cardlist_clear(&list);return FALSE;}
        }
        if(!cardlist_push(&list,&card)) {card_clear(&card);cc_error(err,L"内存不足。");rc=store_finish(st,rc);cardlist_clear(&list);return FALSE;}
    }
    rc=store_finish(st,rc);
    if(rc!=SQLITE_DONE) {db_error(s->db,err);cardlist_clear(&list);return FALSE;}
    list.total=db_int(s->db,"SELECT count(*) FROM computers",-1);if(list.total<0){db_error(s->db,err);cardlist_clear(&list);return FALSE;}
    cardlist_clear(out);*out=list;return TRUE;
}
BOOL store_delete(Store *s, const sqlite3_int64 *ids, size_t count, WCHAR *err) {
    sqlite3_stmt *st=NULL;size_t i;int rc;
    if(!store_exec(s,"BEGIN IMMEDIATE",err)) return FALSE;
    rc=sqlite3_prepare_v2(s->db,"DELETE FROM computers WHERE id=?1",-1,&st,NULL);
    for(i=0;i<count&&rc==SQLITE_OK;i++){
        rc=sqlite3_bind_int64(st,1,ids[i]);if(rc==SQLITE_OK)rc=sqlite3_step(st);if(rc==SQLITE_DONE)rc=store_reset(st);
    }
    rc=store_finish(st,rc);
    if(rc==SQLITE_OK){
        rc=sqlite3_prepare_v2(s->db,"DELETE FROM settings WHERE key='computer.order.'||?1",-1,&st,NULL);
        for(i=0;i<count&&rc==SQLITE_OK;i++){rc=sqlite3_bind_int64(st,1,ids[i]);if(rc==SQLITE_OK)rc=sqlite3_step(st);if(rc==SQLITE_DONE)rc=store_reset(st);}
        rc=store_finish(st,rc);
    }
    if(rc==SQLITE_OK && store_exec(s,"COMMIT",err)) return TRUE;
    if(rc!=SQLITE_OK) db_error(s->db,err);
    store_rollback(s);return FALSE;
}
static BOOL db_copy(sqlite3 *dst, sqlite3 *src, WCHAR *err) {
    sqlite3_backup *bk=sqlite3_backup_init(dst,"main",src,"main");int rc,finish;DWORD start=GetTickCount();
    if(!bk) {db_error(dst,err);return FALSE;}
    do {
        rc=sqlite3_backup_step(bk,256);
        if(rc==SQLITE_BUSY || rc==SQLITE_LOCKED) Sleep(20);
    } while((rc==SQLITE_OK || rc==SQLITE_BUSY || rc==SQLITE_LOCKED) && GetTickCount()-start<10000);
    finish=sqlite3_backup_finish(bk);
    if(rc!=SQLITE_DONE || finish!=SQLITE_OK) {db_error(dst,err);return FALSE;}
    return TRUE;
}
BOOL store_backup(Store *s,const WCHAR *path,WCHAR *err) {
    WCHAR temp[CC_PATH],num[32];char *utf;sqlite3 *dst=NULL;BOOL ok=FALSE,reading=FALSE;int rc;
    if(cc_same_path(s->path,path)){cc_error(err,L"备份文件不能覆盖正在使用的数据库。");return FALSE;}
    cc_number(num,CC_COUNT(num),(sqlite3_int64)GetCurrentProcessId());
    if(!cc_copy(temp,CC_PATH,path)||!cc_cat(temp,CC_PATH,L".tmp-")||!cc_cat(temp,CC_PATH,num)){cc_error(err,L"备份路径过长。");return FALSE;}
    {HANDLE h=CreateFileW(temp,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(h==INVALID_HANDLE_VALUE){cc_syserror(err,L"不能创建临时备份文件。");return FALSE;}CloseHandle(h);}
    utf=cc_utf8(temp);rc=utf?sqlite3_open_v2(utf,&dst,SQLITE_OPEN_READWRITE,NULL):SQLITE_NOMEM;cc_free(utf);
    if(rc==SQLITE_OK){
        reading=store_exec(s,"BEGIN;SELECT count(*) FROM computers;",err);
        if(reading)ok=db_copy(dst,s->db,err);
    }else cc_error(err,L"不能打开临时备份数据库。");
    if(reading)store_rollback(s);
    if(dst&&!db_close_local(dst)){cc_error(err,L"无法关闭备份数据库。");ok=FALSE;}
    if(ok&&!MoveFileExW(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){cc_syserror(err,L"不能保存备份文件。");ok=FALSE;}
    if(!ok)DeleteFileW(temp);
    cc_logf("%s database.backup.complete text_database=1",ok?"INFO":"ERROR");return ok;
}
BOOL store_restore(Store *s,const WCHAR *path,WCHAR *err) {
    sqlite3 *src=NULL;char *utf;sqlite3_stmt *st=NULL;int rc,version;BOOL ok=FALSE,attached=FALSE;
    if(cc_same_path(s->path,path)){cc_error(err,L"请选择其他备份文件。");return FALSE;}
    utf=cc_utf8(path);rc=utf?sqlite3_open_v2(utf,&src,SQLITE_OPEN_READONLY,NULL):SQLITE_NOMEM;cc_free(utf);
    if(rc!=SQLITE_OK){cc_error(err,L"不能读取备份数据库。");if(src)db_close_local(src);return FALSE;}
    if(sqlite3_exec(src,"PRAGMA trusted_schema=OFF",NULL,NULL,NULL)!=SQLITE_OK){db_error(src,err);db_close_local(src);return FALSE;}
    if(!store_validate(src,err)){db_close_local(src);return FALSE;}
    version=db_int(src,"PRAGMA user_version",0);if(!db_close_local(src)){cc_error(err,L"无法关闭备份读取连接。");return FALSE;}
    rc=sqlite3_prepare_v2(s->db,"ATTACH DATABASE ?1 AS restore_source",-1,&st,NULL);
    if(rc==SQLITE_OK)rc=store_bind_text(st,1,path);if(rc==SQLITE_OK)rc=sqlite3_step(st);rc=store_finish(st,rc);
    if(rc!=SQLITE_DONE){db_error(s->db,err);return FALSE;}attached=TRUE;
    if(!store_exec(s,"BEGIN IMMEDIATE",err)||!store_exec(s,"DELETE FROM computers;DELETE FROM settings;DELETE FROM navigation;",err))goto done;
    if(version==1){
        if(!store_exec(s,"INSERT INTO computers(id," CC_SQL_COLS ",created_at,updated_at) SELECT id,name,cpu,board,memory,gpu,disk,network,notes,'','','','','','','','','','','',created_at,updated_at FROM restore_source.computers",err))goto done;
    }else if(!store_exec(s,"INSERT INTO computers(id," CC_SQL_COLS ",created_at,updated_at) SELECT id," CC_SQL_COLS ",created_at,updated_at FROM restore_source.computers",err))goto done;
    if(!store_exec(s,"INSERT INTO settings(key,value) SELECT key,value FROM restore_source.settings",err))goto done;
    if(version>=2){if(!store_exec(s,"INSERT INTO navigation(position,title,target) SELECT position,title,target FROM restore_source.navigation",err))goto done;}
    else if(!store_exec(s,"INSERT INTO navigation VALUES(0,'电脑名称',0),(1,'处理器CPU',1),(2,'主板',2),(3,'内存',3),(4,'显卡',4),(5,'硬盘',5),(6,'网卡',6),(7,'备注',7)",err))goto done;
    ok=store_exec(s,"COMMIT",err);
done:
    if(!ok)store_rollback(s);
    if(attached){WCHAR detach_error[CC_ERROR];if(!store_exec(s,"DETACH DATABASE restore_source",detach_error)){if(ok)cc_copy(err,CC_ERROR,detach_error);ok=FALSE;}}
    cc_logf("%s database.restore.complete source_schema=%d text_only=1",ok?"INFO":"ERROR",version);return ok;
}
BOOL store_setting(Store *s, const char *key, int *value, BOOL write) {
    sqlite3_stmt *st=NULL;int rc;
    rc=sqlite3_prepare_v2(s->db,write?"INSERT OR REPLACE INTO settings(key,value) VALUES(?1,?2)":"SELECT value FROM settings WHERE key=?1",-1,&st,NULL);
    if(rc==SQLITE_OK) rc=sqlite3_bind_text(st,1,key,(int)strlen(key),SQLITE_TRANSIENT);
    if(rc==SQLITE_OK && write) rc=sqlite3_bind_int(st,2,*value);
    if(rc==SQLITE_OK) rc=sqlite3_step(st);
    if(!write && rc==SQLITE_ROW) *value=sqlite3_column_int(st,0);
    rc=store_finish(st,rc);if(rc!=SQLITE_ROW&&rc!=SQLITE_DONE)cc_logf("ERROR database.setting sqlite_code=%d",rc);return write?rc==SQLITE_DONE:rc==SQLITE_ROW;
}

BOOL store_navigation(Store *s, Navigation *nav, BOOL write, WCHAR *err) {
    sqlite3_stmt *st=NULL;int rc=SQLITE_OK;unsigned i;
    if(write) {
        if(nav->count>CC_NAV_MAX){cc_error(err,L"导航最多 64 项。");return FALSE;}
        for(i=0;i<nav->count;i++)if(!nav->items[i].title[0]||nav->items[i].target<0||nav->items[i].target>8){cc_error(err,L"导航名称或目标无效。");return FALSE;}
        if(!store_exec(s,"BEGIN IMMEDIATE",err))return FALSE;
        if(!store_exec(s,"DELETE FROM navigation",err)){store_rollback(s);return FALSE;}
        rc=sqlite3_prepare_v2(s->db,"INSERT INTO navigation(position,title,target) VALUES(?1,?2,?3)",-1,&st,NULL);
        for(i=0;i<nav->count&&rc==SQLITE_OK;i++) {
            rc=sqlite3_bind_int(st,1,(int)i);
            if(rc==SQLITE_OK)rc=store_bind_text(st,2,nav->items[i].title);
            if(rc==SQLITE_OK)rc=sqlite3_bind_int(st,3,nav->items[i].target);
            if(rc==SQLITE_OK)rc=sqlite3_step(st);
            if(rc==SQLITE_DONE)rc=store_reset(st);
        }
        rc=store_finish(st,rc);
        if(rc==SQLITE_OK&&store_exec(s,"COMMIT",err)){cc_logf("INFO navigation.save count=%u",nav->count);return TRUE;}
        if(rc!=SQLITE_OK)db_error(s->db,err);
        store_rollback(s);return FALSE;
    }
    memset(nav,0,sizeof(*nav));
    rc=sqlite3_prepare_v2(s->db,"SELECT title,target FROM navigation ORDER BY position",-1,&st,NULL);
    if(rc!=SQLITE_OK){db_error(s->db,err);return FALSE;}
    while((rc=sqlite3_step(st))==SQLITE_ROW) {
        const WCHAR *title=sqlite3_column_text16(st,0);int target=sqlite3_column_int(st,1);
        if(nav->count==CC_NAV_MAX||!title||!title[0]||target<0||target>8||!cc_copy(nav->items[nav->count].title,128,title)) {
            rc=store_finish(st,rc);cc_error(err,L"导航数据超出支持范围。");return FALSE;
        }
        nav->items[nav->count++].target=target;
    }
    rc=store_finish(st,rc);if(rc!=SQLITE_DONE){db_error(s->db,err);return FALSE;}
    return TRUE;
}

BOOL store_computer_order(Store *s, const sqlite3_int64 *ids, size_t count, WCHAR *err) {
    sqlite3_stmt *st=NULL;int rc;size_t i;
    cc_logf("INFO computer.order.save.start rows=%llu",(unsigned long long)count);
    if(!store_exec(s,"BEGIN IMMEDIATE",err))return FALSE;
    if(!store_exec(s,"DELETE FROM settings WHERE key LIKE 'computer.order.%'",err)){store_rollback(s);return FALSE;}
    rc=sqlite3_prepare_v2(s->db,"INSERT INTO settings(key,value) SELECT 'computer.order.'||id,?2 FROM computers WHERE id=?1",-1,&st,NULL);
    for(i=0;i<count&&rc==SQLITE_OK;i++) {
        rc=sqlite3_bind_int64(st,1,ids[i]);if(rc==SQLITE_OK)rc=sqlite3_bind_int64(st,2,(sqlite3_int64)i);
        if(rc==SQLITE_OK)rc=sqlite3_step(st);
        if(rc==SQLITE_DONE&&sqlite3_changes(s->db)==1)rc=store_reset(st);else if(rc==SQLITE_DONE)rc=SQLITE_NOTFOUND;
    }
    rc=store_finish(st,rc);
    if(rc==SQLITE_OK&&store_exec(s,"COMMIT",err)){cc_logf("INFO computer.order.save.complete rows=%llu",(unsigned long long)count);return TRUE;}
    if(rc==SQLITE_NOTFOUND){cc_error(err,L"排序列表中的电脑已不存在，请刷新后再试。");cc_log("ERROR computer.order.save missing_record=1");}else db_error(s->db,err);
    store_rollback(s);return FALSE;
}
