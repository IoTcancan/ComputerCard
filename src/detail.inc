/* Native ListView rows, grouped labels and standard buttons. No owner-drawn table. */
static int detail_field(App *app, int row) {
    return row>=0&&row<ListView_GetItemCount(app->details)&&row<(int)CC_COUNT(app->detail_fields)?app->detail_fields[row]:-1;
}
static WCHAR *detail_row_value(App *app, int row) {
    WCHAR *value=cc_alloc((CC_MAX_TEXT+1)*sizeof(WCHAR));
    if(value)ListView_GetItemText(app->details,row,1,value,CC_MAX_TEXT+1);
    return value;
}
/* Draw both kinds of horizontal rule inside the ListView's repaint cycle. */
static BOOL detail_divider_rect(App *app,HWND table,int index,const RECT *client,BOOL group,RECT *line) {
    if(!ListView_GetSubItemRect(table,index,1,LVIR_BOUNDS,line)||
       line->bottom<=0||line->bottom>client->bottom)return FALSE;
    line->top=line->bottom-1;
    if(group){line->left=0;line->right=client->right;}
    else{line->left+=px(app,4);line->right=min(line->right,client->right)-px(app,4);}
    return line->right>line->left;
}
static LRESULT detail_table_draw(App *app,const NMLVCUSTOMDRAW *draw,const int *start,const int *count) {
    HWND table=draw->nmcd.hdr.hwndFrom;
    const COLORREF group_color=GetSysColor(app->high_contrast?COLOR_WINDOWTEXT:COLOR_3DSHADOW);
    const COLORREF value_color=app->high_contrast?group_color:CC_UI_HARDWARE_DIVIDER;
    int row,last,field=0;
    RECT client,line;
    if(draw->nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYPOSTPAINT;
    if(draw->nmcd.dwDrawStage!=CDDS_POSTPAINT||!GetClientRect(table,&client))return CDRF_DODEFAULT;
    last=ListView_GetItemCount(table)-1;
    for(row=ListView_GetTopIndex(table);row<last;row++){
        BOOL group;
        while(field<5&&row>=start[field]+count[field])field++;
        group=row+1==start[field]+count[field];
        if(!ListView_GetSubItemRect(table,row,1,LVIR_BOUNDS,&line)||line.top>=client.bottom)break;
        if(detail_divider_rect(app,table,row,&client,group,&line)){
            COLORREF previous=SetDCBrushColor(draw->nmcd.hdc,group?group_color:value_color);
            FillRect(draw->nmcd.hdc,&line,(HBRUSH)GetStockObject(DC_BRUSH));
            SetDCBrushColor(draw->nmcd.hdc,previous);
        }
    }
    return CDRF_DODEFAULT;
}
static LRESULT detail_custom_draw(App *app,const NMLVCUSTOMDRAW *draw) {
    if(app->detail_rebuilding)return CDRF_DODEFAULT;
    return detail_table_draw(app,draw,app->field_start,app->field_count);
}
static void detail_table_labels(HWND table,const RECT *client,const HWND *controls,
    const int *start,const int *count,int label_width) {
    UiPosition labels[6];
    const UINT hide=SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_HIDEWINDOW;
    int i,rows=ListView_GetItemCount(table);
    for(i=0;i<6;i++){
        RECT first,last;
        HWND label=controls[i];
        int next=start[i]+count[i];
        labels[i]=(UiPosition){label,0,0,0,0,hide};
        if(count[i]>0&&
           ListView_GetItemRect(table,start[i],&first,LVIR_BOUNDS)&&
           ListView_GetItemRect(table,next-1,&last,LVIR_BOUNDS)){
            int top=max(0,first.top),bottom=min(client->bottom,last.bottom);
            /* Leave a pixel for a visible group divider. The last label covers its entire column. */
            if(next<rows&&last.bottom<=client->bottom)bottom--;
            if(bottom>top)
                labels[i]=(UiPosition){label,0,top,label_width,bottom-top,SWP_SHOWWINDOW};
        }
    }
    ui_place_controls(table,labels,CC_COUNT(labels));
}
static void detail_separators_sync(App *app) {
    RECT client;
    POINT origin={0,0};
    UiPosition buttons[CC_COUNT(app->field_copy)];
    const UINT hide=SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_HIDEWINDOW;
    int i,count,value_right,button_left,button_width;
    if(!app->details||app->detail_rebuilding)return;
    if(!GetClientRect(app->details,&client))return;
    value_right=ListView_GetColumnWidth(app->details,0)+ListView_GetColumnWidth(app->details,1);
    button_width=px(app,CC_DETAIL_COPY_WIDTH_DIP);
    button_left=client.right-px(app,CC_DETAIL_COPY_RIGHT_DIP)-button_width;
    MapWindowPoints(app->details,app->window,&origin,1);
    count=ListView_GetItemCount(app->details);
    detail_table_labels(app->details,&client,app->field_label,app->field_start,app->field_count,px(app,CC_DETAIL_LABEL_WIDTH_DIP));
    for(i=0;i<(int)CC_COUNT(app->field_copy);i++){
        RECT row;
        HWND button=app->field_copy[i];
        buttons[i]=(UiPosition){button,0,0,0,0,hide};
        if(i<count&&button_left>=value_right+px(app,CC_DETAIL_COPY_GAP_DIP)&&ListView_GetItemRect(app->details,i,&row,LVIR_BOUNDS)){
            int height=min(px(app,CC_DETAIL_COPY_HEIGHT_DIP),row.bottom-row.top);
            int top=row.top+(row.bottom-row.top-height)/2;
            if(top>=0&&top+height<=client.bottom)
                buttons[i]=(UiPosition){button,origin.x+button_left,origin.y+top,button_width,height,SWP_SHOWWINDOW};
        }
    }
    ui_place_controls(app->window,buttons,CC_COUNT(buttons));
}
static LRESULT CALLBACK detail_native_proc(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR context) {
    App *app=app_from_window(window);LRESULT result;(void)context;
    if(message==WM_NCDESTROY){RemoveWindowSubclass(window,detail_native_proc,id);return DefSubclassProc(window,message,w,l);}
    if(message==WM_CTLCOLORSTATIC)return SendMessageW(app->window,message,w,l);
    if(app->inplace.input){
        if(message==WM_LBUTTONDOWN||message==WM_LBUTTONDBLCLK||message==WM_RBUTTONDOWN){
            SetFocus(app->window);PostMessageW(app->window,WM_CC_INLINE_FINISH,app->inplace.session,0);return 0;
        }
        if(message==WM_MOUSEWHEEL||message==WM_VSCROLL||message==WM_HSCROLL||message==WM_KEYDOWN)return 0;
    }
    result=DefSubclassProc(window,message,w,l);
    switch(message){
    case WM_SIZE:case WM_VSCROLL:case WM_HSCROLL:case WM_MOUSEWHEEL:case WM_KEYDOWN:
    case LVM_SCROLL:case LVM_ENSUREVISIBLE:case LVM_SETITEMSTATE:
    case LVM_DELETEALLITEMS:case LVM_INSERTITEMW:case WM_THEMECHANGED:
        if(!app->laying_out)detail_separators_sync(app);break;
    }
    return result;
}
static BOOL detail_subclass_create(App *app) {
    if(!SetWindowSubclass(app->details,detail_native_proc,1,0)){cc_log("ERROR ui.detail.subclass.create");return FALSE;}
    return TRUE;
}
static int detail_value_width(App *app,int client_width) {
    return max(1,client_width-px(app,CC_DETAIL_LABEL_WIDTH_DIP)-px(app,CC_DETAIL_COPY_WIDTH_DIP)
        -px(app,CC_DETAIL_COPY_GAP_DIP)-px(app,CC_DETAIL_COPY_RIGHT_DIP));
}
static BOOL detail_needs_full_value(App *app, int width) {
    if(first_selected(app)<0||ListView_GetSelectedCount(app->list)!=1)return TRUE;
    /* The expanded panel can make the hardware list acquire a scrollbar. */
    return app->detail_selected_width>detail_value_width(app,width-GetSystemMetrics(SM_CXVSCROLL))-px(app,16);
}
static void detail_value_refresh(App *app) {
    int row=ListView_GetNextItem(app->details,-1,LVNI_SELECTED),field=detail_field(app,row);
    WCHAR *value=field>=0?detail_row_value(app,row):NULL;
    app->detail_selected_width=value&&*value?ListView_GetStringWidth(app->details,value):0;
    SetWindowTextW(app->value_label,field>=0?cc_labels[field+1]:L"完整内容");
    cc_set_edit_text(app->full_value,value?value:L"");
    cc_free(value);
}
static void detail_layout(App *app) {
    RECT client;
    int label=px(app,CC_DETAIL_LABEL_WIDTH_DIP),width;
    if(!GetClientRect(app->details,&client))return;
    width=detail_value_width(app,client.right);
    if(ListView_GetColumnWidth(app->details,0)!=label)ListView_SetColumnWidth(app->details,0,label);
    if(ListView_GetColumnWidth(app->details,1)!=width)ListView_SetColumnWidth(app->details,1,width);
    detail_separators_sync(app);
}
/* Split only explicit line breaks. Spaces within a hardware model are preserved. */
static BOOL detail_table_insert(HWND table,const WCHAR *text,int limit,int *count,int *fields,int field) {
    const WCHAR *cursor=text?text:L"";
    *count=0;
    do{
        const WCHAR *start=cursor,*end;WCHAR *value;LVITEMW item;int index;
        while(*cursor&&*cursor!=L'\r'&&*cursor!=L'\n')cursor++;
        end=cursor;if(*cursor==L'\r')cursor++;if(*cursor==L'\n')cursor++;
        while(start<end&&(*start==L' '||*start==L'\t'))start++;
        while(end>start&&(end[-1]==L' '||end[-1]==L'\t'))end--;
        if(start==end&&(*cursor||*count))continue;
        value=cc_alloc(((size_t)(end-start)+1)*sizeof(WCHAR));if(!value)return FALSE;
        memcpy(value,start,(size_t)(end-start)*sizeof(WCHAR));
        memset(&item,0,sizeof(item));item.mask=LVIF_TEXT;item.iItem=ListView_GetItemCount(table);item.pszText=L"";
        index=ListView_InsertItem(table,&item);
        item.iSubItem=1;item.pszText=value;
        if(index<0||!SendMessageW(table,LVM_SETITEMTEXTW,(WPARAM)index,(LPARAM)&item)){cc_free(value);return FALSE;}
        if(fields)fields[index]=field;
        ++*count;cc_free(value);
    }while(*cursor&&*count<limit);
    return TRUE;
}
static BOOL detail_insert_values(App *app,unsigned field,const WCHAR *text) {
    app->field_start[field]=ListView_GetItemCount(app->details);
    return detail_table_insert(app->details,text,field<2?1:6,&app->field_count[field],app->detail_fields,(int)field);
}
static WCHAR *detail_numbered_notes(const WCHAR *text) {
    const WCHAR *start=text?text:L"";
    WCHAR *numbered=cc_alloc(((size_t)lstrlenW(start)*9+1)*sizeof(*numbered));
    WCHAR *out=numbered;
    unsigned number=1;
    if(!numbered)return NULL;
    while(*start){
        const WCHAR *end=start;
        BOOL nonblank=FALSE;
        while(*end&&*end!=L'\r'&&*end!=L'\n'){
            if(*end!=L' '&&*end!=L'\t'&&*end!=0x3000)nonblank=TRUE;
            end++;
        }
        if(nonblank)out+=wsprintfW(out,L"%u. ",number++);
        memcpy(out,start,(size_t)(end-start)*sizeof(*out));
        out+=end-start;
        if(!*end)break;
        start=end+1;
        if(*end==L'\r'&&*start==L'\n')start++;
        *out++=L'\r';
        *out++=L'\n';
    }
    *out=0;
    return numbered;
}

static BOOL detail_set_numbered_notes(HWND notes,const WCHAR *text) {
    WCHAR *numbered=detail_numbered_notes(text);
    BOOL loaded=numbered&&SetWindowTextW(notes,numbered)&&GetWindowTextLengthW(notes)==lstrlenW(numbered);
    cc_free(numbered);
    return loaded;
}

static void detail_refresh(App *app) {
    int index=first_selected(app);unsigned i;BOOL valid=index>=0&&ListView_GetSelectedCount(app->list)==1;
    if(app->copied_field_button){KillTimer(app->window,CC_FIELD_COPY_TIMER);ui_set_copied_field(app,0);}
    app->detail_rebuilding=TRUE;SendMessageW(app->details,WM_SETREDRAW,FALSE,0);ListView_DeleteAllItems(app->details);
    memset(app->field_count,0,sizeof(app->field_count));
    {
        sqlite3_int64 record=valid?app->rows.items[index].id:0;
        if(record!=app->title_record)SetScrollPos(app->card_title,SB_HORZ,0,FALSE);
        app->title_record=record;
        SetWindowTextW(app->card_title,valid?app->rows.items[index].v[0]:L"电脑硬件信息");
    }
    if(valid)for(i=0;i<6;i++)if(!detail_insert_values(app, i,app->rows.items[index].v[i+1])){show_error(app, L"无法显示全部硬件内容，原数据未更改。");break;}
    if(!detail_set_numbered_notes(app->notes,valid?app->rows.items[index].v[7]:L""))
        cc_set_edit_text(app->notes,valid?app->rows.items[index].v[7]:L"");
    EnableWindow(app->details,valid);EnableWindow(app->notes,valid);EnableWindow(app->full_value,valid);
    if(!valid){app->detail_selected_width=0;SetWindowTextW(app->value_label,L"选择电脑");SetWindowTextW(app->full_value,ListView_GetSelectedCount(app->list)>1?L"已选择多台电脑，可复制为文本或删除。":L"请从左侧电脑资产列表选择设备。");}
    else detail_value_refresh(app);
    app->detail_rebuilding=FALSE;SendMessageW(app->details,WM_SETREDRAW,TRUE,0);layout(app);InvalidateRect(app->details,NULL,TRUE);
    status_update(app);
}
static void detail_copy_field(App *app, unsigned row) {
    int index=first_selected(app),field=detail_field(app, (int)row);WCHAR *text;const WCHAR *error;
    if(field<0||index<0||ListView_GetSelectedCount(app->list)!=1||!app->query_valid||app->query_pending)return;
    text=detail_row_value(app, (int)row);if(!text){show_error(app, L"内存不足，无法复制。");return;}
    error=clipboard_copy(app->window,text,"hardware_value");
    cc_free(text);
    if(error){cc_copy(app->notice,CC_COUNT(app->notice),error);status_update(app);return;}
    if(SetTimer(app->window,CC_FIELD_COPY_TIMER,CC_FEEDBACK_MS,NULL))ui_set_copied_field(app,row+1);
    {WCHAR message[64];cc_copy(message,CC_COUNT(message),cc_labels[field+1]);
        cc_cat(message,CC_COUNT(message),L"当前行已复制");status_feedback(app,message);}
}
static void detail_clear_selection(App *app) {
    if(!app->details||app->inplace.input)return;
    ListView_SetItemState(app->details,-1,0,LVIS_SELECTED|LVIS_FOCUSED);
    detail_value_refresh(app);if(app->ready)layout(app);
    InvalidateRect(app->details,NULL,TRUE);
}