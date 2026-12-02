/* Classic system chrome with a pale-yellow notes surface. */
#define CC_UI_SURFACE RGB(255,255,255)
#define CC_UI_DIALOG_SURFACE RGB(246,247,249)
/* NG DevUI light colors and role-specific surfaces. */
#define CC_UI_CANVAS RGB(243,246,248)
#define CC_UI_FRAME RGB(223,225,230)
#define CC_UI_ACCENT RGB(82,110,204)
#define CC_UI_BRAND RGB(94,124,224)
#define CC_UI_HOVER RGB(242,245,252)
#define CC_UI_SELECTED RGB(233,237,250)
#define CC_UI_PRIMARY RGB(11,102,215)
#define CC_UI_PRIMARY_PRESSED RGB(8,77,174)
#define CC_UI_HEADER RGB(248,248,248)
#define CC_UI_DANGER_SURFACE RGB(255,238,237)
#define CC_UI_DANGER_HOVER RGB(255,221,219)
#define CC_UI_DISABLED RGB(174,178,186)
#define CC_UI_SUCCESS_TEXT RGB(29,110,79)
#define CC_UI_SUCCESS_BG RGB(232,247,239)
#define CC_UI_SUCCESS_EDGE RGB(163,215,192)

static void ui_fill(HDC dc,const RECT *bounds,COLORREF fill) {
    COLORREF previous=SetDCBrushColor(dc,fill);
    FillRect(dc,bounds,(HBRUSH)GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,previous);
}

static void ui_panel_gdi(const App *app,HDC dc,const RECT *bounds,int radius,COLORREF fill,COLORREF edge) {
    if(IsRectEmpty(bounds)||!RectVisible(dc,bounds))return;
    if(!app->high_contrast&&radius>0){
        int diameter=MulDiv(radius*2,app->dpi,96);
        HGDIOBJ old_brush=SelectObject(dc,GetStockObject(DC_BRUSH));
        HGDIOBJ old_pen=SelectObject(dc,GetStockObject(DC_PEN));
        COLORREF old_fill=SetDCBrushColor(dc,fill),old_edge=SetDCPenColor(dc,edge);
        RoundRect(dc,bounds->left,bounds->top,bounds->right,bounds->bottom,diameter,diameter);
        SetDCPenColor(dc,old_edge);
        SetDCBrushColor(dc,old_fill);
        SelectObject(dc,old_pen);
        SelectObject(dc,old_brush);
        return;
    }
    ui_fill(dc,bounds,app->high_contrast?GetSysColor(COLOR_WINDOW):fill);
    if(app->high_contrast){FrameRect(dc,bounds,GetSysColorBrush(COLOR_WINDOWTEXT));return;}
    if(edge!=fill){
        COLORREF previous=SetDCBrushColor(dc,edge);
        FrameRect(dc,bounds,(HBRUSH)GetStockObject(DC_BRUSH));
        SetDCBrushColor(dc,previous);
    }
}

static void ui_panel(const App *app,HDC dc,const RECT *bounds,int radius,COLORREF backdrop,COLORREF fill,COLORREF edge) {
    if(IsRectEmpty(bounds)||!RectVisible(dc,bounds))return;
    if(!app->high_contrast&&ui_d2d_round(UI_SURFACE_FRAME,dc,bounds,app->dpi,radius,backdrop,fill,edge))return;
    ui_fill(dc,bounds,backdrop);
    ui_panel_gdi(app,dc,bounds,radius,fill,edge);
}

static void ui_draw_primary_button(const App *app,const DRAWITEMSTRUCT *item,const WCHAR *text,COLORREF backdrop) {
    RECT bounds=item->rcItem;
    HDC dc=item->hDC;
    BOOL pressed=(item->itemState&ODS_SELECTED)!=0;
    COLORREF fill=pressed?CC_UI_PRIMARY_PRESSED:CC_UI_PRIMARY;
    HGDIOBJ font=SelectObject(dc,app->font);
    ui_panel(app,dc,&bounds,4,backdrop,fill,fill);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,app->high_contrast?app->text_color:CC_UI_SURFACE);
    DrawTextW(dc,text,-1,&bounds,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    if((item->itemState&ODS_FOCUS)&&!(item->itemState&ODS_NOFOCUSRECT)){
        int inset=MulDiv(4,app->dpi,96);
        InflateRect(&bounds,-inset,-inset);
        DrawFocusRect(dc,&bounds);
    }
    SelectObject(dc,font);
}

