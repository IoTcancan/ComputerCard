/* Test-only nested message pump; production never waits synchronously for SQL. */
static BOOL layout_wait(App *app) {
    DWORD start=GetTickCount();MSG message;
    do{
        while(PeekMessageW(&message,NULL,0,0,PM_REMOVE)){if(message.message==WM_QUIT)return FALSE;TranslateMessage(&message);DispatchMessageW(&message);}
        if(!app->busy&&!app->query_pending&&!app->status_pending)return TRUE;
        MsgWaitForMultipleObjects(0,NULL,FALSE,25,QS_ALLINPUT);
    }while(GetTickCount()-start<15000);return FALSE;
}
/* Hidden integration checks exercise actual standard controls, without saving fixtures. */
static char layout_failure_names[2048];
static size_t layout_failure_length;
static char layout_failure_context[128];
static void layout_expect(BOOL ok,const char *name,unsigned *passed,unsigned *failed) {
    if(ok)(*passed)++;else{size_t n=0,m=0;(*failed)++;while(name[n])n++;while(layout_failure_context[m])m++;if(layout_failure_length+n+m+3<sizeof(layout_failure_names)){if(layout_failure_length)layout_failure_names[layout_failure_length++]=',';memcpy(layout_failure_names+layout_failure_length,name,n);layout_failure_length+=n;if(m){memcpy(layout_failure_names+layout_failure_length,layout_failure_context,m);layout_failure_length+=m;}layout_failure_names[layout_failure_length]=0;}}
    cc_logf("TEST layout.%s %s",ok?"PASS":"FAIL",name);
}
static RECT layout_rect(HWND child,HWND parent) {
    RECT r;GetWindowRect(child,&r);MapWindowPoints(NULL,parent,(POINT *)&r,2);return r;
}
static BOOL layout_class(HWND control,const WCHAR *expected) {
    WCHAR name[80];GetClassNameW(control,name,CC_COUNT(name));return lstrcmpiW(name,expected)==0;
}
static BOOL layout_text(HWND control,const WCHAR *expected) {
    int n=GetWindowTextLengthW(control);WCHAR *text=cc_alloc(((size_t)n+1)*sizeof(WCHAR));BOOL same=FALSE;
    if(text){GetWindowTextW(control,text,n+1);same=lstrcmpW(text,expected)==0;cc_free(text);}return same;
}
static BOOL layout_font_face(HWND control,const WCHAR *expected) {
    HDC dc=GetDC(control);HFONT font=(HFONT)SendMessageW(control,WM_GETFONT,0,0),old;WCHAR face[LF_FACESIZE];BOOL same=FALSE;
    if(!dc)return FALSE;old=(HFONT)SelectObject(dc,font);if(GetTextFaceW(dc,CC_COUNT(face),face)>0)same=lstrcmpiW(face,expected)==0;
    SelectObject(dc,old);ReleaseDC(control,dc);return same;
}
static void layout_lines_verify(App *app, unsigned *passed,unsigned *failed) {
    RECT client;
    int i,count=ListView_GetItemCount(app->details);
    BOOL groups_aligned=TRUE,values_aligned=TRUE;
    GetClientRect(app->details,&client);
    for(i=0;i+1<count;i++){
        RECT item,line;
        BOOL group=detail_field(app,i)!=detail_field(app,i+1);
        BOOL visible=ListView_GetItemRect(app->details,i,&item,LVIR_BOUNDS)&&item.bottom>0&&item.bottom<=client.bottom;
        BOOL aligned=detail_divider_rect(app,app->details,i,&client,group,&line)==visible;
        if(visible&&aligned){
            aligned=line.top==item.bottom-1&&line.bottom==item.bottom&&line.right<=client.right;
            aligned=aligned&&(group?(line.left==0&&line.right==client.right):line.left>px(app,CC_DETAIL_LABEL_WIDTH_DIP));
        }
        if(group)groups_aligned=groups_aligned&&aligned;
        else values_aligned=values_aligned&&aligned;
    }
    if(count>0){
        int field=detail_field(app,count-1);
        RECT item;
        if(field>=0&&ListView_GetItemRect(app->details,count-1,&item,LVIR_BOUNDS)&&item.bottom>0&&item.top<client.bottom){
            RECT label=layout_rect(app->field_label[field],app->details);
            groups_aligned=groups_aligned&&label.left==0&&label.right==px(app,CC_DETAIL_LABEL_WIDTH_DIP)&&label.bottom==min(client.bottom,item.bottom);
        }
    }
    layout_expect(groups_aligned,"group separators follow rows and the last label has no gap underneath",passed,failed);
    layout_expect(values_aligned,"adjacent values in one group have a one-pixel rule confined to the value column",passed,failed);
}
static void layout_verify(App *app, unsigned *passed,unsigned *failed) {
    HWND controls[]={app->card_title,app->hardware_label,app->details,app->value_label,app->full_value,app->note_label,app->notes};
    RECT root,left,path,search,label,status,previous={0},hardware,detail;LayoutWidthProfile width_profile;BOOL bounds=TRUE,ordered=TRUE;unsigned i;int lastheight=0;
    GetClientRect(app->window,&root);wsprintfA(layout_failure_context,"[%dx%d rows=%d]",root.right,root.bottom,ListView_GetItemCount(app->details));left=layout_rect(app->list,app->window);detail=layout_rect(app->details,app->window);status=layout_rect(app->status,app->window);width_profile=layout_width_profile(app,root.right);
    path=layout_rect(app->path,app->window);search=layout_rect(app->search,app->window);label=layout_rect(app->label,app->window);
    if(left.left<0||left.bottom>status.top||left.right>=detail.left||
       path.top<=left.top||path.bottom>status.top||path.right>root.right||label.right>search.left||search.right>root.right)bounds=FALSE;
    for(i=0;i<CC_COUNT(controls);i++){
        RECT r=layout_rect(controls[i],app->window);if(!(GetWindowLongPtrW(controls[i],GWL_STYLE)&WS_VISIBLE))continue;
        if(r.left<=left.right||r.right>root.right||r.bottom>status.top||r.right<=r.left||r.bottom<=r.top)bounds=FALSE;
        if(previous.bottom&&r.top<previous.bottom)ordered=FALSE;previous=r;
    }
    if(left.right-left.left!=width_profile.list_width)bounds=FALSE;
    layout_expect(bounds,"native panels stay within client area above status bar",passed,failed);
    {RECT note=layout_rect(app->notes,app->window),title=layout_rect(app->card_title,app->window);
        int start=left.right+width_profile.gap,end=root.right-px(app,CC_LAYOUT_MARGIN_DIP);
        layout_expect(title.left==start&&title.right==end&&detail.left==start&&detail.right==end&&
            note.left==start&&note.right==end,"title, hardware and notes fill the right pane",passed,failed);}
    {int length=GetWindowTextLengthW(app->card_title);WCHAR *title=cc_alloc(((size_t)length+1)*sizeof(*title));SIZE extent={0};HDC dc=GetDC(app->card_title);HFONT font=(HFONT)SendMessageW(app->card_title,WM_GETFONT,0,0),old=NULL;RECT title_rect;BOOL fits=FALSE;
        if(title&&dc){GetWindowTextW(app->card_title,title,length+1);old=(HFONT)SelectObject(dc,font);fits=GetTextExtentPoint32W(dc,title,length,&extent)!=FALSE;GetClientRect(app->card_title,&title_rect);fits=fits&&extent.cx<=title_rect.right-title_rect.left-px(app,16);cc_logf("TEST ui.title.measure chars=%d width=%ld text_px=%ld font=%ld fits=%d",length,title_rect.right-title_rect.left,extent.cx,app->card_title_dip,fits);SelectObject(dc,old);ReleaseDC(app->card_title,dc);}
        else if(dc)ReleaseDC(app->card_title,dc);cc_free(title);
        layout_expect(fits!=((GetWindowLongPtrW(app->card_title,GWL_STYLE)&WS_HSCROLL)!=0),"selected computer title fits or offers horizontal scrolling",passed,failed);}
    {RECT note=layout_rect(app->notes,app->window);int expected=status.top-px(app,CC_LAYOUT_FOOTER_HEIGHT_DIP);BOOL hardware_fits=FALSE;
        if(ListView_GetItemCount(app->details)>0){RECT first,last,client;GetClientRect(app->details,&client);
            hardware_fits=ListView_GetItemRect(app->details,0,&first,LVIR_BOUNDS)&&
                ListView_GetItemRect(app->details,ListView_GetItemCount(app->details)-1,&last,LVIR_BOUNDS)&&first.top>=0&&last.bottom<=client.bottom;}
        layout_expect(note.bottom==expected,"notes panel extends to the available detail-area boundary",passed,failed);
        layout_expect(note.bottom-note.top<=px(app,160)||hardware_fits,"long notes do not shrink the hardware viewport; spare space may expand notes after all rows fit",passed,failed);
        if(ListView_GetItemCount(app->details)<=8&&root.bottom>=px(app, 900))
            layout_expect(note.bottom-note.top>px(app, 160),"short hardware details give spare vertical space to the notes panel",passed,failed);}
    cc_logf("TEST ui.search.bounds label=%ld,%ld,%ld,%ld edit=%ld,%ld,%ld,%ld style=%llx",label.left,label.top,label.right,label.bottom,search.left,search.top,search.right,search.bottom,(unsigned long long)GetWindowLongPtrW(app->search,GWL_STYLE));
    {BOOL label_text=layout_text(app->label,L"搜索：");int center_delta=(label.top+label.bottom)-(search.top+search.bottom);
        cc_logf("TEST ui.search.align label_right=%ld edit_left=%ld center_delta=%d text=%d",
            label.right,search.left,center_delta,label_text);
        layout_expect(label.right<search.left&&label_text&&center_delta>=-2&&center_delta<=2,
        "search label is centered beside the native edit without overlap",passed,failed);
    }
    {int row;BOOL aligned=TRUE;RECT detail_bounds=layout_rect(app->details,app->window);
        RECT client;GetClientRect(app->details,&client);
        for(row=0;row<ListView_GetItemCount(app->details);row++)if(GetWindowLongPtrW(app->field_copy[row],GWL_STYLE)&WS_VISIBLE){
            RECT copy=layout_rect(app->field_copy[row],app->window),value;
            if(!ListView_GetSubItemRect(app->details,row,1,LVIR_BOUNDS,&value)||
                copy.left!=detail_bounds.left+value.right+px(app,CC_DETAIL_COPY_GAP_DIP)||
                copy.right!=detail_bounds.left+client.right-px(app,CC_DETAIL_COPY_RIGHT_DIP)||
                copy.right-copy.left!=px(app,CC_DETAIL_COPY_WIDTH_DIP)||
                copy.top+copy.bottom<2*detail_bounds.top+value.top+value.bottom-1||
                copy.top+copy.bottom>2*detail_bounds.top+value.top+value.bottom+1)aligned=FALSE;
        }
        layout_expect(aligned,"copy buttons share the right edge of the table client area and leave room for the scrollbar",passed,failed);}
    layout_expect(ordered,"title hardware full-value notes are ordered without overlap",passed,failed);
    {RECT footer_label=layout_rect(app->path_label,app->window),card=layout_rect(app->list,app->window);
        layout_expect(footer_label.left==px(app, 16)&&footer_label.top==path.top&&footer_label.bottom==path.bottom&&
            footer_label.right==path.left&&path.left==search.left&&path.bottom<=status.top&&card.bottom<path.top&&
            status.left==0&&status.right==root.right&&status.bottom==root.bottom&&
            layout_class(app->path,L"Static")&&layout_text(app->path,L"data/computers.db"),
            "database footer shares baseline and stays below the card and above status",passed,failed);}
    layout_expect(Header_GetItemCount(ListView_GetHeader(app->details))==2&&
        (GetWindowLongPtrW(app->details,GWL_STYLE)&LVS_NOCOLUMNHEADER)!=0,
        "two hardware columns without redundant visible headings",passed,failed);
    if(ListView_GetItemCount(app->details)>=6){
        BOOL equal=TRUE;for(i=0;i<(unsigned)ListView_GetItemCount(app->details);i++){
            RECT r;if(!ListView_GetItemRect(app->details,(int)i,&r,LVIR_BOUNDS)){equal=FALSE;break;}
            if(i&&r.bottom-r.top!=lastheight)equal=FALSE;lastheight=r.bottom-r.top;
        }
        layout_expect(equal&&lastheight==px(app, CC_HARDWARE_ROW_HEIGHT_DIP),"hardware value rows retain the DevUI 42 DIP baseline when window resizes",passed,failed);
        ListView_EnsureVisible(app->details,ListView_GetItemCount(app->details)-1,FALSE);layout_lines_verify(app, passed,failed);GetClientRect(app->details,&hardware);
        {RECT r;ListView_GetItemRect(app->details,ListView_GetItemCount(app->details)-1,&r,LVIR_BOUNDS);
        cc_logf("TEST ui.scroll.last_row top=%ld bottom=%ld client=%ld items=%d window=%ld",r.top,r.bottom,hardware.bottom,ListView_GetItemCount(app->details),layout_rect(app->details,app->window).bottom-layout_rect(app->details,app->window).top);
        {BOOL visible=r.top>=0&&r.bottom<=hardware.bottom;if(!visible)wsprintfA(layout_failure_context,"[%dx%d rows=%d item=%ld..%ld client=%ld style=%llx]",root.right,root.bottom,ListView_GetItemCount(app->details),r.top,r.bottom,hardware.bottom,(unsigned long long)GetWindowLongPtrW(app->details,GWL_STYLE));layout_expect(visible,"native vertical scrolling reaches last hardware row",passed,failed);}}
        ListView_EnsureVisible(app->details,0,FALSE);
    }
}
static void layout_selection(App *app, int count,unsigned *passed,unsigned *failed) {
    HMENU menu=CreatePopupMenu();BOOL single=count==1,any=count>0;
    ListView_SetItemState(app->list,-1,0,LVIS_SELECTED);
    if(count>0)ListView_SetItemState(app->list,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    if(count>1)ListView_SetItemState(app->list,1,LVIS_SELECTED,LVIS_SELECTED);
    AppendMenuW(menu,MF_STRING,IDM_EDIT,L"Edit");AppendMenuW(menu,MF_STRING,IDM_DUPLICATE,L"Duplicate");AppendMenuW(menu,MF_STRING,IDM_DELETE,L"Delete");
    detail_refresh(app);layout_wait(app);SendMessageW(app->window,WM_INITMENUPOPUP,(WPARAM)menu,0);
    layout_expect((SendMessageW(app->toolbar,TB_ISBUTTONENABLED,IDM_EDIT,0)!=0)==single&&
        SendMessageW(app->toolbar,TB_COMMANDTOINDEX,IDM_DUPLICATE,0)==-1&&
        (SendMessageW(app->toolbar,TB_ISBUTTONENABLED,IDM_DELETE,0)!=0)==any,
        "toolbar edit/delete follow selection and duplicate card button is absent",passed,failed);
    layout_expect(((GetMenuState(menu,IDM_EDIT,MF_BYCOMMAND)&MF_GRAYED)==0)==single&&
        ((GetMenuState(menu,IDM_DUPLICATE,MF_BYCOMMAND)&MF_GRAYED)==0)==single&&
        ((GetMenuState(menu,IDM_DELETE,MF_BYCOMMAND)&MF_GRAYED)==0)==any,
        "context menu actions match toolbar selection state",passed,failed);DestroyMenu(menu);
    layout_expect((single?(ListView_GetItemCount(app->details)>=6&&ListView_GetItemCount(app->details)<=26):ListView_GetItemCount(app->details)==0)&&IsWindowEnabled(app->notes)==single&&
        IsWindowEnabled(app->full_value)==single,
        "details require exactly one selected computer",passed,failed);
    layout_lines_verify(app, passed,failed);
}
static void layout_default_order(App *app, unsigned *passed,unsigned *failed) {
    sqlite3_int64 original[3];unsigned k,token=app->next_token;BOOL numbered=TRUE;
    layout_expect(!GetDlgItem(app->window,IDM_ORDER_UP)&&!GetDlgItem(app->window,IDM_ORDER_DOWN),
        "computer list has no manual reorder controls",passed,failed);
    SendMessageW(app->window,WM_COMMAND,IDM_ORDER_UP,0);SendMessageW(app->window,WM_COMMAND,IDM_ORDER_DOWN,0);
    layout_expect(app->next_token==token&&!command_available(app, IDM_ORDER_UP)&&!command_available(app, IDM_ORDER_DOWN),
        "retired reorder commands cannot modify the database",passed,failed);
    if(app->rows.count!=3)return;
    for(k=0;k<3;k++){
        WCHAR number[32],expected[32];original[k]=app->rows.items[k].id;
        ListView_GetItemText(app->list,(int)k,0,number,CC_COUNT(number));wsprintfW(expected,L"%02u",k+1);
        if(lstrcmpW(number,expected)!=0)numbered=FALSE;
    }
    layout_expect(numbered,"computer list numbers increase downwards automatically",passed,failed);
    SetWindowTextW(app->search,app->rows.items[0].v[0]);layout_wait(app);
    SetWindowTextW(app->search,L"");layout_wait(app);
    layout_expect(app->rows.count==3&&app->rows.items[0].id==original[0]&&app->rows.items[1].id==original[1]&&app->rows.items[2].id==original[2],
        "clearing search restores the existing stable computer order",passed,failed);
}
static void layout_stale_results(App *app, unsigned *passed,unsigned *failed) {
    unsigned i;BOOL ok;
    if(app->rows.count!=3)return;
    for(i=0;i<3;i++){ListView_SetItemState(app->list,-1,0,LVIS_SELECTED);ListView_SetItemState(app->list,(int)i,LVIS_SELECTED,LVIS_SELECTED);detail_refresh(app);}
    ok=layout_wait(app)&&first_selected(app)==2&&layout_text(app->card_title,app->rows.items[2].v[0])&&layout_text(app->notes,app->rows.items[2].v[7]);
    layout_expect(ok,"rapid selection retains final computer text identity",passed,failed);    SetWindowTextW(app->search,L"不存在的测试名称");reload(app, 0);SetWindowTextW(app->search,L"");reload(app, 0);
    layout_expect(layout_wait(app)&&app->rows.count==3,"latest query wins when pending searches are replaced",passed,failed);
}
typedef struct LayoutLock { HANDLE ready,release;WCHAR path[CC_PATH];BOOL ok; } LayoutLock;
static DWORD WINAPI layout_lock_thread(void *context) {
    LayoutLock *test=context;Store store={0};WCHAR err[CC_ERROR];
    test->ok=store_open(&store,test->path,err)&&store_exec(&store,"BEGIN EXCLUSIVE",err);SetEvent(test->ready);
    if(test->ok)WaitForSingleObject(test->release,3000);store_rollback(&store);store_close(&store);return 0;
}

static VOID CALLBACK layout_tick(HWND window,UINT message,UINT_PTR id,DWORD time) {App *app=app_from_window(window);(void)message;(void)id;(void)time;if(app)app->layout_ticks++;}
static void layout_responsive(App *app, unsigned *passed,unsigned *failed) {
    LayoutLock *test=cc_alloc(sizeof(*test));HANDLE thread;DWORD start;MSG msg;BOOL pending=FALSE,ready=FALSE;
    if(!test){layout_expect(FALSE,"allocate external-lock test",passed,failed);return;}
    test->ready=CreateEventW(NULL,TRUE,FALSE,NULL);test->release=CreateEventW(NULL,TRUE,FALSE,NULL);cc_copy(test->path,CC_PATH,app->database);
    thread=test->ready&&test->release?CreateThread(NULL,0,layout_lock_thread,test,0,NULL):NULL;
    if(!thread){layout_expect(FALSE,"start external-lock test thread",passed,failed);if(test->ready)CloseHandle(test->ready);if(test->release)CloseHandle(test->release);cc_free(test);return;}
    start=GetTickCount();while(GetTickCount()-start<7000){
        if(WaitForSingleObject(test->ready,0)==WAIT_OBJECT_0){ready=TRUE;break;}
        MsgWaitForMultipleObjects(0,NULL,FALSE,10,QS_ALLINPUT);while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
    if(ready&&test->ok){
        app->layout_ticks=0;SetTimer(app->window,3,20,layout_tick);reload(app, 0);start=GetTickCount();
        while(GetTickCount()-start<220){MsgWaitForMultipleObjects(0,NULL,FALSE,10,QS_ALLINPUT);while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
        pending=app->query_pending;KillTimer(app->window,3);
    }
    SetEvent(test->release);
    layout_expect(ready&&test->ok&&pending&&app->layout_ticks>=4,"UI timer continues dispatching while database worker waits for external lock",passed,failed);
    layout_expect(layout_wait(app)&&!app->query_pending,"query finishes successfully after external writer releases lock",passed,failed);
    start=GetTickCount();while(WaitForSingleObject(thread,0)==WAIT_TIMEOUT&&GetTickCount()-start<7000){MsgWaitForMultipleObjects(0,NULL,FALSE,10,QS_ALLINPUT);while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
    if(WaitForSingleObject(thread,0)==WAIT_OBJECT_0){CloseHandle(thread);CloseHandle(test->ready);CloseHandle(test->release);cc_free(test);}else layout_expect(FALSE,"external-lock thread exits cleanly",passed,failed);
}
static void layout_multivalue(App *app,unsigned *passed,unsigned *failed) {
    static const WCHAR *const values[]={L"值1",L"值2",L"值3",L"值4",L"值5",L"值6"};
    WCHAR *original[6];int selected=first_selected(app);unsigned field,j;BOOL correct=TRUE,aligned=TRUE;
    if(selected<0)return;
    for(field=0;field<6;field++){
        original[field]=app->rows.items[selected].v[field+1];
        app->rows.items[selected].v[field+1]=L"值1\r\n\r\n值2\n值3\r\n值4\n值5\r\n值6\n忽略第7值";
    }
    detail_refresh(app);layout_wait(app);
    layout_expect(ListView_GetItemCount(app->details)==26,"CPU and board render one value; four multiline fields render at most six",passed,failed);
    for(field=0;field<6;field++){
        unsigned count=field<2?1:6;
        if(app->field_count[field]!=(int)count)correct=FALSE;
        for(j=0;j<count;j++){
            WCHAR *actual=detail_row_value(app,app->field_start[field]+(int)j);RECT rect;
            if(!actual||lstrcmpW(actual,values[j])!=0)correct=FALSE;cc_free(actual);
            if(!ListView_GetSubItemRect(app->details,app->field_start[field]+(int)j,1,LVIR_BOUNDS,&rect)||rect.left!=px(app,CC_DETAIL_LABEL_WIDTH_DIP))aligned=FALSE;
        }
        if(lstrcmpW(app->rows.items[selected].v[field+1],L"值1\r\n\r\n值2\n值3\r\n值4\n值5\r\n值6\n忽略第7值")!=0)correct=FALSE;
    }
    layout_expect(correct,"explicit CRLF LF and empty lines yield six exact values without modifying stored source",passed,failed);
    layout_expect(aligned,"all multiline hardware values share the same native value column",passed,failed);
    for(j=0;j<2;j++){
        SetWindowPos(app->window,NULL,0,0,px(app,j?1180:760),px(app,j?780:480),SWP_NOZORDER|SWP_NOACTIVATE);
        layout_verify(app,passed,failed);
    }
    layout_expect(app->background_color==GetSysColor(COLOR_BTNFACE)&&app->value_color==RGB(255,255,255)&&app->text_color==RGB(25,25,25)&&app->note_color==RGB(255,248,214),
        "normal palette has system chrome, white surfaces, dark text and pale yellow notes",passed,failed);
    for(field=0;field<6;field++)app->rows.items[selected].v[field+1]=original[field];
    detail_refresh(app);layout_wait(app);
}
#include "interactioncheck.inc"
static int layout_selftest(App *app) {
    static const int cases[][2]={{760,480},{860,560},{899,600},{940,600},{1000,700},{1180,780},{1366,768},{1920,1080}};
    unsigned passed=0,failed=0,k;size_t row,count=app->rows.count;RECT before,after;
    layout_failure_length=0;layout_failure_names[0]=0;cc_logf("TEST layout.start native_controls=1 dpi=%d rows=%llu",app->dpi,(unsigned long long)count);
    {NONCLIENTMETRICSW system={0};LOGFONTW body={0};system.cbSize=sizeof(system);
        layout_expect(SystemParametersInfoW(SPI_GETNONCLIENTMETRICS,sizeof(system),&system,0)&&
            GetObjectW(app->font,sizeof(body),&body)==sizeof(body)&&lstrcmpW(body.lfFaceName,system.lfMessageFont.lfFaceName)==0,
            "body uses the configured Windows UI font",&passed,&failed);}
    {LOGFONTW body={0},hardware={0},value={0},note={0};BOOL sizes=
        GetObjectW(app->font,sizeof(body),&body)==sizeof(body)&&
        GetObjectW(app->hardware_font,sizeof(hardware),&hardware)==sizeof(hardware)&&
        GetObjectW((HFONT)SendMessageW(app->details,WM_GETFONT,0,0),sizeof(value),&value)==sizeof(value)&&
        GetObjectW(app->aux_font,sizeof(note),&note)==sizeof(note);
        layout_expect(sizes&&body.lfHeight==-px(app,14)&&hardware.lfHeight==-px(app,14)&&note.lfHeight==-px(app,CC_FONT_AUX_DIP)&&
            value.lfHeight==hardware.lfHeight&&value.lfWeight==body.lfWeight&&hardware.lfWeight==body.lfWeight,
            "hardware values use the regular 14 DIP system font",&passed,&failed);}
    {LOGFONTW body={0};GetObjectW(app->font,sizeof(body),&body);
        layout_expect(layout_font_face(app->field_label[0],body.lfFaceName)&&layout_font_face(app->notes,body.lfFaceName),
            "hardware labels and notes share the Windows UI font",&passed,&failed);}
    {RECT first={0},last={0};WCHAR version[64]={0};
        layout_expect(GetMenu(app->window)==NULL&&SendMessageW(app->toolbar,TB_BUTTONCOUNT,0,0)==6&&
            SendMessageW(app->toolbar,TB_GETRECT,IDM_NEW,(LPARAM)&first)&&
            SendMessageW(app->toolbar,TB_GETRECT,IDM_EXIT,(LPARAM)&last)&&
            first.left>=px(app,CC_LAYOUT_MARGIN_DIP)&&first.right-first.left>=px(app,CC_TOOLBAR_BUTTON_WIDTH_DIP)&&last.left>first.right,
            "six spaced toolbar actions are left aligned with Exit and no main menu",&passed,&failed);
        cc_logf("TEST ui.toolbar.bounds first=%ld..%ld last=%ld..%ld target_width=%d",first.left,first.right,last.left,last.right,px(app,CC_TOOLBAR_BUTTON_WIDTH_DIP));
        SendMessageW(app->status,SB_GETTEXTW,1,(LPARAM)version);
        layout_expect(layout_text(app->db_status,L"在线")&&
            lstrcmpW(version,L"\t\t版本号：" CC_VERSION)==0,"connected database and release version have dedicated footer space",&passed,&failed);}
    layout_expect(layout_class(app->list,WC_LISTVIEWW)&&layout_class(app->details,WC_LISTVIEWW)&&
        layout_class(app->full_value,L"Edit")&&layout_class(app->notes,L"Edit")&&
        layout_class(app->toolbar,TOOLBARCLASSNAMEW),"hardware asset list edits and toolbar are system controls",&passed,&failed);
    layout_expect(!(GetWindowLongPtrW(app->details,GWL_STYLE)&LVS_OWNERDRAWFIXED)&&
        !(ListView_GetExtendedListViewStyle(app->details)&LVS_EX_GRIDLINES)&&
        !(GetWindowLongPtrW(app->details,GWL_EXSTYLE)&WS_EX_CLIENTEDGE),
        "native hardware rows have no owner drawing vertical grid or recessed frame",&passed,&failed);
    {RECT hardware_row;int measured=0;
        if(ListView_GetItemRect(app->details,0,&hardware_row,LVIR_BOUNDS))measured=hardware_row.bottom-hardware_row.top;
        cc_logf("TEST ui.detail_horizontal baseline_dip=42 actual_row_px=%d dpi=%d",measured,app->dpi);
        layout_expect(measured==px(app, CC_HARDWARE_ROW_HEIGHT_DIP),"native ListView uses DevUI 42 DIP hardware rows",&passed,&failed);}
    {HDC dc=GetDC(app->notes);HBRUSH brush=(HBRUSH)SendMessageW(app->window,WM_CTLCOLORSTATIC,(WPARAM)dc,(LPARAM)app->notes);LOGBRUSH b;
        memset(&b,0,sizeof(b));GetObjectW(brush,sizeof(b),&b);ReleaseDC(app->notes,dc);
        layout_expect(b.lbColor==app->note_color&&app->note_color==CC_UI_NOTE&&(GetWindowLongPtrW(app->notes,GWL_STYLE)&ES_READONLY),
            "notes use the pale yellow native readonly Edit background",&passed,&failed);}
    {BOOL ok=ui_palette_apply(app,FALSE);
        layout_expect(ok&&app->background_color==GetSysColor(COLOR_BTNFACE)&&app->value_color==CC_UI_SURFACE&&
            app->text_color==CC_UI_INK&&app->muted_color==CC_UI_MUTED&&app->note_color==CC_UI_NOTE,
            "classic system chrome retains readable text and pale yellow notes",&passed,&failed);}
    {BOOL ok=ui_palette_apply(app, TRUE);HDC dc=GetDC(app->notes);COLORREF text,bg;HBRUSH brush;
        brush=(HBRUSH)SendMessageW(app->window,WM_CTLCOLORSTATIC,(WPARAM)dc,(LPARAM)app->notes);
        text=GetTextColor(dc);bg=GetBkColor(dc);ReleaseDC(app->notes,dc);
        layout_expect(ok&&brush==app->note_brush&&text==GetSysColor(COLOR_WINDOWTEXT)&&bg==GetSysColor(COLOR_WINDOW),
            "high contrast fallback uses system foreground and background for notes",&passed,&failed);
        dc=GetDC(app->card_title);SendMessageW(app->window,WM_CTLCOLORSTATIC,(WPARAM)dc,(LPARAM)app->card_title);text=GetTextColor(dc);ReleaseDC(app->card_title,dc);
        layout_expect(text==GetSysColor(COLOR_WINDOWTEXT),"high contrast title keeps readable system text instead of fixed blue",&passed,&failed);
        ui_refresh(app);}
    {DWORD gdi_before=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),gdi_after;BOOL ok=TRUE;unsigned i;
        for(i=0;i<20;i++)if(!ui_refresh(app))ok=FALSE;
        gdi_after=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
        cc_logf("TEST ui.theme.resource_cycles=20 gdi_before=%lu gdi_after=%lu",gdi_before,gdi_after);
        layout_expect(ok&&gdi_after<=gdi_before+2,"repeated theme refresh does not leak GDI brushes",&passed,&failed);}
    if(count&&ListView_GetItemCount(app->details)==6){RECT item,client;
        SetWindowPos(app->window,NULL,0,0,px(app, 1180),px(app, 780),SWP_NOZORDER|SWP_NOACTIVATE);
        ListView_EnsureVisible(app->details,0,FALSE);GetClientRect(app->details,&client);ListView_GetItemRect(app->details,5,&item,LVIR_BOUNDS);
        cc_logf("TEST ui.default_hardware last_bottom=%ld client_height=%ld dpi=%d",item.bottom,client.bottom,app->dpi);
        layout_expect(item.top>=0&&item.bottom<=client.bottom,"default window displays all six hardware rows without scrolling",&passed,&failed);
        layout_expect(!(GetWindowLongPtrW(app->full_value,GWL_STYLE)&WS_VISIBLE),
            "default short fields avoid a duplicate full-value area",&passed,&failed);}
    for(row=0;row<(count?count:1);row++){
        if(count){ListView_SetItemState(app->list,-1,0,LVIS_SELECTED);ListView_SetItemState(app->list,(int)row,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);detail_refresh(app);layout_wait(app);}
        for(k=0;k<CC_COUNT(cases);k++){
            SetWindowPos(app->window,NULL,0,0,px(app, cases[k][0]),px(app, cases[k][1]),SWP_NOZORDER|SWP_NOACTIVATE);
            cc_logf("TEST layout.case row=%llu window_dip=%dx%d",(unsigned long long)row,cases[k][0],cases[k][1]);layout_verify(app, &passed,&failed);
        }
        if(count)for(k=0;k<(unsigned)ListView_GetItemCount(app->details);k++){
            ListView_SetItemState(app->details,(int)k,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
            {WCHAR *value=detail_row_value(app, (int)k);layout_expect(value&&layout_text(app->full_value,value),
                "hardware row selection exposes the exact displayed value",&passed,&failed);cc_free(value);}
        }
    }
    {
        LayoutWidthProfile narrow=layout_width_profile(app,px(app,760));
        LayoutWidthProfile below=layout_width_profile(app,px(app,899));
        LayoutWidthProfile above=layout_width_profile(app,px(app,900));
        LayoutWidthProfile wide=layout_width_profile(app,px(app,1600));
        layout_expect(narrow.list_width<below.list_width&&below.list_width<=above.list_width&&
            above.list_width-below.list_width<=px(app,1)&&above.gap-below.gap<=px(app,1),
            "left pane grows continuously across the previous breakpoint",&passed,&failed);
        layout_expect(wide.list_width==px(app,CC_LIST_MAX_WIDTH_DIP)&&wide.gap==px(app,CC_LAYOUT_MAX_GAP_DIP),
            "wide windows cap list and gap to leave room for hardware values",&passed,&failed);
        layout_verify(app,&passed,&failed);
    }
    layout_multivalue(app,&passed,&failed);
    interaction_selftest(app, &passed,&failed);
    layout_default_order(app, &passed,&failed);layout_stale_results(app, &passed,&failed);layout_responsive(app, &passed,&failed);
    layout_selection(app, 0,&passed,&failed);
    if(count)layout_selection(app, 1,&passed,&failed);
    if(count>1)layout_selection(app, 2,&passed,&failed);
    layout_expect(!(ListView_GetExtendedListViewStyle(app->list)&LVS_EX_CHECKBOXES),"computer list has no meaningless checkboxes",&passed,&failed);
    if(count){
        WCHAR *longtext=cc_alloc(16000*sizeof(WCHAR)),*original=app->rows.items[0].v[1],*note=app->rows.items[0].v[7];unsigned i;
        layout_selection(app, 1,&passed,&failed);
        if(longtext){
            longtext[0]=0;for(i=0;i<100;i++)cc_cat(longtext,16000,L"中文长字段测试 Intel Core Ultra 7，独立设备和驱动说明。");
            app->rows.items[0].v[1]=longtext;app->rows.items[0].v[7]=longtext;detail_refresh(app);ListView_SetItemState(app->details,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);layout_wait(app);
            for(k=0;k<3;k++){
                SCROLLINFO scroll;SetWindowPos(app->window,NULL,0,0,px(app, cases[k][0]),px(app, cases[k][1]),SWP_NOZORDER|SWP_NOACTIVATE);
                memset(&scroll,0,sizeof(scroll));scroll.cbSize=sizeof(scroll);scroll.fMask=SIF_ALL;
                layout_expect(!GetScrollInfo(app->details,SB_HORZ,&scroll)||scroll.nMax<=(int)scroll.nPage,
                    "long hardware uses a bounded summary and a wrapped full-value reader",&passed,&failed);
                layout_expect(layout_text(app->full_value,longtext)&&layout_text(app->notes,longtext),
                    "long single hardware value and notes retain all original characters",&passed,&failed);
                layout_expect((GetWindowLongPtrW(app->full_value,GWL_STYLE)&WS_VISIBLE)!=0,"long selected hardware exposes complete native reading area",&passed,&failed);
                layout_lines_verify(app, &passed,&failed);
                SendMessageW(app->notes,EM_LINESCROLL,0,10000);
                layout_expect(SendMessageW(app->notes,EM_GETFIRSTVISIBLELINE,0,0)>0,
                    "native note Edit scrolls to long content",&passed,&failed);
                SendMessageW(app->full_value,EM_LINESCROLL,0,10000);
                layout_expect(SendMessageW(app->full_value,EM_GETFIRSTVISIBLELINE,0,0)>0,
                    "native full-value Edit reaches end of long hardware value",&passed,&failed);
                layout_verify(app, &passed,&failed);
            }
            app->rows.items[0].v[1]=original;app->rows.items[0].v[7]=note;cc_free(longtext);detail_refresh(app);layout_wait(app);
        }else layout_expect(FALSE,"allocate long text fixture",&passed,&failed);
    }
    GetClientRect(app->details,&before);SendMessageW(app->window,WM_SIZE,SIZE_MINIMIZED,0);GetClientRect(app->details,&after);
    layout_expect(EqualRect(&before,&after),"minimized notification preserves native detail geometry",&passed,&failed);
    SendMessageW(app->window,WM_SIZE,SIZE_RESTORED,0);layout_verify(app, &passed,&failed);
    detail_refresh(app);layout_wait(app);
    if(failed)cc_logf("TEST layout.failed_cases %s",layout_failure_names);cc_logf("TEST layout.complete passed=%u failed=%u",passed,failed);return failed?1:0;
}
