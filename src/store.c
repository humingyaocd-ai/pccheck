#include "model.h"

static I letter(W c) { return (c>='A' && c<='Z') || (c>='a' && c<='z'); }
static I invalid_path_char(W c) {
    return c<32 || c=='<' || c=='>' || c=='"' || c=='|' || c=='?' || c=='*' || c==':' || c=='/';
}
I local_disk(S root) {
    if(!letter(root[0]) || root[1]!=':' || root[2]!='\\' || root[3]) return 0;
    W drive[3]={root[0],':',0}, location[260];
    if(!QueryDosDeviceW(drive,location,ENDOF(location)) || !prefix(location,S_("\\Device\\HarddiskVolume"))) return 0;
    U type=GetDriveTypeW(root);
    return type==DRIVE_FIXED || type==DRIVE_REMOVABLE;
}
I is_cloud_path(S path) {
    size_t pathLength=length(path);
    static S const variables[]={S_("OneDrive"),S_("OneDriveCommercial"),S_("OneDriveConsumer"),S_("COLLECTOR_BLOCKED_ROOT")};
    for(U i=0;i<ENDOF(variables);i++) {
        W sync[260];
        U size=GetEnvironmentVariableW(variables[i],sync,ENDOF(sync));
        if(size>=ENDOF(sync)) return 1;
        if(size<3) continue;
        while(size>3 && sync[size-1]=='\\') size--;
        if(pathLength>=size && (size==3 || pathLength==size || path[size]=='\\') &&
           CompareStringOrdinal(path,(I)size,sync,(I)size,1)==2) return 1;
    }
    return 0;
}
I extend_local_path(S input,W *out,size_t cap) {
    size_t len=length(input);
    if(!len || len>=cap) return 0;
    if(len>=248 && letter(input[0]) && input[1]==':' && input[2]=='\\') {
        if(len+5>cap) return 0;
        out[0]='\\'; out[1]='\\'; out[2]='?'; out[3]='\\';
        memcpy(out+4,input,(len+1)*sizeof(W));
        return 1;
    }
    memcpy(out,input,(len+1)*sizeof(W));
    return 1;
}
I verify_local_item(S input,W *out,size_t cap,I *isDirectory) {
    size_t len=length(input);
    if(len<3 || len>=LONG_PATH_CAP || len>=cap) return 0;
    W root[4]={input[0],input[1],input[2],0};
    if(!local_disk(root) || is_cloud_path(input)) return 0;
    copy(out,cap,root);
    W *probe=len>=240 ? alloc((len+6)*sizeof(W)) : 0;
    if(len>=240 && !probe) return 0;
    U attr=FILE_ATTRIBUTE_DIRECTORY;
    size_t start=3;
    I ok=1;
    for(size_t i=3;i<=len;i++) {
        if(i<len && input[i]!='\\') {
            if(invalid_path_char(input[i])) { ok=0; break; }
            continue;
        }
        if(i==start) {
            if(i==len) break;
            ok=0; break;
        }
        if(input[i-1]=='.' || input[i-1]==' ') { ok=0; break; }
        if(start!=3) append_char(out,cap,'\\');
        for(size_t k=start;k<i;k++) append_char(out,cap,input[k]);
        S query=out;
        if(probe && extend_local_path(out,probe,len+6)) query=probe;
        attr=GetFileAttributesW(query);
        if(attr==INVALID_ATTRIBUTES || (attr&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|
            FILE_ATTRIBUTE_RECALL_ON_OPEN|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS))) { ok=0; break; }
        if(i<len && !(attr&FILE_ATTRIBUTE_DIRECTORY)) { ok=0; break; }
        start=i+1;
    }
    release(probe);
    if(!ok) return 0;
    *isDirectory=(attr&FILE_ATTRIBUTE_DIRECTORY)!=0;
    return 1;
}
I normalize_local_dir(S input,W *out,size_t cap) {
    I directory=0;
    return length(input)<=200 && verify_local_item(input,out,cap,&directory) && directory;
}
void initial_dir(W *path,size_t size) {
    U n=GetModuleFileNameW(0,path,(U)size);
    if(n<3 || n>=size) { path[0]=0; return; }
    while(n>0 && path[n-1]!='\\') n--;
    if(n<3) path[0]=0;
    else path[n==3 ? n : n-1]=0;
}
static I space(W c) { return c==' ' || c=='\t' || c=='\r' || c=='\n' || c==0x3000; }
static void report_name(W *out,size_t cap,S name,S fallback) {
    while(space(*name)) name++;
    copy(out,cap,*name ? name : fallback);
    size_t end=length(out);
    while(end && space(out[end-1])) out[--end]=0;
}
static W upper(W c) { return c>='a' && c<='z' ? (W)(c-'a'+'A') : c; }
static I dos_reserved(S name,size_t n) {
    if(n!=3 && n!=4) return 0;
    W a=upper(name[0]), b=upper(name[1]), c=upper(name[2]);
    if(n==3) return (a=='C' && b=='O' && c=='N') || (a=='P' && b=='R' && c=='N') ||
        (a=='A' && b=='U' && c=='X') || (a=='N' && b=='U' && c=='L');
    W d=name[3];
    return ((a=='C' && b=='O' && c=='M') || (a=='L' && b=='P' && c=='T')) &&
        ((d>='1' && d<='9') || d==0xb9 || d==0xb2 || d==0xb3);
}
static void file_name_part(W *out,size_t cap,S name) {
    size_t at=0;
    for(;*name && at+1<cap;name++) {
        W c=*name;
        I lead=c>=0xd800 && c<=0xdbff;
        I pair=lead && name[1]>=0xdc00 && name[1]<=0xdfff;
        if(pair) {
            if(at+2>=cap) break;
            out[at++]=c;
            out[at++]=*++name;
        } else {
            I invalid=invalid_path_char(c) || c=='\\' || lead || (c>=0xdc00 && c<=0xdfff);
            out[at++]=invalid ? '_' : c;
        }
    }
    while(at && (out[at-1]=='.' || space(out[at-1]))) at--;
    out[at]=0;
    for(size_t i=0;i<at;i++) {
        if(out[i]!='.') continue;
        if(dos_reserved(out,i)) out[i]='_';
        break;
    }
}
static void compose(W *path,size_t size,S dir,S file) {
    copy(path,size,dir);
    if(path[length(path)-1]!='\\') append_char(path,size,'\\');
    append(path,size,file);
}
/* Keep the directory chain open without FILE_SHARE_DELETE during export.
   Do not reopen the temporary file by name for either rename or cleanup. */
