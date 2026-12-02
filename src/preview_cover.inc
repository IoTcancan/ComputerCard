#define CC_COVER_FIELDS 6
#define CC_COVER_DATE_LIMIT 24
#define CC_COVER_VALUE_FLAGS (DT_WORDBREAK|DT_EDITCONTROL|DT_NOPREFIX)

typedef struct CoverPreview {
    App *app;
    const WCHAR *plain_text;
    WCHAR *values[CC_COVER_FIELDS];
    WCHAR date[CC_COVER_DATE_LIMIT+1];
    WCHAR date_path[CC_PATH];
    HBITMAP image;
    HDC image_dc;
    HGDIOBJ previous_bitmap;
    BITMAP image_info;
    HFONT label_font,value_font,title_font,date_font,date_small_font;
    int font_size,header_font_size,canvas_height,header_height,body_bottom;
    int left,value_left,right,row_gap,content_height,scroll,wheel;
    int label_height,row_height[CC_COVER_FIELDS],value_height[CC_COVER_FIELDS];
    BOOL laying_out;
} CoverPreview;

static HFONT cover_make_font(App *app,int height,LONG weight) {
    LOGFONTW spec={0};
    if(GetObjectW(app->font,sizeof(spec),&spec)!=sizeof(spec))return NULL;
    spec.lfHeight=-height;
    spec.lfWeight=weight;
    spec.lfQuality=ANTIALIASED_QUALITY;
    return CreateFontIndirectW(&spec);
}

static void cover_release_fonts(CoverPreview *cover) {
    if(cover->label_font)DeleteObject(cover->label_font);
    if(cover->value_font)DeleteObject(cover->value_font);
    if(cover->title_font)DeleteObject(cover->title_font);
    if(cover->date_font)DeleteObject(cover->date_font);
    if(cover->date_small_font)DeleteObject(cover->date_small_font);
}

static BOOL cover_date_is_single_line(const WCHAR *text) {
    for(;*text;text++)if(*text==L'\r'||*text==L'\n'||*text==L'\t')return FALSE;
    return TRUE;
}

static void cover_load_date(CoverPreview *cover) {
    WIN32_FILE_ATTRIBUTE_DATA info;
    WCHAR *wide,err[CC_ERROR];
    char *text;
    size_t bytes;
    if(!cc_join(cover->date_path,cover->app->data,L"cover-date.txt")){
        cover->date_path[0]=0;
        return;
    }
    if(!GetFileAttributesExW(cover->date_path,GetFileExInfoStandard,&info)||info.nFileSizeHigh||
       info.nFileSizeLow>CC_COVER_DATE_LIMIT*4||
       !cc_read_file(cover->date_path,&text,&bytes,err))return;
    wide=cc_wide(text,(int)bytes);
    if(wide&&cover_date_is_single_line(wide))cc_copy(cover->date,CC_COUNT(cover->date),wide);
    cc_free(wide);
    cc_free(text);
}

