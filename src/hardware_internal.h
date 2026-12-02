#ifndef CC_HARDWARE_INTERNAL_H
#define CC_HARDWARE_INTERNAL_H
#include "hardware.h"
typedef struct HwText { WCHAR *value;BOOL valid; } HwText;
typedef struct HwScan { Hardware *result;DWORD started;unsigned cpu_signature;BOOL cpu_valid; } HwScan;
BOOL hw_stopped(const HwScan *scan);
void hw_warning(HwScan *scan,const char *source,DWORD code);
void hw_error(HwScan *scan,const char *source,DWORD code);
BOOL hw_text_init(HwText *text);
void hw_text_clear(HwText *text);
void hw_text_add(HwText *text,const WCHAR *value,const WCHAR *separator);
void hw_text_number(HwText *text,sqlite3_int64 value,const WCHAR *unit,const WCHAR *separator);
BOOL hw_publish(HwScan *scan,unsigned field,const HwText *text,const char *source);
void hw_trim(WCHAR *text);
void hw_smbios(HwScan *scan);
void hw_devices(HwScan *scan);
#endif
