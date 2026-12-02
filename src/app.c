#include "base.h"
#include "worker.h"
#include "csv.h"
#include "hardware.h"
#include "resource.h"
#include "ui_paint.h"
#include <commdlg.h>
#include <shellapi.h>
#include <ole2.h>
#include <wchar.h>

#define WM_CC_STATUS (WM_APP+10)
#define WM_CC_INLINE_FINISH (WM_APP+22)
/* Reserve room for names while giving additional width to the detail pane. */
#define CC_LIST_MIN_WIDTH_DIP 198
#define CC_LIST_MAX_WIDTH_DIP 320
#define CC_LAYOUT_MARGIN_DIP 16
#define CC_MAIN_LABEL_WIDTH_DIP 76
#define CC_LAYOUT_FOOTER_HEIGHT_DIP 52
#define CC_DETAIL_COPY_GAP_DIP 8
#define CC_LAYOUT_MIN_GAP_DIP 12
#define CC_LAYOUT_MAX_GAP_DIP 24
#define CC_DETAIL_LABEL_WIDTH_DIP 72
#define CC_DETAIL_COPY_WIDTH_DIP 56
#define CC_DETAIL_COPY_RIGHT_DIP 4
#define CC_DETAIL_COPY_HEIGHT_DIP 24
#define CC_ASSET_ROW_HEIGHT_DIP 34
#define CC_ASSET_HEADER_HEIGHT_DIP 34
/* DevUI default data table: 22 DIP line box, 19 DIP padding, 1 DIP rule. */
#define CC_HARDWARE_ROW_HEIGHT_DIP 42
#define CC_TOOLBAR_BUTTON_WIDTH_DIP 84
#define CC_TOOLBAR_BUTTON_HEIGHT_DIP 38
#define CC_TOOLBAR_ICON_DIP 18
#define CC_TOOLBAR_PREVIEW_WIDTH_DIP 108
#define CC_TOOLBAR_COVER_WIDTH_DIP 122
#define CC_TOOLBAR_JSON_WIDTH_DIP 118
#define CC_FONT_CONTROL_DIP 14
#define CC_SEARCH_HEIGHT_DIP 28
#define CC_SEARCH_INSET_DIP 8
/* DevUI typography roles adapted to the Windows system font. */
#define CC_FONT_AUX_DIP 12
#define CC_FONT_BODY_DIP 14
#define CC_FONT_SECTION_DIP 16
#define CC_FONT_DIALOG_DIP 18
#define CC_FONT_TITLE_DIP 30
#define CC_FEEDBACK_TIMER 3
#define CC_FIELD_COPY_TIMER 4
#define CC_FEEDBACK_MS 2400
typedef HRESULT (WINAPI *ThemeSetWindow)(HWND,LPCWSTR,LPCWSTR);
typedef struct Inplace { HWND input;Card card;int field;BOOL full,saving,composing,close_after;unsigned token,session; } Inplace;
typedef struct App {
    HINSTANCE instance;HWND window,toolbar,list,status,path,search,label,details,path_label,db_status;HFONT font,title_font,card_title_font,section_font,hardware_font,field_font,aux_font;HFONT table_header_font,dialog_title_font;int card_title_dip;
    RECT search_band,search_frame,search_shortcut,list_panel,detail_panel,notes_panel,db_panel;
    HICON window_icon,window_small_icon,monitor_icon,search_icon;
    HWND card_title,hardware_label,full_value,value_label,notes,note_label;sqlite3_int64 title_record;HBRUSH note_brush;HIMAGELIST row_images;
    HBRUSH background_brush,value_brush,hardware_label_brush;HIMAGELIST list_images,toolbar_images;HMODULE theme_module;ThemeSetWindow set_window_theme;
    COLORREF background_color,text_color,muted_color,title_color,note_color,value_color;BOOL high_contrast;
    Worker *worker;CardList rows;WCHAR dir[CC_PATH],data[CC_PATH],database[CC_PATH];HANDLE lock;
    int detail_selected_width;unsigned sort;BOOL desc,ready,status_pending;int dpi;
    HWND editor;BOOL laying_out,context_active,size_move,size_pending;unsigned layout_ticks;
    HWND field_copy[26],field_label[6];unsigned copied_field_button;int field_start[6],field_count[6],detail_fields[26];BOOL detail_rebuilding;Inplace inplace;
    unsigned next_token,query_token,busy_token,inline_sequence;BOOL db_ready,query_valid,busy,query_pending,closing,applying_rows;    WCHAR notice[256];WCHAR feedback[128];DWORD feedback_at;
} App;
typedef struct Editor { Card card; Hardware hw;HANDLE thread;BOOL autocollect,cancel_close;unsigned save_token;int focus_field; } Editor;
/* The launch scope owns this state until all windows and workers have stopped. */
static App *app_from_window(HWND window) {
    HWND root=GetAncestor(window,GA_ROOTOWNER);
    return root?(App *)GetWindowLongPtrW(root,GWLP_USERDATA):NULL;
}
static int detail_field(App *app, int row);
static void detail_layout(App *app);
static BOOL detail_needs_full_value(App *app, int width);
static void detail_refresh(App *app);
static void detail_clear_selection(App *app);
static void work_results(App *app);
static void edit_card_field(App *app, int mode,int field);
static void command(App *app, UINT id);
static void begin_close(App *app);
static void inplace_layout(App *app);
static void inplace_begin(App *app, int field,BOOL full);
#define WM_CC_SAVED (WM_APP+21)
#define CC_SEARCH_DEBOUNCE_MS 90 /* Keep typing responsive while coalescing input. */
static BOOL submit_work(App *app, Work *work,BOOL busy);

static int px(const App *app, int n) { return MulDiv(n,app->dpi,96); }
typedef struct LayoutWidthProfile { int list_width, gap; } LayoutWidthProfile;
static LayoutWidthProfile layout_width_profile(App *app,int width_px) {
    LayoutWidthProfile profile;
    /* Work in client pixels after applying the current DPI to the limits. */
    profile.list_width=max(px(app,CC_LIST_MIN_WIDTH_DIP),min(width_px/4,px(app,CC_LIST_MAX_WIDTH_DIP)));
    profile.gap=max(px(app,CC_LAYOUT_MIN_GAP_DIP),min(width_px/58,px(app,CC_LAYOUT_MAX_GAP_DIP)));
    return profile;
}
#include "ui.inc"
static void show_error(App *app, const WCHAR *err) {MessageBoxW(app->window,err,CC_TITLE,MB_OK|MB_ICONERROR);}

static BOOL database_online(const App *app) {return app->db_ready&&!app->closing;}