static INT_PTR CALLBACK cover_date_proc(HWND dialog,UINT message,WPARAM w,LPARAM l) {
    CoverPreview *cover=(CoverPreview *)GetWindowLongPtrW(dialog,DWLP_USER);
    if(message==WM_INITDIALOG){
        cover=(CoverPreview *)l;
        SetWindowLongPtrW(dialog,DWLP_USER,l);
        EnumChildWindows(dialog,ui_body_font_child,(LPARAM)cover->app);
        SendDlgItemMessageW(dialog,IDC_COVER_DATE_TEXT,EM_SETLIMITTEXT,CC_COVER_DATE_LIMIT,0);
        SetDlgItemTextW(dialog,IDC_COVER_DATE_TEXT,cover->date);
        return TRUE;
    }
    if(message==WM_COMMAND&&LOWORD(w)==IDOK&&cover){
        WCHAR input[CC_COVER_DATE_LIMIT+1],err[CC_ERROR];
        WCHAR *start,*end;
        char *text;
        BOOL saved;
        GetDlgItemTextW(dialog,IDC_COVER_DATE_TEXT,input,CC_COUNT(input));
        start=input;
        while(*start==L' '||*start==L'\t')start++;
        end=start+lstrlenW(start);
        while(end>start&&(end[-1]==L' '||end[-1]==L'\t'))*--end=0;
        if(!cover->date_path[0]||!cover_date_is_single_line(start)||(text=cc_utf8(start))==NULL){
            MessageBoxW(dialog,L"请输入一行日期或年份。",CC_TITLE,MB_OK|MB_ICONERROR);
            return TRUE;
        }
        saved=cc_replace_file(cover->date_path,text,strlen(text),err);
        cc_free(text);
        cc_logf("%s configuration.save.complete setting=cover_date success=%d",saved?"INFO":"ERROR",saved);
        if(!saved){MessageBoxW(dialog,err,CC_TITLE,MB_OK|MB_ICONERROR);return TRUE;}
        cc_copy(cover->date,CC_COUNT(cover->date),start);
        EndDialog(dialog,IDOK);
        return TRUE;
    }
    if(message==WM_CLOSE||(message==WM_COMMAND&&LOWORD(w)==IDCANCEL)){
        EndDialog(dialog,IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

static void cover_measure(CoverPreview *cover,HDC dc,const RECT *client) {
    App *app=cover->app;
    int width=client->right;
    int minimum=px(app,16);
    int size=max(minimum,min(px(app,38),width/55));
    cover->canvas_height=max(1,client->bottom-px(app,48));
    cover->header_height=max(px(app,54),min(width*7/100,cover->canvas_height/6));
    cover->body_bottom=max(cover->header_height+1,cover->canvas_height-px(app,12));
    int available=cover->body_bottom-cover->header_height;
    int margin=max(px(app,16),width*7/100);
    int padding=px(app,width<px(app,700)?16:24);
    cover->left=margin+padding;
    cover->right=max(cover->left+1,width-margin-padding);
    cover->row_gap=px(app,8);
    for(;;){
        TEXTMETRICW metrics={0};
        if(cover->font_size!=size){
            if(cover->label_font)DeleteObject(cover->label_font);
            if(cover->value_font)DeleteObject(cover->value_font);
            cover->label_font=cover_make_font(app,size+max(2,size/5),FW_BOLD);
            cover->value_font=cover_make_font(app,size,FW_NORMAL);
            cover->font_size=size;
        }
        cover->value_left=min(cover->right-1,cover->left+max(px(app,68),size*4));
        HGDIOBJ old=SelectObject(dc,cover->label_font?cover->label_font:app->section_font);
        GetTextMetricsW(dc,&metrics);
        cover->label_height=max(size,metrics.tmHeight);
        SelectObject(dc,cover->value_font?cover->value_font:app->font);
        cover->content_height=0;
        for(unsigned field=0;field<CC_COVER_FIELDS;field++){
            RECT measure={0,0,cover->right-cover->value_left,0};
            DrawTextW(dc,cover->values[field],-1,&measure,CC_COVER_VALUE_FLAGS|DT_CALCRECT);
            cover->value_height[field]=max(1,measure.bottom);
            cover->row_height[field]=max(cover->label_height,measure.bottom)+px(app,16)+cover->row_gap;
            cover->content_height+=cover->row_height[field];
        }
        SelectObject(dc,old);
        cover->content_height-=cover->row_gap;
        if(cover->content_height<=available||size==minimum)break;
        size=max(minimum,min(size-1,MulDiv(size,available,cover->content_height)));
    }
    int extra=min(px(app,12),max(0,available-cover->content_height)/CC_COVER_FIELDS);
    for(unsigned field=0;field<CC_COVER_FIELDS;field++)cover->row_height[field]+=extra;
    cover->content_height+=extra*CC_COVER_FIELDS;
    int header_size=max(px(app,20),min(px(app,38),width/55));
    if(cover->header_font_size!=header_size){
        if(cover->title_font)DeleteObject(cover->title_font);
        if(cover->date_font)DeleteObject(cover->date_font);
        if(cover->date_small_font)DeleteObject(cover->date_small_font);
        cover->title_font=cover_make_font(app,header_size+px(app,6),FW_BOLD);
        cover->date_font=cover_make_font(app,min(cover->header_height*2/3,header_size*2),FW_BOLD);
        cover->date_small_font=cover_make_font(app,header_size,FW_SEMIBOLD);
        cover->header_font_size=header_size;
    }
}

static void cover_layout(HWND dialog,CoverPreview *cover) {
    App *app=cover->app;
    RECT client;
    HDC dc;
    if(cover->laying_out||IsIconic(dialog)||!GetClientRect(dialog,&client)||client.right<=0||client.bottom<=0)return;
    dc=GetDC(dialog);
    if(!dc)return;
    cover->laying_out=TRUE;
    for(int pass=0;pass<2;pass++){
        RECT updated;
        SCROLLINFO info={0};
        cover_measure(cover,dc,&client);
        int body_height=cover->body_bottom-cover->header_height;
        cover->scroll=max(0,min(cover->scroll,cover->content_height-body_height));
        info.cbSize=sizeof(info);info.fMask=SIF_RANGE|SIF_PAGE|SIF_POS;
        info.nMax=cover->content_height-1;info.nPage=(UINT)body_height;info.nPos=cover->scroll;
        SetScrollInfo(dialog,SB_VERT,&info,TRUE);
        if(!GetClientRect(dialog,&updated)||updated.right==client.right||pass==1)break;
        client=updated;
    }
    ReleaseDC(dialog,dc);
    {
        int gap=px(app,12),height=px(app,28),y=cover->canvas_height+px(app,10);
        int date_width=px(app,103),copy_width=px(app,114),close_width=px(app,68);
        int close_x=client.right-close_width-gap,feedback_x=date_width+copy_width+3*gap;
        const UiPosition positions[]={
            {GetDlgItem(dialog,IDC_COVER_DATE_BUTTON),gap,y,date_width,height,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_PREVIEW_COPY),date_width+2*gap,y,copy_width,height,SWP_NOZORDER},
            {GetDlgItem(dialog,IDC_PREVIEW_FEEDBACK),feedback_x,y,max(1,close_x-gap-feedback_x),height,SWP_NOZORDER},
            {GetDlgItem(dialog,IDOK),close_x,y,close_width,height,SWP_NOZORDER}
        };
        ui_place_controls(dialog,positions,CC_COUNT(positions));
    }
    cover->laying_out=FALSE;
    InvalidateRect(dialog,NULL,FALSE);
}

static void cover_scroll(HWND dialog,CoverPreview *cover,int position) {
    RECT body;
    if(!GetClientRect(dialog,&body))return;
    body.top=cover->header_height;body.bottom=cover->body_bottom;
    position=max(0,min(position,cover->content_height-(body.bottom-body.top)));
    if(position==cover->scroll)return;
    cover->scroll=position;
    SetScrollPos(dialog,SB_VERT,position,TRUE);
    InvalidateRect(dialog,&body,FALSE);
}

static BYTE cover_mix(BYTE start,BYTE end,int offset,int length) {
    return (BYTE)(start+MulDiv((int)end-start,offset,length));
}

static BOOL cover_gradient_text(HDC dc,const WCHAR *text,const RECT *bounds,
        const SIZE *extent,UINT flags,const COLORREF colors[3]) {
    BITMAPINFO info={0};
    BLENDFUNCTION blend={AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    int width=extent->cx+2,height=extent->cy+2;
    int x=(flags&DT_RIGHT)?bounds->right-width:bounds->left;
    int y=bounds->top+(bounds->bottom-bounds->top-height)/2;
    RECT mask={0,0,width,height};
    DWORD *pixels;
    BOOL drawn=FALSE;
    HDC memory=CreateCompatibleDC(dc);
    if(!memory)return FALSE;
    info.bmiHeader.biSize=sizeof(info.bmiHeader);
    info.bmiHeader.biWidth=width;
    info.bmiHeader.biHeight=-height;
    info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=32;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void **)&pixels,NULL,0);
    if(bitmap){
        HGDIOBJ previous=SelectObject(memory,bitmap);
        if(previous&&previous!=HGDI_ERROR){
            PatBlt(memory,0,0,width,height,BLACKNESS);
            SelectObject(memory,GetCurrentObject(dc,OBJ_FONT));
            SetTextColor(memory,RGB(255,255,255));SetBkMode(memory,TRANSPARENT);
            DrawTextW(memory,text,-1,&mask,flags&~DT_END_ELLIPSIS);
            GdiFlush();
            int half=max(1,(width-1)/2);
            for(int column=0;column<width;column++){
                int segment=column>=half,offset=segment?column-half:column;
                int length=segment?max(1,width-1-half):half;
                COLORREF a=colors[segment],b=colors[segment+1];
                DWORD red=cover_mix(GetRValue(a),GetRValue(b),offset,length);
                DWORD green=cover_mix(GetGValue(a),GetGValue(b),offset,length);
                DWORD blue=cover_mix(GetBValue(a),GetBValue(b),offset,length);
                for(int row=0;row<height;row++){
                    DWORD *pixel=pixels+row*width+column,alpha=*pixel&255U;
                    *pixel=(alpha<<24)|((red*alpha/255U)<<16)|((green*alpha/255U)<<8)|(blue*alpha/255U);
                }
            }
            drawn=AlphaBlend(dc,x,y,width,height,memory,0,0,width,height,blend);
            SelectObject(memory,previous);
        }
        DeleteObject(bitmap);
    }
    DeleteDC(memory);
    return drawn;
}

static void cover_draw_header(CoverPreview *cover,HDC dc,int width) {
    static const COLORREF title_colors[]={RGB(255,31,122),RGB(129,66,249),RGB(71,218,198)};
    static const COLORREF date_colors[]={RGB(119,232,242),RGB(248,173,226),RGB(255,115,132)};
    SYSTEMTIME time;
    WCHAR year[8];
    const WCHAR *text=cover->date;
    SIZE extent={0};
    int edge=max(px(cover->app,18),width*3/100);
    RECT title={edge,0,width/2,cover->header_height};
    RECT date={width/2,0,width-edge,cover->header_height};
    const UINT line=DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS;
    const WCHAR heading[]=L"电脑配置信息";
    HGDIOBJ old=SelectObject(dc,cover->title_font?cover->title_font:cover->app->title_font);
    GetTextExtentPoint32W(dc,heading,CC_COUNT(heading)-1,&extent);
    if(extent.cx+2>title.right-title.left){
        SelectObject(dc,cover->app->section_font);
        GetTextExtentPoint32W(dc,heading,CC_COUNT(heading)-1,&extent);
    }
    if(cover->app->high_contrast||extent.cx<=0||extent.cx+2>title.right-title.left||
       !cover_gradient_text(dc,heading,&title,&extent,line,title_colors)){
        SetTextColor(dc,cover->app->high_contrast?GetSysColor(COLOR_WINDOWTEXT):RGB(225,223,255));
        DrawTextW(dc,heading,-1,&title,line);
    }
    SelectObject(dc,cover->date_font?cover->date_font:cover->app->title_font);
    if(!*text){GetLocalTime(&time);wsprintfW(year,L"%04u",(unsigned)time.wYear);text=year;}
    int length=lstrlenW(text);
    GetTextExtentPoint32W(dc,text,length,&extent);
    if(extent.cx+2>date.right-date.left){
        SelectObject(dc,cover->date_small_font?cover->date_small_font:cover->app->section_font);
        GetTextExtentPoint32W(dc,text,length,&extent);
    }
    if(cover->app->high_contrast||extent.cx<=0||extent.cx+2>date.right-date.left||
       !cover_gradient_text(dc,text,&date,&extent,line|DT_RIGHT,date_colors)){
        SetTextColor(dc,cover->app->high_contrast?GetSysColor(COLOR_WINDOWTEXT):RGB(152,222,232));
        DrawTextW(dc,text,length,&date,line|DT_RIGHT);
    }
    SelectObject(dc,old);
}

static void cover_paint(HWND dialog,CoverPreview *cover,HDC dc,const RECT *dirty) {
    RECT client,surface,footer;
    int saved=SaveDC(dc);
    BOOL high_contrast=cover->app->high_contrast;
    if(!saved)return;
    GetClientRect(dialog,&client);
    surface=(RECT){0,0,client.right,cover->canvas_height};
    footer=(RECT){0,surface.bottom,client.right,client.bottom};
    IntersectClipRect(dc,dirty->left,dirty->top,dirty->right,dirty->bottom);
    ui_fill(dc,&footer,high_contrast?GetSysColor(COLOR_BTNFACE):CC_UI_DIALOG_SURFACE);
    int surface_dc=SaveDC(dc);
    if(surface_dc){
        IntersectClipRect(dc,0,0,surface.right,surface.bottom);
        ui_fill(dc,&surface,high_contrast?GetSysColor(COLOR_WINDOW):RGB(18,18,18));
        SetBkMode(dc,TRANSPARENT);
        if(!high_contrast&&cover->image_dc){
            int height=max(surface.bottom,MulDiv(surface.right,cover->image_info.bmHeight,cover->image_info.bmWidth));
            SetStretchBltMode(dc,HALFTONE);
            SetBrushOrgEx(dc,0,0,NULL);
            StretchBlt(dc,0,0,surface.right,height,cover->image_dc,0,0,cover->image_info.bmWidth,cover->image_info.bmHeight,SRCCOPY);
        }
        if(dirty->top<cover->header_height)cover_draw_header(cover,dc,surface.right);
        int pad=px(cover->app,surface.right<px(cover->app,700)?16:24);
        int diameter=px(cover->app,12);
        COLORREF edge=high_contrast?GetSysColor(COLOR_WINDOWTEXT):RGB(80,81,83);
        IntersectClipRect(dc,0,cover->header_height,surface.right,cover->body_bottom);
        SelectObject(dc,GetStockObject(HOLLOW_BRUSH));
        SelectObject(dc,GetStockObject(DC_PEN));
        SetDCPenColor(dc,edge);
        int y=cover->header_height-cover->scroll;
        SetTextColor(dc,high_contrast?GetSysColor(COLOR_WINDOWTEXT):RGB(248,249,251));
        for(unsigned field=0;field<CC_COVER_FIELDS;field++){
            int next=y+cover->row_height[field],bottom=next-cover->row_gap;
            if(bottom>max(cover->header_height,dirty->top)&&y<min(cover->body_bottom,dirty->bottom)){
                RECT frame={cover->left-pad,y,cover->right+pad,bottom};
                if(high_contrast)FrameRect(dc,&frame,GetSysColorBrush(COLOR_WINDOWTEXT));
                else RoundRect(dc,frame.left,frame.top,frame.right,frame.bottom,diameter,diameter);
                int label_y=y+(bottom-y-cover->label_height)/2;
                int value_y=y+(bottom-y-cover->value_height[field])/2;
                RECT label={cover->left,label_y,cover->value_left, label_y+cover->label_height};
                RECT value={cover->value_left,value_y,cover->right,value_y+cover->value_height[field]};
                SelectObject(dc,cover->label_font?cover->label_font:cover->app->section_font);
                DrawTextW(dc,cc_labels[field+1],-1,&label,DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
                SelectObject(dc,cover->value_font?cover->value_font:cover->app->font);
                DrawTextW(dc,cover->values[field],-1,&value,CC_COVER_VALUE_FLAGS);
            }
            y=next;
        }
        RestoreDC(dc,surface_dc);
    }
    RestoreDC(dc,saved);
}

static INT_PTR CALLBACK cover_proc(HWND dialog,UINT message,WPARAM w,LPARAM l) {
    CoverPreview *cover=(CoverPreview *)GetWindowLongPtrW(dialog,DWLP_USER);
    if(message==WM_INITDIALOG){
        cover=(CoverPreview *)l;
        SetWindowLongPtrW(dialog,DWLP_USER,l);
        EnumChildWindows(dialog,ui_body_font_child,(LPARAM)cover->app);
        ui_apply_window_icons(cover->app,dialog);
        SendMessageW(dialog,DM_SETDEFID,IDOK,0);
        ui_fit_window(dialog,cover->app->window,px(cover->app,1050),px(cover->app,640),TRUE);
        ShowWindow(dialog,SW_MAXIMIZE);
        cover_layout(dialog,cover);
        cc_log("INFO card.render mode=cover");
        SetFocus(GetDlgItem(dialog,IDOK));
        return FALSE;
    }
    if(!cover)return FALSE;
    switch(message){
    case WM_ERASEBKGND:return TRUE;
    case WM_CTLCOLORSTATIC:
        if((HWND)l==GetDlgItem(dialog,IDC_PREVIEW_FEEDBACK)){
            COLORREF surface=cover->app->high_contrast?GetSysColor(COLOR_BTNFACE):CC_UI_DIALOG_SURFACE;
            SetTextColor((HDC)w,cover->app->high_contrast?GetSysColor(COLOR_BTNTEXT):cover->app->text_color);
            SetBkColor((HDC)w,surface);
            SetDCBrushColor((HDC)w,surface);
            return (INT_PTR)GetStockObject(DC_BRUSH);
        }
        break;
    case WM_PAINT:{
        PAINTSTRUCT paint;
        HDC dc=BeginPaint(dialog,&paint);
        if(dc)cover_paint(dialog,cover,dc,&paint.rcPaint);
        EndPaint(dialog,&paint);
        return TRUE;
    }
    case WM_PRINTCLIENT:{
        RECT client;
        if(GetClientRect(dialog,&client))cover_paint(dialog,cover,(HDC)w,&client);
        return TRUE;
    }
    case WM_SIZE:
        if(w!=SIZE_MINIMIZED)cover_layout(dialog,cover);
        return TRUE;
    case WM_GETMINMAXINFO:{
        MINMAXINFO *bounds=(MINMAXINFO *)l;
        RECT work;
        if(ui_monitor_work_area(dialog,&work)){
            bounds->ptMinTrackSize.x=min(px(cover->app,420),work.right-work.left);
            bounds->ptMinTrackSize.y=min(px(cover->app,300),work.bottom-work.top);
        }
        return TRUE;
    }
    case WM_MOUSEWHEEL:{
        cover->wheel+=(SHORT)HIWORD(w);
        int steps=cover->wheel/WHEEL_DELTA;
        cover->wheel%=WHEEL_DELTA;
        cover_scroll(dialog,cover,cover->scroll-steps*px(cover->app,64));
        return TRUE;
    }
    case WM_VSCROLL:{
        SCROLLINFO info={0};
        int position=cover->scroll;
        int page=cover->body_bottom-cover->header_height;
        switch(LOWORD(w)){
        case SB_TOP:position=0;break;
        case SB_BOTTOM:position=cover->content_height;break;
        case SB_LINEUP:position-=px(cover->app,24);break;
        case SB_LINEDOWN:position+=px(cover->app,24);break;
        case SB_PAGEUP:position-=page;break;
        case SB_PAGEDOWN:position+=page;break;
        case SB_THUMBTRACK:case SB_THUMBPOSITION:
            info.cbSize=sizeof(info);info.fMask=SIF_TRACKPOS;
            if(GetScrollInfo(dialog,SB_VERT,&info))position=info.nTrackPos;
            break;
        }
        cover_scroll(dialog,cover,position);
        return TRUE;
    }
    case WM_DRAWITEM:{
        const WCHAR *label=w==IDC_COVER_DATE_BUTTON?L"设置时间…":
            w==IDC_PREVIEW_COPY?L"复制配置信息":w==IDOK?L"关闭":NULL;
        if(!label)return FALSE;
        if(w==IDC_PREVIEW_COPY)preview_draw_copy_button(cover->app,(const DRAWITEMSTRUCT *)l,CC_UI_DIALOG_SURFACE);
        else ui_draw_primary_button(cover->app,(const DRAWITEMSTRUCT *)l,label,CC_UI_DIALOG_SURFACE);
        return TRUE;
    }
    case WM_COMMAND:
        switch(LOWORD(w)){
        case IDC_COVER_DATE_BUTTON:
            if(DialogBoxParamW(cover->app->instance,MAKEINTRESOURCEW(IDD_COVER_DATE),dialog,cover_date_proc,(LPARAM)cover)==IDOK){
                RECT header;
                if(GetClientRect(dialog,&header)){
                    header.bottom=cover->header_height;
                    InvalidateRect(dialog,&header,FALSE);
                }
            }
            return TRUE;
        case IDC_PREVIEW_COPY:{
            const WCHAR *error=clipboard_copy(dialog,cover->plain_text,"cover");
            SetDlgItemTextW(dialog,IDC_PREVIEW_FEEDBACK,error?error:L"已复制");
            return TRUE;
        }
        case IDOK:case IDCANCEL:EndDialog(dialog,LOWORD(w));return TRUE;
        }
        break;
    case WM_CLOSE:EndDialog(dialog,IDCANCEL);return TRUE;
    }
    return FALSE;
}

static void preview_cover(App *app) {
    CoverPreview cover={0};
    int selected=ListView_GetNextItem(app->list,-1,LVNI_SELECTED);
    WCHAR *plain_text;
    unsigned field;
    if(selected<0||(size_t)selected>=app->rows.count)return;
    cover.app=app;
    plain_text=selected_cards_text(app,1,CC_FIELDS-1);
    cover.plain_text=plain_text;
    for(field=0;field<CC_COVER_FIELDS;field++){
        const WCHAR *value=app->rows.items[selected].v[field+1];
        cover.values[field]=cc_crlf(value&&*value?value:L"—");
        if(!cover.values[field])break;
    }
    if(plain_text&&field==CC_COVER_FIELDS){
        cover_load_date(&cover);
        if(!app->high_contrast)cover.image=ui_load_bitmap_resource(app->instance,IDB_PREVIEW_COVER);
        if(cover.image&&GetObjectW(cover.image,sizeof(cover.image_info),&cover.image_info)==sizeof(cover.image_info)){
            cover.image_dc=CreateCompatibleDC(NULL);
            if(cover.image_dc){
                cover.previous_bitmap=SelectObject(cover.image_dc,cover.image);
                if(!cover.previous_bitmap){DeleteDC(cover.image_dc);cover.image_dc=NULL;}
            }
        }
        if(DialogBoxParamW(app->instance,MAKEINTRESOURCEW(IDD_PREVIEW_COVER),app->window,cover_proc,(LPARAM)&cover)==-1)
            show_error(app,L"无法打开名片封面。");
    }else show_error(app,L"无法生成名片封面。");
    if(cover.image_dc){SelectObject(cover.image_dc,cover.previous_bitmap);DeleteDC(cover.image_dc);}
    if(cover.image)DeleteObject(cover.image);
    cover_release_fonts(&cover);
    for(field=0;field<CC_COVER_FIELDS;field++)cc_free(cover.values[field]);
    cc_free(plain_text);
}
