#include "json.h"

/* Compatibility with the portable file reader. */
#define CC_JSON_MAX_BYTES (64*1024*1024)

static BOOL json_read_card(sqlite3_stmt *fields,sqlite3_stmt *rows,Card *card,WCHAR *err) {
    int rc=store_reset(fields);
    if(rc==SQLITE_OK)rc=sqlite3_bind_value(fields,1,sqlite3_column_value(rows,0));
    if(rc==SQLITE_OK)while((rc=sqlite3_step(fields))==SQLITE_ROW){
        const char *key=(const char *)sqlite3_column_text(fields,0);
        int length=sqlite3_column_bytes(fields,0);
        unsigned field;
        if(!key)break;
        for(field=0;field<CC_VALUES;field++)
            if((size_t)length==strlen(cc_columns[field])&&!memcmp(key,cc_columns[field],(size_t)length))break;
        if(field==CC_VALUES)continue;
        if(card->v[field]||sqlite3_column_type(fields,1)!=SQLITE_TEXT)break;
        card->v[field]=store_column_text(fields,1);
        if(!card->v[field]||lstrlenW(card->v[field])>CC_MAX_TEXT)break;
    }
    if(rc==SQLITE_DONE)return TRUE;
    cc_error(err,L"JSON 字段必须为文本，且不能重复、包含空字符或超过 32767 个字符。");
    return FALSE;
}

BOOL card_json_import(Store *store,const WCHAR *path,size_t *count,WCHAR *err) {
    sqlite3_stmt *check=NULL,*rows=NULL,*fields=NULL;
    char *file=NULL,*text;
    size_t bytes,row_count=0;
    int rc;
    BOOL ok=FALSE,transaction=FALSE;
    *count=0;
    if(!cc_read_file(path,&file,&bytes,err))return FALSE;
    text=file;
    if(bytes>=3&&!memcmp(text,"\xef\xbb\xbf",3)){text+=3;bytes-=3;}
    cc_error(err,L"JSON 必须是 UTF-8 编码的名片数组，例如 [{\"name\":\"办公电脑\"}]。");
    if(!bytes||memchr(text,0,bytes)||!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,(int)bytes,NULL,0))goto done;
    rc=sqlite3_prepare_v2(store->db,"SELECT CASE WHEN json_valid(?1) THEN json_type(?1)='array' ELSE 0 END",-1,&check,NULL);
    if(rc!=SQLITE_OK||sqlite3_bind_text(check,1,text,(int)bytes,SQLITE_STATIC)!=SQLITE_OK||
       sqlite3_step(check)!=SQLITE_ROW||!sqlite3_column_int(check,0))goto done;
    store_finish(check,SQLITE_OK);check=NULL;
    cc_error(err,L"无法读取 JSON 记录。");
    if(sqlite3_prepare_v2(store->db,"SELECT value, type='object' FROM json_each(?1)",-1,&rows,NULL)!=SQLITE_OK||
       sqlite3_bind_text(rows,1,text,(int)bytes,SQLITE_STATIC)!=SQLITE_OK||
       sqlite3_prepare_v2(store->db,"SELECT key, atom FROM json_each(?1)",-1,&fields,NULL)!=SQLITE_OK)goto done;
    if(!store_exec(store,"BEGIN IMMEDIATE",err))goto done;
    transaction=TRUE;
    while((rc=sqlite3_step(rows))==SQLITE_ROW){
        Card card={0};
        BOOL valid=sqlite3_column_int(rows,1)!=0;
        if(!valid)cc_error(err,L"JSON 数组中的每条名片必须是对象。");
        else valid=json_read_card(fields,rows,&card,err)&&store_save(store,&card,err);
        card_clear(&card);
        if(!valid)goto done;
        row_count++;
    }
    if(rc==SQLITE_DONE){
        store_finish(fields,SQLITE_OK);fields=NULL;
        store_finish(rows,SQLITE_OK);rows=NULL;
        ok=store_exec(store,"COMMIT",err);
    }else cc_error(err,L"读取 JSON 名片时出错，未导入任何记录。");
done:
    store_finish(check,SQLITE_OK);
    store_finish(fields,SQLITE_OK);
    store_finish(rows,SQLITE_OK);
    if(transaction&&!ok)store_rollback(store);
    if(ok)*count=row_count;
    cc_free(file);
    return ok;
}

BOOL card_json_export(Store *store,const CardList *list,const WCHAR *path,WCHAR *err) {
    sqlite3_stmt *record=NULL;
    sqlite3_str *literal=sqlite3_str_new(store->db),*output;
    char *sql,*text;
    size_t index;
    unsigned field;
    int rc,bytes;
    BOOL ok=FALSE;
    sqlite3_str_appendall(literal,"SELECT json_object(");
    for(field=0;field<CC_VALUES;field++)
        sqlite3_str_appendf(literal,"%s%Q,?%u",field?",":"",cc_columns[field],field+1);
    sqlite3_str_appendall(literal,")");
    sql=sqlite3_str_finish(literal);
    rc=sql?sqlite3_prepare_v2(store->db,sql,-1,&record,NULL):SQLITE_NOMEM;
    sqlite3_free(sql);
    output=sqlite3_str_new(store->db);
    sqlite3_str_appendall(output,"[");
    for(index=0;index<list->count&&rc==SQLITE_OK;index++){
        const char *object;
        for(field=0;field<CC_VALUES&&rc==SQLITE_OK;field++)
            rc=store_bind_text(record,(int)field+1,list->items[index].v[field]);
        if(rc==SQLITE_OK)rc=sqlite3_step(record);
        if(rc!=SQLITE_ROW)break;
        object=(const char *)sqlite3_column_text(record,0);
        bytes=sqlite3_column_bytes(record,0);
        if(!object){rc=SQLITE_NOMEM;break;}
        if(sqlite3_str_length(output)>CC_JSON_MAX_BYTES-bytes-8){rc=SQLITE_TOOBIG;break;}
        sqlite3_str_appendall(output,index?",\n  ":"\n  ");
        sqlite3_str_append(output,object,bytes);
        rc=sqlite3_str_errcode(output);
        if(rc==SQLITE_OK)rc=store_reset(record);
    }
    rc=store_finish(record,rc);
    if(rc==SQLITE_DONE||rc==SQLITE_ROW)rc=SQLITE_ERROR;
    sqlite3_str_appendall(output,list->count?"\n]\n":"]\n");
    bytes=sqlite3_str_length(output);
    text=sqlite3_str_finish(output);
    if(rc==SQLITE_OK&&text)ok=cc_replace_file(path,text,(size_t)bytes,err);
    else cc_error(err,rc==SQLITE_TOOBIG?L"JSON 文件超过 64 MB，请缩小导出范围。":L"无法生成 JSON 文件。");
    sqlite3_free(text);
    return ok;
}
