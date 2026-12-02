#include "store.h"
#include "csv.h"

typedef struct Tests { Store db;WCHAR dir[CC_PATH];unsigned passed,failed;sqlite3_str *report; } Tests;
static void check(Tests *t, BOOL ok, const char *label) {
    if(ok)t->passed++;else t->failed++;
    sqlite3_str_appendf(t->report,"%s %s\r\n",ok?"PASS":"FAIL",label);cc_logf("TEST %s %s",ok?"PASS":"FAIL",label);
}
static BOOL write_fixture(Tests *t, const WCHAR *name, const char *text, WCHAR *path, WCHAR *err) {
    return cc_join(path,t->dir,name)&&cc_write_file(path,text,strlen(text),err);
}
int cc_selftest(const WCHAR *dir, const WCHAR *sample) {
    Tests t;Card card={0};CardList rows={0},round={0};WCHAR path[CC_PATH],csv[CC_PATH],backup[CC_PATH],err[CC_ERROR],name[80],root[CC_PATH];SYSTEMTIME st;
    sqlite3_int64 id=0;size_t imported=0;BOOL ok;unsigned i;DWORD begin,insert_ms=0,query_ms=0,search_ms=0;int setting;
    char *report;int code;memset(&t,0,sizeof(t));err[0]=0;
    if(!CreateDirectoryW(dir,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return 2;
    if(!GetFullPathNameW(dir,CC_PATH,root,NULL))return 2;
    GetLocalTime(&st);wsprintfW(name,L"run-%04u%02u%02u-%02u%02u%02u-%lu",st.wYear,st.wMonth,st.wDay,st.wHour,st.wMinute,st.wSecond,GetTickCount());
    if(!cc_join(t.dir,root,name)||!CreateDirectoryW(t.dir,NULL)||!cc_log_init(t.dir))return 2;
    t.report=sqlite3_str_new(NULL);if(!t.report){cc_log_close();return 2;}
    sqlite3_str_appendf(t.report,"ComputerCard self-test; SQLite %s; x64; %s %s\r\n",sqlite3_libversion(),__DATE__,__TIME__);
    cc_join(path,t.dir,L"名片数据库.db");ok=store_open(&t.db,path,err);check(&t,ok,"Create Unicode-path database with expected application ID and schema");if(!ok)goto finish;
    check(&t,card_set(&card,0,L"研发电脑, \"甲\"")&&card_set(&card,1,L"AMD Ryzen / Intel")&&card_set(&card,7,L"第一行\r\n第二行，含逗号, 和引号\"测试\"\r\n=SUM(1,2)"),"Prepare Chinese, comma, quote and multiline fields");
    check(&t,store_save(&t.db,&card,err),"Create card");id=card.id;
    check(&t,store_query(&t.db,L"",0,FALSE,&rows,err)&&rows.count==1&&rows.items[0].id==id&&lstrcmpW(rows.items[0].v[7],card.v[7])==0,"Read all eight fields without data loss");
    check(&t,store_query(&t.db,L"研发",0,FALSE,&rows,err)&&rows.count==1,"Chinese substring search");
    check(&t,store_query(&t.db,L"amd",1,TRUE,&rows,err)&&rows.count==1,"ASCII case-insensitive hardware search");
    check(&t,store_query(&t.db,L"%_'; DROP TABLE computers;--",0,FALSE,&rows,err)&&rows.count==0,"Bound search treats SQL and wildcard characters as literal text");
    card_set(&card,8,L"24");card_set(&card,9,L"8");card_set(&card,10,L"16");card_set(&card,11,L"0");card_set(&card,12,L"24");card_set(&card,13,L"5.5 GHz");card_set(&card,14,L"5.5 GHz");card_set(&card,15,L"5.4 GHz");card_set(&card,16,L"4.7 GHz");card_set(&card,17,L"3.7 GHz");card_set(&card,18,L"3.2 GHz");
    card_set(&card,1,L"Edited CPU");check(&t,store_save(&t.db,&card,err),"Update card by persistent ID");
    store_close(&t.db);check(&t,store_open(&t.db,path,err)&&store_query(&t.db,L"",0,FALSE,&rows,err)&&rows.count==1&&lstrcmpW(rows.items[0].v[1],L"Edited CPU")==0,"Close and reopen preserves data");
    {BOOL same=TRUE;for(i=CC_FIELDS;i<CC_VALUES;i++)if(!rows.items[0].v[i]||lstrcmpW(rows.items[0].v[i],card.v[i])!=0)same=FALSE;
        check(&t,same,"Eleven independent CPU parameters survive close and reopen");}
    cc_join(csv,t.dir,L"中文导出.csv");check(&t,csv_export(&rows,csv,err),"Export UTF-8 BOM CSV");
    check(&t,csv_import(&t.db,csv,&imported,err)&&imported==1&&store_query(&t.db,L"",0,FALSE,&round,err)&&round.count==2&&lstrcmpW(round.items[1].v[7],card.v[7])==0,"CSV round-trip preserves quotes, commas and CRLF");
    {BOOL same=round.count==2;for(i=CC_FIELDS;i<CC_VALUES&&same;i++)if(lstrcmpW(round.items[1].v[i],card.v[i])!=0)same=FALSE;
        check(&t,same,"Extended CSV round-trip preserves every CPU parameter");}
    {Navigation original={0},edited={0},readback={0};
        ok=store_navigation(&t.db,&original,FALSE,err);check(&t,ok&&original.count==9,"Default ordered navigation includes CPU details");
        edited.count=3;cc_copy(edited.items[0].title,128,L"Z 我的备注");edited.items[0].target=7;cc_copy(edited.items[1].title,128,L"A CPU 规格");edited.items[1].target=8;cc_copy(edited.items[2].title,128,L"B 内存");edited.items[2].target=3;
        ok=store_navigation(&t.db,&edited,TRUE,err)&&store_navigation(&t.db,&readback,FALSE,err);
        check(&t,ok&&readback.count==3&&readback.items[0].target==7&&lstrcmpW(readback.items[1].title,L"A CPU 规格")==0,"Custom navigation labels, targets and explicit order persist");
        edited.items[0].target=9;check(&t,!store_navigation(&t.db,&edited,TRUE,err)&&store_navigation(&t.db,&readback,FALSE,err)&&readback.items[0].target==7,"Invalid navigation rejected without losing previous list");
        edited.count=0;check(&t,store_navigation(&t.db,&edited,TRUE,err)&&store_navigation(&t.db,&readback,FALSE,err)&&readback.count==0,"Empty custom navigation persists");
        store_navigation(&t.db,&original,TRUE,err);
    }
    {Card appended={0};CardList ordered={0};sqlite3_int64 added[2]={0};BOOL appended_ok;
        appended_ok=store_exec(&t.db,"BEGIN IMMEDIATE",err)&&card_set(&appended,0,L"默认顺序测试-Z")&&store_save(&t.db,&appended,err);added[0]=appended.id;
        appended.id=0;appended_ok=appended_ok&&card_set(&appended,0,L"默认顺序测试-A")&&store_save(&t.db,&appended,err);added[1]=appended.id;
        if(appended_ok)appended_ok=store_exec(&t.db,"COMMIT",err);else store_rollback(&t.db);
        appended_ok=appended_ok&&store_query(&t.db,L"默认顺序测试",CC_FIELDS,FALSE,&ordered,err)&&ordered.count==2&&ordered.items[0].id==added[0]&&ordered.items[1].id==added[1];
        check(&t,appended_ok,"Default order appends by creation ID rather than alphabetically sorting computer names");
        appended.id=added[0];appended_ok=appended_ok&&card_set(&appended,0,L"默认顺序测试-0")&&store_save(&t.db,&appended,err)&&store_query(&t.db,L"默认顺序测试",CC_FIELDS,FALSE,&ordered,err)&&ordered.items[0].id==added[0]&&ordered.items[1].id==added[1];
        check(&t,appended_ok,"Editing a computer name preserves its original list position");
        check(&t,store_delete(&t.db,added,2,err),"Remove automatic ordering fixtures transactionally");
        card_clear(&appended);cardlist_clear(&ordered);
    }
    cc_join(backup,t.dir,L"snapshot.db");check(&t,store_backup(&t.db,backup,err),"Online SQLite backup");
    check(&t,!store_backup(&t.db,t.db.path,err),"Reject backup over active database");
    check(&t,store_delete(&t.db,&id,1,err)&&store_query(&t.db,L"",0,FALSE,&rows,err)&&rows.count==1,"Delete card transaction");
    check(&t,store_restore(&t.db,backup,err)&&store_query(&t.db,L"",0,FALSE,&rows,err)&&rows.count==2,"Restore database contents");
    {Card bad={0};card_set(&bad,0,L" \t\r\n　");check(&t,!store_save(&t.db,&bad,err),"Reject blank computer names");card_clear(&bad);}
    {Card longcard={0};WCHAR *text=cc_alloc((CC_MAX_TEXT+2)*sizeof(WCHAR));
        if(text){for(i=0;i<CC_MAX_TEXT;i++)text[i]=L'中';card_set(&longcard,0,L"长备注测试");card_set(&longcard,7,text);ok=store_save(&t.db,&longcard,err)&&store_query(&t.db,L"长备注测试",0,FALSE,&round,err)&&round.count==1&&lstrlenW(round.items[0].v[7])==CC_MAX_TEXT;check(&t,ok,"32767 UTF-16 unit field persists without truncation");text[CC_MAX_TEXT]=L'中';check(&t,!card_set(&longcard,7,text),"Reject oversized field");cc_free(text);}else check(&t,FALSE,"Allocate long text fixture");card_clear(&longcard);}
    {static const char invalid[]="电脑名称,处理器CPU,主板,内存,显卡,硬盘,网卡,备注\r\nvalid,cpu,board,ram,gpu,disk,nic,note\r\nbroken,too,few\r\n";
        sqlite3_int64 previous;store_query(&t.db,L"",0,FALSE,&rows,err);previous=rows.total;
        ok=write_fixture(&t,L"invalid.csv",invalid,path,err)&&!csv_import(&t.db,path,&imported,err)&&store_query(&t.db,L"",0,FALSE,&rows,err)&&rows.total==previous;check(&t,ok,"Malformed CSV rolls back earlier valid rows in same batch");}
    {static const char invalid_utf8[]="电脑名称,处理器CPU,主板,内存,显卡,硬盘,网卡,备注\ninvalid,\xff,,,,,,\n";
        check(&t,write_fixture(&t,L"invalid-utf8.csv",invalid_utf8,path,err)&&!csv_import(&t.db,path,&imported,err),"Reject invalid UTF-8 import");}
    {static const char bad_quote[]="电脑名称,处理器CPU,主板,内存,显卡,硬盘,网卡,备注\n\"unclosed,cpu,,,,,,\n";
        check(&t,write_fixture(&t,L"bad-quote.csv",bad_quote,path,err)&&!csv_import(&t.db,path,&imported,err),"Reject unterminated quoted CSV fields");}
    check(&t,write_fixture(&t,L"not-a-db.db","Not SQLite",path,err)&&!store_restore(&t.db,path,err),"Reject corrupt backup without replacing active data");
    {sqlite3 *other=NULL;char *u;cc_join(path,t.dir,L"foreign.db");u=cc_utf8(path);sqlite3_open(u,&other);cc_free(u);sqlite3_exec(other,"CREATE TABLE unrelated(value TEXT)",NULL,NULL,NULL);sqlite3_close(other);check(&t,!store_restore(&t.db,path,err),"Reject database from another application");}
    {static const char oldcsv[]="电脑名称,处理器CPU,主板,内存,显卡,硬盘,网卡,备注\r\n旧版导入,cpu,board,ram,gpu,disk,nic,note\r\n";
        check(&t,write_fixture(&t,L"legacy-eight.csv",oldcsv,path,err)&&csv_import(&t.db,path,&imported,err)&&imported==1,"Legacy eight-column CSV remains supported");}
    {Store legacy={0};sqlite3 *raw=NULL;char *u;WCHAR legacy_path[CC_PATH];
        cc_join(legacy_path,t.dir,L"schema1.db");u=cc_utf8(legacy_path);sqlite3_open(u,&raw);cc_free(u);
        sqlite3_exec(raw,"CREATE TABLE computers(id INTEGER PRIMARY KEY,name TEXT NOT NULL,cpu TEXT NOT NULL DEFAULT '',board TEXT NOT NULL DEFAULT '',memory TEXT NOT NULL DEFAULT '',gpu TEXT NOT NULL DEFAULT '',disk TEXT NOT NULL DEFAULT '',network TEXT NOT NULL DEFAULT '',notes TEXT NOT NULL DEFAULT '',created_at TEXT NOT NULL,updated_at TEXT NOT NULL);CREATE TABLE settings(key TEXT PRIMARY KEY,value INTEGER NOT NULL);INSERT INTO computers(name,created_at,updated_at) VALUES('legacy','before','before');PRAGMA application_id=1128481106;PRAGMA user_version=1;",NULL,NULL,NULL);sqlite3_close(raw);
        ok=store_open(&legacy,legacy_path,err)&&store_query(&legacy,L"legacy",0,FALSE,&round,err)&&round.count==1&&round.items[0].v[8][0]==0;
        check(&t,ok,"Schema 1 migrates transactionally while retaining original computer");store_close(&legacy);
        check(&t,store_restore(&t.db,legacy_path,err)&&store_query(&t.db,L"legacy",0,FALSE,&round,err)&&round.count==1,"Restore migrated database retains card");
    }
    setting=237;check(&t,store_setting(&t.db,"test.setting",&setting,TRUE),"Save portable settings");setting=0;check(&t,store_setting(&t.db,"test.setting",&setting,FALSE)&&setting==237,"Read portable settings");
    card_clear(&card);begin=GetTickCount();ok=store_exec(&t.db,"BEGIN IMMEDIATE",err);
    for(i=0;i<10000&&ok;i++){WCHAR title[64];wsprintfW(title,L"批量电脑-%05u",i);card_set(&card,0,title);card_set(&card,1,L"Intel Core / AMD Ryzen");card_set(&card,7,L"Synthetic benchmark record");card.id=0;ok=store_save(&t.db,&card,err);}
    if(ok)ok=store_exec(&t.db,"COMMIT",err);else sqlite3_exec(t.db.db,"ROLLBACK",NULL,NULL,NULL);insert_ms=GetTickCount()-begin;
    check(&t,ok,"Insert 10000 synthetic cards in one transaction");
    begin=GetTickCount();ok=store_query(&t.db,L"",0,FALSE,&rows,err);query_ms=GetTickCount()-begin;check(&t,ok&&rows.count>=10000,"Materialize and sort 10000+ cards");
    begin=GetTickCount();ok=store_query(&t.db,L"批量电脑-09999",0,FALSE,&round,err);search_ms=GetTickCount()-begin;check(&t,ok&&round.count==1,"Search matching final benchmark record");
    if(sample) {
        static const WCHAR *const expected[]={L"24",L"8",L"16",L"0",L"24",L"5.5 GHz",L"5.5 GHz",L"5.4 GHz",L"4.7 GHz",L"3.7 GHz",L"3.2 GHz"};
        check(&t,csv_import(&t.db,sample,&imported,err)&&imported==3,"Import three complete computer samples");
        ok=store_query(&t.db,L"专业办公电脑",0,FALSE,&round,err)&&round.count==1;
        for(i=0;i<CC_CPU_FIELDS&&ok;i++)if(lstrcmpW(round.items[0].v[CC_FIELDS+i],expected[i])!=0)ok=FALSE;
        check(&t,ok,"User sample retains all eleven exact CPU test values");
        check(&t,ok&&lstrcmpW(round.items[0].v[1],L"Intel Core Ultra 7 270K Plus")==0&&lstrcmpW(round.items[0].v[3],L"海盗船 32GB DDR5 4800MHz（16GB×2）")==0,"Memory remains one complete hardware field without extra brand rows");
        {CardList simulated={0},ordered={0};sqlite3_int64 ids[3],badids[2];BOOL order_ok;
            order_ok=store_query(&t.db,L"（模拟）",0,FALSE,&simulated,err)&&simulated.count==2&&round.count==1;
            if(order_ok){ids[0]=simulated.items[1].id;ids[1]=round.items[0].id;ids[2]=simulated.items[0].id;
                order_ok=store_computer_order(&t.db,ids,3,err)&&store_query(&t.db,L"",CC_FIELDS,FALSE,&ordered,err)&&ordered.count>=3&&ordered.items[0].id==ids[0]&&ordered.items[1].id==ids[1]&&ordered.items[2].id==ids[2];}
            check(&t,order_ok,"Computer-name navigation follows explicit three-computer order");
            if(order_ok){store_close(&t.db);cc_join(path,t.dir,L"名片数据库.db");order_ok=store_open(&t.db,path,err)&&store_query(&t.db,L"",CC_FIELDS,FALSE,&ordered,err)&&ordered.items[0].id==ids[0]&&ordered.items[1].id==ids[1];}
            check(&t,order_ok,"Computer order survives closing and reopening the portable database");
            if(order_ok){badids[0]=ids[0];badids[1]=ids[0];order_ok=!store_computer_order(&t.db,badids,2,err)&&store_query(&t.db,L"",CC_FIELDS,FALSE,&ordered,err)&&ordered.items[0].id==ids[0]&&ordered.items[1].id==ids[1];}
            check(&t,order_ok,"Duplicate computer order rolls back without changing saved positions");
            cardlist_clear(&simulated);cardlist_clear(&ordered);
        }
        cc_join(csv,t.dir,L"sample-roundtrip.csv");ok=ok&&csv_export(&round,csv,err)&&csv_import(&t.db,csv,&imported,err)&&store_query(&t.db,L"专业办公电脑",0,FALSE,&rows,err)&&rows.count==2;
        for(i=0;i<CC_VALUES&&ok;i++)if(lstrcmpW(rows.items[0].v[i],rows.items[1].v[i])!=0)ok=FALSE;
        check(&t,ok,"All nineteen user sample fields survive CSV export and re-import");
    }
    check(&t,store_exec(&t.db,"CREATE TRIGGER unexpected_write AFTER UPDATE ON computers BEGIN DELETE FROM settings; END",err)&&!store_validate(t.db.db,err),"Reject unexpected database triggers before accepting external data");
    check(&t,store_exec(&t.db,"DROP TRIGGER unexpected_write;CREATE VIEW unexpected_view AS SELECT * FROM computers",err)&&!store_validate(t.db.db,err),"Reject unexpected database views");
    check(&t,store_exec(&t.db,"DROP VIEW unexpected_view",err),"Remove isolated security fixtures without changing records");
    check(&t,store_validate(t.db.db,err),"Final database integrity and schema check");
    sqlite3_str_appendf(t.report,"\r\nMetrics (single run; GetTickCount granularity): insert_10000_ms=%lu query_all_ms=%lu search_ms=%lu\r\n",(unsigned long)insert_ms,(unsigned long)query_ms,(unsigned long)search_ms);
finish:
    sqlite3_str_appendf(t.report,"\r\nPassed=%u Failed=%u\r\n",t.passed,t.failed);code=t.failed?1:0;
    cc_logf("TEST summary passed=%u failed=%u insert_ms=%lu query_ms=%lu search_ms=%lu",t.passed,t.failed,(unsigned long)insert_ms,(unsigned long)query_ms,(unsigned long)search_ms);
    report=sqlite3_str_finish(t.report);cc_join(path,t.dir,L"test-report.txt");if(report){if(!cc_write_file(path,report,strlen(report),err))code=2;sqlite3_free(report);}else code=2;
    card_clear(&card);cardlist_clear(&rows);cardlist_clear(&round);store_close(&t.db);cc_log_close();return code;
}