static void ui_workspace_paint(const App *app,HDC dc) {
    ui_panel(app,dc,&app->list_panel,7,app->background_color,app->value_color,CC_UI_FRAME);
    ui_panel(app,dc,&app->detail_panel,7,app->background_color,app->value_color,CC_UI_FRAME);
    ui_panel(app,dc,&app->notes_panel,5,app->value_color,app->note_color,RGB(237,224,164));
    ui_panel(app,dc,&app->db_panel,6,app->background_color,app->value_color,CC_UI_FRAME);
}
#define CC_UI_INK RGB(37,43,58)
#define CC_UI_MUTED RGB(87,93,108)
#define CC_UI_NOTE RGB(255,248,214)
#define CC_UI_SEARCH_SURFACE RGB(248,249,252)
#define CC_UI_SECTION_RULE RGB(184,191,202)

static COLORREF ui_search_surface(const App *app) {
    return app->high_contrast?GetSysColor(COLOR_WINDOW):CC_UI_SEARCH_SURFACE;
}
static void ui_paint_search_band(const App *app,HDC dc) {
    RECT panel=app->search_band,shortcut=app->search_shortcut;
    HBRUSH brush=(HBRUSH)GetStockObject(DC_BRUSH);
    COLORREF fill=ui_search_surface(app);
    COLORREF line=app->high_contrast?GetSysColor(COLOR_WINDOWTEXT):RGB(212,219,232);
    COLORREF old;
    if(IsRectEmpty(&panel))return;
    InflateRect(&panel,-px(app,CC_LAYOUT_MARGIN_DIP),-px(app,3));
    old=SetDCBrushColor(dc,fill);
    if(app->high_contrast||!ui_d2d_round(UI_SURFACE_SEARCH,dc,&panel,app->dpi,7,app->background_color,fill,line)){
        FillRect(dc,&panel,brush);
        SetDCBrushColor(dc,line);
        FrameRect(dc,&panel,brush);
    }
    if(!IsRectEmpty(&app->search_frame)){
        const COLORREF field=GetSysColor(COLOR_WINDOW);
        const COLORREF edge=GetFocus()==app->search&&!app->high_contrast?CC_UI_BRAND:line;
        if(app->high_contrast||!ui_d2d_round(UI_SURFACE_SEARCH,dc,&app->search_frame,app->dpi,3,fill,field,edge)){
            SetDCBrushColor(dc,field);FillRect(dc,&app->search_frame,brush);
            SetDCBrushColor(dc,edge);FrameRect(dc,&app->search_frame,brush);
        }
    }
    if(app->search_icon){
        int size=MulDiv(22,app->dpi,96);
        DrawIconEx(dc,panel.left+MulDiv(10,app->dpi,96),(panel.top+panel.bottom-size)/2,
            app->search_icon,size,size,0,NULL,DI_NORMAL);
    }
    if(!IsRectEmpty(&shortcut)){
        COLORREF key=app->high_contrast?fill:RGB(234,237,244);
        if(app->high_contrast||!ui_d2d_round(UI_SURFACE_SEARCH,dc,&shortcut,app->dpi,4,fill,key,line)){
            SetDCBrushColor(dc,key);FillRect(dc,&shortcut,brush);
            SetDCBrushColor(dc,line);FrameRect(dc,&shortcut,brush);
        }
        HFONT font=SelectObject(dc,app->aux_font);
        int mode=SetBkMode(dc,TRANSPARENT);
        COLORREF text=SetTextColor(dc,app->muted_color);
        DrawTextW(dc,L"Ctrl + F",-1,&shortcut,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
        SetTextColor(dc,text);SetBkMode(dc,mode);SelectObject(dc,font);
    }
    SetDCBrushColor(dc,old);
}

/* Light DevUI table surfaces and a status green with contrast on gray chrome. */
#define CC_UI_HARDWARE_LABEL CC_UI_HOVER
#define CC_UI_HARDWARE_DIVIDER RGB(223,225,230)
#define CC_UI_DANGER RGB(177,34,32)
#define CC_UI_DANGER_BORDER RGB(246,111,106)
#define CC_UI_DB_ONLINE RGB(29,123,89)
#define CC_UI_DB_OFFLINE RGB(108,113,126)

static void ui_draw_database_status(const App *app,const DRAWITEMSTRUCT *item) {
    RECT bounds=item->rcItem;
    WCHAR state[16]={0};
    SIZE size={0};
    HDC dc=item->hDC;
    BOOL online=app->db_ready&&!app->closing;
    COLORREF tint=online?CC_UI_SUCCESS_BG:RGB(240,242,246);
    COLORREF ink=app->high_contrast?app->text_color:(online?CC_UI_DB_ONLINE:CC_UI_DB_OFFLINE);
    HGDIOBJ font=SelectObject(dc,app->aux_font);
    int dot=max(1,MulDiv(5,app->dpi,96)),gap=MulDiv(6,app->dpi,96),x,y;
    GetWindowTextW(item->hwndItem,state,CC_COUNT(state));
    GetTextExtentPoint32W(dc,state,lstrlenW(state),&size);
    RECT badge=bounds;
    badge.right=min(bounds.right,bounds.left+dot+gap+size.cx+2*px(app,8));
    InflateRect(&badge,0,-px(app,1));
    ui_fill(dc,&bounds,app->value_color);
    ui_panel(app,dc,&badge,5,app->value_color,tint,tint);
    x=badge.left+(badge.right-badge.left-dot-gap-size.cx)/2;
    y=bounds.top+(bounds.bottom-bounds.top-dot)/2;
    {
        HGDIOBJ brush=SelectObject(dc,GetStockObject(DC_BRUSH));
        HGDIOBJ pen=SelectObject(dc,GetStockObject(NULL_PEN));
        COLORREF previous=SetDCBrushColor(dc,ink);
        Ellipse(dc,x,y,x+dot,y+dot);
        SetDCBrushColor(dc,previous);
        SelectObject(dc,pen);
        SelectObject(dc,brush);
    }
    bounds.left=x+dot+gap;
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,ink);
    DrawTextW(dc,state,-1,&bounds,DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    SelectObject(dc,font);
}

/* Position related controls together. Let Windows repaint after the layout is
   consistent, without copying stale pixels from each control's old rectangle. */
typedef struct UiPosition { HWND control; int x,y,width,height; UINT flags; } UiPosition;
static UINT ui_position_flags(HWND parent,const UiPosition *p) {
    RECT current;UINT flags=p->flags|SWP_NOACTIVATE|SWP_NOCOPYBITS;
    BOOL visible=(GetWindowLongPtrW(p->control,GWL_STYLE)&WS_VISIBLE)!=0;
    if(visible)flags&=~SWP_SHOWWINDOW;
    else flags&=~SWP_HIDEWINDOW;
    if(GetWindowRect(p->control,&current)){
        MapWindowPoints(NULL,parent,(POINT *)&current,2);
        if(p->x==current.left&&p->y==current.top)flags|=SWP_NOMOVE;
        if(p->width==current.right-current.left&&p->height==current.bottom-current.top)flags|=SWP_NOSIZE;
    }
    if((flags&(SWP_NOMOVE|SWP_NOSIZE))==(SWP_NOMOVE|SWP_NOSIZE)&&
        !(flags&(SWP_SHOWWINDOW|SWP_HIDEWINDOW)))return 0;
    return flags;
}
static void ui_place_controls(HWND parent,const UiPosition *positions,unsigned count) {
    HDWP batch=BeginDeferWindowPos((int)count);unsigned i;
    if(batch){
        for(i=0;i<count&&batch;i++){
            const UiPosition *p=&positions[i];UINT flags=ui_position_flags(parent,p);
            if(flags)batch=DeferWindowPos(batch,p->control,HWND_TOP,p->x,p->y,p->width,p->height,flags);
        }
        if(batch&&EndDeferWindowPos(batch))return;
        cc_log("WARN ui.layout.batch");
    }
    for(i=0;i<count;i++){
        const UiPosition *p=&positions[i];UINT flags=ui_position_flags(parent,p);
        if(flags&&!SetWindowPos(p->control,HWND_TOP,p->x,p->y,p->width,p->height,flags))
            cc_logf("WARN ui.layout.position win32=%lu",(unsigned long)GetLastError());
    }
}
static BOOL ui_monitor_work_area(HWND window,RECT *work) {
    MONITORINFO monitor={0};monitor.cbSize=sizeof(monitor);
    if(GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor)){
        *work=monitor.rcWork;return TRUE;
    }
    return SystemParametersInfoW(SPI_GETWORKAREA,0,work,0);
}
static void ui_fit_window(HWND window,HWND monitor_window,int width,int height,BOOL center) {
    RECT work,current;
    int x,y;
    if(IsIconic(window)||IsZoomed(window)||!GetWindowRect(window,&current)||
       !ui_monitor_work_area(monitor_window,&work))return;
    width=min(width>0?width:current.right-current.left,work.right-work.left);
    height=min(height>0?height:current.bottom-current.top,work.bottom-work.top);
    x=center?work.left+(work.right-work.left-width)/2:max(work.left,min(current.left,work.right-width));
    y=center?work.top+(work.bottom-work.top-height)/2:max(work.top,min(current.top,work.bottom-height));
    if(x!=current.left||y!=current.top||width!=current.right-current.left||height!=current.bottom-current.top)
        SetWindowPos(window,NULL,x,y,width,height,SWP_NOZORDER|SWP_NOACTIVATE|
            (width==current.right-current.left&&height==current.bottom-current.top?SWP_NOSIZE:SWP_NOCOPYBITS));
}
/* Light native Windows surfaces; selection and focus use the system theme. */
static BOOL ui_palette_apply(App *app, BOOL high_contrast) {
    HBRUSH background,note,value,label;
    COLORREF bg=high_contrast?GetSysColor(COLOR_WINDOW):CC_UI_CANVAS;
    COLORREF nb=high_contrast?GetSysColor(COLOR_WINDOW):CC_UI_NOTE;
    COLORREF vb=high_contrast?GetSysColor(COLOR_WINDOW):CC_UI_SURFACE;
    background=CreateSolidBrush(bg);note=CreateSolidBrush(nb);value=CreateSolidBrush(vb);
    label=CreateSolidBrush(high_contrast?GetSysColor(COLOR_WINDOW):CC_UI_HARDWARE_LABEL);
    if(!background||!note||!value||!label){
        if(background)DeleteObject(background);if(note)DeleteObject(note);if(value)DeleteObject(value);
        if(label)DeleteObject(label);
        cc_log("ERROR ui.palette.allocate");return FALSE;
    }
    if(app->background_brush)DeleteObject(app->background_brush);
    if(app->note_brush)DeleteObject(app->note_brush);if(app->value_brush)DeleteObject(app->value_brush);
    if(app->hardware_label_brush)DeleteObject(app->hardware_label_brush);
    app->hardware_label_brush=label;
    app->background_brush=background;app->note_brush=note;app->value_brush=value;
    app->background_color=bg;app->note_color=nb;app->value_color=vb;app->high_contrast=high_contrast;
    app->text_color=high_contrast?GetSysColor(COLOR_WINDOWTEXT):CC_UI_INK;
    app->muted_color=high_contrast?GetSysColor(COLOR_WINDOWTEXT):CC_UI_MUTED;
    app->title_color=high_contrast?GetSysColor(COLOR_WINDOWTEXT):CC_UI_INK;
    return TRUE;
}
static void ui_native_theme_load(App *app) {
    WCHAR path[MAX_PATH];UINT n;union {FARPROC address;ThemeSetWindow function;} proc;
    n=GetSystemDirectoryW(path,CC_COUNT(path));if(!n||n>=CC_COUNT(path)-14)return;
    cc_cat(path,CC_COUNT(path),L"\\uxtheme.dll");app->theme_module=LoadLibraryW(path);
    if(app->theme_module){proc.address=GetProcAddress(app->theme_module,"SetWindowTheme");app->set_window_theme=proc.function;}
}
static BOOL ui_vertical_scroll_visible(HWND control) {
    SCROLLBARINFO info;memset(&info,0,sizeof(info));info.cbSize=sizeof(info);
    if(!(GetWindowLongPtrW(control,GWL_STYLE)&WS_VSCROLL))return FALSE;
    if(!GetScrollBarInfo(control,OBJID_VSCROLL,&info))return TRUE;
    return (info.rgstate[0]&STATE_SYSTEM_INVISIBLE)==0;
}
static void ui_vertical_scroll_set(HWND control, BOOL visible) {
    LONG_PTR style=GetWindowLongPtrW(control,GWL_STYLE);
    LONG_PTR updated=visible?(style|WS_VSCROLL):(style&~(LONG_PTR)WS_VSCROLL);
    if(updated!=style){
        SetLastError(ERROR_SUCCESS);
        if(!SetWindowLongPtrW(control,GWL_STYLE,updated)&&GetLastError()!=ERROR_SUCCESS){
            cc_logf("WARN ui.edit.scroll.style win32=%lu",(unsigned long)GetLastError());return;
        }
        if(!SetWindowPos(control,NULL,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED))
            cc_logf("WARN ui.edit.scroll.frame win32=%lu",(unsigned long)GetLastError());
    }
    ShowScrollBar(control,SB_VERT,visible);
    /* Refresh the native Edit's client layout after toggling its scrollbar. */
    SendMessageW(control,WM_SIZE,0,0);
}
/* Draw each glyph at the toolbar's pixel size, using the system button text color. */
static const POINT ui_copy_glyph[]={{8,7},{20,7},{20,21},{8,21},{8,7},{-1,0},{4,17},{4,3},{16,3},{16,5}};
static const POINT ui_monitor_glyph[]={{3,4},{21,4},{21,16},{3,16},{3,4},{-1,0},{12,16},{12,21},{-1,0},{7,21},{17,21}};