static int first_selected(App *app) {return ListView_GetNextItem(app->list,-1,LVNI_SELECTED);}
static void status_update(App *app) {
    WCHAR text[512],n[32];UINT selected=ListView_GetSelectedCount(app->list);BOOL enabled=app->db_ready&&app->query_valid&&!app->busy&&!app->query_pending&&!app->closing&&!app->inplace.input;unsigned i;
    cc_copy(text,CC_COUNT(text),L"共 ");cc_number(n,CC_COUNT(n),app->rows.total);cc_cat(text,CC_COUNT(text),n);
    cc_cat(text,CC_COUNT(text),L" 条    显示 ");cc_number(n,CC_COUNT(n),(sqlite3_int64)app->rows.count);cc_cat(text,CC_COUNT(text),n);
    cc_cat(text,CC_COUNT(text),L" 条    已选 ");cc_number(n,CC_COUNT(n),selected);cc_cat(text,CC_COUNT(text),n);cc_cat(text,CC_COUNT(text),L" 条");
    if(app->closing)cc_cat(text,CC_COUNT(text),L"    正在完成已接受任务并关闭…");
    else if(!app->db_ready)cc_cat(text,CC_COUNT(text),L"    正在后台打开数据库…");
    else if(app->busy)cc_cat(text,CC_COUNT(text),L"    正在后台处理，可继续浏览…");
    else if(app->query_pending)cc_cat(text,CC_COUNT(text),L"    正在查询…");
    else if(app->notice[0]){cc_cat(text,CC_COUNT(text),L"    ");cc_cat(text,CC_COUNT(text),app->notice);}
    else if(app->feedback[0]){cc_cat(text,CC_COUNT(text),L"    ");cc_cat(text,CC_COUNT(text),app->feedback);}
    SendMessageW(app->status,SB_SETTEXTW,SBT_NOBORDERS,(LPARAM)text);
    {
        const WCHAR *state=database_online(app)?L"在线":app->closing?L"正在关闭":L"正在连接";
        WCHAR previous[16];
        GetWindowTextW(app->db_status,previous,CC_COUNT(previous));
        if(lstrcmpW(previous,state)!=0){
            SetWindowTextW(app->db_status,state);
            InvalidateRect(app->db_status,NULL,FALSE);
        }
    }
    SendMessageW(app->toolbar,TB_ENABLEBUTTON,IDM_NEW,MAKELONG(enabled,0));
    SendMessageW(app->toolbar,TB_ENABLEBUTTON,IDM_IMPORT_JSON,MAKELONG(enabled,0));
    SendMessageW(app->toolbar,TB_ENABLEBUTTON,IDM_EXPORT_JSON,MAKELONG(enabled,0));
    SendMessageW(app->toolbar,TB_ENABLEBUTTON,IDM_EDIT,MAKELONG(enabled&&selected==1,0));
    SendMessageW(app->toolbar,TB_ENABLEBUTTON,IDM_PREVIEW,MAKELONG(enabled&&selected==1,0));
    SendMessageW(app->toolbar,TB_ENABLEBUTTON,IDM_PREVIEW_COVER,MAKELONG(enabled&&selected==1,0));
    SendMessageW(app->toolbar,TB_ENABLEBUTTON,IDM_COPYTEXT,MAKELONG(enabled&&selected==1,0));

    SendMessageW(app->toolbar,TB_ENABLEBUTTON,IDM_DELETE,MAKELONG(enabled&&selected>0,0));
    for(i=0;i<CC_COUNT(app->field_copy);i++)EnableWindow(app->field_copy[i],enabled&&selected==1);
    EnableWindow(app->list,!app->inplace.input&&!app->closing);EnableWindow(app->search,!app->inplace.input&&!app->closing);
    EnableWindow(app->details,selected==1);EnableWindow(app->full_value,!app->inplace.input&&selected==1);
}
static void status_feedback(App *app,const WCHAR *text) {
    app->notice[0]=0;
    cc_copy(app->feedback,CC_COUNT(app->feedback),text);
    app->feedback_at=GetTickCount();
    if(!SetTimer(app->window,CC_FEEDBACK_TIMER,CC_FEEDBACK_MS,NULL)){
        app->feedback[0]=0;
        cc_log("WARN ui.feedback.timer");
    }
    status_update(app);
}
static BOOL submit_work(App *app, Work *work,BOOL busy) {
    if(!work){show_error(app, L"内存不足。");return FALSE;}
    work->token=++app->next_token;
    if(!worker_submit(app->worker,work)){work_free(work);show_error(app, L"后台服务尚未就绪或正在关闭，请稍后重试。");return FALSE;}
    if(busy){app->busy=TRUE;app->busy_token=work->token;app->notice[0]=0;app->feedback[0]=0;}
    status_update(app);return TRUE;
}
static BOOL reload(App *app, sqlite3_int64 select_id) {
    Work *work;if(!app->db_ready||app->closing)return FALSE;KillTimer(app->window,1);work=work_new(WORK_QUERY);if(!work)return submit_work(app, NULL,FALSE);
    GetWindowTextW(app->search,work->filter,CC_COUNT(work->filter));work->sort=CC_FIELDS;
    if(!select_id){int index=first_selected(app);if(index>=0&&(size_t)index<app->rows.count)select_id=app->rows.items[index].id;}
    work->select_id=select_id;app->query_valid=FALSE;
    if(!submit_work(app, work,FALSE))return FALSE;app->query_token=work->token;app->query_pending=TRUE;status_update(app);return TRUE;
}
static void card_title_fit(App *app, int width) {
    HWND title=app->card_title;
    int length=GetWindowTextLengthW(title),available=max(1,width-px(app,16)),dip=CC_FONT_TITLE_DIP;
    WCHAR *text=cc_alloc(((size_t)length+1)*sizeof(*text));
    HDC dc=GetDC(title);
    HFONT font=app->title_font,old;
    SIZE extent={0};
    SCROLLINFO scroll={0};
    if(!text||!dc)goto cleanup;
    GetWindowTextW(title,text,length+1);
    old=(HFONT)SelectObject(dc,font);
    if(!old)goto cleanup;
    while(GetTextExtentPoint32W(dc,text,length,&extent)&&extent.cx>available&&dip>CC_FONT_SECTION_DIP){
        LOGFONTW spec;
        HFONT smaller;
        if(GetObjectW(app->title_font,sizeof(spec),&spec)!=sizeof(spec))break;
        int next=max(CC_FONT_SECTION_DIP,min(dip-1,MulDiv(dip,available,extent.cx)));
        spec.lfHeight=-px(app,next);
        smaller=next==app->card_title_dip?app->card_title_font:CreateFontIndirectW(&spec);
        if(!smaller)break;
        SelectObject(dc,smaller);
        if(font!=app->title_font&&font!=app->card_title_font)DeleteObject(font);
        font=smaller;
        dip=next;
    }
    SelectObject(dc,old);
    if(font!=app->card_title_font){
        SendMessageW(title,WM_SETFONT,(WPARAM)font,FALSE);
        if(app->card_title_font)DeleteObject(app->card_title_font);
        app->card_title_font=font==app->title_font?NULL:font;
    }
    app->card_title_dip=dip;
    scroll.cbSize=sizeof(scroll);scroll.fMask=SIF_RANGE|SIF_PAGE;
    scroll.nMax=max(0,extent.cx-1);scroll.nPage=(UINT)available;
    SetScrollInfo(title,SB_HORZ,&scroll,TRUE);
    InvalidateRect(title,NULL,FALSE);
cleanup:
    if(dc)ReleaseDC(title,dc);
    cc_free(text);
}
static void card_title_draw(App *app,const DRAWITEMSTRUCT *item) {
    RECT text_rect=item->rcItem,rule=text_rect;
    HDC dc=item->hDC;
    int length=GetWindowTextLengthW(item->hwndItem);
    WCHAR *text=cc_alloc(((size_t)length+1)*sizeof(*text));
    BOOL scroll=(GetWindowLongPtrW(item->hwndItem,GWL_STYLE)&WS_HSCROLL)!=0;
    ui_fill(dc,&text_rect,app->value_color);
    rule.top=rule.bottom-1;
    ui_fill(dc,&rule,app->high_contrast?GetSysColor(COLOR_WINDOWTEXT):CC_UI_FRAME);
    if(text){
        HFONT font=app->card_title_font?app->card_title_font:app->title_font;
        HGDIOBJ previous=SelectObject(dc,font);
        int old_mode=SetBkMode(dc,TRANSPARENT);
        COLORREF old_color=SetTextColor(dc,app->title_color);
        GetWindowTextW(item->hwndItem,text,length+1);
        text_rect.bottom=rule.top;
        if(scroll){
            int minimum=0,maximum=0;
            GetScrollRange(item->hwndItem,SB_HORZ,&minimum,&maximum);
            text_rect.left+=px(app,8)-GetScrollPos(item->hwndItem,SB_HORZ);
            text_rect.right=text_rect.left+maximum+1;
        }
        DrawTextW(dc,text,length,&text_rect,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|(scroll?DT_LEFT:DT_CENTER));
        SetTextColor(dc,old_color);SetBkMode(dc,old_mode);SelectObject(dc,previous);
        cc_free(text);
    }
}
static void card_title_scroll(App *app,UINT code) {
    HWND title=app->card_title;
    SCROLLINFO info={0};
    int position,step=px(app,24);
    info.cbSize=sizeof(info);info.fMask=SIF_ALL;
    if(!GetScrollInfo(title,SB_HORZ,&info))return;
    position=info.nPos;
    switch(code){
    case SB_LINELEFT:position-=step;break;
    case SB_LINERIGHT:position+=step;break;
    case SB_PAGELEFT:position-=(int)info.nPage;break;
    case SB_PAGERIGHT:position+=(int)info.nPage;break;
    case SB_LEFT:position=0;break;
    case SB_RIGHT:position=info.nMax;break;
    case SB_THUMBPOSITION:case SB_THUMBTRACK:position=info.nTrackPos;break;
    default:return;
    }
    position=max(info.nMin,min(position,info.nMax-(int)info.nPage+1));
    if(info.nPos!=position){SetScrollPos(title,SB_HORZ,position,TRUE);InvalidateRect(title,NULL,FALSE);}
}
static void rows_apply(App *app, Work *work) {
    size_t i;app->applying_rows=TRUE;
    SendMessageW(app->list,WM_SETREDRAW,FALSE,0);ListView_SetItemCountEx(app->list,0,LVSICF_NOSCROLL);
    cardlist_clear(&app->rows);app->rows=work->rows;memset(&work->rows,0,sizeof(work->rows));
    ListView_SetItemCountEx(app->list,(int)app->rows.count,LVSICF_NOSCROLL);
    if(work->select_id)for(i=0;i<app->rows.count;i++)if(app->rows.items[i].id==work->select_id){ListView_SetItemState(app->list,(int)i,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);ListView_EnsureVisible(app->list,(int)i,FALSE);break;}
    if(first_selected(app)<0&&app->rows.count)ListView_SetItemState(app->list,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    SendMessageW(app->list,WM_SETREDRAW,TRUE,0);InvalidateRect(app->list,NULL,TRUE);app->applying_rows=FALSE;detail_refresh(app);
}
static void layout(App *app) {
    RECT client,toolbar,status,row={0};
    UiPosition positions[13];
    LayoutWidthProfile profile;
    int width,margin,top,content_top,content_height,left,x,mid,footer_top;
    int gap,heading,title,full,value,notes,hardware,cursor,available,minimum,search_width,panel_padding,list_padding;
    BOOL compact,short_view,expanded;
    if(app->size_move){app->size_pending=TRUE;return;}
    if(app->laying_out||IsIconic(app->window)||!GetClientRect(app->window,&client)||
       client.right<=0||client.bottom<=0)return;
    app->laying_out=TRUE;
    width=client.right;
    margin=px(app,CC_LAYOUT_MARGIN_DIP);
    profile=layout_width_profile(app,width);
    {
        int height=px(app,CC_TOOLBAR_BUTTON_HEIGHT_DIP);
        int count=(int)SendMessageW(app->toolbar,TB_BUTTONCOUNT,0,0);
        int i;
        GetWindowRect(app->toolbar,&toolbar);
        if(toolbar.right-toolbar.left!=width){
            SetWindowPos(app->toolbar,NULL,0,0,width,max(height,toolbar.bottom-toolbar.top),
                SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);
            SendMessageW(app->toolbar,TB_AUTOSIZE,0,0);
        }
        for(i=0;i<count;i++){
            RECT button;
            if(SendMessageW(app->toolbar,TB_GETITEMRECT,i,(LPARAM)&button))height=max(height,button.bottom);
        }
        height+=px(app,3);
        GetWindowRect(app->toolbar,&toolbar);
        if(toolbar.right-toolbar.left!=width||toolbar.bottom-toolbar.top!=height)
            SetWindowPos(app->toolbar,NULL,0,0,width,height,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);
        GetWindowRect(app->toolbar,&toolbar);
    }
    GetWindowRect(app->status,&status);
    MapWindowPoints(NULL,app->window,(POINT *)&status,2);
    if(status.right!=width||status.bottom!=client.bottom){
        SendMessageW(app->status,WM_SIZE,0,0);
        GetWindowRect(app->status,&status);
        MapWindowPoints(NULL,app->window,(POINT *)&status,2);
    }
    {
        int right=max(1,width-GetSystemMetrics(SM_CXVSCROLL)-px(app,6));
        int parts[]={max(1,right-px(app,128)),right};
        if(SendMessageW(app->status,SB_SETPARTS,CC_COUNT(parts),(LPARAM)parts))
            SendMessageW(app->status,SB_SETTEXTW,1|SBT_NOBORDERS,(LPARAM)(L"\t\t版本号：" CC_VERSION));
    }
    MapWindowPoints(NULL,app->window,(POINT *)&toolbar,2);
    top=toolbar.bottom;
    {
        int search_height=px(app,CC_SEARCH_HEIGHT_DIP);
        int inset=px(app,CC_SEARCH_INSET_DIP);
        RECT band={0,top,width,top+search_height+2*inset};
        if(!EqualRect(&app->search_band,&band)){
            RECT dirty;
            UnionRect(&dirty,&app->search_band,&band);
            app->search_band=band;
            InvalidateRect(app->window,&dirty,TRUE);
        }
        search_width=max(1,width-margin*2);
        ui_search_positions(app,positions,margin,top+inset,search_width,search_height);
    }
    content_top=app->search_band.bottom+px(app,CC_SEARCH_INSET_DIP);
    footer_top=status.top-px(app,36);
    content_height=max(1,status.top-px(app,CC_LAYOUT_FOOTER_HEIGHT_DIP)-content_top);
    left=profile.list_width;
    x=margin+left+profile.gap;
    mid=max(1,width-x-margin);
    list_padding=px(app,3);
    panel_padding=px(app,9);
    app->list_panel=(RECT){margin,content_top,margin+left,content_top+content_height};
    app->detail_panel=(RECT){x,content_top,x+mid,content_top+content_height};
    app->db_panel=(RECT){margin,footer_top-px(app,2),width-margin,footer_top+px(app,30)};
    positions[2]=(UiPosition){app->list,margin+list_padding,content_top+list_padding,
        max(1,left-list_padding*2),max(1,content_height-list_padding*2),SWP_NOZORDER};
    positions[3]=(UiPosition){app->path_label,margin+px(app,10),footer_top,px(app,68),px(app,28),SWP_NOZORDER};
    positions[4]=(UiPosition){app->path,margin+px(app,80),footer_top,px(app,152),px(app,28),SWP_NOZORDER};
    positions[11]=(UiPosition){app->db_status,margin+px(app,244),
        app->db_panel.top+(app->db_panel.bottom-app->db_panel.top-px(app,20))/2,
        px(app,90),px(app,20),SWP_NOZORDER};
    x+=panel_padding;
    mid=max(1,mid-2*panel_padding);
    content_top+=panel_padding;
    content_height=max(1,content_height-2*panel_padding);

    compact=content_height<px(app,440);
    short_view=content_height<px(app,280);
    expanded=(app->inplace.input&&app->inplace.full)||detail_needs_full_value(app,mid);
    gap=px(app,short_view?5:compact?8:12);
    heading=px(app,short_view?20:24);
    title=px(app,short_view?37:compact?44:52);
    full=px(app,264);
    value=expanded?px(app,compact?56:72):0;
    if(ListView_GetItemCount(app->details)>0&&ListView_GetItemRect(app->details,0,&row,LVIR_BOUNDS))
        full=(row.bottom-row.top)*ListView_GetItemCount(app->details);
    available=max(2,content_height-title-gap-heading*2-(expanded?heading+value+gap:0));
    minimum=max(px(app,CC_HARDWARE_ROW_HEIGHT_DIP),row.bottom-row.top);
    notes=max(1,min(px(app,short_view?44:compact?76:96),available-minimum));
    hardware=min(available-1,max(minimum,min(available-notes,full)));
    notes=available-hardware;
    cursor=content_top;
    positions[5]=(UiPosition){app->card_title,x,cursor,mid,title,SWP_NOZORDER};
    cursor+=title;
    positions[12]=(UiPosition){app->hardware_label,x,cursor,mid,heading,SWP_NOZORDER};
    cursor+=heading;
    positions[6]=(UiPosition){app->details,x,cursor,mid,hardware,SWP_NOZORDER};
    cursor+=hardware+gap;
    if(expanded){
        positions[7]=(UiPosition){app->value_label,x,cursor,mid,heading,SWP_NOZORDER|SWP_SHOWWINDOW};
        cursor+=heading;
        positions[8]=(UiPosition){app->full_value,x,cursor,mid,value,SWP_NOZORDER|SWP_SHOWWINDOW};
        cursor+=value+gap;
    }else{
        positions[7]=(UiPosition){app->value_label,0,0,0,0,SWP_NOZORDER|SWP_NOMOVE|SWP_NOSIZE|SWP_HIDEWINDOW};
        positions[8]=(UiPosition){app->full_value,0,0,0,0,SWP_NOZORDER|SWP_NOMOVE|SWP_NOSIZE|SWP_HIDEWINDOW};
    }
    positions[9]=(UiPosition){app->note_label,x,cursor,mid,heading,SWP_NOZORDER};
    cursor+=heading;
    app->notes_panel=(RECT){x,cursor,x+mid,cursor+notes};
    positions[10]=(UiPosition){app->notes,x+list_padding,cursor+list_padding,
        max(1,mid-list_padding*2),max(1,notes-list_padding*2),SWP_NOZORDER};
    ui_place_controls(app->window,positions,CC_COUNT(positions));
    InvalidateRect(app->window,&app->detail_panel,TRUE);
    ui_edit_inset(app,app->search,6,0);
    ui_list_columns_fit(app);
    card_title_fit(app,mid);
    if(expanded)ui_edit_inset(app,app->full_value,8,compact?2:5);
    ui_edit_inset(app,app->notes,8,compact?3:7);
    detail_layout(app);
    inplace_layout(app);
    app->laying_out=FALSE;
}
static BOOL choose_file(App *app, BOOL save, const WCHAR *filter, const WCHAR *ext, const WCHAR *title, WCHAR *path) {
    OPENFILENAMEW ofn;memset(&ofn,0,sizeof(ofn));ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=app->window;ofn.lpstrFilter=filter;ofn.lpstrFile=path;ofn.nMaxFile=CC_PATH;ofn.lpstrDefExt=ext;ofn.lpstrTitle=title;ofn.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(save?GetSaveFileNameW(&ofn):GetOpenFileNameW(&ofn))return TRUE;
    {DWORD error=CommDlgExtendedError();if(error){WCHAR err[CC_ERROR];cc_logf("ERROR file.dialog code=%lu",(unsigned long)error);cc_error(err,L"文件选择窗口无法打开。");show_error(app, err);}}
    return FALSE;
}

/* Clipboard ownership transfers to Windows only after SetClipboardData succeeds. */
static const WCHAR *clipboard_write(HWND owner,const WCHAR *text) {
    SIZE_T bytes=((SIZE_T)lstrlenW(text)+1)*sizeof(*text);
    HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,bytes);
    void *target;
    BOOL copied;
    if(!memory)return L"内存不足，无法复制。";
    target=GlobalLock(memory);
    if(!target){GlobalFree(memory);return L"无法准备剪贴板内容。";}
    memcpy(target,text,bytes);
    GlobalUnlock(memory);
    if(!OpenClipboard(owner)){GlobalFree(memory);return L"剪贴板正忙，请重试。";}
    copied=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,memory)!=NULL;
    CloseClipboard();
    if(!copied){GlobalFree(memory);return L"复制失败，请重试。";}
    return NULL;
}
static const WCHAR *clipboard_copy(HWND owner,const WCHAR *text,const char *source) {
    const WCHAR *error=clipboard_write(owner,text);
    cc_logf("%s clipboard.copy.complete source=%s success=%d",error?"ERROR":"INFO",source,error==NULL);
    return error;
}
#include "detail.inc"
#include "inplace.inc"
#include "interactions.inc"

