typedef struct CardPreview {
    App *app;
    const Card *card;
    const WCHAR *plain_text;
    HWND table,labels[6],values[6];
    HFONT label_font,value_font;
    HICON icons[6];
    RECT notes_frame,cards[6];
    int content_height,scroll,wrap_width,card_minimum,text_height[6];
    int notes_width,notes_lines,notes_line_height;
    BOOL laying_out,compact,size_move,size_pending;
} CardPreview;

#define CC_PREVIEW_LABEL_WIDTH 116
#define CC_PREVIEW_LABEL_DIP 18
#define CC_PREVIEW_VALUE_DIP 16
#define CC_PREVIEW_ICON_DIP 24
#define CC_PREVIEW_FIELD_BASE 2420
#define CC_PREVIEW_VALUE_BASE 2430

static int preview_card_width(const App *app,int pane_width) {
    return max(px(app,CC_PREVIEW_LABEL_WIDTH+12),pane_width-GetSystemMetrics(SM_CXVSCROLL));
}

static void preview_measure_cards(CardPreview *preview,int width) {
    App *app=preview->app;
    int inset=px(app,preview->compact?6:8),label=px(app,CC_PREVIEW_LABEL_WIDTH),gap=px(app,preview->compact?5:7);
    TEXTMETRICW metrics={0};
    HDC dc;
    int line=px(app,20),top=0;
    if(width==preview->wrap_width)return;
    dc=GetDC(preview->table);
    if(dc){
        HGDIOBJ old=SelectObject(dc,preview->value_font?preview->value_font:app->font);
        if(GetTextMetricsW(dc,&metrics))line=metrics.tmHeight;
        SelectObject(dc,old);
        ReleaseDC(preview->table,dc);
    }
    for(int field=0;field<6;field++){
        HWND edit=preview->values[field];
        int edit_width=max(1,width-label-inset),height;
        RECT format={0,0,edit_width,line};
        SetWindowPos(edit,NULL,0,0,edit_width,line,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW);
        SendMessageW(edit,EM_SETRECTNP,0,(LPARAM)&format);
        preview->text_height[field]=max(1,(int)SendMessageW(edit,EM_GETLINECOUNT,0,0))*line;
        height=max(px(app,preview->card_minimum),preview->text_height[field]+2*inset);
        preview->cards[field]=(RECT){0,top,width,top+height};
        top+=height+gap;
    }
    preview->content_height=top-gap;
    preview->wrap_width=width;
}

static void preview_scroll_layout(CardPreview *preview) {
    App *app=preview->app;
    HWND pane=preview->table;
    RECT client,outer;
    UiPosition children[12];
    SCROLLINFO info={0};
    int field,width,inset=px(app,preview->compact?6:8),label=px(app,CC_PREVIEW_LABEL_WIDTH);
    if(preview->laying_out||!GetClientRect(pane,&client)||client.right<=0||client.bottom<=0||
       !GetWindowRect(pane,&outer))return;
    preview->laying_out=TRUE;
    width=preview_card_width(app,outer.right-outer.left);
    preview_measure_cards(preview,width);
    preview->scroll=max(0,min(preview->scroll,preview->content_height-client.bottom));
    info.cbSize=sizeof(info);info.fMask=SIF_RANGE|SIF_PAGE|SIF_POS;
    info.nMax=max(0,preview->content_height-1);info.nPage=(UINT)client.bottom;info.nPos=preview->scroll;
    SetScrollInfo(pane,SB_VERT,&info,TRUE);
    for(field=0;field<6;field++){
        RECT card=preview->cards[field];
        int y=card.top-preview->scroll,height=card.bottom-card.top;
        int edit_height=preview->text_height[field];
        RECT edit_rect={0,0,max(1,width-label-inset),max(1,edit_height)};
        children[2*field]=(UiPosition){preview->labels[field],inset,y+inset,label-inset,
            max(1,height-2*inset),SWP_NOZORDER|SWP_NOREDRAW};
        children[2*field+1]=(UiPosition){preview->values[field],label,y+(height-edit_height)/2,edit_rect.right,
            edit_rect.bottom,SWP_NOZORDER|SWP_NOREDRAW};
    }
    ui_place_controls(pane,children,CC_COUNT(children));
    for(field=0;field<6;field++){
        RECT format={0,0,children[2*field+1].width,children[2*field+1].height};
        SendMessageW(preview->values[field],EM_SETRECTNP,0,(LPARAM)&format);
    }
    RedrawWindow(pane,NULL,NULL,RDW_INVALIDATE|RDW_NOERASE|RDW_ALLCHILDREN);
    preview->laying_out=FALSE;
}

