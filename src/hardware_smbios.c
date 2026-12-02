/* SMBIOS formatted-field offsets follow DMTF DSP0134; no packed-struct casts. */
#include "hardware_internal.h"
typedef UINT (WINAPI *HwFirmwareTable)(DWORD,DWORD,PVOID,DWORD);
static unsigned smb_u16(const BYTE *p) {return (unsigned)p[0]|((unsigned)p[1]<<8);}
static DWORD smb_u32(const BYTE *p) {return (DWORD)p[0]|((DWORD)p[1]<<8)|((DWORD)p[2]<<16)|((DWORD)p[3]<<24);}
static BOOL smb_string(const BYTE *record,size_t end,unsigned index,WCHAR *out,size_t cap) {
    size_t position=record[1],start;unsigned current=1;int length;out[0]=0;
    if(!index)return TRUE;
    while(position<end&&record[position]){
        start=position;while(position<end&&record[position])position++;
        if(current++==index){
            if(position>=end||position-start>=cap)return FALSE;
            length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(const char *)record+start,(int)(position-start),out,(int)cap-1);
            if(!length)length=MultiByteToWideChar(CP_ACP,0,(const char *)record+start,(int)(position-start),out,(int)cap-1);
            if(!length)return FALSE;out[length]=0;hw_trim(out);
            if(!lstrcmpiW(out,L"To be filled by O.E.M.")||!lstrcmpiW(out,L"Default string")||!lstrcmpiW(out,L"Unknown")||!lstrcmpiW(out,L"Not Specified"))out[0]=0;
            return TRUE;
        }
        position++;
    }
    return FALSE;
}
static void smb_add_string(HwScan *scan,HwText *text,const BYTE *record,size_t end,unsigned index) {
    WCHAR value[1024];
    if(!smb_string(record,end,index,value,CC_COUNT(value))){hw_error(scan,"smbios.string",ERROR_INVALID_DATA);return;}
    hw_text_add(text,value,L" ");
}
static const WCHAR *smb_memory_type(BYTE type) {
    switch(type){case 0x12:return L"DDR";case 0x13:return L"DDR2";case 0x18:return L"DDR3";case 0x1a:return L"DDR4";
        case 0x1b:return L"LPDDR";case 0x1c:return L"LPDDR2";case 0x1d:return L"LPDDR3";case 0x1e:return L"LPDDR4";
        case 0x22:return L"DDR5";case 0x23:return L"LPDDR5";default:return L"";}
}
static void smb_memory(HwScan *scan,const BYTE *record,size_t end,HwText *memory,HwText *line) {
    unsigned length=record[1],size;DWORD speed=0;ULONGLONG kib=0;BOOL known=TRUE;
    if(length<0x15){hw_error(scan,"smbios.memory.length",ERROR_INVALID_DATA);return;}
    size=smb_u16(record+0x0c);if(!size)return;
    if(size==0xffff)known=FALSE;
    else if(size==0x7fff){if(length>=0x20)kib=(ULONGLONG)(smb_u32(record+0x1c)&0x7fffffffU)*1024;else known=FALSE;}
    else kib=(ULONGLONG)(size&0x7fff)*((size&0x8000)?1:1024);
    line->value[0]=0;line->valid=TRUE;
    if(length>=0x1b){smb_add_string(scan,line,record,end,record[0x17]);smb_add_string(scan,line,record,end,record[0x1a]);}
    hw_text_add(line,smb_memory_type(record[0x12]),L" ");
    if(known&&kib){if(kib%1048576==0)hw_text_number(line,(sqlite3_int64)(kib/1048576),L"GiB",L" ");
        else if(kib%1024==0)hw_text_number(line,(sqlite3_int64)(kib/1024),L"MiB",L" ");
        else hw_text_number(line,(sqlite3_int64)kib,L"KiB",L" ");}
    else hw_text_add(line,L"容量未知",L" ");
    if(length>=0x22)speed=smb_u16(record+0x20);
    if(speed==0xffff)speed=length>=0x5c?(smb_u32(record+0x58)&0x7fffffffU):0;
    if(!speed&&length>=0x17){speed=smb_u16(record+0x15);if(speed==0xffff)speed=length>=0x58?(smb_u32(record+0x54)&0x7fffffffU):0;}
    if(speed)hw_text_number(line,speed,L"MT/s",L" ");
    if(!line->valid)memory->valid=FALSE;else hw_text_add(memory,line->value,L"\r\n");
}
void hw_smbios(HwScan *scan) {
    union {FARPROC address;HwFirmwareTable function;} api;HMODULE kernel=GetModuleHandleW(L"kernel32.dll");
    BYTE *raw=NULL;DWORD capacity,received,table_length;size_t offset,end;unsigned records=0,processors=0,matches=0;BOOL valid=TRUE;
    HwText board={0},memory={0},cpu={0},line={0};
    api.address=kernel?GetProcAddress(kernel,"GetSystemFirmwareTable"):NULL;
    if(!api.function){hw_warning(scan,"smbios.api",ERROR_CALL_NOT_IMPLEMENTED);return;}
    capacity=api.function(0x52534d42U,0,NULL,0); /* 'RSMB' provider, independent of compiler multi-char literals. */
    if(capacity<8||capacity>16*1024*1024){hw_error(scan,"smbios.size",capacity?ERROR_INVALID_DATA:GetLastError());return;}
    raw=cc_alloc(capacity);
    if(!raw||!hw_text_init(&board)||!hw_text_init(&memory)||!hw_text_init(&cpu)||!hw_text_init(&line)){
        hw_error(scan,"smbios.allocate",ERROR_NOT_ENOUGH_MEMORY);goto cleanup;}
    received=api.function(0x52534d42U,0,raw,capacity);
    if(received<8||received>capacity){hw_error(scan,"smbios.read",received?ERROR_INVALID_DATA:GetLastError());goto cleanup;}
    table_length=smb_u32(raw+4);
    if(table_length>received-8){hw_error(scan,"smbios.table.length",ERROR_INVALID_DATA);goto cleanup;}
    offset=8;end=8+(size_t)table_length;
    while(offset<end&&!hw_stopped(scan)){
        const BYTE *record=raw+offset;size_t next;unsigned length;
        if(end-offset<4||++records>8192){valid=FALSE;break;}
        length=record[1];if(length<4||length>end-offset){valid=FALSE;break;}
        next=offset+length;
        while(next+1<end&&(raw[next]||raw[next+1]))next++;
        if(next+1>=end){valid=FALSE;break;}next+=2;
        if(record[0]==2&&length>=8){
            line.value[0]=0;line.valid=TRUE;smb_add_string(scan,&line,record,next-offset,record[4]);smb_add_string(scan,&line,record,next-offset,record[5]);
            if(!line.valid)board.valid=FALSE;else hw_text_add(&board,line.value,L"\r\n");
        }else if(record[0]==4&&length>=0x1a&&(record[0x18]&0x40)){
            processors++;if(scan->cpu_valid&&smb_u32(record+8)==scan->cpu_signature)matches++;
            line.value[0]=0;line.valid=TRUE;smb_add_string(scan,&line,record,next-offset,record[0x10]);
            if(!line.valid)cpu.valid=FALSE;else hw_text_add(&cpu,line.value,L"\r\n");
        }else if(record[0]==17)smb_memory(scan,record,next-offset,&memory,&line);
        offset=next;if(record[0]==127)break;
    }
    if(!valid){hw_error(scan,"smbios.record.bounds",ERROR_INVALID_DATA);goto cleanup;}
    if(scan->cpu_valid&&processors==1){
        if(!matches)hw_warning(scan,"cpu.signature.different",ERROR_INVALID_DATA);
    }
    if(!scan->result->card.v[1])hw_publish(scan,1,&cpu,"smbios.type4.fallback");
    hw_publish(scan,2,&board,"smbios.type2");hw_publish(scan,3,&memory,"smbios.type17");
cleanup:
    hw_text_clear(&board);hw_text_clear(&memory);hw_text_clear(&cpu);hw_text_clear(&line);cc_free(raw);
}