static void ui_draw_hardware_heading(App *app,const DRAWITEMSTRUCT *item) {
    HDC dc=item->hDC;
    RECT bounds=item->rcItem;
    int size=px(app,18);
    HFONT previous=SelectObject(dc,app->table_header_font);
    ui_fill(dc,&bounds,app->value_color);
    if(app->monitor_icon){
        DrawIconEx(dc,bounds.left,(bounds.top+bounds.bottom-size)/2,app->monitor_icon,size,size,0,NULL,DI_NORMAL);
        bounds.left+=size+px(app,7);
    }
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,app->text_color);
    DrawTextW(dc,L"电脑配置信息",-1,&bounds,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    SelectObject(dc,previous);
}

static BOOL ui_toolbar_images(App *app) {
    static const POINT add[]={{5,21},{5,3},{14,3},{19,8},{19,11},{-1,0},{14,3},{14,8},{19,8},
        {-1,0},{5,21},{11,21},{-1,0},{12,16},{21,16},{-1,0},{16,12},{16,21}};
    static const POINT edit[]={{4,20},{5,14},{16,3},{21,8},{10,19},{4,20},{-1,0},{13,6},{18,11},
        {-1,0},{5,14},{10,19},{-1,0},{12,21},{21,21}};
    static const POINT remove[]={{3,6},{21,6},{-1,0},{9,6},{9,3},{15,3},{15,6},{-1,0},{5,6},{6,21},{18,21},{19,6},{-1,0},{10,10},{10,17},{-1,0},{14,10},{14,17}};
    static const POINT preview[]={{4,4},{15,4},{20,9},{20,20},{4,20},{4,4},{-1,0},{15,4},{15,9},{20,9},
        {-1,0},{7,10},{12,10},{-1,0},{7,14},{17,14},{-1,0},{7,17},{17,17}};
    static const POINT cover[]={{3,4},{21,4},{21,20},{3,20},{3,4},{-1,0},{7,8},{13,8},{-1,0},{7,12},{17,12},{-1,0},{7,16},{17,16}};
    static const POINT import_json[]={{4,15},{4,20},{20,20},{20,15},{-1,0},{12,3},{12,15},{-1,0},{8,11},{12,15},{16,11}};
    static const POINT export_json[]={{4,15},{4,20},{20,20},{20,15},{-1,0},{12,15},{12,3},{-1,0},{8,7},{12,3},{16,7}};
    static const POINT about[]={{8,3},{16,3},{21,8},{21,16},{16,21},{8,21},{3,16},{3,8},{8,3},
        {-1,0},{12,7},{12,9},{-1,0},{12,11},{12,17}};
    static const POINT exit_icon[]={{11,4},{4,4},{4,20},{11,20},{-1,0},{9,12},{21,12},
        {-1,0},{16,7},{21,12},{16,17}};
    static const struct {const POINT *points;unsigned count;} icons[]={
        {add,CC_COUNT(add)},{edit,CC_COUNT(edit)},{remove,CC_COUNT(remove)},
        {preview,CC_COUNT(preview)},{cover,CC_COUNT(cover)},{ui_copy_glyph,CC_COUNT(ui_copy_glyph)},
        {import_json,CC_COUNT(import_json)},{export_json,CC_COUNT(export_json)},
        {about,CC_COUNT(about)},{exit_icon,CC_COUNT(exit_icon)}};
    static const COLORREF glyph_colors[]={
        RGB(41,127,96), RGB(105,80,178), CC_UI_DANGER, CC_UI_ACCENT,
        RGB(105,80,178), RGB(26,120,121), RGB(41,127,96), CC_UI_ACCENT, RGB(63,88,123), RGB(123,91,62)
    };
    const int size=px(app,CC_TOOLBAR_ICON_DIP);
    const COLORREF ink=app->high_contrast?GetSysColor(COLOR_BTNTEXT):CC_UI_MUTED;
    const COLORREF mask=ink^RGB(255,255,255);
    RECT bounds={0,0,size*(int)CC_COUNT(icons),size};
    HDC screen,canvas=NULL;
    HBITMAP bitmap=NULL;
    HPEN pen=NULL;
    HGDIOBJ old_bitmap=NULL,old_pen=NULL;
    HIMAGELIST images=NULL;
    BOOL success=FALSE;
    unsigned i,j;
    images=ImageList_Create(size,size,ILC_COLOR32|ILC_MASK,CC_COUNT(icons),0);
    if(images){
        for(i=0;i<CC_COUNT(icons);i++){
            COLORREF glyph=app->high_contrast?ink:glyph_colors[i];
            HICON icon=ui_d2d_icon(size,glyph,icons[i].points,icons[i].count);
            int index=icon?ImageList_AddIcon(images,icon):-1;
            if(icon)DestroyIcon(icon);
            if(index<0)break;
        }
        if(i==CC_COUNT(icons))goto attach;
        ImageList_Destroy(images);
        images=NULL;
    }
    screen=GetDC(app->toolbar);
    if(!screen)return FALSE;
    canvas=CreateCompatibleDC(screen);
    bitmap=CreateCompatibleBitmap(screen,bounds.right,bounds.bottom);
    ReleaseDC(app->toolbar,screen);
    if(!canvas||!bitmap)goto cleanup;
    old_bitmap=SelectObject(canvas,bitmap);
    if(!old_bitmap)goto cleanup;
    SetDCBrushColor(canvas,mask);
    if(!FillRect(canvas,&bounds,(HBRUSH)GetStockObject(DC_BRUSH)))goto cleanup;
    for(i=0;i<CC_COUNT(icons);i++){
        BOOL move=TRUE;
        pen=CreatePen(PS_SOLID,max(1,px(app,1)),app->high_contrast?ink:glyph_colors[i]);
        if(!pen)goto cleanup;
        old_pen=SelectObject(canvas,pen);
        if(!old_pen)goto cleanup;
        for(j=0;j<icons[i].count;j++){
            POINT point=icons[i].points[j];
            int x,y;
            if(point.x<0){move=TRUE;continue;}
            x=(int)i*size+px(app,point.x);
            y=px(app,point.y);
            if(move){MoveToEx(canvas,x,y,NULL);move=FALSE;}
            else LineTo(canvas,x,y);
        }
        SelectObject(canvas,old_pen);old_pen=NULL;
        DeleteObject(pen);pen=NULL;
    }
    SelectObject(canvas,old_bitmap);old_bitmap=NULL;
    images=ImageList_Create(size,size,ILC_COLOR24|ILC_MASK,CC_COUNT(icons),0);
    if(!images||ImageList_AddMasked(images,bitmap,mask)<0)goto cleanup;
attach:
    SendMessageW(app->toolbar,TB_SETIMAGELIST,0,(LPARAM)images);
    if(app->toolbar_images)ImageList_Destroy(app->toolbar_images);
    app->toolbar_images=images;
    images=NULL;
    success=TRUE;
cleanup:
    if(old_pen)SelectObject(canvas,old_pen);
    if(old_bitmap)SelectObject(canvas,old_bitmap);
    if(pen)DeleteObject(pen);
    if(bitmap)DeleteObject(bitmap);
    if(canvas)DeleteDC(canvas);
    if(images)ImageList_Destroy(images);
    return success;
}
static BOOL ui_refresh(App *app) {
    HIGHCONTRASTW contrast;HWND lists[]={app->list,app->details};unsigned i;BOOL high;
    memset(&contrast,0,sizeof(contrast));contrast.cbSize=sizeof(contrast);
    high=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0)&&(contrast.dwFlags&HCF_HIGHCONTRASTON);
    if(!ui_palette_apply(app, high))return FALSE;
    for(i=0;i<CC_COUNT(lists);i++){
        ListView_SetBkColor(lists[i],GetSysColor(COLOR_WINDOW));
        ListView_SetTextBkColor(lists[i],GetSysColor(COLOR_WINDOW));ListView_SetTextColor(lists[i],app->text_color);
        if(app->set_window_theme){HRESULT hr=app->set_window_theme(lists[i],NULL,NULL);
            if(FAILED(hr))cc_logf("WARN ui.theme.fallback hr=%ld",(long)hr);}
    }
    RedrawWindow(app->window,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    return TRUE;
}
static LRESULT ui_toolbar_custom_draw(App *app,NMTBCUSTOMDRAW *draw) {
    NMCUSTOMDRAW *item=&draw->nmcd;
    RECT bounds=item->rc;
    HDC dc=item->hdc;
    if(app->high_contrast)return CDRF_DODEFAULT;
    if(item->dwDrawStage==CDDS_PREPAINT){
        if(GetClientRect(app->toolbar,&bounds))ui_fill(dc,&bounds,app->background_color);
        return CDRF_NOTIFYITEMDRAW;
    }
    if(item->dwDrawStage!=CDDS_ITEMPREPAINT)return CDRF_DODEFAULT;
    {
        UINT state=item->uItemState;
        int command=(int)item->dwItemSpec;
        int index=(int)SendMessageW(app->toolbar,TB_COMMANDTOINDEX,command,0);
        TBBUTTON button;
        WCHAR text[32];
        BOOL enabled=(state&CDIS_DISABLED)==0;
        BOOL danger=enabled&&command==IDM_DELETE;
        BOOL hot=(state&(CDIS_HOT|CDIS_SELECTED))!=0;
        COLORREF fill=app->background_color,color=app->text_color,edge;
        HGDIOBJ font;
        int size=px(app,CC_TOOLBAR_ICON_DIP),x,y;
        if(index<0||!SendMessageW(app->toolbar,TB_GETBUTTON,index,(LPARAM)&button))return CDRF_DODEFAULT;
        if(SendMessageW(app->toolbar,TB_GETBUTTONTEXTW,command,0)>=(LRESULT)CC_COUNT(text)||
           SendMessageW(app->toolbar,TB_GETBUTTONTEXTW,command,(LPARAM)text)<0)return CDRF_DODEFAULT;
        InflateRect(&bounds,-px(app,2),-px(app,2));
        if(!enabled)color=CC_UI_DISABLED;
        if(hot&&enabled)fill=(state&CDIS_SELECTED)?CC_UI_SELECTED:CC_UI_HOVER;
        if(danger){fill=hot?CC_UI_DANGER_HOVER:CC_UI_DANGER_SURFACE;color=CC_UI_DANGER;}
        edge=danger?CC_UI_DANGER_BORDER:(hot&&enabled?CC_UI_SELECTED:fill);
        ui_panel(app,dc,&bounds,5,app->background_color,fill,edge);
        x=bounds.left+px(app,8);
        y=(bounds.top+bounds.bottom-size)/2;
        ImageList_Draw(app->toolbar_images,button.iBitmap,dc,x,y,enabled?ILD_TRANSPARENT:ILD_BLEND50);
        if(state&CDIS_FOCUS){RECT focus=bounds;InflateRect(&focus,-2,-2);DrawFocusRect(dc,&focus);}
        bounds.left=x+size+px(app,4);
        bounds.right-=px(app,4);
        font=SelectObject(dc,app->font);
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,color);
        DrawTextW(dc,text,-1,&bounds,DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
        SelectObject(dc,font);
    }
    return CDRF_SKIPDEFAULT;
}
static void ui_set_copied_field(App *app,unsigned button) {
    unsigned previous=app->copied_field_button;
    app->copied_field_button=button;
    if(previous&&previous!=button){
        SetWindowTextW(app->field_copy[previous-1],L"复制");
        InvalidateRect(app->field_copy[previous-1],NULL,FALSE);
    }
    if(button){
        SetWindowTextW(app->field_copy[button-1],L"已复制");
        InvalidateRect(app->field_copy[button-1],NULL,FALSE);
    }
}

