/* One native in-place editor owns a card snapshot. SQL stays on the worker. */
static void inplace_end(App *app) {
    HWND input=app->inplace.input;
    app->inplace.input=NULL;
    if(input)DestroyWindow(input);
    card_clear(&app->inplace.card);memset(&app->inplace,0,sizeof(app->inplace));
    if(!app->closing){status_update(app);detail_refresh(app);}
}
static void inplace_layout(App *app) {
    RECT r,client;int x,y,width,height;HWND source;
    if(!app->inplace.input)return;
    if(app->inplace.field>0&&app->inplace.field<7&&!app->inplace.full){
        RECT row,last,value;POINT origin={0,0};int field=app->inplace.field-1,index=app->field_start[field];
        ListView_EnsureVisible(app->details,index,FALSE);detail_separators_sync(app);
        if(!ListView_GetItemRect(app->details,index,&row,LVIR_BOUNDS)||
           !ListView_GetSubItemRect(app->details,index,1,LVIR_BOUNDS,&value)||
           !ListView_GetItemRect(app->details,index+app->field_count[field]-1,&last,LVIR_BOUNDS))return;
        GetClientRect(app->details,&client);MapWindowPoints(app->details,app->window,&origin,1);
        r.left=origin.x+value.left;r.right=origin.x+min(value.right,client.right);
        r.top=origin.y+(row.top<0?0:row.top)+px(app,1);
        r.bottom=origin.y+(last.bottom>client.bottom?client.bottom:last.bottom)-px(app,1);
    }else{
        source=app->inplace.field==0?app->card_title:app->inplace.field==7?app->notes:app->full_value;
        GetWindowRect(source,&r);MapWindowPoints(NULL,app->window,(POINT *)&r,2);
        if(app->inplace.field==0){r.top+=px(app, 5);r.bottom-=px(app, 5);}
    }
    x=r.left;y=r.top;width=r.right-r.left;height=r.bottom-r.top;
    height=max(1,height);
    {UiPosition position={app->inplace.input,x,y,max(1,width),height,SWP_SHOWWINDOW};
        ui_place_controls(app->window,&position,1);}
    if(GetWindowLongPtrW(app->inplace.input,GWL_STYLE)&ES_MULTILINE)ui_edit_inset(app, app->inplace.input,4,3);
}
static BOOL inplace_save(App *app) {
    Work *work;WCHAR *value,*original;int length;unsigned i;
    if(!app->inplace.input||app->inplace.saving)return FALSE;
    length=GetWindowTextLengthW(app->inplace.input);
    value=cc_alloc(((size_t)length+1)*sizeof(WCHAR));
    if(!value){cc_copy(app->notice,CC_COUNT(app->notice),L"内存不足，输入已保留，请重试。");status_update(app);return FALSE;}
    GetWindowTextW(app->inplace.input,value,length+1);
    if(app->inplace.field==0){BOOL visible=FALSE;int j;
        for(j=0;value[j];j++)if(value[j]!=L' '&&value[j]!=L'\t'&&value[j]!=L'\r'&&value[j]!=L'\n'){visible=TRUE;break;}
        if(!visible){cc_free(value);cc_copy(app->notice,CC_COUNT(app->notice),L"电脑名称不能为空，请填写后保存。");status_update(app);SetFocus(app->inplace.input);return FALSE;}
    }
    original=cc_crlf(app->inplace.card.v[app->inplace.field]);
    if(!original){cc_free(value);cc_copy(app->notice,CC_COUNT(app->notice),L"内存不足，输入已保留。");status_update(app);return FALSE;}
    if(lstrcmpW(value,original)==0){
        cc_free(original);
        BOOL close_after=app->inplace.close_after;cc_free(value);inplace_end(app);
        status_feedback(app,L"内容未改变");if(close_after)begin_close(app);return TRUE;
    }
    cc_free(original);
    if(length>CC_MAX_TEXT){cc_free(value);cc_copy(app->notice,CC_COUNT(app->notice),L"字段超过32767个字符，请缩短内容后重试，输入已保留。");status_update(app);return FALSE;}
    work=work_new(WORK_SAVE);
    if(!work){cc_free(value);cc_copy(app->notice,CC_COUNT(app->notice),L"内存不足，输入已保留，请重试。");status_update(app);return FALSE;}
    work->card.id=app->inplace.card.id;
    for(i=0;i<CC_VALUES;i++)if(!card_set(&work->card,i,i==(unsigned)app->inplace.field?value:app->inplace.card.v[i])){
        cc_free(value);work_free(work);cc_copy(app->notice,CC_COUNT(app->notice),L"内存不足，输入已保留，请重试。");status_update(app);return FALSE;
    }
    cc_free(value);
    if(!submit_work(app, work,TRUE))return FALSE;
    app->inplace.token=work->token;app->inplace.saving=TRUE;
    EnableWindow(app->inplace.input,FALSE);
    return TRUE;
}
static void inplace_cancel(App *app) {
    if(!app->inplace.input||app->inplace.saving)return;
    inplace_end(app);status_feedback(app,L"已取消编辑，原内容保留");SetFocus(app->details);
}
static void inplace_post_finish(App *app) {
    if(app->inplace.input&&!app->inplace.saving)
        PostMessageW(app->window,WM_CC_INLINE_FINISH,app->inplace.session,0);
}
static LRESULT CALLBACK inplace_proc(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR context) {
    App *app=app_from_window(window);(void)context;
    if(message==WM_NCDESTROY){RemoveWindowSubclass(window,inplace_proc,id);return DefSubclassProc(window,message,w,l);}
    if(message==WM_IME_STARTCOMPOSITION)app->inplace.composing=TRUE;
    if(message==WM_IME_ENDCOMPOSITION){app->inplace.composing=FALSE;if(GetFocus()!=window)inplace_post_finish(app);}
    if(message==WM_KILLFOCUS&&(HWND)w!=window&&!IsChild(window,(HWND)w))inplace_post_finish(app);
    if(message==WM_KEYDOWN&&!app->inplace.composing){
        if(w==VK_ESCAPE){inplace_cancel(app);return 0;}
        if(w==VK_RETURN&&GetKeyState(VK_SHIFT)>=0&&(app->inplace.field!=7||GetKeyState(VK_CONTROL)<0)){inplace_save(app);return 0;}
    }
    return DefSubclassProc(window,message,w,l);
}
static BOOL inplace_message(App *app, MSG *message) {
    HWND focus;
    if(!app->inplace.input)return FALSE;
    focus=GetFocus();
    if(message->message==WM_KEYDOWN&&message->wParam==VK_TAB&&!app->inplace.composing){
        SetFocus(app->window);inplace_post_finish(app);return TRUE;
    }
    if(message->message==WM_KEYDOWN&&message->wParam==VK_ESCAPE&&!app->inplace.composing){inplace_cancel(app);return TRUE;}
    if(focus==app->inplace.input&&(message->message==WM_KEYDOWN||message->message==WM_CHAR||message->message==WM_KEYUP)){
        /* Let Edit/IME own text shortcuts and composition, ahead of app accelerators. */
        if(message->message==WM_KEYDOWN&&message->wParam==VK_RETURN&&!app->inplace.composing&&
           GetKeyState(VK_SHIFT)>=0&&(app->inplace.field!=7||GetKeyState(VK_CONTROL)<0)){
            DispatchMessageW(message);return TRUE;
        }
        TranslateMessage(message);DispatchMessageW(message);return TRUE;
    }
    return FALSE;
}
static void inplace_begin(App *app, int field,BOOL full) {
    int selected=first_selected(app);unsigned i;DWORD style=WS_CHILD|WS_TABSTOP|WS_CLIPSIBLINGS|WS_BORDER;
    if(field<0||field>=CC_FIELDS||app->inplace.input||app->editor||!app->db_ready||!app->query_valid||
       app->busy||app->query_pending||app->closing||ListView_GetSelectedCount(app->list)!=1||selected<0||(size_t)selected>=app->rows.count)return;
    app->inplace.field=field;app->inplace.full=full&&field>0&&field<7;app->inplace.session=++app->inline_sequence;
    app->inplace.card.id=app->rows.items[selected].id;
    for(i=0;i<CC_VALUES;i++)if(!card_set(&app->inplace.card,i,app->rows.items[selected].v[i])){
        card_clear(&app->inplace.card);show_error(app, L"内存不足。");return;
    }
    if(field>=3){style|=ES_MULTILINE|ES_WANTRETURN|ES_AUTOVSCROLL|WS_VSCROLL;}else style|=ES_AUTOHSCROLL|(field==0?ES_CENTER:0);
    if(field>0&&field<7){ListView_SetItemState(app->details,app->field_start[field-1],LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);ListView_EnsureVisible(app->details,app->field_start[field-1],FALSE);}
    app->inplace.input=CreateWindowExW(0,L"EDIT",L"",style,0,0,1,1,app->window,(HMENU)IDC_INLINE,app->instance,NULL);
    if(!app->inplace.input||!SetWindowSubclass(app->inplace.input,inplace_proc,3,0)){
        inplace_end(app);show_error(app, L"无法创建行内编辑框。");return;
    }
    /* Size the empty Edit before text/caret operations: a 1px AUTOHSCROLL Edit
       can retain an end-of-text scroll offset after it is enlarged. */
    inplace_layout(app);
    SendMessageW(app->inplace.input,WM_SETFONT,(WPARAM)(field==0?app->title_font:app->font),TRUE);
    SendMessageW(app->inplace.input,EM_LIMITTEXT,CC_MAX_TEXT*2,0);
    if(!(style&ES_MULTILINE))SendMessageW(app->inplace.input,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(app, 6),px(app, 6)));
    if(!cc_set_edit_text(app->inplace.input,app->inplace.card.v[field])){inplace_end(app);show_error(app,L"无法加载完整编辑内容，原资料未更改。");return;}
    cc_copy(app->notice,CC_COUNT(app->notice),field==0?L"正在编辑电脑名称：点击空白处或 Enter 保存，Esc 撤销。":field==7?L"正在编辑备注：点击空白处或 Ctrl+Enter 保存；Enter 换行，Esc 撤销。":L"正在原位编辑：点击空白处或 Enter 保存；Shift+Enter 换行，Esc 撤销。");
    status_update(app);inplace_layout(app);SetFocus(app->inplace.input);
    SendMessageW(app->inplace.input,EM_SETSEL,0,0);SendMessageW(app->inplace.input,EM_SCROLLCARET,0,0);
    if(style&ES_MULTILINE)ui_edit_inset(app, app->inplace.input,4,3);
    cc_log("INFO card.edit.open operation=inline");
}
static BOOL inplace_result(App *app, Work *work) {
    if(!app->inplace.input||!app->inplace.saving||work->token!=app->inplace.token||work->kind!=WORK_SAVE)return FALSE;
    if(work->ok){BOOL close_after=app->inplace.close_after;inplace_end(app);if(close_after)begin_close(app);}
    else{
        app->inplace.saving=FALSE;app->inplace.close_after=FALSE;
        EnableWindow(app->inplace.input,TRUE);
        cc_copy(app->notice,CC_COUNT(app->notice),L"保存失败，输入已保留：");cc_cat(app->notice,CC_COUNT(app->notice),work->error);
        SetFocus(app->inplace.input);status_update(app);
    }
    return TRUE;
}
static BOOL inplace_close_request(App *app) {
    int answer;
    if(!app->inplace.input)return TRUE;
    if(app->inplace.saving){cc_copy(app->notice,CC_COUNT(app->notice),L"正在保存当前字段，完成后即可关闭。");status_update(app);return FALSE;}
    answer=MessageBoxW(app->window,L"当前字段正在编辑。是否保存后退出？\r\n选择“否”放弃本次修改；“取消”继续编辑。",CC_TITLE,MB_YESNOCANCEL|MB_ICONQUESTION|MB_DEFBUTTON3);
    if(answer==IDCANCEL)return FALSE;
    if(answer==IDYES){app->inplace.close_after=TRUE;if(!inplace_save(app))app->inplace.close_after=FALSE;return FALSE;}
    inplace_cancel(app);return TRUE;
}