typedef struct { U replace; H root; U bytes; W name[260]; } Rename;
_Static_assert(offsetof(Rename,name)==(sizeof(H)==8?20:12),"FILE_RENAME_INFO");
static I commit(H file,S name) {
    Rename op={0};
    if(length(name)>=ENDOF(op.name)) return 0;
    copy(op.name,ENDOF(op.name),name);
    op.bytes=(U)length(name)*sizeof(W);
    return SetFileInformationByHandle(file,3,&op,sizeof(op));
}
typedef struct { H handles[102]; U used; } Pins;
static void unpin(Pins *pins) {
    while(pins->used) CloseHandle(pins->handles[--pins->used]);
}
static I pin_directory(Pins *pins,S dir) {
    W part[260];
    size_t n=length(dir);
    for(size_t i=3;i<=n;i++) {
        if(i!=3 && i<n && dir[i]!='\\') continue;
        memcpy(part,dir,i*sizeof(W)); part[i]=0;
        if(pins->used>=ENDOF(pins->handles)) return 0;
        H h=CreateFileW(part,0x80,3,0,3,0x02200000u,0);
        if(h==BAD_HANDLE) return 0;
        pins->handles[pins->used++]=h;
        if(i>3) {
            U a=GetFileAttributesW(part);
            if(!(a&FILE_ATTRIBUTE_DIRECTORY) || (a&(FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_REPARSE_POINT|
                FILE_ATTRIBUTE_RECALL_ON_OPEN|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS))) return 0;
        }
    }
    return 1;
}
static I save_drive_allowed(S dir) {
    if(!removable_only) return 1;
    W root[4]={dir[0],':','\\',0};
    return GetDriveTypeW(root)==DRIVE_REMOVABLE;
}
static I still_local(S dir) {
    W check[260];
    return normalize_local_dir(dir,check,ENDOF(check)) && save_drive_allowed(check);
}
static I same_location(H file,S dir) {
    W actual[300];
    U n=GetFinalPathNameByHandleW(file,actual,ENDOF(actual),0);
    if(n<8 || n>=ENDOF(actual) || !prefix(actual,S_("\\\\?\\"))) return 0;
    while(n>7 && actual[n-1]!='\\') n--;
    if(n>7) n--;
    actual[n]=0;
    return CompareStringOrdinal(actual+4,-1,dir,-1,1)==2 && still_local(actual+4);
}
static H new_report(S dir) {
    W temporary[270],leaf[64];
    B nonce[16];
    if(!SystemFunction036(nonce,sizeof(nonce))) return BAD_HANDLE;
    copy(leaf,ENDOF(leaf),S_("collect-"));
    for(U i=0;i<sizeof(nonce);i++) {
        append_char(leaf,ENDOF(leaf),"0123456789abcdef"[nonce[i]>>4]);
        append_char(leaf,ENDOF(leaf),"0123456789abcdef"[nonce[i]&15]);
    }
    append(leaf,ENDOF(leaf),S_(".tmp"));
    compose(temporary,ENDOF(temporary),dir,leaf);
    return CreateFileW(temporary,GENERIC_WRITE|0x10000u,0,0,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,0);
}
I save(const Dataset *d,S name,S typed,W *result,size_t cap) {
    W dir[260], time[32], leaf[122], identified[MAX_NAME+1];
    if(!normalize_local_dir(typed,dir,ENDOF(dir))) {
        copy(result,cap,S_("请输入存在的本地磁盘目录。路径须为盘符路径，例如 D:\\采集。"));
        return 0;
    }
    if(!save_drive_allowed(dir)) {
        copy(result,cap,S_("已开启「仅允许保存至移动盘」，禁止写入主机本地硬盘。请选择 U 盘等可移动磁盘目录。"));
        return 0;
    }
    report_name(identified,ENDOF(identified),name,d->computer);
    Moment saved={0};
    current_moment(&saved);
    Pins pins={0};
    H file=pin_directory(&pins,dir) && still_local(dir) ? new_report(dir) : BAD_HANDLE;
    if(file==BAD_HANDLE) {
        unpin(&pins);
        copy(result,cap,S_("无法在该目录创建结果。请核对目录写入权限。"));
        return 0;
    }
    I written=same_location(file,dir) && write_xlsx(file,d,identified,&saved);
    if(written && same_location(file,dir)) {
        W safe[MAX_NAME+1];
        format_filename_time(time,ENDOF(time),&d->finished);
        size_t available=260-length(dir)-1-1-length(time)-1-5-4-3;
        size_t limit=available+1<ENDOF(safe) ? available+1 : ENDOF(safe);
        file_name_part(safe,limit,identified);
        for(U index=1;index<=100;index++) {
            copy(leaf,ENDOF(leaf),safe[0] ? safe : S_("Computer"));
            append_char(leaf,ENDOF(leaf),'_');
            append(leaf,ENDOF(leaf),time);
            append(leaf,ENDOF(leaf),d->audit==REPORT_AUDIT?S_("_专项"):d->audit==REPORT_FILES?S_("_文件"):S_("_基础"));
            if(index>1) { append_char(leaf,ENDOF(leaf),'_'); number(leaf,ENDOF(leaf),index,0); }
            append(leaf,ENDOF(leaf),S_(".xlsx"));
            if(length(dir)+length(leaf)+2>260) break;
            compose(result,cap,dir,leaf);
            if(commit(file,result)) {
                CloseHandle(file);
                unpin(&pins);
                return 1;
            }
            U error=GetLastError();
            if(error!=ERROR_FILE_EXISTS && error!=ERROR_ALREADY_EXISTS) break;
        }
    }
    /* FILE_DISPOSITION_INFO: provide a full zero-padded Win32 BOOL. */
    struct { I DeleteFile; } remove={1};
    _Static_assert(sizeof(remove)==4,"disposition buffer");
    I cleaned=SetFileInformationByHandle(file,4,&remove,sizeof(remove));
    CloseHandle(file);
    unpin(&pins);
    if(!cleaned) {
        copy(result,cap,S_("保存失败，目标目录可能留有含敏感数据的临时文件，请人工核查。"));
        return 0;
    }
    copy(result,cap,S_("保存未完成。请检查本地目录权限、剩余空间或缩短路径。"));
    return 0;
}
I save_diag_log(S typed,W *result,size_t cap) {
    W dir[260], time[32], leaf[122];
    if(!normalize_local_dir(typed,dir,ENDOF(dir))) {
        copy(result,cap,S_("请先选择有效的本地保存目录。"));
        return 0;
    }
    if(!save_drive_allowed(dir)) {
        copy(result,cap,S_("已开启「仅允许保存至移动盘」，禁止写入主机本地硬盘。"));
        return 0;
    }
    W *text=alloc(32768*sizeof(W));
    if(!text) { copy(result,cap,S_("可用内存不足。")); return 0; }
    size_t used=diag_copy(text,32768);
    if(!used) {
        release(text);
        copy(result,cap,S_("当前无诊断日志记录。请先启用诊断日志并执行任务。"));
        return 0;
    }
    Moment saved={0};
    current_moment(&saved);
    Pins pins={0};
    H file=pin_directory(&pins,dir) && still_local(dir) ? new_report(dir) : BAD_HANDLE;
    if(file==BAD_HANDLE) {
        unpin(&pins); release(text);
        copy(result,cap,S_("无法在目标目录创建诊断日志。"));
        return 0;
    }
    I written=same_location(file,dir) && write_utf8_text(file,text);
    release(text);
    if(written && same_location(file,dir)) {
        format_filename_time(time,ENDOF(time),&saved);
        for(U index=1;index<=100;index++) {
            copy(leaf,ENDOF(leaf),S_("PCCheck_diag_"));
            append(leaf,ENDOF(leaf),time);
            if(index>1) { append_char(leaf,ENDOF(leaf),'_'); number(leaf,ENDOF(leaf),index,0); }
            append(leaf,ENDOF(leaf),S_(".log"));
            if(length(dir)+length(leaf)+2>260) break;
            compose(result,cap,dir,leaf);
            if(commit(file,result)) {
                CloseHandle(file); unpin(&pins);
                return 1;
            }
            U error=GetLastError();
            if(error!=ERROR_FILE_EXISTS && error!=ERROR_ALREADY_EXISTS) break;
        }
    }
    struct { I DeleteFile; } remove={1};
    SetFileInformationByHandle(file,4,&remove,sizeof(remove));
    CloseHandle(file);
    unpin(&pins);
    copy(result,cap,S_("诊断日志保存失败。"));
    return 0;
}
