#include "csv.h"

typedef struct Buffer { char *p; size_t n,cap; } Buffer;
static BOOL add(Buffer *b, const char *s, size_t n) {
    if(b->n+n+1>b->cap) {
        size_t cap=b->cap?b->cap*2:4096;char *p;
        if(cap<b->n+n+1) cap=b->n+n+1;
        if(cap>128*1024*1024) return FALSE;
        p=cc_alloc(cap);if(!p)return FALSE;
        if(b->n)memcpy(p,b->p,b->n);cc_free(b->p);b->p=p;b->cap=cap;
    }
    memcpy(b->p+b->n,s,n);b->n+=n;b->p[b->n]=0;return TRUE;
}
static BOOL field(Buffer *b, const WCHAR *w) {
    char *s=cc_utf8(w?w:L"");size_t i;BOOL ok=TRUE;
    if(!s) return FALSE;
    ok=add(b,"\"",1);
    for(i=0;s[i]&&ok;i++) {if(s[i]=='"')ok=add(b,"\"",1);if(ok)ok=add(b,s+i,1);}
    if(ok)ok=add(b,"\"",1);cc_free(s);return ok;
}
BOOL csv_export(const CardList *list, const WCHAR *path, WCHAR *err) {
    Buffer b={0};size_t row;unsigned col;BOOL ok=TRUE;
    if(!add(&b,"\xef\xbb\xbf",3))ok=FALSE;
    for(row=0;row<=list->count&&ok;row++) {
        for(col=0;col<CC_VALUES&&ok;col++) {
            if(col)ok=add(&b,",",1);
            if(ok)ok=field(&b,row?list->items[row-1].v[col]:cc_labels[col]);
        }
        if(ok)ok=add(&b,"\r\n",2);
    }
    if(!ok){cc_free(b.p);cc_error(err,L"导出数据过大或内存不足。");return FALSE;}
    ok=cc_replace_file(path,b.p,b.n,err);cc_free(b.p);
    return ok;
}
/* Strict RFC 4180-style reader: quoted newlines, escaped quotes, CRLF or LF. */
static BOOL parse_field(const char *p, size_t n, size_t *at, WCHAR **value, int *end, WCHAR *err) {
    Buffer b={0};BOOL quoted=FALSE,closed=FALSE;size_t i=*at;
    *value=NULL;*end=0;
    if(i<n&&p[i]=='"'){quoted=TRUE;i++;}
    while(i<n) {
        char c=p[i];
        if(quoted) {
            if(c=='"') {
                if(i+1<n&&p[i+1]=='"'){if(!add(&b,"\"",1))goto memory;i+=2;continue;}
                i++;closed=TRUE;break;
            }
            if(!c)goto bad;
            if(!add(&b,p+i,1))goto memory;i++;
        } else {
            if(c==','||c=='\r'||c=='\n')break;
            if(c=='"'||!c)goto bad;
            if(!add(&b,p+i,1))goto memory;i++;
        }
        if(b.n>CC_MAX_TEXT*4)goto bad;
    }
    if(quoted&&!closed)goto bad;
    if(i<n) {
        if(p[i]==','){*end=1;i++;}
        else if(p[i]=='\n'){*end=2;i++;}
        else if(p[i]=='\r'){i++;if(i<n&&p[i]=='\n')i++;*end=2;}
        else goto bad;
    }
    *value=cc_wide(b.p?b.p:"",(int)b.n);cc_free(b.p);
    if(!*value||lstrlenW(*value)>CC_MAX_TEXT){cc_free(*value);*value=NULL;cc_error(err,L"CSV 包含无效 UTF-8 或字段超过 32767 个字符。");return FALSE;}
    *at=i;return TRUE;
bad:
    cc_free(b.p);cc_error(err,L"CSV 格式错误：请检查引号、字段长度和列数。");return FALSE;
memory:
    cc_free(b.p);cc_error(err,L"内存不足。");return FALSE;
}
BOOL csv_import(Store *store, const WCHAR *path, size_t *count, WCHAR *err) {
    char *p=NULL;size_t n,at=0,row=0;BOOL ok=FALSE;int end=0;
    *count=0;
    if(!cc_read_file(path,&p,&n,err))return FALSE;
    if(n>=3&&(unsigned char)p[0]==0xef&&(unsigned char)p[1]==0xbb&&(unsigned char)p[2]==0xbf)at=3;
    if(at==n){cc_error(err,L"CSV 文件为空。");cc_free(p);return FALSE;}
    if(!store_exec(store,"BEGIN IMMEDIATE",err)){cc_free(p);return FALSE;}
    {unsigned columns=0;
    while(at<n) {
        Card card={0};unsigned col=0;
        do {
            if(col==CC_VALUES){card_clear(&card);cc_error(err,L"CSV 列数过多。");goto finish;}
            if(!parse_field(p,n,&at,&card.v[col],&end,err)){card_clear(&card);goto finish;}
            col++;
        } while(end==1);
        if(row==0) {
            if(col!=CC_FIELDS&&col!=CC_VALUES){card_clear(&card);cc_error(err,L"CSV 需要八列基础字段或十九列（含 CPU 详情）。");goto finish;}
            columns=col;
            for(col=0;col<columns;col++)if(lstrcmpW(card.v[col],cc_labels[col])!=0&&!(col==1&&lstrcmpW(card.v[col],L"处理器CPU")==0)){card_clear(&card);cc_error(err,L"CSV 表头不匹配，请先导出模板。");goto finish;}
        } else if(col!=columns||!store_save(store,&card,err)){card_clear(&card);if(col!=columns)cc_error(err,L"CSV 数据列数与表头不一致。");goto finish;}
        card_clear(&card);row++;
    }}
    ok=store_exec(store,"COMMIT",err);
finish:
    if(!ok)store_rollback(store);
    else *count=row?row-1:0;
    cc_free(p);return ok;
}
