#ifndef CC_BASE_H
#define CC_BASE_H
#include <windows.h>
#include <commctrl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "sqlite3.h"

#define CC_FIELDS 8
#define CC_CPU_FIELDS 11
#define CC_VALUES (CC_FIELDS+CC_CPU_FIELDS)
#define CC_NAV_MAX 64
#define CC_MAX_TEXT 32767
#define CC_PATH 1024
#define CC_ERROR 1024
#define CC_APP_ID 0x43434152
#define CC_SCHEMA 4
#define CC_TITLE L"电脑管理软件"
#define CC_VERSION_TEXT "1.5.2"
#define CC_WIDE_LITERAL(text) L##text
#define CC_VERSION_WIDE(text) CC_WIDE_LITERAL(text)
#define CC_VERSION CC_VERSION_WIDE(CC_VERSION_TEXT)
#define CC_COUNT(a) (sizeof(a)/sizeof((a)[0]))

typedef struct Card { sqlite3_int64 id; WCHAR *v[CC_VALUES]; } Card;
typedef struct NavItem { WCHAR title[128]; int target; } NavItem;
typedef struct Navigation { NavItem items[CC_NAV_MAX]; unsigned count; } Navigation;
typedef struct CardList { Card *items; size_t count, capacity; sqlite3_int64 total; } CardList;
extern const WCHAR *const cc_labels[CC_VALUES];
extern const char *const cc_columns[CC_VALUES];
void *cc_alloc(size_t n);
void cc_free(void *p);
WCHAR *cc_wdup(const WCHAR *s);
WCHAR *cc_crlf(const WCHAR *s);
BOOL cc_set_edit_text(HWND edit,const WCHAR *text);
BOOL cc_copy(WCHAR *dst, size_t cap, const WCHAR *s);
BOOL cc_cat(WCHAR *dst, size_t cap, const WCHAR *s);
char *cc_utf8(const WCHAR *s);
WCHAR *cc_wide(const char *s, int bytes);
void cc_error(WCHAR *out, const WCHAR *text);
void cc_syserror(WCHAR *out, const WCHAR *context);
void cc_number(WCHAR *out, size_t cap, sqlite3_int64 n);
void cc_now(char out[32]);
void card_clear(Card *card);
BOOL card_set(Card *card, unsigned field, const WCHAR *value);
void cardlist_clear(CardList *list);
BOOL cardlist_push(CardList *list, Card *card);
BOOL cc_exe_dir(WCHAR *out);
BOOL cc_join(WCHAR *out, const WCHAR *dir, const WCHAR *name);
BOOL cc_read_file(const WCHAR *path, char **out, size_t *size, WCHAR *err);
BOOL cc_write_file(const WCHAR *path, const void *data, size_t size, WCHAR *err);
BOOL cc_replace_file(const WCHAR *path, const void *data, size_t size, WCHAR *err);
BOOL cc_same_path(const WCHAR *a, const WCHAR *b);
int cc_selftest(const WCHAR *dir, const WCHAR *sample);
BOOL cc_log_init(const WCHAR *data_dir);
void cc_log(const char *event);
void cc_logf(const char *format, ...);
void cc_log_close(void);
#ifdef CC_DIAGNOSTICS
int cc_log_selftest(const WCHAR *directory);
#endif
#endif
