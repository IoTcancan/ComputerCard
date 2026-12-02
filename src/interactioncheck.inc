/* Isolated native in-place checks; About appearance was confirmed by the user. */
static void interaction_open(App *app, unsigned field) {
    if(field==0)SendMessageW(app->card_title,WM_LBUTTONDBLCLK,0,0);
    else if(field==7)SendMessageW(app->notes,WM_LBUTTONDBLCLK,0,0);
    else{NMITEMACTIVATE activate;memset(&activate,0,sizeof(activate));activate.hdr.hwndFrom=app->details;
        activate.hdr.code=NM_DBLCLK;activate.iItem=app->field_start[field-1];SendMessageW(app->window,WM_NOTIFY,IDC_DETAILS,(LPARAM)&activate);}
}
static void interaction_selftest(App *app, unsigned *passed,unsigned *failed) {
    static const WCHAR *const labels[]={L"CPU",L"主板",L"内存",L"显卡",L"硬盘",L"网卡"};
    unsigned i,j;size_t count=app->rows.count;sqlite3_int64 computer;Card original={0};BOOL copied=TRUE;
    if(!count)return;
    ListView_SetItemState(app->list,-1,0,LVIS_SELECTED);ListView_SetItemState(app->list,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    detail_refresh(app);layout_wait(app);computer=app->rows.items[0].id;
    for(i=0;i<CC_VALUES;i++)if(!card_set(&original,i,app->rows.items[0].v[i]))copied=FALSE;
    if(!copied){card_clear(&original);layout_expect(FALSE,"allocate in-place fixture",passed,failed);return;}
    for(i=0;i<6;i++)layout_expect(layout_text(app->field_label[i],labels[i]),"six global hardware labels use the requested standard names",passed,failed);
    for(i=0;i<CC_FIELDS;i++){
        BOOL same=TRUE;int selected;RECT input,client;unsigned token;
        interaction_open(app, i);token=app->next_token;
        if(!app->inplace.input){layout_expect(FALSE,"double click creates in-place edit",passed,failed);continue;}
        for(j=0;j<CC_VALUES;j++)if(lstrcmpW(app->inplace.card.v[j],original.v[j])!=0)same=FALSE;
        layout_expect(!app->editor&&layout_class(app->inplace.input,L"Edit")&&GetParent(app->inplace.input)==app->window&&
            app->inplace.field==(int)i&&same&&layout_text(app->inplace.input,original.v[i]),
            "double click edits exact original field in main window without modal dialog or truncated hidden fields",passed,failed);
        {RECT edit_client;LRESULT first=SendMessageW(app->inplace.input,EM_GETFIRSTVISIBLELINE,0,0);
            GetClientRect(app->inplace.input,&edit_client);
            layout_expect(first==0&&edit_client.right>px(app, 100),
                "opening editor reveals the beginning of the original text at final usable width",passed,failed);}
        layout_expect(!IsWindowEnabled(app->list)&&!IsWindowEnabled(app->search)&&!command_available(app, IDM_DELETE)&&!command_available(app, IDM_EDIT),
            "unsaved field locks conflicting selection search and destructive actions",passed,failed);
        layout_expect(IsWindowEnabled(app->details),"editing keeps native detail viewport enabled without a grey disabled scroll track",passed,failed);
        if(i>0&&i<7){RECT edit=layout_rect(app->inplace.input,app->window),detail=layout_rect(app->details,app->window),value;
            layout_expect(ListView_GetSubItemRect(app->details,app->field_start[i-1],1,LVIR_BOUNDS,&value)&&
                edit.right==detail.left+value.right,"in-place editor stays within the table value column",passed,failed);
            layout_expect((GetWindowLongPtrW(app->field_copy[app->field_start[i-1]],GWL_STYLE)&WS_VISIBLE)!=0,
                "copy column remains visible while a hardware field is edited",passed,failed);}
        if(i>=3&&i<7){
            RECT format;HDC dc=GetDC(app->inplace.input);TEXTMETRICW metrics;HFONT old;
            old=(HFONT)SelectObject(dc,(HFONT)SendMessageW(app->inplace.input,WM_GETFONT,0,0));
            memset(&metrics,0,sizeof(metrics));GetTextMetricsW(dc,&metrics);SelectObject(dc,old);ReleaseDC(app->inplace.input,dc);
            SendMessageW(app->inplace.input,EM_GETRECT,0,(LPARAM)&format);
            {int lines=(int)SendMessageW(app->inplace.input,EM_GETLINECOUNT,0,0);BOOL overflow=lines*metrics.tmHeight>(format.bottom-format.top)+(metrics.tmHeight/2);
                cc_logf("TEST ui.inline.overflow field=%u lines=%d line_px=%ld usable_height=%ld scrollbar=%d format=%ld..%ld edit=%d..%d",i,lines,metrics.tmHeight,format.bottom-format.top,ui_vertical_scroll_visible(app->inplace.input),format.top,format.bottom,layout_rect(app->inplace.input,app->window).top,layout_rect(app->inplace.input,app->window).bottom);
                wsprintfA(layout_failure_context,"[field=%u lines=%d line=%ld area=%ld scroll=%d]",i,lines,metrics.tmHeight,format.bottom-format.top,ui_vertical_scroll_visible(app->inplace.input));
                layout_expect(ui_vertical_scroll_visible(app->inplace.input)==overflow,
                    "hardware editor scrollbar matches actual wrapped content overflow",passed,failed);}
            SetWindowTextW(app->inplace.input,L"短硬件值");ui_edit_inset(app, app->inplace.input,4,3);
            {int short_lines=(int)SendMessageW(app->inplace.input,EM_GETLINECOUNT,0,0);BOOL short_scroll=ui_vertical_scroll_visible(app->inplace.input);
                cc_logf("TEST ui.inline.short field=%u lines=%d scroll=%d style=%llx",i,short_lines,short_scroll,
                    (unsigned long)(DWORD)GetWindowLongPtrW(app->inplace.input,GWL_STYLE));
                wsprintfA(layout_failure_context,"[field=%u lines=%d scroll=%d style=%08lx]",i,short_lines,short_scroll,
                    (unsigned long)(DWORD)GetWindowLongPtrW(app->inplace.input,GWL_STYLE));
                layout_expect(short_lines==1&&!short_scroll,"one short hardware line has no empty vertical scrollbar",passed,failed);}
            SetWindowTextW(app->inplace.input,L"1\r\n2\r\n3\r\n4\r\n5\r\n6\r\n7\r\n8\r\n9\r\n10");
            ui_edit_inset(app, app->inplace.input,4,3);
            layout_expect(ui_vertical_scroll_visible(app->inplace.input),
                "overflowing hardware edit retains native vertical scrolling",passed,failed);
        }
        {LOGFONTW body={0};GetObjectW(app->font,sizeof(body),&body);
            layout_expect(layout_font_face(app->inplace.input,body.lfFaceName),"inline editor uses the Windows UI font",passed,failed);}
        SetWindowTextW(app->inplace.input,L"取消测试，不应保存");
        SetWindowPos(app->window,NULL,0,0,px(app, 760),px(app, 480),SWP_NOZORDER|SWP_NOACTIVATE);
        GetWindowRect(app->inplace.input,&input);GetWindowRect(app->window,&client);
        layout_expect(input.left>=client.left&&input.right<=client.right&&input.bottom>input.top&&
            (GetWindowLongPtrW(app->inplace.input,GWL_STYLE)&WS_VISIBLE),"button-free in-place editor stays within smallest window",passed,failed);
        SendMessageW(app->inplace.input,WM_KEYDOWN,VK_ESCAPE,0);
        selected=first_selected(app);layout_expect(!app->inplace.input&&!app->editor&&app->next_token==token&&selected>=0&&
            lstrcmpW(app->rows.items[selected].v[i],original.v[i])==0,"Escape cancels without queuing a database write",passed,failed);
        interaction_open(app, i);if(!app->inplace.input)continue;
        SetWindowTextW(app->inplace.input,i==0?L"专业办公电脑-原位测试":L"原位编辑 中文硬件与备注\r\n第二行：保留完整内容");
        SendMessageW(app->window,WM_LBUTTONDOWN,0,0);layout_wait(app);selected=first_selected(app);same=selected>=0&&app->rows.items[selected].id==computer;
        for(j=0;j<CC_VALUES&&same;j++)if(lstrcmpW(app->rows.items[selected].v[j],j==i?
            (i==0?L"专业办公电脑-原位测试":L"原位编辑 中文硬件与备注\r\n第二行：保留完整内容"):original.v[j])!=0)same=FALSE;
        layout_expect(!app->inplace.input&&same&&app->rows.count==count,"blank-area click saves only edited field by stable ID and preserves other eighteen values",passed,failed);
        interaction_open(app, i);if(app->inplace.input){SetWindowTextW(app->inplace.input,original.v[i]);SendMessageW(app->window,WM_LBUTTONDOWN,0,0);layout_wait(app);}
        selected=first_selected(app);layout_expect(selected>=0&&lstrcmpW(app->rows.items[selected].v[i],original.v[i])==0,"restore fixture using normal in-place save and worker reload",passed,failed);
    }
    {int selected=first_selected(app);unsigned token=app->next_token;WCHAR *saved=selected>=0?app->rows.items[selected].v[6]:NULL;
        if(selected>=0){
            app->rows.items[selected].v[6]=L"网卡1\n网卡2\r网卡3\r\n网卡4";detail_refresh(app);interaction_open(app,6);
            layout_expect(app->inplace.input&&layout_text(app->inplace.input,L"网卡1\r\n网卡2\r\n网卡3\r\n网卡4")&&
                SendMessageW(app->inplace.input,EM_GETLINECOUNT,0,0)>=4,"LF CR and CRLF imported values appear as separate lines in native inline Edit",passed,failed);
            if(app->inplace.input)inplace_save(app);
            layout_expect(!app->inplace.input&&app->next_token==token&&lstrcmpW(app->rows.items[selected].v[6],L"网卡1\n网卡2\r网卡3\r\n网卡4")==0,
                "entering and leaving newline-normalized editor queues no write and preserves exact stored source",passed,failed);
            app->rows.items[selected].v[6]=saved;detail_refresh(app);
        }
    }
    interaction_open(app, 0);
    if(app->inplace.input){unsigned token=app->next_token;SetWindowTextW(app->inplace.input,L" \t ");inplace_save(app);
        layout_expect(app->inplace.input&&!app->inplace.saving&&app->next_token==token&&app->notice[0],"blank name stays editable with visible error and no write",passed,failed);inplace_cancel(app);}
    interaction_open(app, 1);
    if(app->inplace.input){Work failure;unsigned token=app->next_token;memset(&failure,0,sizeof(failure));
        SendMessageW(app->inplace.input,WM_IME_STARTCOMPOSITION,0,0);SendMessageW(app->inplace.input,WM_KEYDOWN,VK_RETURN,0);
        layout_expect(app->inplace.input&&!app->inplace.saving&&app->next_token==token,"IME confirmation does not submit a field while composing",passed,failed);
        SendMessageW(app->inplace.input,WM_IME_ENDCOMPOSITION,0,0);SetWindowTextW(app->inplace.input,L"失败后保留的内容");
        app->inplace.saving=TRUE;app->inplace.token=token+1;failure.kind=WORK_SAVE;failure.token=token;
        layout_expect(!inplace_result(app, &failure),"stale save result cannot close another in-place session",passed,failed);
        failure.token=app->inplace.token;cc_copy(failure.error,CC_ERROR,L"模拟数据库锁错误");inplace_result(app, &failure);
        layout_expect(app->inplace.input&&!app->inplace.saving&&IsWindowEnabled(app->inplace.input)&&
            layout_text(app->inplace.input,L"失败后保留的内容")&&app->notice[0],"failed-result recovery keeps input for retry without buttons",passed,failed);inplace_cancel(app);
    }
    interaction_open(app, 7);
    if(app->inplace.input){SetWindowTextW(app->inplace.input,L"备注第一行");SendMessageW(app->inplace.input,WM_CHAR,L'\r',0);
        layout_expect(app->inplace.input&&!app->inplace.saving&&SendMessageW(app->inplace.input,EM_GETLINECOUNT,0,0)>1,
            "Enter in notes inserts newline without implicit save",passed,failed);inplace_cancel(app);}
    SetWindowPos(app->window,NULL,0,0,px(app, 1180),px(app, 780),SWP_NOZORDER|SWP_NOACTIVATE);
    interaction_open(app, 1);if(app->inplace.input){SetWindowTextW(app->inplace.input,L"Enter保存测试");SendMessageW(app->inplace.input,WM_KEYDOWN,VK_RETURN,0);layout_wait(app);
        int selected=first_selected(app);if(app->inplace.input||selected<0||lstrcmpW(app->rows.items[selected].v[1],L"Enter保存测试")!=0)wsprintfA(layout_failure_context,"[input=%d selected=%d token=%u saving=%d]",app->inplace.input!=NULL,selected,app->next_token,app->inplace.saving);layout_expect(!app->inplace.input&&selected>=0&&lstrcmpW(app->rows.items[selected].v[1],L"Enter保存测试")==0,"Enter saves a hardware field through the worker",passed,failed);
        interaction_open(app, 1);if(app->inplace.input){SetWindowTextW(app->inplace.input,original.v[1]);inplace_save(app);layout_wait(app);}}
    ListView_SetItemState(app->details,app->field_start[5],LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    SendMessageW(app->window,WM_LBUTTONDOWN,0,0);layout_wait(app);
    layout_expect(ListView_GetSelectedCount(app->details)==0&&ListView_GetNextItem(app->details,-1,LVNI_FOCUSED)==-1&&
        !(GetWindowLongPtrW(app->details,GWL_STYLE)&LVS_SHOWSELALWAYS),
        "blank-area click clears hardware selection focus and inactive grey background",passed,failed);
    card_clear(&original);
    layout_expect(LoadImageW(app->instance,MAKEINTRESOURCEW(IDI_COMPUTER),IMAGE_ICON,0,0,LR_DEFAULTSIZE|LR_SHARED)!=NULL&&
        SendMessageW(app->toolbar,TB_COMMANDTOINDEX,IDM_ABOUT,0)>=0,
        "About toolbar button remains accessible with the application icon resource",passed,failed);
}
