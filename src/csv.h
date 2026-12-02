#ifndef CC_CSV_H
#define CC_CSV_H
#include "store.h"
BOOL csv_export(const CardList *list, const WCHAR *path, WCHAR *err);
BOOL csv_import(Store *store, const WCHAR *path, size_t *count, WCHAR *err);
#endif