static void collect_start(HWND dialog, Editor *e) {
    unsigned i;BOOL has_data=FALSE;
    if(e->thread)return;
    for(i=0;i<7;i++)if(GetWindowTextLengthW(GetDlgItem(dialog,IDC_NAME+(int)i))>0)has_data=TRUE;
    if(has_data&&MessageBoxW(dialog,L"使用本机信息替换电脑名称和硬件字段？\r\n备注会保留，点击确定保存前不会写入数据库。",CC_TITLE,MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
    memset(&e->hw,0,sizeof(e->hw));e->cancel_close=FALSE;
    cc_log("INFO hardware.collection.trigger");
    e->thread=CreateThread(NULL,0,hardware_collect,&e->hw,0,NULL);
    if(!e->thread){WCHAR err[CC_ERROR];cc_logf("ERROR hardware.collection.start_failed win32=%lu",(unsigned long)GetLastError());cc_syserror(err,L"无法启动硬件读取。");MessageBoxW(dialog,err,CC_TITLE,MB_OK|MB_ICONERROR);return;}
    EnableWindow(GetDlgItem(dialog,IDC_COLLECT),FALSE);EnableWindow(GetDlgItem(dialog,IDOK),FALSE);
    SetDlgItemTextW(dialog,IDC_PROGRESS,L"正在读取本机硬件...");SetTimer(dialog,1,100,NULL);
}
/* Keep all form controls within the active monitor work area. Reduce the
   visible lines in multiline editors on short displays; those edits scroll. */
static void editor_size_controls(App *app, HWND dialog) {
    static const int lines[CC_FIELDS]={1,1,1,4,2,4,2,4};
    UiPosition positions[CC_FIELDS*2+5];
    RECT frame={0},work;
    TEXTMETRICW metrics={0};
    HDC dc=GetDC(dialog);
    int line=px(app,20),heights[CC_FIELDS]={0},i,total,available,excess,rows=CC_FIELDS,column_width;
    int margin=px(app,CC_LAYOUT_MARGIN_DIP),gap=px(app,8),label=px(app,88),width=px(app,680),footer=px(app,32);
    int button=px(app,76),collect=px(app,104),hint,edit_x,y,footer_x,minimum_height;
    unsigned used=0;
    if(dc){
        HFONT font=app->font;
        HGDIOBJ old=SelectObject(dc,font);
        if(old&&old!=HGDI_ERROR){
            if(GetTextMetricsW(dc,&metrics))line=metrics.tmHeight;
            SelectObject(dc,old);
        }
        ReleaseDC(dialog,dc);
    }
    if(!ui_monitor_work_area(IsWindowVisible(dialog)?dialog:GetParent(dialog),&work))return;
    if(!AdjustWindowRectEx(&frame,(DWORD)GetWindowLongPtrW(dialog,GWL_STYLE),FALSE,
                           (DWORD)GetWindowLongPtrW(dialog,GWL_EXSTYLE)))return;
    width=min(width,max(1,work.right-work.left-(frame.right-frame.left)-2*margin));
    hint=line+gap;
    available=work.bottom-work.top-(frame.bottom-frame.top);
    minimum_height=max(px(app,32),line+px(app,10));
    if(available<2*margin+(CC_FIELDS+2)*gap+line+footer+CC_FIELDS*minimum_height){
        margin=px(app,7);
        gap=px(app,4);
        hint=line+gap;
    }
    if(available<2*margin+(CC_FIELDS+1)*gap+hint+footer+CC_FIELDS*minimum_height&&width>=px(app,460))
        rows=CC_FIELDS/2;
    column_width=(width-2*margin-(rows<CC_FIELDS?gap:0))/(CC_FIELDS/rows);
    total=2*margin+(rows+1)*gap+hint+footer;
    for(i=0;i<CC_FIELDS;i++)heights[i%rows]=max(heights[i%rows],max(minimum_height,lines[i]*line+px(app,10)));
    for(i=0;i<rows;i++)total+=heights[i];
    excess=max(0,total-available);
    while(excess){
        int tallest=0,take;
        for(i=1;i<rows;i++)if(heights[i]>heights[tallest])tallest=i;
        take=min(excess,min(line,heights[tallest]-minimum_height));
        if(take<=0)break;
        heights[tallest]-=take;
        excess-=take;
        total-=take;
    }
    y=margin;
    edit_x=margin+label;
    for(i=0;i<CC_FIELDS;i++){
        HWND text=GetDlgItem(dialog,1100+i),edit=GetDlgItem(dialog,IDC_NAME+i);
        int x=margin+(i/rows)*(column_width+gap),height=heights[i%rows];
        if(i%rows==0)y=margin;
        positions[used++]=(UiPosition){text,x,y,label-gap,minimum_height,SWP_NOZORDER};
        positions[used++]=(UiPosition){edit,x+label,y,max(1,column_width-label),height,SWP_NOZORDER};
        y+=height+gap;
    }
    positions[used++]=(UiPosition){GetDlgItem(dialog,1108),edit_x,y,max(1,width-edit_x-margin),hint,SWP_NOZORDER};
    y+=hint+gap;
    footer_x=width-margin-button;
    positions[used++]=(UiPosition){GetDlgItem(dialog,IDC_COLLECT),margin,y,collect,footer,SWP_NOZORDER};
    positions[used++]=(UiPosition){GetDlgItem(dialog,IDC_PROGRESS),margin+collect+gap,y,
        max(1,footer_x-button-margin-collect-2*gap),footer,SWP_NOZORDER};
    positions[used++]=(UiPosition){GetDlgItem(dialog,IDOK),footer_x-button-gap,y,button,footer,SWP_NOZORDER};
    positions[used++]=(UiPosition){GetDlgItem(dialog,IDCANCEL),footer_x,y,button,footer,SWP_NOZORDER};
    ui_place_controls(dialog,positions,used);
    for(i=3;i<=6;i++){
        HWND edit=GetDlgItem(dialog,IDC_NAME+i);
        RECT area;
        if(GetClientRect(edit,&area)){
            int pad=px(app,3);
            int visible=max(1,min(lines[i],(area.bottom-2*pad)/line));
            area.left+=pad;
            area.right=max(area.left+1,area.right-pad);
            area.top+=pad;
            area.bottom=min(area.bottom,area.top+visible*line);
            SendMessageW(edit,EM_SETRECTNP,0,(LPARAM)&area);
        }
    }
    width+=frame.right-frame.left;
    total+=frame.bottom-frame.top;
    if(!SetWindowPos(dialog,NULL,work.left+((work.right-work.left)-width)/2,
        work.top+max(0,((work.bottom-work.top)-total)/2),width,total,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS))
        cc_logf("WARN ui.editor.layout win32=%lu",(unsigned long)GetLastError());
}
/* Load each field after its final size/font is known.  The name field is
   single-line and may be wider than the edit box; reset its viewport to the
   beginning so reopening the editor always shows the stored name. */
static BOOL editor_load_fields(HWND dialog, Editor *e) {
    unsigned i;HWND edit;int length;
    for(i=0;i<CC_FIELDS;i++){
        edit=GetDlgItem(dialog,IDC_NAME+(int)i);
        if(!edit||!cc_set_edit_text(edit,e->card.v[i]?e->card.v[i]:L"")){
            cc_logf("ERROR ui.editor.field_load win32=%lu",(unsigned long)GetLastError());
            return FALSE;
        }
    }
    edit=GetDlgItem(dialog,IDC_NAME);
    length=GetWindowTextLengthW(edit);
    SendMessageW(edit,EM_SETSEL,0,0);
    SendMessageW(edit,EM_SCROLLCARET,0,0);
    return TRUE;
}
static INT_PTR CALLBACK editor_proc(HWND dialog, UINT message, WPARAM w, LPARAM l) {
    App *app=app_from_window(GetParent(dialog));Editor *e=(Editor *)GetWindowLongPtrW(dialog,GWLP_USERDATA);unsigned i;
    if(!app)return FALSE;
    switch(message) {
    case WM_CTLCOLOREDIT:
        if((HWND)l==GetDlgItem(dialog,IDC_NAME+7)){
            SetTextColor((HDC)w,app->text_color);
            SetBkColor((HDC)w,app->note_color);
            return (INT_PTR)app->note_brush;
        }
        break;
    case WM_INITDIALOG:
        ui_apply_window_icons(app,dialog);
        app->editor=dialog;e=(Editor *)l;SetWindowLongPtrW(dialog,GWLP_USERDATA,(LONG_PTR)e);
        SetWindowTextW(dialog,e->card.id?L"编辑电脑名片":L"新增电脑名片");
        EnumChildWindows(dialog,ui_body_font_child,(LPARAM)app);
        SendDlgItemMessageW(dialog,1108,WM_SETFONT,(WPARAM)app->aux_font,FALSE);
        SendDlgItemMessageW(dialog,IDC_PROGRESS,WM_SETFONT,(WPARAM)app->aux_font,FALSE);
        editor_size_controls(app,dialog);
        for(i=0;i<CC_FIELDS;i++){
            SendDlgItemMessageW(dialog,IDC_NAME+(int)i,EM_LIMITTEXT,CC_MAX_TEXT,0);
        }
        if(!editor_load_fields(dialog,e)){
            SetDlgItemTextW(dialog,IDC_PROGRESS,L"无法显示当前电脑名称或硬件内容。");
            MessageBoxW(dialog,L"当前电脑名称无法显示，原资料未更改。",CC_TITLE,MB_OK|MB_ICONERROR);
            EndDialog(dialog,IDCANCEL);return TRUE;
        }
        SendDlgItemMessageW(dialog,IDC_NAME,EM_SETCUEBANNER,TRUE,(LPARAM)L"必填：例如 专业办公电脑");
        for(i=3;i<7;i++)SendDlgItemMessageW(dialog,IDC_NAME+(int)i,EM_SETCUEBANNER,FALSE,(LPARAM)L"每行一个硬件值（可留空）");
        SendDlgItemMessageW(dialog,IDC_NAME+7,EM_SETCUEBANNER,FALSE,(LPARAM)L"补充说明（可留空）");
        if(e->autocollect)PostMessageW(dialog,WM_COMMAND,IDC_COLLECT,0);
        SetFocus(GetDlgItem(dialog,IDC_NAME+e->focus_field));
        SendDlgItemMessageW(dialog,IDC_NAME+e->focus_field,EM_SETSEL,0,-1);
        SendDlgItemMessageW(dialog,IDC_NAME+e->focus_field,EM_SCROLLCARET,0,0);
        return FALSE;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        if(e&&(message==WM_DISPLAYCHANGE||w==SPI_SETWORKAREA))editor_size_controls(app,dialog);
        break;
    case WM_CC_SAVED:
        if(e){Work *work=(Work *)l;if(e->save_token!=work->token)return TRUE;e->save_token=0;
            if(work->ok){e->card.id=work->computer;EndDialog(dialog,IDOK);}
            else{for(i=0;i<CC_FIELDS;i++)EnableWindow(GetDlgItem(dialog,IDC_NAME+(int)i),TRUE);SetDlgItemTextW(dialog,IDC_PROGRESS,L"保存失败，内容已保留，请检查名称或日志。");MessageBoxW(dialog,work->error,CC_TITLE,MB_OK|MB_ICONERROR);EnableWindow(GetDlgItem(dialog,IDOK),TRUE);EnableWindow(GetDlgItem(dialog,IDC_COLLECT),TRUE);SetFocus(GetDlgItem(dialog,IDC_NAME));}}
        return TRUE;
    case WM_DESTROY:app->editor=NULL;return TRUE;
    case WM_TIMER:
        if(e&&e->thread&&WaitForSingleObject(e->thread,0)==WAIT_OBJECT_0) {
            CloseHandle(e->thread);e->thread=NULL;KillTimer(dialog,1);
            if(e->cancel_close){card_clear(&e->hw.card);EndDialog(dialog,IDCANCEL);return TRUE;}
            for(i=0;i<7;i++)if(e->hw.card.v[i])cc_set_edit_text(GetDlgItem(dialog,IDC_NAME+(int)i),e->hw.card.v[i]);
            SetDlgItemTextW(dialog,IDC_PROGRESS,e->hw.found?((e->hw.warnings||e->hw.errors)?L"部分信息受限或存在差异，详见日志。":L"读取完成，请检查后保存。"):L"未读到硬件信息，可手工填写。");
            EnableWindow(GetDlgItem(dialog,IDC_COLLECT),TRUE);EnableWindow(GetDlgItem(dialog,IDOK),TRUE);
            if(e->hw.error[0])MessageBoxW(dialog,e->hw.error,CC_TITLE,MB_OK|MB_ICONINFORMATION);
            card_clear(&e->hw.card);
        }
        return TRUE;
    case WM_CLOSE: PostMessageW(dialog,WM_COMMAND,IDCANCEL,0);return TRUE;
    case WM_COMMAND:
        if(!e)return FALSE;
        switch(LOWORD(w)) {
        case IDC_COLLECT:collect_start(dialog,e);return TRUE;
        case IDCANCEL:
            if(e->save_token){SetDlgItemTextW(dialog,IDC_PROGRESS,L"保存进行中，完成后即可关闭。");return TRUE;}
            if(e->thread){InterlockedExchange(&e->hw.cancel,1);e->cancel_close=TRUE;SetDlgItemTextW(dialog,IDC_PROGRESS,L"正在取消，请稍候...");return TRUE;}
            EndDialog(dialog,IDCANCEL);return TRUE;
        case IDOK:
            if(e->thread||e->save_token)return TRUE;
            for(i=0;i<CC_FIELDS;i++) {
                int n=GetWindowTextLengthW(GetDlgItem(dialog,IDC_NAME+(int)i));WCHAR *text=cc_alloc(((size_t)n+1)*sizeof(WCHAR));
                if(!text){MessageBoxW(dialog,L"内存不足。",CC_TITLE,MB_OK|MB_ICONERROR);return TRUE;}
                GetDlgItemTextW(dialog,IDC_NAME+(int)i,text,n+1);cc_free(e->card.v[i]);e->card.v[i]=text;
            }
            {Work *work=work_new(WORK_SAVE);unsigned j;
                if(!work){SetDlgItemTextW(dialog,IDC_PROGRESS,L"内存不足，请重试。");return TRUE;}
                work->card.id=e->card.id;
                for(j=0;j<CC_VALUES;j++)if(!card_set(&work->card,j,e->card.v[j]?e->card.v[j]:L"")){work_free(work);SetDlgItemTextW(dialog,IDC_PROGRESS,L"内存不足，请重试。");return TRUE;}
                if(submit_work(app, work,TRUE)){e->save_token=work->token;for(j=0;j<CC_FIELDS;j++)EnableWindow(GetDlgItem(dialog,IDC_NAME+(int)j),FALSE);EnableWindow(GetDlgItem(dialog,IDOK),FALSE);EnableWindow(GetDlgItem(dialog,IDC_COLLECT),FALSE);SetDlgItemTextW(dialog,IDC_PROGRESS,L"正在后台保存，请稍候…");}
            }
            return TRUE;
        }
        break;
    }
    return FALSE;
}
static void edit_card_field(App *app, int mode,int field) {
    Editor e;int index=first_selected(app);unsigned i;INT_PTR result;
    if(!app->db_ready||!app->query_valid||app->busy||app->query_pending||app->closing||app->editor||app->inplace.input)return;
    memset(&e,0,sizeof(e));e.focus_field=field>=0&&field<CC_FIELDS?field:0;
    if(mode==1||mode==2) {
        if(index<0||(size_t)index>=app->rows.count||ListView_GetSelectedCount(app->list)!=1)return;
        if(mode==1)e.card.id=app->rows.items[index].id;
        for(i=0;i<CC_VALUES;i++)if(!card_set(&e.card,i,app->rows.items[index].v[i])){card_clear(&e.card);show_error(app, L"内存不足。");return;}
    }
    e.autocollect=mode==3;cc_logf("INFO card.edit.open operation=%s",mode==1?"edit":mode==2?"duplicate":"add");
    result=DialogBoxParamW(app->instance,MAKEINTRESOURCEW(IDD_CARD),app->window,editor_proc,(LPARAM)&e);
    if(result==IDOK)reload(app, e.card.id);
    else if(result==-1){WCHAR err[CC_ERROR];cc_syserror(err,L"无法打开名片编辑窗口。");show_error(app, err);}
    card_clear(&e.card);SetFocus(app->list);
}
static void delete_selected(App *app) {
    UINT count=ListView_GetSelectedCount(app->list);Work *work;size_t n=0;int i=-1;WCHAR text[160],number[32];
    if(!count||app->busy||app->query_pending)return;
    cc_number(number,CC_COUNT(number),count);cc_copy(text,CC_COUNT(text),L"确定删除选中的 ");cc_cat(text,CC_COUNT(text),number);cc_cat(text,CC_COUNT(text),L" 条电脑名片？删除前会自动备份。");
    if(MessageBoxW(app->window,text,CC_TITLE,MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)return;
    work=work_new(WORK_DELETE);if(!work){submit_work(app, NULL,FALSE);return;}
    work->ids=cc_alloc(count*sizeof(*work->ids));if(!work->ids){work_free(work);submit_work(app, NULL,FALSE);return;}
    while((i=ListView_GetNextItem(app->list,i,LVNI_SELECTED))!=-1)work->ids[n++]=app->rows.items[i].id;work->count=n;submit_work(app, work,TRUE);
}
static WCHAR *selected_cards_text(App *app,unsigned first_field,unsigned end_field) {
    sqlite3_str *builder=sqlite3_str_new(NULL);
    char *utf;
    WCHAR *wide;
    int index=-1;
    unsigned col;
    if(!builder)return NULL;
    while((index=ListView_GetNextItem(app->list,index,LVNI_SELECTED))!=-1){
        for(col=first_field;col<end_field;col++){
            char *label=cc_utf8(cc_labels[col]),*value=cc_utf8(app->rows.items[index].v[col]);
            BOOL converted=label&&value;
            if(converted)sqlite3_str_appendf(builder,"%s: %s\r\n",label,value);
            cc_free(label);cc_free(value);
            if(!converted){sqlite3_free(sqlite3_str_finish(builder));return NULL;}
        }
        sqlite3_str_appendall(builder,"\r\n");
    }
    utf=sqlite3_str_finish(builder);
    if(!utf)return NULL;
    wide=cc_wide(utf,-1);sqlite3_free(utf);
    return wide;
}
static void copy_text(App *app) {
    WCHAR *wide=selected_cards_text(app,0,CC_FIELDS);
    const WCHAR *error;
    if(!wide){show_error(app,L"无法生成名片内容。");return;}
    error=clipboard_copy(app->window,wide,"card");
    cc_free(wide);
    if(error){cc_copy(app->notice,CC_COUNT(app->notice),error);status_update(app);}
    else status_feedback(app,L"选中电脑资料已复制");
}
#include "preview.inc"
#include "preview_cover.inc"
static void data_command(App *app, UINT command) {
    static const WCHAR csv_filter[]=L"CSV 文件 (*.csv)\0*.csv\0所有文件 (*.*)\0*.*\0\0";
    static const WCHAR json_filter[]=L"JSON 文件 (*.json)\0*.json\0\0";
    static const WCHAR db_filter[]=L"名片数据库 (*.db)\0*.db\0所有文件 (*.*)\0*.*\0\0";
    Work *work;WorkKind kind;WCHAR path[CC_PATH]={0};
    BOOL json=command==IDM_IMPORT_JSON||command==IDM_EXPORT_JSON;
    BOOL save=command==IDM_EXPORT||command==IDM_EXPORT_JSON||command==IDM_BACKUP;
    const WCHAR *filter=db_filter,*extension=L"db";
    if(app->busy||app->query_pending||!app->db_ready||!app->query_valid)return;
    if(json||command==IDM_IMPORT||command==IDM_EXPORT){
        kind=save?WORK_EXPORT:WORK_IMPORT;
        filter=json?json_filter:csv_filter;
        extension=json?L"json":L"csv";
        if(save)cc_copy(path,CC_PATH,json?L"电脑名片.json":L"电脑名片.csv");
    }else if(command==IDM_BACKUP){kind=WORK_BACKUP;cc_copy(path,CC_PATH,L"电脑名片备份.db");}
    else kind=WORK_RESTORE;
    if(!choose_file(app,save,filter,extension,save?L"选择保存文件":L"选择导入或恢复文件",path))return;
    if(kind==WORK_IMPORT&&MessageBoxW(app->window,L"导入将新增名片，不覆盖同名记录。导入前会自动备份，格式错误时整批回滚。是否继续？",CC_TITLE,MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
    if(kind==WORK_RESTORE&&MessageBoxW(app->window,L"恢复将替换当前全部电脑资料和设置，旧备份仅恢复文字资料。当前数据会先自动备份。是否继续？",CC_TITLE,MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return;
    work=work_new(kind);
    if(!work){submit_work(app,NULL,FALSE);return;}
    work->json=json;
    cc_copy(work->path,CC_PATH,path);
    GetWindowTextW(app->search,work->filter,CC_COUNT(work->filter));
    work->sort=CC_FIELDS;
    submit_work(app,work,TRUE);
}
static void work_results(App *app) {
    Work *work;
    while((work=worker_take(app->worker))!=NULL){
        if(work->kind==WORK_READY){
            app->db_ready=work->ok;
            if(work->ok){
                RECT r;int width=work->width,height=work->height;
                if(work->dpi>0&&work->dpi!=app->dpi){width=MulDiv(width,app->dpi,work->dpi);height=MulDiv(height,app->dpi,work->dpi);}
                SystemParametersInfoW(SPI_GETWORKAREA,0,&r,0);
                if(width>=px(app, 760)&&height>=px(app, 480)){if(width>r.right-r.left)width=r.right-r.left;if(height>r.bottom-r.top)height=r.bottom-r.top;SetWindowPos(app->window,NULL,0,0,width,height,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);}
                reload(app,0);
            }else{lstrcpynW(app->notice,work->error,CC_COUNT(app->notice));show_error(app, work->error);PostMessageW(app->window,WM_CLOSE,0,0);}
        }else if(work->kind==WORK_QUERY){
            if(work->token==app->query_token){app->query_pending=FALSE;if(work->ok){app->query_valid=TRUE;rows_apply(app, work);}else lstrcpynW(app->notice,work->error,CC_COUNT(app->notice));}
        }else{
            if(work->token==app->busy_token)app->busy=FALSE;
            if(inplace_result(app, work)){/* Field editor owns save errors and retains failed input. */}
            else if(app->editor&&work->kind==WORK_SAVE)SendMessageW(app->editor,WM_CC_SAVED,0,(LPARAM)work);
            else if(!work->ok){lstrcpynW(app->notice,work->error,CC_COUNT(app->notice));if(!app->closing)show_error(app, work->error);}
            if(work->ok){
                WCHAR n[32],message[128];cc_copy(message,CC_COUNT(message),L"操作完成");
                if(work->kind==WORK_ORDER)cc_copy(message,CC_COUNT(message),L"顺序已保存");
                else if(work->kind==WORK_SAVE)cc_copy(message,CC_COUNT(message),L"名片已保存");
                else if(work->kind==WORK_IMPORT||work->kind==WORK_EXPORT){cc_number(n,CC_COUNT(n),(sqlite3_int64)work->count);cc_copy(message,CC_COUNT(message),work->kind==WORK_IMPORT?L"导入完成：":L"导出完成：");cc_cat(message,CC_COUNT(message),n);cc_cat(message,CC_COUNT(message),L" 条");}
                status_feedback(app,message);
                if(work->kind==WORK_SAVE||work->kind==WORK_DELETE||work->kind==WORK_IMPORT||work->kind==WORK_RESTORE||work->kind==WORK_ORDER)reload(app, work->kind==WORK_ORDER?work->select_id:work->kind==WORK_SAVE?work->computer:0);
            }
        }
        work_free(work);status_update(app);
    }
}
#define CC_ABOUT_SURFACE CC_UI_DIALOG_SURFACE
#define CC_ABOUT_EDGE RGB(223,226,232)

typedef struct AboutImages { HICON logo,copy; HBITMAP qr; RECT card; } AboutImages;

static void about_round_rect(HDC dc,const RECT *bounds,int diameter,COLORREF fill,COLORREF edge) {
    HGDIOBJ brush=SelectObject(dc,GetStockObject(DC_BRUSH));
    HGDIOBJ pen=SelectObject(dc,GetStockObject(DC_PEN));
    COLORREF old_fill=SetDCBrushColor(dc,fill),old_edge=SetDCPenColor(dc,edge);
    RoundRect(dc,bounds->left,bounds->top,bounds->right,bounds->bottom,diameter,diameter);
    SetDCBrushColor(dc,old_fill);SetDCPenColor(dc,old_edge);
    SelectObject(dc,pen);SelectObject(dc,brush);
}

static void about_draw_copy(App *app,HICON icon,const DRAWITEMSTRUCT *item) {
    HDC dc=item->hDC;
    RECT button=item->rcItem;
    BOOL pressed=(item->itemState&ODS_SELECTED)!=0;
    BOOL high=app->high_contrast;
    COLORREF fill=high?GetSysColor(COLOR_BTNFACE):(pressed?RGB(222,232,253):RGB(247,249,255));
    COLORREF edge=high?GetSysColor(COLOR_BTNTEXT):RGB(202,213,237);
    if(high||!ui_d2d_round(UI_SURFACE_PRIMARY,dc,&button,app->dpi,4,CC_UI_SURFACE,fill,edge))
        about_round_rect(dc,&button,px(app,8),fill,edge);
    if(icon){
        int size=px(app,18);
        DrawIconEx(dc,(button.left+button.right-size)/2,(button.top+button.bottom-size)/2,
            icon,size,size,0,NULL,DI_NORMAL);
    }else{
        int size=px(app,9),x=(button.left+button.right-size)/2,y=(button.top+button.bottom-size)/2;
        RECT back={x-2,y-2,x+size-2,y+size-2},front={x+1,y+1,x+size+1,y+size+1};
        HBRUSH ink=GetSysColorBrush(COLOR_BTNTEXT);
        FrameRect(dc,&back,ink);
        FillRect(dc,&front,GetSysColorBrush(COLOR_BTNFACE));
        FrameRect(dc,&front,ink);
    }
    if((item->itemState&ODS_FOCUS)&&!(item->itemState&ODS_NOFOCUSRECT)){
        InflateRect(&button,-px(app,3),-px(app,3));
        DrawFocusRect(dc,&button);
    }
}

static void about_draw_qr(HBITMAP image,const DRAWITEMSTRUCT *item) {
    const RECT bounds=item->rcItem;
    HDC dc=item->hDC;
    BITMAP info;
    HDC source;
    int width,height,padding,x,y,mode;
    HGDIOBJ old;
    POINT origin;
    FillRect(dc,&bounds,(HBRUSH)GetStockObject(WHITE_BRUSH));
    if(!image||!GetObjectW(image,sizeof(info),&info))return;
    width=bounds.right-bounds.left;
    height=bounds.bottom-bounds.top;
    padding=max(1,min(width,height)/20);
    width-=2*padding;
    height-=2*padding;
    if(width<=0||height<=0)return;
    if(MulDiv(width,info.bmHeight,info.bmWidth)>height)
        width=MulDiv(height,info.bmWidth,info.bmHeight);
    else height=MulDiv(width,info.bmHeight,info.bmWidth);
    x=(bounds.left+bounds.right-width)/2;
    y=(bounds.top+bounds.bottom-height)/2;
    source=CreateCompatibleDC(dc);
    if(!source)return;
    old=SelectObject(source,image);
    mode=SetStretchBltMode(dc,HALFTONE);
    SetBrushOrgEx(dc,0,0,&origin);
    StretchBlt(dc,x,y,width,height,source,0,0,info.bmWidth,info.bmHeight,SRCCOPY);
    SetBrushOrgEx(dc,origin.x,origin.y,NULL);
    SetStretchBltMode(dc,mode);
    SelectObject(source,old);
    DeleteDC(source);
}

static void about_draw_icon(App *app,HICON icon,const DRAWITEMSTRUCT *item) {
    RECT bounds=item->rcItem;
    HDC dc=item->hDC;
    HBRUSH brush=(HBRUSH)GetStockObject(DC_BRUSH);
    COLORREF previous=SetDCBrushColor(dc,app&&!app->high_contrast?CC_ABOUT_SURFACE:GetSysColor(COLOR_BTNFACE));
    FillRect(dc,&bounds,brush);
    SetDCBrushColor(dc,previous);
    if(icon){
        int size=min(app?px(app,48):48,min(bounds.right-bounds.left,bounds.bottom-bounds.top));
        int x=bounds.left+(bounds.right-bounds.left-size)/2;
        int y=bounds.top+(bounds.bottom-bounds.top-size)/2;
        DrawIconEx(dc,x,y,icon,size,size,0,NULL,DI_NORMAL);
    }
}

static void about_layout(App *app,HWND dialog,AboutImages *images,HWND monitor_window,BOOL center) {
    RECT work,outer,client;
    int frame_x,frame_y,width,height,margin,body_top,body_bottom,button_y;
    int label,value,row,fields_y,title_x,qr_x,qr_width,qr_top,qr_height;
    int button=px(app,110),button_height=px(app,34),line=px(app,22);
    if(!ui_monitor_work_area(monitor_window,&work)||!GetWindowRect(dialog,&outer)||!GetClientRect(dialog,&client))return;
    frame_x=outer.right-outer.left-client.right;
    frame_y=outer.bottom-outer.top-client.bottom;
    width=min(px(app,656),work.right-work.left-frame_x);
    height=min(px(app,432),work.bottom-work.top-frame_y);
    margin=px(app,height<px(app,390)?14:24);
    body_top=margin+px(app,height<px(app,390)?58:78);
    button_y=height-margin-button_height;
    body_bottom=button_y-line-px(app,12);
    images->card=(RECT){margin,body_top,width-margin,body_bottom};
    title_x=margin+px(app,64);
    label=margin+px(app,14);
    value=label+px(app,94);
    qr_width=min(px(app,216),width/3);
    qr_x=width-margin-qr_width-px(app,8);
    qr_top=body_top+px(app,7);
    qr_height=max(1,body_bottom-qr_top-line-px(app,5));
    row=px(app,34);
    fields_y=body_top+max(0,(body_bottom-body_top-3*row)/2);
    {
        int phone=px(app,112),copy=px(app,32),feedback=value+phone+copy+px(app,6);
        const UiPosition positions[]={
            {GetDlgItem(dialog,IDC_ABOUT_ICON),margin,margin,px(app,52),px(app,52),SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_TITLE),title_x,margin,max(1,width-title_x-margin),px(app,28),SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_VERSION),title_x,margin+px(app,28),max(1,width-title_x-margin),line,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_DB_LABEL),label,fields_y,value-label,row,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_DB_VALUE),value,fields_y,max(1,qr_x-value),row,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_LOG_LABEL),label,fields_y+row,value-label,row,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_LOG_VALUE),value,fields_y+row,max(1,qr_x-value),row,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_PHONE_LABEL),label,fields_y+2*row,value-label,row,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_PHONE),value,fields_y+2*row,phone,row,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_COPY),value+phone,fields_y+2*row,copy,row,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_FEEDBACK),feedback,fields_y+2*row,max(1,qr_x-feedback),row,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_QR),qr_x,qr_top,qr_width,qr_height,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_QR_LABEL),qr_x,qr_top+qr_height,qr_width,line,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_ABOUT_COPYRIGHT),margin,body_bottom+px(app,6),width-2*margin,line,SWP_NOZORDER},
            {GetDlgItem(dialog,IDOK),width-margin-button,button_y,button,button_height,SWP_NOZORDER}
        };
        ui_fit_window(dialog,monitor_window,width+frame_x,height+frame_y,center);
        ui_place_controls(dialog,positions,CC_COUNT(positions));
    }
    RedrawWindow(dialog,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}

