#ifndef CC_HARDWARE_H
#define CC_HARDWARE_H
#include "base.h"
typedef struct Hardware { Card card; volatile LONG cancel; WCHAR error[CC_ERROR]; unsigned found,warnings,errors; } Hardware;
DWORD WINAPI hardware_collect(void *arg);
#endif