static void preview_set_scroll(CardPreview *preview,int position) {
    RECT client;
    if(!GetClientRect(preview->table,&client))return;
    position=max(0,min(position,preview->content_height-client.bottom));
    if(position==preview->scroll)return;
    preview->scroll=position;
    preview_scroll_layout(preview);
}

static LRESULT CALLBACK preview_value_proc(HWND edit,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR context) {
    (void)context;
    if(message==WM_MOUSEWHEEL)return SendMessageW(GetParent(edit),message,w,l);
    if(message==WM_NCDESTROY)RemoveWindowSubclass(edit,preview_value_proc,id);
    return DefSubclassProc(edit,message,w,l);
}

static const WCHAR preview_table_class[]=L"ComputerCardPreviewTable";

static void preview_paint_table(CardPreview *preview,HDC dc,const RECT *dirty) {
    App *app=preview->app;
    ui_fill(dc,dirty,app->background_color);
    for(int field=0;field<6;field++){
        RECT bounds=preview->cards[field],intersection;
        OffsetRect(&bounds,0,-preview->scroll);
        if(IntersectRect(&intersection,&bounds,dirty))
            ui_panel_gdi(app,dc,&bounds,8,app->value_color,CC_UI_FRAME);
    }
}

static LRESULT CALLBACK preview_table_proc(HWND pane,UINT message,WPARAM w,LPARAM l) {
    CardPreview *preview=(CardPreview *)GetWindowLongPtrW(pane,GWLP_USERDATA);
    if(message==WM_NCCREATE){
        preview=(CardPreview *)((const CREATESTRUCTW *)l)->lpCreateParams;
        SetWindowLongPtrW(pane,GWLP_USERDATA,(LONG_PTR)preview);
    }
    if(!preview)return DefWindowProcW(pane,message,w,l);
    switch(message){
    case WM_DRAWITEM:return SendMessageW(GetParent(pane),message,w,l);
    case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:
        SetTextColor((HDC)w,preview->app->text_color);
        SetBkColor((HDC)w,preview->app->value_color);
        return (LRESULT)preview->app->value_brush;
    case WM_ERASEBKGND:return TRUE;
    case WM_PAINT:{
        PAINTSTRUCT paint;
        HDC dc=BeginPaint(pane,&paint);
        if(dc)preview_paint_table(preview,dc,&paint.rcPaint);
        EndPaint(pane,&paint);
        return 0;
    }
    case WM_PRINTCLIENT:{
        RECT client;
        if(GetClientRect(pane,&client))preview_paint_table(preview,(HDC)w,&client);
        return 0;
    }
    case WM_COMMAND:
        if(HIWORD(w)==EN_SETFOCUS&&LOWORD(w)>=CC_PREVIEW_VALUE_BASE&&LOWORD(w)<CC_PREVIEW_VALUE_BASE+6){
            RECT card=preview->cards[LOWORD(w)-CC_PREVIEW_VALUE_BASE],client;
            int previous=preview->scroll;
            if(GetClientRect(pane,&client)){
                if(card.top<previous)preview_set_scroll(preview,card.top);
                else if(card.bottom>previous+client.bottom)
                    preview_set_scroll(preview,min(card.top,card.bottom-client.bottom));
            }
        }
        break;
    case WM_MOUSEWHEEL:
        preview_set_scroll(preview,preview->scroll-MulDiv((SHORT)HIWORD(w),px(preview->app,72),WHEEL_DELTA));
        return 0;
    case WM_VSCROLL:{
        SCROLLINFO info={0};
        int position=preview->scroll;
        info.cbSize=sizeof(info);info.fMask=SIF_PAGE|SIF_TRACKPOS;
        GetScrollInfo(pane,SB_VERT,&info);
        switch(LOWORD(w)){
        case SB_LINEUP:position-=px(preview->app,24);break;
        case SB_LINEDOWN:position+=px(preview->app,24);break;
        case SB_PAGEUP:position-=(int)info.nPage;break;
        case SB_PAGEDOWN:position+=(int)info.nPage;break;
        case SB_THUMBTRACK:case SB_THUMBPOSITION:position=info.nTrackPos;break;
        case SB_TOP:position=0;break;
        case SB_BOTTOM:position=preview->content_height;break;
        }
        preview_set_scroll(preview,position);
        return 0;
    }
    }
    return DefWindowProcW(pane,message,w,l);
}