static void ui_draw_field_copy(App *app,const DRAWITEMSTRUCT *item) {
    HDC dc=item->hDC;
    RECT bounds=item->rcItem;
    BOOL selected=(item->itemState&ODS_SELECTED)!=0;
    BOOL copied=app->copied_field_button==item->CtlID-IDC_FIELD_COPY+1;
    BOOL disabled=(item->itemState&ODS_DISABLED)!=0;
    COLORREF fill=copied?CC_UI_SUCCESS_BG:(selected?CC_UI_SELECTED:CC_UI_HOVER);
    COLORREF edge=copied?CC_UI_SUCCESS_EDGE:RGB(207,218,242);
    HGDIOBJ font=SelectObject(dc,app->aux_font);
    ui_panel(app,dc,&bounds,4,app->value_color,fill,edge);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,app->high_contrast?app->text_color:(disabled?CC_UI_DISABLED:(copied?CC_UI_SUCCESS_TEXT:CC_UI_ACCENT)));
    DrawTextW(dc,copied?L"已复制":L"复制",-1,&bounds,DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    if((item->itemState&ODS_FOCUS)&&!(item->itemState&ODS_NOFOCUSRECT)){
        InflateRect(&bounds,-2,-2);
        DrawFocusRect(dc,&bounds);
    }
    SelectObject(dc,font);
}

