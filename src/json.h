#ifndef CC_JSON_H
#define CC_JSON_H
#include "store.h"
BOOL card_json_import(Store *store,const WCHAR *path,size_t *count,WCHAR *err);
BOOL card_json_export(Store *store,const CardList *list,const WCHAR *path,WCHAR *err);
#endif