static BOOL preview_create_table(HWND dialog,CardPreview *preview) {
    App *app=preview->app;
    LOGFONTW spec={0};
    unsigned field;
    static const POINT chip[]={{6,6},{18,6},{18,18},{6,18},{6,6},{-1,0},{9,3},{9,6},{-1,0},{15,3},{15,6},{-1,0},{9,18},{9,21},{-1,0},{15,18},{15,21},{-1,0},{3,9},{6,9},{-1,0},{18,9},{21,9}};
    static const POINT board[]={{3,4},{21,4},{21,20},{3,20},{3,4},{-1,0},{7,8},{12,8},{12,13},{7,13},{7,8},{-1,0},{16,8},{17,8},{-1,0},{16,12},{17,12},{-1,0},{8,16},{17,16}};
    static const POINT memory[]={{3,6},{21,6},{21,17},{3,17},{3,6},{-1,0},{7,10},{10,10},{-1,0},{14,10},{17,10},{-1,0},{7,14},{17,14}};
    static const POINT video[]={{4,6},{21,6},{21,17},{4,17},{4,6},{-1,0},{3,4},{3,20},{-1,0},{8,11},{16,11},{-1,0},{9,17},{9,20},{-1,0},{16,17},{16,20}};
    static const POINT disk[]={{4,4},{20,4},{20,20},{4,20},{4,4},{-1,0},{4,14},{20,14},{-1,0},{8,17},{9,17},{-1,0},{13,17},{17,17}};
    static const POINT network[]={{5,5},{19,5},{19,15},{15,15},{15,19},{9,19},{9,15},{5,15},{5,5},{-1,0},{9,9},{9,12},{-1,0},{12,9},{12,12},{-1,0},{15,9},{15,12}};
    static const struct {const POINT *points;UINT count;} glyphs[]={
        {chip,CC_COUNT(chip)},{board,CC_COUNT(board)},{memory,CC_COUNT(memory)},
        {video,CC_COUNT(video)},{disk,CC_COUNT(disk)},{network,CC_COUNT(network)}
    };
    WNDCLASSW wc={0};
    wc.lpfnWndProc=preview_table_proc;
    wc.hInstance=app->instance;
    wc.hCursor=LoadCursorW(NULL,IDC_ARROW);
    wc.lpszClassName=preview_table_class;
    if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return FALSE;
    preview->table=CreateWindowExW(WS_EX_CONTROLPARENT,preview_table_class,L"硬件配置",WS_CHILD|WS_VISIBLE|
        WS_CLIPCHILDREN|WS_CLIPSIBLINGS|WS_VSCROLL,0,0,0,0,dialog,(HMENU)IDC_PREVIEW_TEXT,app->instance,preview);
    if(!preview->table)return FALSE;
    if(GetObjectW(app->font,sizeof(spec),&spec)==sizeof(spec)){
        spec.lfHeight=-px(app,CC_PREVIEW_LABEL_DIP);
        preview->label_font=CreateFontIndirectW(&spec);
        spec.lfHeight=-px(app,CC_PREVIEW_VALUE_DIP);
        preview->value_font=CreateFontIndirectW(&spec);
    }
    /* DevUI category accents, in hardware-field order. */
    static const COLORREF category_ink[]={
        RGB(82,110,204), RGB(105,80,178), RGB(35,117,158),
        RGB(174,99,30), RGB(41,127,96), RGB(26,120,121)
    };
    for(field=0;field<CC_COUNT(preview->labels);field++){
        preview->labels[field]=CreateWindowExW(0,L"STATIC",cc_labels[field+1],WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|
            SS_OWNERDRAW,0,0,0,0,preview->table,(HMENU)(INT_PTR)(CC_PREVIEW_FIELD_BASE+field),app->instance,NULL);
        preview->values[field]=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_CLIPSIBLINGS|
            ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,0,0,0,0,preview->table,
            (HMENU)(INT_PTR)(CC_PREVIEW_VALUE_BASE+field),app->instance,NULL);
        if(!preview->labels[field]||!preview->values[field])return FALSE;
        SendMessageW(preview->values[field],WM_SETFONT,(WPARAM)(preview->value_font?preview->value_font:app->font),FALSE);
        SendMessageW(preview->values[field],EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
        if(!cc_set_edit_text(preview->values[field],preview->card->v[field+1])||
           !SetWindowSubclass(preview->values[field],preview_value_proc,1,0))return FALSE;
        preview->icons[field]=ui_d2d_icon(px(app,CC_PREVIEW_ICON_DIP),app->high_contrast?app->text_color:category_ink[field],
            glyphs[field].points,glyphs[field].count);
    }
    return TRUE;
}