static INT_PTR CALLBACK about_proc(HWND dialog,UINT message,WPARAM w,LPARAM l) {
    App *app=app_from_window(dialog);
    AboutImages *images=(AboutImages *)GetWindowLongPtrW(dialog,DWLP_USER);
    switch(message){
    case WM_INITDIALOG:{
        WCHAR version[64];
        if(app)ui_apply_window_icons(app,dialog);
        images=(AboutImages *)l;
        SetWindowLongPtrW(dialog,DWLP_USER,l);
        wsprintfW(version,CC_VERSION L" (Build %04u) x64",(unsigned)CC_BUILD_NUMBER);
        SetDlgItemTextW(dialog,IDC_ABOUT_VERSION,version);
        {
            int size=app?px(app,48):48;
            if(app){
                EnumChildWindows(dialog,ui_body_font_child,(LPARAM)app);
                SendDlgItemMessageW(dialog,IDC_ABOUT_TITLE,WM_SETFONT,(WPARAM)app->dialog_title_font,FALSE);
                SendDlgItemMessageW(dialog,IDC_ABOUT_COPYRIGHT,WM_SETFONT,(WPARAM)app->aux_font,FALSE);
                SendDlgItemMessageW(dialog,IDC_ABOUT_FEEDBACK,WM_SETFONT,(WPARAM)app->aux_font,FALSE);
            }
            images->logo=ui_d2d_icon(size,0,NULL,0);
            if(!images->logo)images->logo=(HICON)LoadImageW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(IDI_COMPUTER),IMAGE_ICON,size,size,0);
            images->copy=ui_d2d_icon(app?px(app,18):18,app&&app->high_contrast?GetSysColor(COLOR_BTNTEXT):CC_UI_PRIMARY,
                ui_copy_glyph,CC_COUNT(ui_copy_glyph));
            images->qr=ui_load_bitmap_resource(GetModuleHandleW(NULL),IDB_WECHAT_QR);
        }
        if(app)about_layout(app,dialog,images,app->window,TRUE);
        SendMessageW(dialog,DM_SETDEFID,IDOK,0);
        SetFocus(GetDlgItem(dialog,IDOK));
        return FALSE;
    }
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        if(app&&images&&(message==WM_DISPLAYCHANGE||w==SPI_SETWORKAREA))about_layout(app,dialog,images,dialog,FALSE);
        break;
    case WM_ERASEBKGND:
        if(app&&images&&!app->high_contrast){
            HDC dc=(HDC)w;
            RECT client,card=images->card;
            COLORREF previous=SetDCBrushColor(dc,CC_ABOUT_SURFACE);
            GetClientRect(dialog,&client);
            FillRect(dc,&client,(HBRUSH)GetStockObject(DC_BRUSH));
            SetDCBrushColor(dc,previous);

            if(!ui_d2d_round(UI_SURFACE_CARD,dc,&card,app->dpi,8,CC_ABOUT_SURFACE,CC_UI_SURFACE,CC_ABOUT_EDGE))
                about_round_rect(dc,&card,px(app,16),CC_UI_SURFACE,CC_ABOUT_EDGE);
            return TRUE;
        }
        break;
    case WM_CTLCOLORSTATIC:
        if(app&&!app->high_contrast){
            HDC dc=(HDC)w;
            int id=GetDlgCtrlID((HWND)l);
            BOOL label=id==IDC_ABOUT_DB_LABEL||id==IDC_ABOUT_LOG_LABEL||id==IDC_ABOUT_PHONE_LABEL;
            BOOL card=label||id==IDC_ABOUT_DB_VALUE||id==IDC_ABOUT_LOG_VALUE||id==IDC_ABOUT_PHONE||id==IDC_ABOUT_FEEDBACK||id==IDC_ABOUT_QR_LABEL;
            SetTextColor(dc,(label||id==IDC_ABOUT_COPYRIGHT||id==IDC_ABOUT_QR_LABEL)?CC_UI_MUTED:CC_UI_INK);
            SetBkColor(dc,card?CC_UI_SURFACE:CC_ABOUT_SURFACE);
            if(id==IDC_ABOUT_FEEDBACK)return (INT_PTR)GetStockObject(WHITE_BRUSH);
            SetBkMode(dc,TRANSPARENT);
            return (INT_PTR)GetStockObject(NULL_BRUSH);
        }
        break;
    case WM_DRAWITEM:
        if(w==IDC_ABOUT_ICON){
            about_draw_icon(app,images?images->logo:NULL,(const DRAWITEMSTRUCT *)l);
            return TRUE;
        }
        if(w==IDC_ABOUT_COPY&&app){about_draw_copy(app,images?images->copy:NULL,(const DRAWITEMSTRUCT *)l);return TRUE;}
        if(w==IDC_ABOUT_QR&&images){about_draw_qr(images->qr,(const DRAWITEMSTRUCT *)l);return TRUE;}
        if(w==IDOK&&app){ui_draw_primary_button(app,(const DRAWITEMSTRUCT *)l,L"确定",CC_ABOUT_SURFACE);return TRUE;}
        break;
    case WM_COMMAND:
        if(LOWORD(w)==IDC_ABOUT_COPY&&HIWORD(w)==BN_CLICKED){
            WCHAR phone[32];
            int i,digits=0,count=GetDlgItemTextW(dialog,IDC_ABOUT_PHONE,phone,CC_COUNT(phone));
            const WCHAR *error=L"电话号码无法读取。";
            for(i=0;i<count;i++)if(phone[i]>=L'0'&&phone[i]<=L'9')phone[digits++]=phone[i];
            phone[digits]=0;
            if(digits)error=clipboard_copy(dialog,phone,"contact");
            SetDlgItemTextW(dialog,IDC_ABOUT_FEEDBACK,error?L"复制失败":L"已复制");
            return TRUE;
        }
        if(LOWORD(w)==IDOK||LOWORD(w)==IDCANCEL){EndDialog(dialog,LOWORD(w));return TRUE;}
        break;
    case WM_CLOSE:
        EndDialog(dialog,IDCANCEL);
        return TRUE;
    case WM_DESTROY:{
        if(images){
            if(images->logo)DestroyIcon(images->logo);
            if(images->copy)DestroyIcon(images->copy);
            if(images->qr)DeleteObject(images->qr);
            SetWindowLongPtrW(dialog,DWLP_USER,0);
        }
        break;
    }
    }
    return FALSE;
}
static void command(App *app, UINT id) {
    if(app->closing)return;
    if(!command_available(app,id))return;
    if(id>=IDC_FIELD_COPY&&id<IDC_FIELD_COPY+CC_COUNT(app->field_copy)){detail_copy_field(app, id-IDC_FIELD_COPY);return;}
    switch(id) {
    case IDM_NEW:edit_card_field(app, 0,0);break;
    case IDM_EDIT:edit_card_field(app, 1,0);break;
    case IDM_DUPLICATE:edit_card_field(app, 2,0);break;
    case IDM_COLLECT:edit_card_field(app, 3,0);break;
    case IDM_DELETE:delete_selected(app);break;
    case IDM_SEARCH:SetFocus(app->search);SendMessageW(app->search,EM_SETSEL,0,-1);break;
    case IDM_SELECTALL:ListView_SetItemState(app->list,-1,LVIS_SELECTED,LVIS_SELECTED);status_update(app);break;
    case IDM_COPYTEXT:copy_text(app);break;
    case IDM_PREVIEW:preview_card(app);break;
    case IDM_PREVIEW_COVER:preview_cover(app);break;
    case IDM_REFRESH:reload(app, 0);break;
    case IDM_IMPORT:case IDM_EXPORT:case IDM_IMPORT_JSON:case IDM_EXPORT_JSON:
    case IDM_BACKUP:case IDM_RESTORE:data_command(app,id);break;
    case IDM_DATADIR:ShellExecuteW(app->window,L"open",app->data,NULL,NULL,SW_SHOWNORMAL);break;
    case IDM_ABOUT:
        AboutImages images={0};
        if(DialogBoxParamW(app->instance,MAKEINTRESOURCEW(IDD_ABOUT),app->window,about_proc,(LPARAM)&images)==-1){
            cc_logf("ERROR ui.about.create win32=%lu",(unsigned long)GetLastError());
            show_error(app,L"无法打开关于窗口。");
        }
        break;
    case IDM_EXIT:PostMessageW(app->window,WM_CLOSE,0,0);break;
    }
}
static BOOL create_controls(App *app) {
    static const UINT ids[]={IDM_NEW,IDM_EDIT,IDM_DELETE,IDM_PREVIEW,IDM_PREVIEW_COVER,IDM_COPYTEXT,IDM_IMPORT_JSON,IDM_EXPORT_JSON,IDM_ABOUT,IDM_EXIT};
    
    static const WCHAR *const labels[]={L"新增",L"编辑",L"删除",L"预览名片",L"预览名片 2",L"复制",L"导入 JSON",L"导出 JSON",L"关于",L"退出"};
    unsigned i;NONCLIENTMETRICSW metrics;HDC dc;
    dc=GetDC(app->window);if(!dc){cc_log("ERROR ui.dc.create");return FALSE;}app->dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(app->window,dc);
    memset(&metrics,0,sizeof(metrics));metrics.cbSize=sizeof(metrics);
    if(!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS,sizeof(metrics),&metrics,0)&&
        GetObjectW(GetStockObject(DEFAULT_GUI_FONT),sizeof(metrics.lfMessageFont),&metrics.lfMessageFont)!=sizeof(metrics.lfMessageFont)){
        cc_log("ERROR ui.font.system_metrics");return FALSE;
    }
    /* Use the system UI font family at each role's DPI-scaled size. */
    metrics.lfMessageFont.lfWidth=0;
    metrics.lfMessageFont.lfHeight=-px(app,CC_FONT_BODY_DIP);
    metrics.lfMessageFont.lfWeight=FW_NORMAL;
    app->font=CreateFontIndirectW(&metrics.lfMessageFont);
    app->hardware_font=CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfHeight=-px(app,CC_FONT_AUX_DIP);
    app->aux_font=CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfHeight=-px(app,CC_FONT_CONTROL_DIP);
    metrics.lfMessageFont.lfWeight=FW_MEDIUM;
    app->table_header_font=CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfHeight=-px(app,CC_FONT_SECTION_DIP);
    metrics.lfMessageFont.lfWeight=FW_BOLD;
    app->section_font=CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfHeight=-px(app,CC_FONT_BODY_DIP);
    app->field_font=CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfHeight=-px(app,CC_FONT_DIALOG_DIP);
    app->dialog_title_font=CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfWeight=FW_NORMAL;
    metrics.lfMessageFont.lfHeight=-px(app,CC_FONT_TITLE_DIP);
    app->title_font=CreateFontIndirectW(&metrics.lfMessageFont);
    if(!app->font||!app->section_font||!app->field_font||!app->aux_font||!app->table_header_font||!app->dialog_title_font||!app->hardware_font||!app->title_font){cc_logf("ERROR ui.font.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    ui_native_theme_load(app);
    app->toolbar=CreateWindowExW(0,TOOLBARCLASSNAMEW,NULL,WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|CCS_NODIVIDER|CCS_NORESIZE|CCS_NOPARENTALIGN|TBSTYLE_FLAT|TBSTYLE_TOOLTIPS|TBSTYLE_LIST|TBSTYLE_WRAPABLE,0,0,0,0,app->window,NULL,app->instance,NULL);
    if(!app->toolbar){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    SendMessageW(app->toolbar,TB_BUTTONSTRUCTSIZE,sizeof(TBBUTTON),0);
    SendMessageW(app->toolbar,WM_SETFONT,(WPARAM)app->font,TRUE);
    if(!ui_toolbar_images(app)){cc_log("ERROR ui.toolbar.images");return FALSE;}
    SendMessageW(app->toolbar,TB_SETINDENT,px(app,CC_LAYOUT_MARGIN_DIP),0);
    SendMessageW(app->toolbar,TB_SETPADDING,0,MAKELONG(px(app, 14),px(app, 10)));
    SendMessageW(app->toolbar,TB_SETBUTTONSIZE,0,MAKELONG(px(app,CC_TOOLBAR_BUTTON_WIDTH_DIP),px(app,CC_TOOLBAR_BUTTON_HEIGHT_DIP)));
    for(i=0;i<CC_COUNT(ids);i++){
        TBBUTTON button={0};TBBUTTONINFOW info={0};
        button.iBitmap=(int)i;
        button.idCommand=ids[i];button.fsState=TBSTATE_ENABLED;button.fsStyle=BTNS_BUTTON;button.iString=(INT_PTR)labels[i];
        if(!SendMessageW(app->toolbar,TB_ADDBUTTONSW,1,(LPARAM)&button))return FALSE;
        info.cbSize=sizeof(info);info.dwMask=TBIF_SIZE;info.cx=(WORD)px(app,ids[i]==IDM_PREVIEW?CC_TOOLBAR_PREVIEW_WIDTH_DIP:
            ids[i]==IDM_PREVIEW_COVER?CC_TOOLBAR_COVER_WIDTH_DIP:
            (ids[i]==IDM_IMPORT_JSON||ids[i]==IDM_EXPORT_JSON)?CC_TOOLBAR_JSON_WIDTH_DIP:CC_TOOLBAR_BUTTON_WIDTH_DIP);
        if(!SendMessageW(app->toolbar,TB_SETBUTTONINFOW,ids[i],(LPARAM)&info))return FALSE;
    }
    app->path_label=CreateWindowExW(0,L"STATIC",L"数据库：",WS_CHILD|WS_VISIBLE|SS_LEFT|SS_CENTERIMAGE|SS_NOPREFIX,0,0,0,0,app->window,NULL,app->instance,NULL);
    if(!app->path_label){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    app->path=CreateWindowExW(0,L"STATIC",L"data/computers.db",WS_CHILD|WS_VISIBLE|SS_LEFT|SS_CENTERIMAGE|SS_NOPREFIX,0,0,0,0,app->window,(HMENU)IDC_PATH,app->instance,NULL);
    if(!app->path){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}

    app->db_status=CreateWindowExW(0,L"STATIC",L"正在连接",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|SS_OWNERDRAW,
        0,0,0,0,app->window,(HMENU)IDC_DB_STATUS,app->instance,NULL);
    if(!app->db_status){cc_log("ERROR ui.database_indicator.create");return FALSE;}
    SendMessageW(app->db_status,WM_SETFONT,(WPARAM)app->aux_font,FALSE);
    app->label=CreateWindowExW(0,L"STATIC",L"搜索：",WS_CHILD|WS_VISIBLE|SS_CENTERIMAGE,0,0,0,0,app->window,NULL,app->instance,NULL);
    if(!app->label){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    app->search=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,0,0,0,0,app->window,(HMENU)IDC_SEARCH,app->instance,NULL);
    if(!app->search){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    SendMessageW(app->search,EM_LIMITTEXT,511,0);

    app->list=CreateWindowExW(0,WC_LISTVIEWW,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_CLIPSIBLINGS|WS_CLIPCHILDREN|LVS_REPORT|LVS_SHAREIMAGELISTS|LVS_OWNERDATA|LVS_SHOWSELALWAYS|LVS_NOSORTHEADER,0,0,0,0,app->window,(HMENU)IDC_LIST,app->instance,NULL);
    if(!app->list){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    ListView_SetExtendedListViewStyle(app->list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP);
    ListView_SetBkColor(app->list,RGB(255,255,255));ListView_SetTextBkColor(app->list,RGB(255,255,255));
    ListView_SetUnicodeFormat(app->list,TRUE);
    {
        /* Windows forces left alignment when inserting column zero. Insert a
           temporary column first, so the number column keeps native centering. */
        LVCOLUMNW c={0};
        c.mask=LVCF_TEXT|LVCF_WIDTH|LVCF_FMT;c.pszText=L"";
        if(ListView_InsertColumn(app->list,0,&c)<0)return FALSE;
        c.pszText=L"编号";c.cx=px(app,44);c.fmt=LVCFMT_CENTER;
        if(ListView_InsertColumn(app->list,1,&c)<0||!ListView_DeleteColumn(app->list,0))return FALSE;
        c.pszText=L"电脑名称";c.cx=px(app,180);c.fmt=LVCFMT_LEFT;
        if(ListView_InsertColumn(app->list,1,&c)<0||!ui_list_header_bind(app))return FALSE;
    }

    app->card_title=CreateWindowExW(0,L"STATIC",L"电脑硬件信息",WS_CHILD|WS_VISIBLE|SS_OWNERDRAW|SS_NOTIFY,0,0,0,0,app->window,(HMENU)IDC_CARD_TITLE,app->instance,NULL);
    if(!app->card_title){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    SendMessageW(app->card_title,WM_SETFONT,(WPARAM)(app->title_font?app->title_font:app->font),TRUE);
    app->hardware_label=CreateWindowExW(0,L"STATIC",L"电脑配置信息",WS_CHILD|WS_VISIBLE|SS_OWNERDRAW,
        0,0,0,0,app->window,(HMENU)IDC_HARDWARE_LABEL,app->instance,NULL);
    if(!app->hardware_label)return FALSE;
    app->details=CreateWindowExW(0,WC_LISTVIEWW,L"硬件信息",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_CLIPSIBLINGS|WS_CLIPCHILDREN|LVS_REPORT|LVS_SHAREIMAGELISTS|LVS_SINGLESEL|LVS_NOCOLUMNHEADER,0,0,0,0,app->window,(HMENU)IDC_DETAILS,app->instance,NULL);
    if(!app->details){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    SendMessageW(app->details,WM_SETFONT,(WPARAM)app->font,FALSE);
    ListView_SetUnicodeFormat(app->details,TRUE);
    ListView_SetExtendedListViewStyle(app->details,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP);
    {LVCOLUMNW c;memset(&c,0,sizeof(c));c.mask=LVCF_TEXT|LVCF_WIDTH;c.pszText=L"硬件";c.cx=px(app,CC_DETAIL_LABEL_WIDTH_DIP);if(ListView_InsertColumn(app->details,0,&c)<0)return FALSE;c.pszText=L"内容";c.cx=px(app, 480);if(ListView_InsertColumn(app->details,1,&c)<0)return FALSE;}
    app->list_images=ImageList_Create(1,px(app, CC_ASSET_ROW_HEIGHT_DIP)-1,ILC_COLOR32,1,0);
    if(app->list_images)ListView_SetImageList(app->list,app->list_images,LVSIL_SMALL);
    app->row_images=ImageList_Create(1,px(app, CC_HARDWARE_ROW_HEIGHT_DIP)-1,ILC_COLOR32,1,0);
    if(app->row_images)ListView_SetImageList(app->details,app->row_images,LVSIL_SMALL);
    for(i=0;i<6;i++){
        app->field_label[i]=CreateWindowExW(0,L"STATIC",cc_labels[i+1],WS_CHILD|WS_CLIPSIBLINGS|SS_CENTER|SS_CENTERIMAGE|SS_NOPREFIX|SS_NOTIFY,0,0,0,0,app->details,NULL,app->instance,NULL);
        if(!app->field_label[i])return FALSE;
        SendMessageW(app->field_label[i],WM_SETFONT,(WPARAM)app->field_font,TRUE);
    }
    for(i=0;i<CC_COUNT(app->field_copy);i++){
        app->field_copy[i]=CreateWindowExW(0,L"BUTTON",L"复制",WS_CHILD|WS_TABSTOP|WS_CLIPSIBLINGS|BS_OWNERDRAW,0,0,0,0,app->window,(HMENU)(INT_PTR)(IDC_FIELD_COPY+i),app->instance,NULL);
        if(!app->field_copy[i])return FALSE;
        SendMessageW(app->field_copy[i],WM_SETFONT,(WPARAM)app->font,TRUE);
    }
    if(!detail_subclass_create(app))return FALSE;
    app->value_label=CreateWindowExW(0,L"STATIC",L"完整内容",WS_CHILD|WS_VISIBLE|SS_NOTIFY|SS_CENTERIMAGE|SS_NOPREFIX|SS_ENDELLIPSIS,0,0,0,0,app->window,NULL,app->instance,NULL);
    if(!app->value_label){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    app->full_value=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_READONLY|ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL,0,0,0,0,app->window,(HMENU)IDC_FULL_VALUE,app->instance,NULL);
    if(!app->full_value){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    app->note_label=CreateWindowExW(0,L"STATIC",L"备注",WS_CHILD|WS_VISIBLE|SS_NOTIFY|SS_CENTERIMAGE|SS_NOPREFIX|SS_ENDELLIPSIS,0,0,0,0,app->window,NULL,app->instance,NULL);
    if(!app->note_label){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    app->notes=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_READONLY|ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL,0,0,0,0,app->window,(HMENU)IDC_NOTES,app->instance,NULL);
    if(!app->notes){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    SendMessageW(app->full_value,EM_LIMITTEXT,CC_MAX_TEXT,0);SendMessageW(app->notes,EM_LIMITTEXT,CC_MAX_TEXT,0);
    {HWND controls[]={app->value_label,app->full_value};
    for(i=0;i<CC_COUNT(controls);i++)SendMessageW(controls[i],WM_SETFONT,(WPARAM)app->font,TRUE);}
    SendMessageW(app->note_label,WM_SETFONT,(WPARAM)app->section_font,TRUE);SendMessageW(app->notes,WM_SETFONT,(WPARAM)app->font,TRUE);
    app->status=CreateWindowExW(0,STATUSCLASSNAMEW,NULL,WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|SBARS_SIZEGRIP,0,0,0,0,app->window,NULL,app->instance,NULL);
    if(!app->status){cc_logf("ERROR ui.control.create win32=%lu",(unsigned long)GetLastError());return FALSE;}
    SendMessageW(app->path_label,WM_SETFONT,(WPARAM)app->aux_font,TRUE);SendMessageW(app->path,WM_SETFONT,(WPARAM)app->aux_font,TRUE);SendMessageW(app->label,WM_SETFONT,(WPARAM)app->font,TRUE);SendMessageW(app->search,WM_SETFONT,(WPARAM)app->font,TRUE);SendMessageW(app->list,WM_SETFONT,(WPARAM)app->font,TRUE);SendMessageW(app->status,WM_SETFONT,(WPARAM)app->aux_font,TRUE);
    if(!ui_refresh(app)||!app->list_images||!app->toolbar||!app->path||!app->label||!app->search||!app->list||!app->status||!app->details||!app->card_title||!app->note_brush||!app->path_label||!app->notes||!app->full_value||!app->value_label||!app->note_label||!app->row_images)return FALSE;
    SendMessageW(ListView_GetHeader(app->list),WM_SETFONT,(WPARAM)app->table_header_font,TRUE);
    SendMessageW(app->hardware_label,WM_SETFONT,(WPARAM)app->section_font,TRUE);
    SendMessageW(app->value_label,WM_SETFONT,(WPARAM)app->section_font,TRUE);
    SendMessageW(app->search,EM_SETCUEBANNER,FALSE,(LPARAM)L"Ctrl + F");
    SendMessageW(app->search,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELONG(px(app, 8),px(app, 8)));
    if(!detail_edit_bind(app))return FALSE;

    app->ready=TRUE;layout(app);SetFocus(app->list);return TRUE;
}
static void begin_close(App *app) {
    WINDOWPLACEMENT wp;int width=0,height=0;if(app->closing)return;
    app->closing=TRUE;KillTimer(app->window,1);memset(&wp,0,sizeof(wp));wp.length=sizeof(wp);
    if(GetWindowPlacement(app->window,&wp)){width=wp.rcNormalPosition.right-wp.rcNormalPosition.left;height=wp.rcNormalPosition.bottom-wp.rcNormalPosition.top;}
    worker_stop(app->worker,width,height,app->dpi);EnableWindow(app->search,FALSE);status_update(app);
    if(worker_stopped(app->worker))DestroyWindow(app->window);
}
static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    App *app=(App *)GetWindowLongPtrW(window,GWLP_USERDATA);
    if(message==WM_NCCREATE){
        app=(App *)((CREATESTRUCTW *)l)->lpCreateParams;if(!app)return FALSE;
        SetLastError(ERROR_SUCCESS);
        if(!SetWindowLongPtrW(window,GWLP_USERDATA,(LONG_PTR)app)&&GetLastError()!=ERROR_SUCCESS)return FALSE;
        app->window=window;
    }
    if(!app)return DefWindowProcW(window,message,w,l);
    if(message==WM_NCDESTROY){SetWindowLongPtrW(window,GWLP_USERDATA,0);return DefWindowProcW(window,message,w,l);}
    switch(message) {
    case WM_DRAWITEM:
        if(w>=IDC_FIELD_COPY&&w<IDC_FIELD_COPY+CC_COUNT(app->field_copy)){ui_draw_field_copy(app,(const DRAWITEMSTRUCT *)l);return TRUE;}
        if(w==IDC_DB_STATUS){ui_draw_database_status(app,(const DRAWITEMSTRUCT *)l);return TRUE;}
        if(w==IDC_HARDWARE_LABEL){ui_draw_hardware_heading(app,(const DRAWITEMSTRUCT *)l);return TRUE;}
        if(w==IDC_CARD_TITLE){card_title_draw(app,(const DRAWITEMSTRUCT *)l);return TRUE;}
        break;
    case WM_CTLCOLORSTATIC:{HDC dc=(HDC)w;HWND control=(HWND)l;BOOL note=control==app->notes,value=control==app->full_value;
        {unsigned field;for(field=0;field<6;field++)if(control==app->field_label[field]){
            RECT bounds={0};
            COLORREF background=app->high_contrast?GetSysColor(COLOR_WINDOW):CC_UI_HARDWARE_LABEL;
            GetClientRect(control,&bounds);
            /* A clipped group still covers the list selection, but suppresses partial glyphs. */
            SetTextColor(dc,bounds.bottom<px(app,CC_FONT_BODY_DIP+5)?background:app->text_color);
            SetBkColor(dc,background);
            return (LRESULT)app->hardware_label_brush;
        }}
        COLORREF text=control==app->card_title?app->title_color:(control==app->label||control==app->hardware_label||control==app->note_label||control==app->value_label)?app->text_color:(note||value?app->text_color:app->muted_color);
        if(app->high_contrast&&!IsWindowEnabled(control))text=GetSysColor(COLOR_GRAYTEXT);
        SetTextColor(dc,text);
        if(control==app->label){
            COLORREF background=ui_search_surface(app);
            SetBkColor(dc,background);
            SetDCBrushColor(dc,background);
            return (LRESULT)GetStockObject(DC_BRUSH);
        }
        if(control==app->path_label||control==app->path||control==app->note_label||control==app->value_label){
            SetBkColor(dc,app->value_color);return (LRESULT)app->value_brush;
        }
        SetBkColor(dc,note?app->note_color:value?app->value_color:app->background_color);
        return (LRESULT)(note?app->note_brush:value?app->value_brush:app->background_brush);}
    case WM_CTLCOLOREDIT:{BOOL note=(HWND)l==app->inplace.input&&app->inplace.field==7;SetTextColor((HDC)w,app->text_color);SetBkColor((HDC)w,note?app->note_color:GetSysColor(COLOR_WINDOW));return (LRESULT)(note?app->note_brush:GetSysColorBrush(COLOR_WINDOW));}
    case WM_DISPLAYCHANGE:
        ui_fit_window(window,window,0,0,FALSE);
        if(app->ready)layout(app);
        return 0;
    case WM_SYSCOLORCHANGE:
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
        if(message==WM_SETTINGCHANGE&&w==SPI_SETWORKAREA)ui_fit_window(window,window,0,0,FALSE);
        if(app->ready){ui_refresh(app);ui_toolbar_images(app);layout(app);}
        break;
    case WM_CREATE:
        app->window=window;
        if(!create_controls(app))return -1;
        app->window_icon=ui_d2d_icon(GetSystemMetrics(SM_CXICON),0,NULL,0);
        app->window_small_icon=ui_d2d_icon(GetSystemMetrics(SM_CXSMICON),0,NULL,0);
        app->monitor_icon=ui_d2d_icon(px(app,18),app->text_color,ui_monitor_glyph,CC_COUNT(ui_monitor_glyph));
        app->search_icon=ui_d2d_search_icon(px(app,22));
        ui_apply_window_icons(app,window);
        return 0;
    case WM_WINDOWPOSCHANGING:{
        WINDOWPOS *position=(WINDOWPOS *)l;
        if(!app->size_move&&!(position->flags&SWP_NOSIZE))position->flags|=SWP_NOCOPYBITS;
        break;
    }
    case WM_ERASEBKGND:{
        RECT client;
        if(app->background_brush&&GetClientRect(window,&client)&&FillRect((HDC)w,&client,app->background_brush)){
            ui_paint_search_band(app,(HDC)w);
            ui_workspace_paint(app,(HDC)w);
            return 1;
        }
        break;
    }
    case WM_ENTERSIZEMOVE:
        app->size_move=TRUE;
        return 0;
    case WM_EXITSIZEMOVE:
        ui_fit_window(window,window,0,0,FALSE);
        app->size_move=FALSE;
        if(app->size_pending){
            app->size_pending=FALSE;
            layout(app);
            RedrawWindow(window,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
        }
        return 0;
    case WM_SIZE:
        if(app->size_move){app->size_pending=TRUE;return 0;}
        if(app->ready&&w!=SIZE_MINIMIZED){
            RECT previous=app->detail_panel,dirty;
            layout(app);
            if(UnionRect(&dirty,&previous,&app->detail_panel))
                RedrawWindow(window,&dirty,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
        }
        return 0;
    case WM_GETMINMAXINFO:{RECT work;MINMAXINFO *m=(MINMAXINFO *)l;if(!ui_monitor_work_area(window,&work))break;m->ptMinTrackSize.x=px(app, 760);m->ptMinTrackSize.y=px(app, 480);if(m->ptMinTrackSize.x>work.right-work.left)m->ptMinTrackSize.x=work.right-work.left;if(m->ptMinTrackSize.y>work.bottom-work.top)m->ptMinTrackSize.y=work.bottom-work.top;return 0;}
    case WM_COMMAND:
        if(LOWORD(w)==IDC_SEARCH&&(HIWORD(w)==EN_SETFOCUS||HIWORD(w)==EN_KILLFOCUS)){
            InvalidateRect(window,&app->search_frame,TRUE);return 0;
        }
        if(HIWORD(w)==EN_CHANGE&&(HWND)l==app->inplace.input){if(app->inplace.field>=3)ui_edit_inset(app, app->inplace.input,4,3);return 0;}
        if(LOWORD(w)==IDC_SEARCH&&HIWORD(w)==EN_CHANGE){KillTimer(window,1);app->query_token=++app->next_token;app->query_pending=TRUE;app->query_valid=FALSE;SetTimer(window,1,CC_SEARCH_DEBOUNCE_MS,NULL);status_update(app);return 0;}
        if((app->toolbar&&(HWND)l==app->toolbar)||
           (LOWORD(w)>=IDM_NEW&&LOWORD(w)<=IDM_PREVIEW_COVER)||
           (LOWORD(w)>=IDC_FIELD_COPY&&LOWORD(w)<IDC_FIELD_COPY+CC_COUNT(app->field_copy))){
            command(app,LOWORD(w));return 0;
        }
        break;
    case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:
        if(message==WM_LBUTTONDOWN&&(PtInRect(&app->search_frame,(POINT){(SHORT)LOWORD(l),(SHORT)HIWORD(l)})||
           PtInRect(&app->search_shortcut,(POINT){(SHORT)LOWORD(l),(SHORT)HIWORD(l)}))){
            SetFocus(app->search);
            return 0;
        }
        SetFocus(window);if(app->inplace.input)inplace_post_finish(app);else detail_clear_selection(app);return 0;
    case WM_CC_INLINE_FINISH:
        if(app->inplace.input&&app->inplace.session==(unsigned)w&&!app->inplace.saving&&!app->inplace.composing&&GetFocus()!=app->inplace.input)inplace_save(app);return 0;
    case WM_CC_WORK:work_results(app);return 0;
    case WM_TIMER:
        if(w==1){KillTimer(window,1);reload(app, 0);}
        if(w==2){work_results(app);if(app->closing&&worker_stopped(app->worker))DestroyWindow(window);}
        if(w==CC_FIELD_COPY_TIMER){KillTimer(window,CC_FIELD_COPY_TIMER);ui_set_copied_field(app,0);}
        if(w==CC_FEEDBACK_TIMER&&GetTickCount()-app->feedback_at>=CC_FEEDBACK_MS){
            KillTimer(window,CC_FEEDBACK_TIMER);app->feedback[0]=0;status_update(app);
        }
        return 0;
    case WM_CC_STATUS:app->status_pending=FALSE;if(!app->closing)detail_refresh(app);status_update(app);return 0;
    case WM_INITMENUPOPUP:if(!HIWORD(l))menu_update(app,(HMENU)w);break;
    case WM_NOTIFY:
        if(((NMHDR *)l)->hwndFrom==app->list&&((NMHDR *)l)->code==NM_CUSTOMDRAW)
            return ui_list_custom_draw(app,(const NMLVCUSTOMDRAW *)l);
        if(((NMHDR *)l)->hwndFrom==app->toolbar&&((NMHDR *)l)->code==NM_CUSTOMDRAW)
            return ui_toolbar_custom_draw(app,(NMTBCUSTOMDRAW *)l);
        if(((NMHDR *)l)->hwndFrom==app->details){
            if(((NMHDR *)l)->code==NM_CUSTOMDRAW)return detail_custom_draw(app,(const NMLVCUSTOMDRAW *)l);
            if(app->inplace.input&&((NMHDR *)l)->code==LVN_ITEMCHANGING&&!app->detail_rebuilding)return TRUE;
            if(((NMHDR *)l)->code==NM_CLICK&&((NMITEMACTIVATE *)l)->iItem<0){SetFocus(window);if(app->inplace.input)inplace_post_finish(app);else detail_clear_selection(app);return 0;}
            if(((NMHDR *)l)->code==NM_DBLCLK){int row=((NMITEMACTIVATE *)l)->iItem;if(detail_field(app, row)>=0)inplace_begin(app, detail_field(app, row)+1,FALSE);return 0;}
            if(((NMHDR *)l)->code==NM_RETURN){int row=ListView_GetNextItem(app->details,-1,LVNI_SELECTED);if(detail_field(app, row)>=0)inplace_begin(app, detail_field(app, row)+1,FALSE);return 0;}
            if(((NMHDR *)l)->code==LVN_ITEMCHANGED){NMLISTVIEW *change=(NMLISTVIEW *)l;if(!app->detail_rebuilding&&(change->uChanged&LVIF_STATE)&&((change->uNewState^change->uOldState)&LVIS_SELECTED)){detail_value_refresh(app);if(app->ready)layout(app);}return 0;}
        }

        if(((NMHDR *)l)->hwndFrom==app->list) {
            NMHDR *h=(NMHDR *)l;
            switch(h->code) {
            case LVN_GETDISPINFOW:{NMLVDISPINFOW *d=(NMLVDISPINFOW *)l;
                if((d->item.mask&LVIF_TEXT)&&d->item.iItem>=0&&(size_t)d->item.iItem<app->rows.count){
                    if(d->item.iSubItem==0){WCHAR num[32];wsprintfW(num,L"%02u",(unsigned)d->item.iItem+1);lstrcpynW(d->item.pszText,num,d->item.cchTextMax);}
                    else if(d->item.iSubItem==1){WCHAR *p=d->item.pszText;int i;lstrcpynW(p,app->rows.items[d->item.iItem].v[0],d->item.cchTextMax);for(i=0;p[i];i++)if(p[i]==L'\r'||p[i]==L'\n'||p[i]==L'\t')p[i]=L' ';}
                }return 0;}
            case LVN_ITEMCHANGED:case LVN_ODSTATECHANGED:if(!app->applying_rows&&!app->status_pending){app->status_pending=TRUE;PostMessageW(window,WM_CC_STATUS,0,0);}return 0;
            case NM_RCLICK:{POINT p=((NMITEMACTIVATE *)l)->ptAction;ClientToScreen(app->list,&p);list_context_menu(app, p,TRUE);return TRUE;}
            case NM_DBLCLK:case NM_RETURN:command(app, IDM_EDIT);return 0;
            }
        }break;
    case WM_CONTEXTMENU:
        if((HWND)w==app->list||(HWND)w==app->card_title){
            POINT p={(short)LOWORD(l),(short)HIWORD(l)};BOOL pointer=p.x!=-1||p.y!=-1;
            list_context_menu(app, p,pointer&&(HWND)w==app->list);return 0;
        }break;
    case WM_CLOSE:if(inplace_close_request(app))begin_close(app);return 0;
    case WM_DESTROY:card_clear(&app->inplace.card);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(window,message,w,l);
}
#include "layoutcheck.inc"
#include "perfcheck.inc"
static int launch(int check_only) {
    WCHAR path[CC_PATH],err[CC_ERROR];WNDCLASSEXW wc;INITCOMMONCONTROLSEX ic;MSG msg;HACCEL accel;int width=0,height=0,check_result=0;DWORD start=GetTickCount();HDC dc;BOOL message_result;
    App state;App *app=&state;memset(app,0,sizeof(*app));
    app->instance=GetModuleHandleW(NULL);app->dpi=96;app->lock=INVALID_HANDLE_VALUE;
    if(!cc_exe_dir(app->dir)||!cc_join(app->data,app->dir,L"data")){MessageBoxW(NULL,L"程序目录路径过长。",CC_TITLE,MB_ICONERROR);return 1;}
    if(!CreateDirectoryW(app->data,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS){cc_syserror(err,L"程序目录不可写，请将便携文件夹放在有写入权限的位置。");MessageBoxW(NULL,err,CC_TITLE,MB_OK|MB_ICONERROR);return 1;}
    {DWORD attributes=GetFileAttributesW(app->data);
    if(attributes==INVALID_FILE_ATTRIBUTES||!(attributes&FILE_ATTRIBUTE_DIRECTORY)||(attributes&FILE_ATTRIBUTE_REPARSE_POINT)){
        MessageBoxW(NULL,L"data 必须为便携目录下的普通文件夹，不能是链接或重定向目录。",CC_TITLE,MB_OK|MB_ICONERROR);return 1;}}
    cc_join(path,app->data,L".instance.lock");app->lock=CreateFileW(path,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_ALWAYS,FILE_ATTRIBUTE_HIDDEN,NULL);
    if(app->lock==INVALID_HANDLE_VALUE){MessageBoxW(NULL,L"当前便携目录已在运行，或没有写入权限。",CC_TITLE,MB_OK|MB_ICONINFORMATION);return 1;}
    if(!cc_log_init(app->data)){MessageBoxW(NULL,L"无法创建运行日志，请检查便携目录写入权限。",CC_TITLE,MB_OK|MB_ICONERROR);CloseHandle(app->lock);return 1;}
    cc_log("INFO application.start version=" CC_VERSION_TEXT " arch=x64");
    cc_join(app->database,app->data,L"computers.db");app->sort=CC_FIELDS;
    dc=GetDC(NULL);app->dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(NULL,dc);width=px(app, 1180);height=px(app, 780);
    ic.dwSize=sizeof(ic);ic.dwICC=ICC_LISTVIEW_CLASSES|ICC_BAR_CLASSES;if(!InitCommonControlsEx(&ic)){cc_log("FATAL application.controls.init");cc_syserror(err,L"无法初始化系统公共控件。");MessageBoxW(NULL,err,CC_TITLE,MB_OK|MB_ICONERROR);CloseHandle(app->lock);cc_log_close();return 1;}
    memset(&wc,0,sizeof(wc));wc.cbSize=sizeof(wc);wc.lpfnWndProc=window_proc;wc.hInstance=app->instance;wc.hCursor=LoadCursorW(NULL,IDC_ARROW);wc.hIcon=LoadIconW(app->instance,MAKEINTRESOURCEW(IDI_COMPUTER));wc.hIconSm=(HICON)LoadImageW(app->instance,MAKEINTRESOURCEW(IDI_COMPUTER),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);wc.hbrBackground=GetSysColorBrush(COLOR_BTNFACE);wc.lpszClassName=L"ComputerCardPortableWindow";
    if(!RegisterClassExW(&wc)||!CreateWindowExW(0,wc.lpszClassName,CC_TITLE L" — x64 便携版",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,width,height,NULL,NULL,app->instance,app)){cc_log("FATAL application.window.create");cc_syserror(err,L"无法创建主窗口。");show_error(app, err);ui_cleanup(app);CloseHandle(app->lock);cc_log_close();return 1;}
    ui_fit_window(app->window,app->window,width,height,TRUE);
    app->worker=worker_start(app->window,app->database,app->data,err);if(!app->worker){show_error(app, err);DestroyWindow(app->window);ui_cleanup(app);CloseHandle(app->lock);cc_log_close();return 1;}SetTimer(app->window,2,100,NULL);
    accel=LoadAcceleratorsW(app->instance,MAKEINTRESOURCEW(IDR_ACCEL));if(!check_only||check_only==2){ShowWindow(app->window,SW_SHOWNORMAL);UpdateWindow(app->window);}
    cc_logf("INFO application.ready elapsed_ms=%lu",(unsigned long)(GetTickCount()-start));
#ifdef CC_DIAGNOSTICS
    if(check_only){
        DWORD timeout=GetTickCount();
        while((!app->db_ready||app->query_pending)&&!worker_stopped(app->worker)&&GetTickCount()-timeout<15000){
            MsgWaitForMultipleObjects(0,NULL,FALSE,100,QS_ALLINPUT);
            while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){if(msg.message==WM_QUIT)break;TranslateMessage(&msg);DispatchMessageW(&msg);}
        }
        if(!app->db_ready||app->query_pending)check_result=1;
        else if(check_only==2)check_result=layout_selftest(app);
        else if(check_only==3)check_result=performance_selftest(app);
        cc_logf("TEST portable.startup rows=%llu schema=%d cwd_independent=1 result=%d",(unsigned long long)app->rows.count,CC_SCHEMA,check_result);begin_close(app);
    }
#endif
    while((message_result=GetMessageW(&msg,NULL,0,0))!=0) {
        if(message_result==-1){cc_logf("FATAL application.message_loop win32=%lu",(unsigned long)GetLastError());check_result=1;begin_close(app);DestroyWindow(app->window);break;}
        if(inplace_message(app, &msg))continue;
        if(msg.message==WM_KEYDOWN&&GetFocus()==app->list) {
            if(msg.wParam==VK_RETURN){command(app, IDM_EDIT);continue;}
            if(msg.wParam==VK_DELETE){command(app, IDM_DELETE);continue;}
            if(GetKeyState(VK_CONTROL)<0&&msg.wParam=='A'){command(app, IDM_SELECTALL);continue;}
            if(GetKeyState(VK_CONTROL)<0&&msg.wParam=='C'){command(app, IDM_COPYTEXT);continue;}
        }
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){SetWindowTextW(app->search,L"");SetFocus(app->list);continue;}
        if(!TranslateAcceleratorW(app->window,accel,&msg)&&!IsDialogMessageW(app->window,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
    ui_cleanup(app);cardlist_clear(&app->rows);worker_destroy(app->worker);CloseHandle(app->lock);cc_logf("INFO application.shutdown clean=%d",check_result==0);cc_log_close();return check_result;
}
#ifdef CC_DIAGNOSTICS
static int seed_samples(const WCHAR *source, const WCHAR *directory) {
    WCHAR root[CC_PATH],data[CC_PATH],path[CC_PATH],err[CC_ERROR]={0};Store store={0};size_t count=0;int result=1;DWORD n;
    n=GetFullPathNameW(directory,CC_PATH,root,NULL);if(!n||n>=CC_PATH)return 2;
    if(!CreateDirectoryW(root,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return 2;
    if(!cc_join(data,root,L"data")||(!CreateDirectoryW(data,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS))return 2;
    if(!cc_join(path,data,L"computers.db"))return 2;
    /* Only seed a new package. Never replace an existing user's database. */
    {HANDLE h=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(h==INVALID_HANDLE_VALUE)return 3;CloseHandle(h);}
    if(!cc_log_init(data))return 2;
    cc_log("TEST sample.package.create.start");
    if(store_open(&store,path,err)&&csv_import(&store,source,&count,err)) {
        CardList cards={0};sqlite3_int64 *ids=NULL;size_t i;
        if(store_query(&store,L"",0,FALSE,&cards,err)) {
            ids=cc_alloc(cards.count*sizeof(*ids));
            if(ids){for(i=0;i<cards.count;i++)ids[i]=cards.items[i].id;result=store_computer_order(&store,ids,cards.count,err)?0:1;cc_free(ids);}else cc_error(err,L"内存不足。");
        }
        cardlist_clear(&cards);
    }
    if(result){char *message=cc_utf8(err);cc_logf("ERROR sample.package.create result=%d detail=%s",result,message?message:"");cc_free(message);}
    cc_logf("TEST sample.package.create.complete result=%d rows=%llu",result,(unsigned long long)count);store_close(&store);cc_log_close();return result;
}
#endif
static void app_entry(void) {
    int result;
#ifdef CC_DIAGNOSTICS
    int argc=0;WCHAR **argv=CommandLineToArgvW(GetCommandLineW(),&argc);
#endif
    {int rc=sqlite3_config(SQLITE_CONFIG_MULTITHREAD);if(rc!=SQLITE_OK){MessageBoxW(NULL,L"SQLite 多线程配置失败。",CC_TITLE,MB_OK|MB_ICONERROR);ExitProcess(2);}}
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOOPENFILEERRORBOX);
#ifdef CC_DIAGNOSTICS
    if((argc==3||argc==4)&&lstrcmpW(argv[1],L"--self-test")==0)result=cc_selftest(argv[2],argc==4?argv[3]:NULL);
    else if(argc==3&&lstrcmpW(argv[1],L"--log-test")==0)result=cc_log_selftest(argv[2]);
    else if(argc==4&&lstrcmpW(argv[1],L"--seed-samples")==0)result=seed_samples(argv[2],argv[3]);
    else if(argc==4&&lstrcmpW(argv[1],L"--worker-test")==0)result=worker_selftest(argv[2],argv[3]);
    else if(argc==2&&lstrcmpW(argv[1],L"--portable-check")==0)result=launch(1);
    else if(argc==2&&lstrcmpW(argv[1],L"--layout-check")==0)result=launch(2);
    else if(argc==2&&lstrcmpW(argv[1],L"--performance-check")==0)result=launch(3);
    else if(argc==3&&lstrcmpW(argv[1],L"--collect")==0) {
        Hardware hw;CardList list={0};WCHAR err[CC_ERROR],folder[CC_PATH],*end;DWORD length;BOOL logged=FALSE;memset(&hw,0,sizeof(hw));
        length=GetFullPathNameW(argv[2],CC_PATH,folder,&end);if(length&&length<CC_PATH&&end){*end=0;logged=cc_log_init(folder);}
        if(!logged)result=2;else{cc_log("TEST hardware.collect.start");hardware_collect(&hw);cardlist_push(&list,&hw.card);result=csv_export(&list,argv[2],err)?0:1;cc_logf("TEST hardware.collect.complete result=%d found=%u",result,hw.found);cardlist_clear(&list);cc_log_close();}
    } else result=launch(FALSE);
    if(argv)LocalFree(argv);
#else
    result=launch(0);
#endif
    ExitProcess((UINT)result);
}


/* Initialize the MSVC stack cookie before entering any protected function. */
void __cdecl __security_init_cookie(void);
__declspec(safebuffers) void WINAPI AppEntry(void) { __security_init_cookie();app_entry(); }
