#ifndef CC_STORE_H
#define CC_STORE_H
#include "base.h"
typedef struct Store { sqlite3 *db; WCHAR path[CC_PATH]; } Store;
BOOL store_open(Store *s, const WCHAR *path, WCHAR *err);
void store_close(Store *s);
void store_rollback(Store *s);
int store_bind_text(sqlite3_stmt *st,int index,const WCHAR *text);
int store_reset(sqlite3_stmt *st);
WCHAR *store_column_text(sqlite3_stmt *st,int column);
int store_finish(sqlite3_stmt *st,int rc);
BOOL store_exec(Store *s, const char *sql, WCHAR *err);
BOOL store_save(Store *s, Card *card, WCHAR *err);
BOOL store_query(Store *s, const WCHAR *filter, unsigned sort, BOOL desc, CardList *out, WCHAR *err);
BOOL store_delete(Store *s, const sqlite3_int64 *ids, size_t count, WCHAR *err);
BOOL store_backup(Store *s, const WCHAR *path, WCHAR *err);
BOOL store_restore(Store *s, const WCHAR *path, WCHAR *err);
BOOL store_setting(Store *s, const char *key, int *value, BOOL write);
BOOL store_computer_order(Store *s, const sqlite3_int64 *ids, size_t count, WCHAR *err);
BOOL store_navigation(Store *s, Navigation *nav, BOOL write, WCHAR *err);
BOOL store_validate(sqlite3 *db, WCHAR *err);
#endif