/* Number stored lines only. Soft wraps are handled by the edit control. */
static void preview_measure_notes(CardPreview *preview,HWND notes,int width) {
    App *app=preview->app;
    TEXTMETRICW metrics={0};
    HDC dc;
    int inset=px(app,6);
    RECT format;
    if(width==preview->notes_width)return;
    preview->notes_width=width;
    dc=GetDC(notes);
    if(dc){
        HGDIOBJ old=SelectObject(dc,app->font);
        GetTextMetricsW(dc,&metrics);
        SelectObject(dc,old);
        ReleaseDC(notes,dc);
    }
    preview->notes_line_height=metrics.tmHeight>0?metrics.tmHeight:px(app,20);
    /* Measure at the full width first. A scrollbar is added only on overflow. */
    format=(RECT){inset,0,max(inset+1,width-inset),preview->notes_line_height};
    SendMessageW(notes,EM_SETRECTNP,0,(LPARAM)&format);
    preview->notes_lines=(int)SendMessageW(notes,EM_GETLINECOUNT,0,0);
}

static void preview_layout(HWND dialog,CardPreview *preview) {
    App *app=preview->app;
    RECT client;
    HWND notes=GetDlgItem(dialog,IDC_PREVIEW_NOTES);
    int margin,pad,right,footer,table_y,table_height,notes_y,width,notes_height;
    int notes_width,notes_insets,available,notes_limit,visible_lines;
    int button=px(app,92),copy=px(app,125),height=px(app,34),title,heading;
    BOOL compact;
    if(!preview->table||IsIconic(dialog)||!GetClientRect(dialog,&client)||client.bottom<=0)return;
    compact=client.bottom<px(app,600);
    margin=px(app,compact?12:20);
    pad=px(app,compact?8:12);
    title=px(app,compact?34:44);
    heading=px(app,23);
    notes_insets=2*px(app,4);
    if(preview->compact!=compact||!preview->card_minimum){
        preview->compact=compact;
        preview->card_minimum=compact?38:44;
        preview->wrap_width=0;
    }
    right=max(margin+1,client.right-margin);
    width=max(1,right-margin);
    table_y=margin+title+pad;
    preview_measure_cards(preview,preview_card_width(app,width));
    notes_width=max(1,width-2*pad);
    preview_measure_notes(preview,notes,notes_width);
    available=max(2,client.bottom-table_y-heading-height-margin-4*pad);
    notes_limit=max(available/2,available-preview->content_height);
    visible_lines=max(1,min(preview->notes_lines,(notes_limit-notes_insets)/preview->notes_line_height));
    notes_height=min(available-1,visible_lines*preview->notes_line_height+notes_insets);
    table_height=max(1,min(preview->content_height,available-notes_height));
    notes_y=table_y+table_height+pad+heading;
    footer=min(client.bottom-margin-pad-height,notes_y+2*pad+notes_height);
    preview->notes_frame=(RECT){margin,notes_y,right,footer+height+pad};
    {
        const UiPosition positions[]={
            {GetDlgItem(dialog,IDC_PREVIEW_HARDWARE_LABEL),margin,margin,width,title,SWP_NOZORDER},
            {preview->table,margin,table_y,width,table_height,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_PREVIEW_NOTES_LABEL),margin,notes_y-heading,max(1,right-margin),heading,SWP_NOZORDER},
            {notes,margin+pad,notes_y+pad,notes_width,max(1,footer-notes_y-2*pad),SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_PREVIEW_COPY),margin+pad,footer,copy,height,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_PREVIEW_FEEDBACK),margin+copy+2*pad,footer,max(1,width-button-copy-4*pad),height,SWP_NOZORDER},
            {GetDlgItem(dialog,IDOK),right-pad-button,footer,button,height,SWP_NOZORDER}
        };
        ui_place_controls(dialog,positions,CC_COUNT(positions));
    }
    ui_edit_inset(app,notes,6,4);
    preview_scroll_layout(preview);
    InvalidateRect(dialog,NULL,FALSE);
}

