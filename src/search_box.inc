/* The native edit supplies input, clipboard, and accessibility behavior. */
static void ui_search_positions(App *app,UiPosition *positions,int x,int y,int width,int height) {
    const int label_x=x+px(app,41);
    const int field_x=x+px(app,89);
    const int key_width=px(app,57);
    const int key_height=px(app,22);
    const int key_right=x+width-px(app,10);
    const int key_left=key_right-key_width;
    const int field_right=max(field_x+px(app,8),key_left-px(app,12));
    const int inset=px(app,3);
    positions[0]=(UiPosition){app->label,label_x,y,field_x-label_x-px(app,3),height,SWP_NOZORDER};
    app->search_frame=(RECT){field_x,y,field_right,y+height};
    app->search_shortcut=(RECT){key_left,y+(height-key_height)/2,key_right,y+(height+key_height)/2};
    positions[1]=(UiPosition){app->search,field_x+inset,y+inset,
        max(1,field_right-field_x-2*inset),max(1,height-2*inset),SWP_NOZORDER};
}