static void ui_edit_inset(App *app, HWND edit,int horizontal,int vertical) {
    RECT r;HDC dc=GetDC(edit);HGDIOBJ old;TEXTMETRICW metrics={0};int pass;
    if(!dc)return;
    old=SelectObject(dc,(HFONT)SendMessageW(edit,WM_GETFONT,0,0));
    if(old&&old!=HGDI_ERROR){GetTextMetricsW(dc,&metrics);SelectObject(dc,old);}
    ReleaseDC(edit,dc);
    if(metrics.tmHeight<=0)return;
    /* A native multiline Edit otherwise reserves a disabled scrollbar even
       when one line fits. Reflow once after scrollbar visibility changes. */
    for(pass=0;pass<3;pass++){
        BOOL needed,visible,style_visible;
        RECT previous={0};int inset;
        if(!GetClientRect(edit,&r))return;
        inset=min(px(app,vertical),max(0,(r.bottom-metrics.tmHeight)/2));
        r.left+=px(app,horizontal);r.right=max(r.left+1,r.right-px(app,horizontal));
        r.top+=inset;r.bottom=max(r.top+1,r.bottom-inset);
        SendMessageW(edit,EM_GETRECT,0,(LPARAM)&previous);
        if(!EqualRect(&previous,&r)){
            SendMessageW(edit,EM_SETRECTNP,0,(LPARAM)&r);
            InvalidateRect(edit,NULL,TRUE);
        }
        needed=SendMessageW(edit,EM_GETLINECOUNT,0,0)*metrics.tmHeight>r.bottom-r.top;
        visible=ui_vertical_scroll_visible(edit);
        style_visible=(GetWindowLongPtrW(edit,GWL_STYLE)&WS_VSCROLL)!=0;
#ifdef CC_DIAGNOSTICS
#endif
        if(needed==visible&&needed==style_visible)break;
        {ui_vertical_scroll_set(edit,needed);
#ifdef CC_DIAGNOSTICS
#endif
        }
    }
}
/* The application owns the rendered icons. Resource fallbacks are shared by Windows. */
static void ui_apply_window_icons(const App *app,HWND window) {
    HICON large_icon=app->window_icon;
    HICON small_icon=app->window_small_icon;
    if(!large_icon)large_icon=LoadIconW(app->instance,MAKEINTRESOURCEW(IDI_COMPUTER));
    if(!small_icon)small_icon=(HICON)LoadImageW(app->instance,MAKEINTRESOURCEW(IDI_COMPUTER),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);
    if(large_icon)SendMessageW(window,WM_SETICON,ICON_BIG,(LPARAM)large_icon);
    if(small_icon)SendMessageW(window,WM_SETICON,ICON_SMALL,(LPARAM)small_icon);
}