static void preview_draw_copy_button(App *app,const DRAWITEMSTRUCT *item,COLORREF backdrop) {
    RECT bounds=item->rcItem;
    HDC dc=item->hDC;
    BOOL pressed=(item->itemState&ODS_SELECTED)!=0;
    COLORREF fill=pressed?RGB(248,238,188):app->value_color;
    HGDIOBJ font=SelectObject(dc,app->font);
    ui_panel(app,dc,&bounds,5,backdrop,fill,RGB(223,207,143));
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,app->text_color);
    DrawTextW(dc,L"复制配置信息",-1,&bounds,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    if((item->itemState&ODS_FOCUS)&&!(item->itemState&ODS_NOFOCUSRECT)){
        InflateRect(&bounds,-px(app,3),-px(app,3));
        DrawFocusRect(dc,&bounds);
    }
    SelectObject(dc,font);
}

static void preview_draw_item(CardPreview *preview,const DRAWITEMSTRUCT *item) {
    App *app=preview->app;
    RECT bounds=item->rcItem;
    HDC dc=item->hDC;
    UINT id=item->CtlID;
    const WCHAR *text;
    HGDIOBJ font;
    UINT flags=DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX;
    COLORREF ink=app->text_color;
    if(id>=CC_PREVIEW_FIELD_BASE&&id<CC_PREVIEW_FIELD_BASE+6){
        UINT field=id-CC_PREVIEW_FIELD_BASE;
        int size=px(app,CC_PREVIEW_ICON_DIP);
        ui_fill(dc,&bounds,app->value_color);
        if(bounds.bottom-bounds.top<size)return;
        if(preview->icons[field])DrawIconEx(dc,0,(bounds.top+bounds.bottom-size)/2,
            preview->icons[field],size,size,0,NULL,DI_NORMAL);
        bounds.left+=px(app,34);
        text=cc_labels[field+1];
        ink=app->muted_color;
        font=SelectObject(dc,preview->label_font?preview->label_font:app->font);
    }else if(id==IDC_PREVIEW_HARDWARE_LABEL){
        ui_fill(dc,&bounds,app->background_color);
        text=L"电脑配置信息";
        if(!app->high_contrast)ink=RGB(0,0,0);
        font=SelectObject(dc,app->title_font);
    }else if(id==IDOK){
        ui_draw_primary_button(app,item,L"关闭",app->note_color);
        return;
    }else{
        preview_draw_copy_button(app,item,app->note_color);
        return;
    }
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,ink);
    DrawTextW(dc,text,-1,&bounds,flags);
    SelectObject(dc,font);
}

