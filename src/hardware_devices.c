/* Native PnP discovery and read-only storage IOCTLs. No kernel driver is installed. */
#include "hardware_internal.h"
#include <setupapi.h>
#include <winioctl.h>
static const GUID hw_display_class={0x4d36e968,0xe325,0x11ce,{0xbf,0xc1,0x08,0x00,0x2b,0xe1,0x03,0x18}};
static const GUID hw_network_class={0x4d36e972,0xe325,0x11ce,{0xbf,0xc1,0x08,0x00,0x2b,0xe1,0x03,0x18}};
static const GUID hw_disk_interface={0x53f56307,0xb6bf,0x11d0,{0x94,0xf2,0x00,0xa0,0xc9,0x1e,0xfb,0x8b}};
static BOOL hw_wide_terminated(const WCHAR *text,size_t count) {
    size_t i;for(i=0;i<count;i++)if(!text[i])return TRUE;return FALSE;
}
static BOOL hw_property(HDEVINFO devices,SP_DEVINFO_DATA *device,DWORD property,WCHAR *value,DWORD bytes) {
    DWORD type=0,required=0;value[0]=0;
    if(!SetupDiGetDeviceRegistryPropertyW(devices,device,property,&type,(PBYTE)value,bytes,&required))return FALSE;
    if(type!=REG_SZ||required>bytes||required<sizeof(WCHAR)||required%sizeof(WCHAR)||!hw_wide_terminated(value,required/sizeof(WCHAR))){value[0]=0;return FALSE;}
    hw_trim(value);return value[0]!=0;
}
static BOOL hw_physical_instance(const WCHAR *instance) {
    return (instance[0]==L'P'&&instance[1]==L'C'&&instance[2]==L'I'&&instance[3]==L'\\')||(instance[0]==L'U'&&instance[1]==L'S'&&instance[2]==L'B'&&instance[3]==L'\\');
}
static void hw_pnp(HwScan *scan,const GUID *class_id,unsigned field) {
    HDEVINFO devices;SP_DEVINFO_DATA device;DWORD index;HwText all;unsigned count=0;
    if(!hw_text_init(&all)){hw_warning(scan,"pnp.allocate",ERROR_NOT_ENOUGH_MEMORY);return;}
    devices=SetupDiGetClassDevsW(class_id,NULL,NULL,DIGCF_PRESENT);
    if(devices==INVALID_HANDLE_VALUE){hw_warning(scan,"pnp.enumerate",GetLastError());hw_text_clear(&all);return;}
    for(index=0;index<256&&!hw_stopped(scan);index++){
        WCHAR name[1024],instance[1024];DWORD required=0;
        memset(&device,0,sizeof(device));device.cbSize=sizeof(device);
        if(!SetupDiEnumDeviceInfo(devices,index,&device)){DWORD error=GetLastError();if(error!=ERROR_NO_MORE_ITEMS)hw_warning(scan,"pnp.device",error);break;}
        memset(instance,0,sizeof(instance));
        if(!SetupDiGetDeviceInstanceIdW(devices,&device,instance,CC_COUNT(instance),&required)||required>CC_COUNT(instance)||!hw_wide_terminated(instance,CC_COUNT(instance))){hw_warning(scan,"pnp.instance",GetLastError());continue;}
        if(!hw_physical_instance(instance))continue;
        if(!hw_property(devices,&device,SPDRP_FRIENDLYNAME,name,sizeof(name))&&!hw_property(devices,&device,SPDRP_DEVICEDESC,name,sizeof(name))){
            size_t i;/* Keep the bus hardware identifier, omitting the instance-specific suffix. */
            for(i=4;instance[i];i++)if(instance[i]==L'\\'){instance[i]=0;break;}
            if(!cc_copy(name,CC_COUNT(name),instance)){hw_warning(scan,"pnp.name",ERROR_INSUFFICIENT_BUFFER);continue;}
            hw_warning(scan,"pnp.name.hardware-id-fallback",ERROR_NOT_FOUND);
        }
        hw_text_add(&all,name,L"\r\n");count++;
    }
    if(index==256)hw_warning(scan,"pnp.limit",ERROR_MORE_DATA);
    if(!SetupDiDestroyDeviceInfoList(devices))hw_warning(scan,"pnp.release",GetLastError());
    hw_publish(scan,field,&all,"setupapi.present-pci-usb");hw_text_clear(&all);
}
static BOOL hw_ioctl(HwScan *scan,HANDLE device,DWORD code,void *input,DWORD input_size,void *output,DWORD output_size,DWORD *received) {
    OVERLAPPED operation;DWORD start=GetTickCount(),error=ERROR_SUCCESS;BOOL ok;
    if(hw_stopped(scan))return FALSE;
    memset(&operation,0,sizeof(operation));operation.hEvent=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(!operation.hEvent){hw_warning(scan,"disk.event",GetLastError());return FALSE;}
    *received=0;ok=DeviceIoControl(device,code,input,input_size,output,output_size,received,&operation);
    if(!ok){
        error=GetLastError();
        if(error==ERROR_IO_PENDING){
            for(;;){
                DWORD wait=WaitForSingleObject(operation.hEvent,50);
                if(wait==WAIT_OBJECT_0){ok=GetOverlappedResult(device,&operation,received,FALSE);error=ok?ERROR_SUCCESS:GetLastError();break;}
                if(wait==WAIT_FAILED||hw_stopped(scan)||GetTickCount()-start>=1500){
                    DWORD reason=wait==WAIT_FAILED?GetLastError():(hw_stopped(scan)?ERROR_OPERATION_ABORTED:WAIT_TIMEOUT);
                    if(!CancelIo(device))hw_warning(scan,"disk.cancel",GetLastError());
                    /* Drain before freeing OVERLAPPED/output. A faulty storage driver may delay cancellation. */
                    if(!GetOverlappedResult(device,&operation,received,TRUE)){DWORD drain=GetLastError();if(drain!=ERROR_OPERATION_ABORTED)hw_warning(scan,"disk.cancel.drain",drain);}
                    ok=FALSE;error=reason;break;
                }
            }
        }
    }
    if(ok){ok=GetOverlappedResult(device,&operation,received,FALSE);if(!ok)error=GetLastError();}
    if(ok&&*received>output_size){ok=FALSE;error=ERROR_INVALID_DATA;}
    if(!CloseHandle(operation.hEvent))hw_warning(scan,"disk.event.close",GetLastError());
    if(!ok&&error!=ERROR_OPERATION_ABORTED){
        hw_error(scan,"disk.read",error);
    }
    return ok;
}
static BOOL hw_disk_string(const BYTE *descriptor,DWORD size,DWORD offset,WCHAR *value,size_t capacity) {
    DWORD length=0;int converted;value[0]=0;
    if(!offset)return TRUE;if(offset>=size)return FALSE;
    while(length<size-offset&&descriptor[offset+length])length++;
    if(length==size-offset||length>=capacity)return FALSE;if(!length)return TRUE;
    converted=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(const char *)descriptor+offset,(int)length,value,(int)capacity-1);
    if(!converted)converted=MultiByteToWideChar(CP_ACP,0,(const char *)descriptor+offset,(int)length,value,(int)capacity-1);
    if(!converted)return FALSE;value[converted]=0;hw_trim(value);return TRUE;
}
static void hw_disk_read(HwScan *scan,HANDLE disk,HwText *all) {
    STORAGE_PROPERTY_QUERY query;STORAGE_DESCRIPTOR_HEADER header;STORAGE_DEVICE_DESCRIPTOR *descriptor=NULL;
    DISK_GEOMETRY_EX geometry;DWORD received=0,size;WCHAR vendor[256],product[512];HwText line={0};
    memset(&query,0,sizeof(query));query.PropertyId=StorageDeviceProperty;query.QueryType=PropertyStandardQuery;
    memset(&header,0,sizeof(header));
    if(!hw_ioctl(scan,disk,IOCTL_STORAGE_QUERY_PROPERTY,&query,sizeof(query),&header,sizeof(header),&received))return;
    if(received<sizeof(header)||header.Size<sizeof(STORAGE_DEVICE_DESCRIPTOR)||header.Size>65536){hw_error(scan,"disk.descriptor.size",ERROR_INVALID_DATA);return;}
    descriptor=cc_alloc(header.Size);
    if(!descriptor||!hw_text_init(&line)){hw_warning(scan,"disk.allocate",ERROR_NOT_ENOUGH_MEMORY);goto cleanup;}
    if(!hw_ioctl(scan,disk,IOCTL_STORAGE_QUERY_PROPERTY,&query,sizeof(query),descriptor,header.Size,&received))goto cleanup;
    if(received<sizeof(*descriptor)||received>header.Size||descriptor->Size<sizeof(*descriptor)||descriptor->Size>received){hw_error(scan,"disk.descriptor.bounds",ERROR_INVALID_DATA);goto cleanup;}
    size=descriptor->Size;
    if(!hw_disk_string((const BYTE *)descriptor,size,descriptor->VendorIdOffset,vendor,CC_COUNT(vendor))||
       !hw_disk_string((const BYTE *)descriptor,size,descriptor->ProductIdOffset,product,CC_COUNT(product))){hw_error(scan,"disk.descriptor.string",ERROR_INVALID_DATA);goto cleanup;}
    hw_text_add(&line,vendor,L" ");hw_text_add(&line,product,L" ");
    if(!line.value[0]){hw_warning(scan,"disk.model.empty",ERROR_NOT_FOUND);goto cleanup;}
    memset(&geometry,0,sizeof(geometry));
    if(hw_ioctl(scan,disk,IOCTL_DISK_GET_DRIVE_GEOMETRY_EX,NULL,0,&geometry,sizeof(geometry),&received)&&received>=offsetof(DISK_GEOMETRY_EX,Data)&&geometry.DiskSize.QuadPart>0)
        hw_text_number(&line,(geometry.DiskSize.QuadPart>>30)+((geometry.DiskSize.QuadPart&((1LL<<30)-1))>=(1LL<<29)?1:0),L"GiB",L" ");
    if(!line.valid)all->valid=FALSE;else hw_text_add(all,line.value,L"\r\n");
cleanup:
    hw_text_clear(&line);cc_free(descriptor);
}
static void hw_disks(HwScan *scan) {
    HDEVINFO devices;DWORD index;HwText all;
    if(!hw_text_init(&all)){hw_warning(scan,"disk.list.allocate",ERROR_NOT_ENOUGH_MEMORY);return;}
    devices=SetupDiGetClassDevsW(&hw_disk_interface,NULL,NULL,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE);
    if(devices==INVALID_HANDLE_VALUE){hw_warning(scan,"disk.interfaces",GetLastError());hw_text_clear(&all);return;}
    for(index=0;index<64&&!hw_stopped(scan);index++){
        SP_DEVICE_INTERFACE_DATA interface_data;SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail;DWORD size=0;HANDLE disk;
        memset(&interface_data,0,sizeof(interface_data));interface_data.cbSize=sizeof(interface_data);
        if(!SetupDiEnumDeviceInterfaces(devices,NULL,&hw_disk_interface,index,&interface_data)){DWORD error=GetLastError();if(error!=ERROR_NO_MORE_ITEMS)hw_warning(scan,"disk.interface",error);break;}
        if(SetupDiGetDeviceInterfaceDetailW(devices,&interface_data,NULL,0,&size,NULL)||GetLastError()!=ERROR_INSUFFICIENT_BUFFER||size<sizeof(*detail)||size>65536){hw_warning(scan,"disk.path.size",ERROR_INVALID_DATA);continue;}
        detail=cc_alloc(size);if(!detail){hw_warning(scan,"disk.path.allocate",ERROR_NOT_ENOUGH_MEMORY);break;}detail->cbSize=sizeof(*detail);
        if(!SetupDiGetDeviceInterfaceDetailW(devices,&interface_data,detail,size,NULL,NULL)||!hw_wide_terminated(detail->DevicePath,(size- offsetof(SP_DEVICE_INTERFACE_DETAIL_DATA_W,DevicePath))/sizeof(WCHAR))){hw_warning(scan,"disk.path",GetLastError());cc_free(detail);continue;}
        disk=CreateFileW(detail->DevicePath,0,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,NULL);
        cc_free(detail);
        if(disk==INVALID_HANDLE_VALUE){hw_error(scan,"disk.open",GetLastError());continue;}
        hw_disk_read(scan,disk,&all);if(!CloseHandle(disk))hw_warning(scan,"disk.close",GetLastError());
    }
    if(index==64)hw_warning(scan,"disk.limit",ERROR_MORE_DATA);
    if(!SetupDiDestroyDeviceInfoList(devices))hw_warning(scan,"disk.interfaces.release",GetLastError());
    hw_publish(scan,5,&all,"storage.ioctl");hw_text_clear(&all);
}
void hw_devices(HwScan *scan) {
    if(!hw_stopped(scan))hw_pnp(scan,&hw_display_class,4);
    if(!hw_stopped(scan))hw_pnp(scan,&hw_network_class,6);
    if(!hw_stopped(scan))hw_disks(scan);
}
