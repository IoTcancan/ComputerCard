/* UI commands share one availability policy across menus and event entry points. */
static BOOL command_available(App *app, UINT id) {
    UINT selected=ListView_GetSelectedCount(app->list);
    if(app->inplace.input)return id==IDM_ABOUT||id==IDM_EXIT;
    BOOL ready=app->db_ready&&app->query_valid&&!app->busy&&!app->query_pending&&!app->closing&&!app->editor;
    switch(id){
    case IDM_NEW:case IDM_COLLECT:case IDM_IMPORT:case IDM_EXPORT:case IDM_IMPORT_JSON:case IDM_EXPORT_JSON:case IDM_BACKUP:case IDM_RESTORE:
    return ready;
    case IDM_ORDER_UP:case IDM_ORDER_DOWN:return FALSE;
    case IDM_EDIT:case IDM_DUPLICATE:case IDM_PREVIEW:case IDM_PREVIEW_COVER:return ready&&selected==1;
    case IDM_DELETE:case IDM_COPYTEXT:return ready&&selected>0;
    case IDM_SELECTALL:return !app->closing&&app->rows.count>0;
    default:return !app->closing;
    }
}
static void menu_update(App *app, HMENU menu) {
    static const UINT commands[]={IDM_NEW,IDM_COLLECT,IDM_IMPORT,IDM_EXPORT,IDM_IMPORT_JSON,IDM_EXPORT_JSON,IDM_BACKUP,IDM_RESTORE,
        IDM_EDIT,IDM_DUPLICATE,IDM_DELETE,IDM_COPYTEXT,IDM_SELECTALL,IDM_PREVIEW_COVER};
    unsigned i;
    for(i=0;i<CC_COUNT(commands);i++)
        if(GetMenuState(menu,commands[i],MF_BYCOMMAND)!=(UINT)-1)
            EnableMenuItem(menu,commands[i],MF_BYCOMMAND|(command_available(app, commands[i])?MF_ENABLED:MF_GRAYED));
}
static void list_context_menu(App *app, POINT screen,BOOL hit_test) {
    static const UINT ids[]={IDM_NEW,IDM_EDIT,IDM_DUPLICATE,IDM_PREVIEW_COVER,IDM_COPYTEXT,IDM_DELETE};
    static const WCHAR *const labels[]={L"新增名片",L"编辑名片",L"复制名片",L"预览名片 2",L"复制为文本",L"删除"};

    static const UINT data_ids[]={IDM_IMPORT,IDM_EXPORT,IDM_IMPORT_JSON,IDM_EXPORT_JSON,IDM_BACKUP,IDM_RESTORE,IDM_DATADIR};
    static const WCHAR *const data_labels[]={L"导入 CSV…",L"导出 CSV…",L"导入 JSON…",L"导出 JSON…",L"备份数据库…",L"恢复数据库…",L"打开数据目录"};
    HMENU menu,data_menu;UINT id;unsigned i,token;int index;
    if(app->context_active||app->closing||app->inplace.input)return;
    if(hit_test){
        LVHITTESTINFO hit;memset(&hit,0,sizeof(hit));hit.pt=screen;ScreenToClient(app->list,&hit.pt);
        index=ListView_HitTest(app->list,&hit);
        if(index>=0&&(size_t)index<app->rows.count){
            if(!(ListView_GetItemState(app->list,index,LVIS_SELECTED)&LVIS_SELECTED))
                ListView_SetItemState(app->list,-1,0,LVIS_SELECTED);
            ListView_SetItemState(app->list,index,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        }else ListView_SetItemState(app->list,-1,0,LVIS_SELECTED|LVIS_FOCUSED);
    }
    SetFocus(app->list);
    if(screen.x==-1&&screen.y==-1){
        RECT row;index=first_selected(app);screen.x=px(app, 12);screen.y=px(app, 12);
        if(index>=0&&ListView_GetItemRect(app->list,index,&row,LVIR_BOUNDS)){screen.x=row.left+px(app, 16);screen.y=row.bottom;}
        ClientToScreen(app->list,&screen);
    }
    menu=CreatePopupMenu();
    if(!menu){cc_log("ERROR ui.context.create");show_error(app, L"无法打开右键菜单。");return;}
    for(i=0;i<CC_COUNT(ids);i++)if(!AppendMenuW(menu,MF_STRING,ids[i],labels[i])){
        DestroyMenu(menu);cc_log("ERROR ui.context.append");show_error(app, L"无法创建右键菜单项。");return;
    }
    data_menu=CreatePopupMenu();
    if(!data_menu||!AppendMenuW(menu,MF_POPUP,(UINT_PTR)data_menu,L"数据管理")){
        if(data_menu)DestroyMenu(data_menu);
        DestroyMenu(menu);show_error(app,L"无法打开数据管理菜单。");return;
    }
    for(i=0;i<CC_COUNT(data_ids);i++)if(!AppendMenuW(data_menu,MF_STRING,data_ids[i],data_labels[i])){
        DestroyMenu(menu);show_error(app,L"无法创建数据管理菜单项。");return;
    }
    menu_update(app,data_menu);
    menu_update(app, menu);status_update(app);token=app->query_token;app->context_active=TRUE;
    id=(UINT)TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,screen.x,screen.y,0,app->window,NULL);
    app->context_active=FALSE;DestroyMenu(menu);
    if(!id||app->closing)return;
    /* A nested popup loop may receive a newer query. Never apply its old action to new rows. */
    if(token!=app->query_token){
        cc_copy(app->notice,CC_COUNT(app->notice),L"列表已更新，请重新选择电脑后操作。");status_update(app);return;
    }
    command(app, id);
}
static LRESULT CALLBACK detail_edit_proc(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR field) {
    App *app=app_from_window(window);
    if(message==WM_NCDESTROY){RemoveWindowSubclass(window,detail_edit_proc,id);return DefSubclassProc(window,message,w,l);}
    if(message==WM_LBUTTONDOWN&&app->inplace.input){SetFocus(app->window);inplace_post_finish(app);return 0;}
    if(message==WM_LBUTTONDBLCLK){
        int target=(int)field;
        if(target==CC_FIELDS){int row=ListView_GetNextItem(app->details,-1,LVNI_SELECTED);target=detail_field(app, row)>=0?detail_field(app, row)+1:-1;}
        if(target>=0&&target<CC_FIELDS)inplace_begin(app, target,window==app->full_value||window==app->value_label);
        return 0;
    }
    if(window==app->card_title&&message==WM_HSCROLL){card_title_scroll(app,LOWORD(w));return 0;}
    if(message==WM_CONTEXTMENU&&window==app->card_title)
        return SendMessageW(app->window,message,(WPARAM)window,l);
    return DefSubclassProc(window,message,w,l);
}
static BOOL detail_edit_bind(App *app) {
    HWND controls[]={app->card_title,app->notes,app->note_label,app->full_value,app->value_label};
    const DWORD_PTR fields[]={0,7,7,CC_FIELDS,CC_FIELDS};unsigned i;
    for(i=0;i<CC_COUNT(controls);i++)if(!SetWindowSubclass(controls[i],detail_edit_proc,2,fields[i])){
        cc_logf("ERROR ui.detail.edit.bind");return FALSE;
    }
    for(i=0;i<6;i++)if(!SetWindowSubclass(app->field_label[i],detail_edit_proc,2,i+1)){
        cc_logf("ERROR ui.detail.edit.bind");return FALSE;
    }
    return TRUE;
}
