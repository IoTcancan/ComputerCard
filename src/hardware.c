/* Independent, user-mode collectors. No WMI, driver installation or direct SMBus access. */
#include "hardware_internal.h"
#include <intrin.h>
#pragma intrinsic(__cpuid)
BOOL hw_stopped(const HwScan *scan) {
    return InterlockedCompareExchange(&scan->result->cancel,0,0)!=0||GetTickCount()-scan->started>=30000;
}
void hw_warning(HwScan *scan,const char *source,DWORD code) {
    scan->result->warnings++;cc_logf("WARN hardware.collection.warning source=%s win32=%lu",source,(unsigned long)code);
}
void hw_error(HwScan *scan,const char *source,DWORD code) {
    if(code==ERROR_ACCESS_DENIED||code==ERROR_PRIVILEGE_NOT_HELD){hw_warning(scan,source,code);return;}
    scan->result->errors++;cc_logf("ERROR hardware.collection.item_failed source=%s win32=%lu",source,(unsigned long)code);
}
BOOL hw_text_init(HwText *text) {
    text->value=cc_alloc((CC_MAX_TEXT+1)*sizeof(WCHAR));text->valid=text->value!=NULL;return text->valid;
}
void hw_text_clear(HwText *text) {cc_free(text->value);text->value=NULL;text->valid=FALSE;}
void hw_trim(WCHAR *text) {
    size_t first=0,last=(size_t)lstrlenW(text),i;
    while(first<last&&text[first]<=L' ')first++;
    while(last>first&&text[last-1]<=L' ')last--;
    for(i=first;i<last;i++)text[i-first]=text[i]<L' '?L' ':text[i];text[last-first]=0;
}
void hw_text_add(HwText *text,const WCHAR *value,const WCHAR *separator) {
    if(!text->valid||!value||!value[0])return;
    if(text->value[0]&&!cc_cat(text->value,CC_MAX_TEXT+1,separator))text->valid=FALSE;
    if(text->valid&&!cc_cat(text->value,CC_MAX_TEXT+1,value))text->valid=FALSE;
}
void hw_text_number(HwText *text,sqlite3_int64 value,const WCHAR *unit,const WCHAR *separator) {
    WCHAR number[48];cc_number(number,CC_COUNT(number),value);
    if(!number[0]){text->valid=FALSE;return;}hw_text_add(text,number,separator);hw_text_add(text,unit,L" ");
}
BOOL hw_publish(HwScan *scan,unsigned field,const HwText *text,const char *source) {
    if(!text->valid){hw_warning(scan,source,ERROR_INSUFFICIENT_BUFFER);return FALSE;}
    if(hw_stopped(scan)||!text->value[0])return FALSE;
    if(!card_set(&scan->result->card,field,text->value)){hw_warning(scan,source,ERROR_NOT_ENOUGH_MEMORY);return FALSE;}
    scan->result->found++;
    return TRUE;
}
static void hw_cpuid(HwScan *scan) {
    int registers[4];unsigned maximum,i;char brand[49];WCHAR wide[49];HwText text;
    __cpuid(registers,0);maximum=(unsigned)registers[0];
    if(maximum>=1){__cpuid(registers,1);scan->cpu_signature=(unsigned)registers[0];scan->cpu_valid=TRUE;}
    __cpuid(registers,(int)0x80000000U);maximum=(unsigned)registers[0];
    if(maximum<0x80000004U){hw_warning(scan,"cpuid.brand",ERROR_NOT_SUPPORTED);return;}
    memset(brand,0,sizeof(brand));
    for(i=0;i<3;i++){__cpuid(registers,(int)(0x80000002U+i));memcpy(brand+i*16,registers,16);}
    for(i=0;i<48;i++)wide[i]=(brand[i]>=32&&brand[i]<=126)?(WCHAR)(unsigned char)brand[i]:L' ';
    wide[48]=0;hw_trim(wide);
    if(!hw_text_init(&text)){hw_warning(scan,"cpuid.allocate",ERROR_NOT_ENOUGH_MEMORY);return;}
    hw_text_add(&text,wide,L"");hw_publish(scan,1,&text,"cpuid.brand");hw_text_clear(&text);
}
DWORD WINAPI hardware_collect(void *arg) {
    Hardware *result=arg;HwScan scan;WCHAR name[256];DWORD size=CC_COUNT(name);unsigned field;
    memset(&scan,0,sizeof(scan));scan.result=result;scan.started=GetTickCount();
    cc_log("INFO hardware.collection.start");
    cc_log("WARN hardware.collection.capabilities smbus_driver=0 serial_stored=0");
    if(!GetComputerNameW(name,&size))hw_warning(&scan,"computer.name",GetLastError());
    else if(!card_set(&result->card,0,name))hw_warning(&scan,"computer.name",ERROR_NOT_ENOUGH_MEMORY);
    if(!hw_stopped(&scan))hw_cpuid(&scan);
    if(!hw_stopped(&scan))hw_smbios(&scan);
    if(!hw_stopped(&scan))hw_devices(&scan);
    for(field=1;field<=6;field++)if(!result->card.v[field]||!result->card.v[field][0]){
        hw_warning(&scan,"field.unavailable",ERROR_NOT_FOUND);}
    if(GetTickCount()-scan.started>=30000)hw_warning(&scan,"scan.budget",WAIT_TIMEOUT);
    if(!result->found&&!result->cancel)cc_error(result->error,L"未读到可用硬件信息，可手工填写；详细原因见运行日志。");
    cc_logf("INFO hardware.collection.complete fields=%u warnings=%u errors=%u cancelled=%ld elapsed_ms=%lu",result->found,result->warnings,result->errors,result->cancel,(unsigned long)(GetTickCount()-scan.started));
    return result->found?0:1;
}