static INT_PTR CALLBACK preview_proc(HWND dialog,UINT message,WPARAM w,LPARAM l) {
    CardPreview *preview=(CardPreview *)GetWindowLongPtrW(dialog,DWLP_USER);
    switch(message){
    case WM_INITDIALOG:{
        cc_log("INFO card.render mode=preview");
        App *app;
        HWND notes;
        BOOL loaded;
        preview=(CardPreview *)l;app=preview->app;
        SetWindowLongPtrW(dialog,DWLP_USER,l);
        EnumChildWindows(dialog,ui_body_font_child,(LPARAM)app);
        notes=GetDlgItem(dialog,IDC_PREVIEW_NOTES);
        SendDlgItemMessageW(dialog,IDC_PREVIEW_HARDWARE_LABEL,WM_SETFONT,(WPARAM)app->title_font,FALSE);
        SendDlgItemMessageW(dialog,IDC_PREVIEW_NOTES_LABEL,WM_SETFONT,(WPARAM)app->section_font,FALSE);
        SendDlgItemMessageW(dialog,IDC_PREVIEW_FEEDBACK,WM_SETFONT,(WPARAM)app->aux_font,FALSE);
        ui_apply_window_icons(app,dialog);
        SendMessageW(dialog,DM_SETDEFID,IDOK,0);
        if(!preview_create_table(dialog,preview)){EndDialog(dialog,-2);return TRUE;}
        loaded=detail_set_numbered_notes(notes,preview->card->v[7]);
        if(!loaded){EndDialog(dialog,-2);return TRUE;}
        ui_fit_window(dialog,app->window,px(app,850),px(app,660),TRUE);
        preview_layout(dialog,preview);
        ShowWindow(dialog,SW_MAXIMIZE);
        SetFocus(GetDlgItem(dialog,IDOK));
        return FALSE;
    }
    case WM_ERASEBKGND:
        if(preview)return TRUE;
        break;
    case WM_PAINT:
        if(preview){
            App *app=preview->app;
            PAINTSTRUCT paint;
            HDC dc=BeginPaint(dialog,&paint);
            if(dc){
                ui_fill(dc,&paint.rcPaint,app->background_color);
                ui_panel_gdi(app,dc,&preview->notes_frame,6,app->note_color,RGB(237,224,164));
            }
            EndPaint(dialog,&paint);
            return TRUE;
        }
        break;
    case WM_DRAWITEM:
        if(preview){preview_draw_item(preview,(const DRAWITEMSTRUCT *)l);return TRUE;}
        break;
    case WM_CTLCOLORSTATIC:
        if(preview){
            App *app=preview->app;
            HWND control=(HWND)l;
            HDC dc=(HDC)w;
            if(control==GetDlgItem(dialog,IDC_PREVIEW_NOTES_LABEL)){
                SetTextColor(dc,app->text_color);
                SetBkColor(dc,app->background_color);
                return (INT_PTR)app->background_brush;
            }
            if(control==GetDlgItem(dialog,IDC_PREVIEW_NOTES)||control==GetDlgItem(dialog,IDC_PREVIEW_FEEDBACK)){
                SetTextColor(dc,app->text_color);
                SetBkColor(dc,app->note_color);
                return (INT_PTR)app->note_brush;
            }
        }
        break;
    case WM_ENTERSIZEMOVE:
        if(preview)preview->size_move=TRUE;
        break;
    case WM_EXITSIZEMOVE:
        if(preview){
            ui_fit_window(dialog,dialog,0,0,FALSE);
            preview->size_move=FALSE;
            if(preview->size_pending){
                preview->size_pending=FALSE;
                preview_layout(dialog,preview);
            }
        }
        break;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        if(preview&&(message!=WM_SETTINGCHANGE||w==SPI_SETWORKAREA))ui_fit_window(dialog,dialog,0,0,FALSE);
        break;
    case WM_SIZE:
        if(preview&&w!=SIZE_MINIMIZED){
            if(preview->size_move)preview->size_pending=TRUE;
            else preview_layout(dialog,preview);
        }
        return TRUE;
    case WM_GETMINMAXINFO:
        if(preview){
            MINMAXINFO *bounds=(MINMAXINFO *)l;
            RECT work;
            if(ui_monitor_work_area(dialog,&work)){
                bounds->ptMinTrackSize.x=min(px(preview->app,360),work.right-work.left);
                bounds->ptMinTrackSize.y=min(px(preview->app,340),work.bottom-work.top);
            }
            return TRUE;
        }
        break;
    case WM_COMMAND:
        if(LOWORD(w)==IDC_PREVIEW_COPY&&HIWORD(w)==BN_CLICKED&&preview){
            const WCHAR *error=clipboard_copy(dialog,preview->plain_text,"preview");
            SetDlgItemTextW(dialog,IDC_PREVIEW_FEEDBACK,error?error:L"已复制");
            return TRUE;
        }
        if(LOWORD(w)==IDOK||LOWORD(w)==IDCANCEL){EndDialog(dialog,LOWORD(w));return TRUE;}
        break;
    case WM_CLOSE:
        EndDialog(dialog,IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

static void preview_card(App *app) {
    int selected=ListView_GetNextItem(app->list,-1,LVNI_SELECTED);
    WCHAR *plain_text;
    Card card={0};
    CardPreview preview={0};
    unsigned i;
    if(selected<0||(size_t)selected>=app->rows.count)return;
    plain_text=selected_cards_text(app,1,CC_FIELDS-1);
    if(plain_text){
        for(i=0;i<CC_FIELDS;i++)if(!card_set(&card,i,app->rows.items[selected].v[i]))break;
        if(i==CC_FIELDS){
            preview.app=app;preview.card=&card;preview.plain_text=plain_text;
            if(DialogBoxParamW(app->instance,MAKEINTRESOURCEW(IDD_PREVIEW),app->window,preview_proc,(LPARAM)&preview)<0)
                show_error(app,L"无法打开名片预览。");
        }else show_error(app,L"无法生成名片预览。");
    }else show_error(app,L"无法生成名片预览。");
    for(i=0;i<CC_COUNT(preview.icons);i++)if(preview.icons[i])DestroyIcon(preview.icons[i]);
    if(preview.label_font)DeleteObject(preview.label_font);
    if(preview.value_font)DeleteObject(preview.value_font);
    card_clear(&card);
    cc_free(plain_text);
}