static void ui_cleanup(App *app) {
    if(app->window_icon)DestroyIcon(app->window_icon);
    if(app->window_small_icon)DestroyIcon(app->window_small_icon);
    if(app->monitor_icon)DestroyIcon(app->monitor_icon);
    if(app->search_icon)DestroyIcon(app->search_icon);
    ui_d2d_shutdown();

    if(app->row_images)ImageList_Destroy(app->row_images);
    if(app->list_images)ImageList_Destroy(app->list_images);
    if(app->toolbar_images)ImageList_Destroy(app->toolbar_images);

    if(app->font&&app->font!=(HFONT)GetStockObject(DEFAULT_GUI_FONT))DeleteObject(app->font);
    if(app->card_title_font)DeleteObject(app->card_title_font);
    if(app->field_font)DeleteObject(app->field_font);
    if(app->hardware_font)DeleteObject(app->hardware_font);
    if(app->aux_font)DeleteObject(app->aux_font);
    if(app->table_header_font)DeleteObject(app->table_header_font);if(app->dialog_title_font)DeleteObject(app->dialog_title_font);
    if(app->title_font)DeleteObject(app->title_font);if(app->section_font)DeleteObject(app->section_font);
    if(app->background_brush)DeleteObject(app->background_brush);if(app->note_brush)DeleteObject(app->note_brush);
    if(app->hardware_label_brush)DeleteObject(app->hardware_label_brush);
    if(app->value_brush)DeleteObject(app->value_brush);if(app->theme_module)FreeLibrary(app->theme_module);
}
static BOOL CALLBACK ui_body_font_child(HWND control,LPARAM context) {
    App *app=(App *)context;SendMessageW(control,WM_SETFONT,(WPARAM)app->font,TRUE);return TRUE;
}
#include "list_card.inc"

#include "search_box.inc"


