#define CC_LIST_CELL_PAD_DIP 10

static LRESULT CALLBACK ui_list_header_proc(HWND header,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR context) {
    LRESULT result=DefSubclassProc(header,message,w,l);
    if(message==WM_NCDESTROY)RemoveWindowSubclass(header,ui_list_header_proc,id);
    if(message==HDM_LAYOUT&&result){
        App *app=(App *)context;
        HDLAYOUT *layout=(HDLAYOUT *)l;
        int requested=px(app,CC_ASSET_HEADER_HEIGHT_DIP);
        if(layout->pwpos->cy<requested){
            layout->prc->top+=requested-layout->pwpos->cy;
            layout->pwpos->cy=requested;
        }
    }
    return result;
}

static LRESULT CALLBACK ui_list_frame_proc(HWND list,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR context) {
    App *app=(App *)context;
    if(message==WM_NCDESTROY)RemoveWindowSubclass(list,ui_list_frame_proc,id);
    if(message==WM_NOTIFY){
        NMCUSTOMDRAW *draw=(NMCUSTOMDRAW *)l;
        if(draw->hdr.code==NM_CUSTOMDRAW&&draw->hdr.hwndFrom==ListView_GetHeader(list)){
            if(draw->dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
            if(draw->dwDrawStage==CDDS_ITEMPREPAINT){
                RECT cell=draw->rc,rule=cell;
                HDC dc=draw->hdc;
                BOOL number=draw->dwItemSpec==0;
                COLORREF fill=app->high_contrast?GetSysColor(COLOR_BTNFACE):
                    ((draw->uItemState&(CDIS_HOT|CDIS_SELECTED))?CC_UI_HOVER:CC_UI_CANVAS);
                HGDIOBJ font=SelectObject(dc,app->table_header_font);
                ui_fill(dc,&cell,fill);
                rule.top=rule.bottom-1;
                ui_fill(dc,&rule,app->high_contrast?GetSysColor(COLOR_WINDOWTEXT):CC_UI_FRAME);
                if(!number){cell.left+=px(app,CC_LIST_CELL_PAD_DIP);cell.right-=px(app,CC_LIST_CELL_PAD_DIP);}
                SetBkMode(dc,TRANSPARENT);
                SetTextColor(dc,app->muted_color);
                DrawTextW(dc,number?L"编号":L"电脑名称",-1,&cell,
                    DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS|(number?DT_CENTER:DT_LEFT));
                SelectObject(dc,font);
                return CDRF_SKIPDEFAULT;
            }
        }
    }
    {
        LRESULT result=DefSubclassProc(list,message,w,l);
        if((message==WM_SETFOCUS||message==WM_KILLFOCUS||message==WM_UPDATEUISTATE)&&!app->high_contrast)
            InvalidateRect(list,NULL,FALSE);
        return result;
    }
}

static BOOL ui_list_header_bind(App *app) {
    HWND header=ListView_GetHeader(app->list);
    return SetWindowSubclass(header,ui_list_header_proc,1,(DWORD_PTR)app)&&
        SetWindowSubclass(app->list,ui_list_frame_proc,1,(DWORD_PTR)app);
}

/* The native report header identifies both columns. */
static void ui_list_columns_fit(App *app) {
    RECT client;
    int number,name_width;
    WCHAR largest[32];
    wsprintfW(largest,L"%02u",(unsigned)app->rows.count);
    number=max(px(app,44),ListView_GetStringWidth(app->list,largest)+px(app,16));
    GetClientRect(app->list,&client);
    name_width=max(1,client.right-number);
    if(ListView_GetColumnWidth(app->list,0)!=number)ListView_SetColumnWidth(app->list,0,number);
    if(ListView_GetColumnWidth(app->list,1)!=name_width)ListView_SetColumnWidth(app->list,1,name_width);
}

/* Keep selection, navigation and accessible names in the native list. */
static BOOL ui_list_draw_row(App *app,const NMLVCUSTOMDRAW *draw,int index) {
    RECT row,num,name,client,rule;
    WCHAR number[32],label[512];
    unsigned i;
    HDC dc=draw->nmcd.hdc;
    HGDIOBJ previous;
    UINT state=ListView_GetItemState(app->list,index,LVIS_SELECTED|LVIS_FOCUSED);
    BOOL selected=(state&LVIS_SELECTED)!=0,active=GetFocus()==app->list;
    if(!ListView_GetItemRect(app->list,index,&row,LVIR_BOUNDS)||!GetClientRect(app->list,&client))return FALSE;
    row.left=client.left;
    row.right=client.right;
    ui_fill(dc,&row,selected?CC_UI_SELECTED:CC_UI_SURFACE);
    rule=row;rule.top=rule.bottom-1;
    ui_fill(dc,&rule,CC_UI_FRAME);
    if(selected){
        RECT marker=row;
        marker.right=min(row.right,marker.left+max(1,px(app,active?3:2)));
        marker.bottom=rule.top;
        ui_fill(dc,&marker,active?CC_UI_ACCENT:CC_UI_BRAND);
    }
    num=row;
    num.right=min(row.right,row.left+ListView_GetColumnWidth(app->list,0));
    name=row;
    name.left=num.right+px(app,CC_LIST_CELL_PAD_DIP);
    name.right-=px(app,CC_LIST_CELL_PAD_DIP);
    wsprintfW(number,L"%02u",(unsigned)index+1);
    lstrcpynW(label,app->rows.items[index].v[0],CC_COUNT(label));
    for(i=0;label[i];i++)if(label[i]==L'\r'||label[i]==L'\n'||label[i]==L'\t')label[i]=L' ';
    previous=SelectObject(dc,app->font);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,selected&&active?CC_UI_ACCENT:app->muted_color);
    DrawTextW(dc,number,-1,&num,DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    SetTextColor(dc,app->text_color);
    DrawTextW(dc,label,-1,&name,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
    SelectObject(dc,previous);
    if(active&&(state&LVIS_FOCUSED)&&!(SendMessageW(app->list,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)){
        HBRUSH brush=(HBRUSH)GetStockObject(DC_BRUSH);
        COLORREF old_color=SetDCBrushColor(dc,CC_UI_ACCENT);
        InflateRect(&row,-px(app,4),-1);
        FrameRect(dc,&row,brush);
        SetDCBrushColor(dc,old_color);
    }
    return TRUE;
}

static LRESULT ui_list_custom_draw(App *app,const NMLVCUSTOMDRAW *draw) {
    if(app->high_contrast)return CDRF_DODEFAULT;
    if(draw->nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
    if(draw->nmcd.dwDrawStage==CDDS_ITEMPREPAINT){
        int index=(int)draw->nmcd.dwItemSpec;
        if(index>=0&&(size_t)index<app->rows.count&&ui_list_draw_row(app,draw,index))return CDRF_SKIPDEFAULT;
    }
    return CDRF_DODEFAULT;
}
