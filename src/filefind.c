#include "model.h"

enum { PATH_CAP=260, MAX_DEPTH=256, MAX_SUBTASKS=512, SKIP_FLAGS=FILE_ATTRIBUTE_REPARSE_POINT|
    FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_RECALL_ON_OPEN|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS };
typedef H (CALLBACK *FindExProc)(S,U,void*,U,void*,U);
typedef struct {
    W roots[4][260];
    U lens[4];
    U count;
    I blockAll;
} CloudCache;
typedef struct {
    W root[PATH_CAP];
    Section results;
    volatile I lock;
    I historical;
    Q scanned, hits, denied, skipped, excluded, tooLong;
    I limited, interrupted;
    U driveType, ioTier;
} SearchRoot;
typedef struct {
    SearchRoot *root;
    W dir[PATH_CAP];
    I checkAttrs, splitDepth;
} SubTask;
typedef struct {
    const FileSearchRequest *request;
    SearchRoot *roots;
    CloudCache *clouds;
    FindExProc findEx;
    SubTask *tasks;
    volatile I taskLock;
    U count,next,taskCount,taskNext,pendingSplits,stored,maxSave;
    I reuse;
    U suffix[MAX_TERMS], termLen[MAX_TERMS], excludeLen[MAX_EXCLUDES];
    B hasWild[MAX_TERMS];
} SearchBatch;
typedef struct {
    H cursor;
    size_t length;
    I first;
    FIND_DATA entry;
} Frame;

static void root_lock(SearchRoot *r) {
    while(__atomic_test_and_set(&r->lock,__ATOMIC_ACQUIRE)) __asm__ volatile("pause");
}
static void root_unlock(SearchRoot *r) {
    __atomic_clear(&r->lock,__ATOMIC_RELEASE);
}
static void batch_lock(SearchBatch *b) {
    while(__atomic_test_and_set(&b->taskLock,__ATOMIC_ACQUIRE)) __asm__ volatile("pause");
}
static void batch_unlock(SearchBatch *b) {
    __atomic_clear(&b->taskLock,__ATOMIC_RELEASE);
}
static I push_subtask(SearchBatch *batch,SearchRoot *root,S dir,size_t len,I checkAttrs,I splitDepth) {
    if(!batch->tasks || len>=PATH_CAP) return 0;
    I ok=0;
    batch_lock(batch);
    if(batch->taskCount<MAX_SUBTASKS) {
        SubTask *st=&batch->tasks[batch->taskCount++];
        st->root=root;
        st->checkAttrs=checkAttrs;
        st->splitDepth=splitDepth;
        memcpy(st->dir,dir,(len+1)*sizeof(W));
        if(splitDepth>0) batch->pendingSplits++;
        ok=1;
    }
    batch_unlock(batch);
    return ok;
}
void live_lock(LiveSearch *live) {
    while(__atomic_test_and_set(&live->lock,__ATOMIC_ACQUIRE)) __asm__ volatile("pause");
}
void live_unlock(LiveSearch *live) {
    __atomic_clear(&live->lock,__ATOMIC_RELEASE);
}
void live_free(LiveSearch *live) {
    if(!live) return;
    free_section(&live->preview);
    release(live);
}

static I same_char(W a,W b) {
    if(a==b) return 1;
    if(a<128 && b<128) {
        if(a>='A' && a<='Z') a+=32;
        if(b>='A' && b<='Z') b+=32;
        return a==b;
    }
    return CompareStringOrdinal(&a,1,&b,1,1)==2;
}
static I same_span(S a,S b,size_t n) {
    for(size_t i=0;i<n;i++) if(!same_char(a[i],b[i])) return 0;
    return 1;
}
static I wildcard(S text,S pattern) {
    S star=0,retry=0;
    while(*text) {
        if(*pattern=='*') { star=++pattern; retry=text; }
        else if(*pattern=='?') {
            text+=(*text>=0xd800 && *text<=0xdbff && text[1]>=0xdc00 && text[1]<=0xdfff) ? 2 : 1;
            pattern++;
        }
        else if(*pattern && same_char(*text,*pattern)) { text++; pattern++; }
        else if(star) { pattern=star; text=++retry; }
        else return 0;
    }
    while(*pattern=='*') pattern++;
    return !*pattern;
}
I prepare_file_search(FileSearchRequest *request,S text) {
    if(!parse_terms(text,&request->terms,FILE_NAME_CAP,&request->used)) return 0;
    for(U i=0;i<request->used;i++) for(S p=request->terms[i];*p;p++)
        if(*p<32 || *p==':' || *p=='\\' || *p=='/' || *p=='"' || *p=='|' || *p=='<' || *p=='>') return 0;
    return 1;
}
static I matches(S name,S pattern,I contains) {
    for(S p=pattern;*p;p++) if(*p=='*' || *p=='?') return wildcard(name,pattern);
    for(S at=name;;at++) {
        S left=at,right=pattern;
        while(*left && *right && same_char(*left,*right)) { left++; right++; }
        if(!*right && (contains || !*left)) return 1;
        if(!contains || !*at) return 0;
    }
}
static I matches_fast(S name,size_t nameLen,S pattern,U pLen,U tail,B isWild,I contains) {
    if(tail) return nameLen>=tail && same_span(name+nameLen-tail,pattern+1,tail);
    if(isWild) return wildcard(name,pattern);
    if(contains) {
        if(nameLen<pLen) return 0;
        size_t limit=nameLen-pLen;
        for(size_t i=0;i<=limit;i++) if(same_span(name+i,pattern,pLen)) return 1;
        return 0;
    }
    return nameLen==pLen && same_span(name,pattern,pLen);
}
I file_matches_request(const FileSearchRequest *r,S name) {
    for(U i=0;i<r->used;i++) if(matches(name,r->terms[i],r->contains)) return 1;
    return 0;
}
static I dot(S name) { return name[0]=='.' && (!name[1] || (name[1]=='.' && !name[2])); }
static I is_excluded(const FileSearchRequest *r,S path) {
    if(!r || !r->excludeCount) return 0;
    size_t len=length(path);
    for(U i=0;i<r->excludeCount;i++) {
        S ex=r->excludeDirs[i];
        size_t exLen=length(ex);
        if(!exLen || len<exLen) continue;
        while(exLen>3 && ex[exLen-1]=='\\') exLen--;
        if(len<exLen) continue;
        if((exLen==3 || len==exLen || path[exLen]=='\\') &&
           CompareStringOrdinal(path,(I)exLen,ex,(I)exLen,1)==2) return 1;
    }
    return 0;
}
static I is_excluded_fast(const SearchBatch *batch,S path,size_t len) {
    const FileSearchRequest *r=batch->request;
    if(!r || !r->excludeCount) return 0;
    for(U i=0;i<r->excludeCount;i++) {
        U exLen=batch->excludeLen[i];
        if(!exLen || len<exLen) continue;
        if((exLen==3 || len==exLen || path[exLen]=='\\') &&
           same_span(path,r->excludeDirs[i],exLen)) return 1;
    }
    return 0;
}
static I is_cloud_fast(const SearchBatch *batch,S path,size_t pathLen) {
    const CloudCache *c=batch->clouds;
    if(!c) return is_cloud_path(path);
    if(c->blockAll) return 1;
    for(U i=0;i<c->count;i++) {
        U sz=c->lens[i];
        if(pathLen>=sz && (sz==3 || pathLen==sz || path[sz]=='\\') &&
           same_span(path,c->roots[i],sz)) return 1;
    }
    return 0;
}
static void load_cloud_roots(CloudCache *c) {
    static S const vars[]={S_("OneDrive"),S_("OneDriveCommercial"),S_("OneDriveConsumer"),S_("COLLECTOR_BLOCKED_ROOT")};
    c->count=0; c->blockAll=0;
    for(U i=0;i<ENDOF(vars);i++) {
        W sync[260];
        U sz=GetEnvironmentVariableW(vars[i],sync,ENDOF(sync));
        if(sz>=ENDOF(sync)) { c->blockAll=1; return; }
        if(sz<3) continue;
        while(sz>3 && sync[sz-1]=='\\') sz--;
        sync[sz]=0;
        memcpy(c->roots[c->count],sync,(sz+1)*sizeof(W));
        c->lens[c->count++]=sz;
    }
}
static I reserve_hit(SearchBatch *batch) {
    U limit=batch->maxSave ? batch->maxSave : MAX_FILE_ROWS;
    U used=__atomic_load_n(&batch->stored,__ATOMIC_RELAXED);
    if(used && !(used&4095u)) {
        MEMSTAT mem={.length=sizeof(MEMSTAT)};
        U maxLoad=low_impact ? 75u : 92u;
        if(GlobalMemoryStatusEx(&mem) && mem.load>=maxLoad) return 0;
    }
    while(used<limit) {
        if(__atomic_compare_exchange_n(&batch->stored,&used,used+1,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED)) return 1;
    }
    return 0;
}
static void notify_live(const FileSearchRequest *request,I force) {
    #if !CORE_BUILD
    LiveSearch *live=request->live;
    if(!live || !request->owner || cancelled(request->stop)) return;
    Q now=GetTickCount64();
    if(!force && now-live->lastNotifyTick<150) return;
    live->lastNotifyTick=now;
    if(!__atomic_exchange_n(&live->notifyPending,1,__ATOMIC_ACQ_REL))
        PostMessageW(request->owner,request->progressMessage,0,2);
    #else
    (void)request; (void)force;
    #endif
}
static void file_row(SearchBatch *batch,SearchRoot *root,S filename,size_t nameLen,U high,U low,const FILETIME *write,S path,I isDir,W *conditions,size_t cap) {
    const FileSearchRequest *request=batch->request;
    Q sc=__atomic_add_fetch(&root->scanned,1,__ATOMIC_RELAXED);
    if(request->live) __atomic_add_fetch(&request->live->scanned,1,__ATOMIC_RELAXED);
    conditions[0]=0;
    for(U i=0;i<request->used;i++) {
        if(!matches_fast(filename,nameLen,request->terms[i],batch->termLen[i],batch->suffix[i],batch->hasWild[i],request->contains))
            continue;
        if(conditions[0]) append(conditions,cap,S_("；"));
        append(conditions,cap,request->terms[i]);
    }
    if(!conditions[0]) {
        if(request->live && !(sc&1023u)) notify_live(request,0);
        return;
    }
    __atomic_add_fetch(&root->hits,1,__ATOMIC_RELAXED);
    if(request->live) __atomic_add_fetch(&request->live->hits,1,__ATOMIC_RELAXED);
    if(!reserve_hit(batch)) { __atomic_store_n(&root->limited,1,__ATOMIC_RELAXED); return; }
    W drive[3]={path[0],':',0},size[28]={0},modified[42];
    if(isDir) copy(size,ENDOF(size),S_("<文件夹>"));
    else number(size,ENDOF(size),((Q)high<<32)|low,0);
    format_file_time(modified,ENDOF(modified),write);
    const S fields[]={filename,drive,path,conditions,size,modified};
    root_lock(root);
    U count=root->results.used;
    add(&root->results,fields);
    I added=(root->results.used!=count);
    root_unlock(root);
    if(!added) {
        __atomic_sub_fetch(&batch->stored,1,__ATOMIC_RELAXED);
        __atomic_store_n(&root->limited,1,__ATOMIC_RELAXED);
        return;
    }
    if(request->live) {
        LiveSearch *live=request->live;
        __atomic_add_fetch(&live->saved,1,__ATOMIC_RELAXED);
        live_lock(live);
        live->preview.cols=FILE_COLUMNS;
        live->preview.maxRows=MAX_ROWS;
        if(live->preview.used<MAX_ROWS) add(&live->preview,fields);
        live_unlock(live);
        notify_live(request,0);
    }
}
#include "snapshot.inc"
I link_snapshot;
void describe_scope(W *out,size_t cap){
    if(!ready || !use_snapshot)return;
    for(U i=0;i<ready;i++){
        if(i)append(out,cap,S_("、"));
        append(out,cap,slots[i].scope);
    }
}
I snapshot_count(S term,const U *stop,Q *hits,W *stamp) {
    if(!ready || !use_snapshot) return 0;
    *hits=0;
    format_moment(stamp,48,&snapshotStart);
    for(U i=0;i<ready;i++) for(Block *p=slots[i].head;p;p=p->next) {
        for(U j=0;j<p->used;) {
            if(cancelled(stop)) return 0;
            Entry *e=(Entry*)(void*)(p->bytes+j);
            j+=e->stride;
            if(e->flags&ENTRY_TOMBSTONE) continue;
            if(matches(e->path+e->offset,term,1)) (*hits)++;
        }
    }
    return 1;
}
I snapshot_collect_matches(S term,const U *stop,Section *out,U maxAdd,Q *totalHits,W *stamp) {
    if(!ready || !use_snapshot) return 0;
    if(!same_volume_devices()) { clear_snapshot(); return 0; }
    *totalHits=0;
    format_moment(stamp,48,&snapshotStart);
    U added=0;
    for(U i=0;i<ready;i++) for(Block *p=slots[i].head;p;p=p->next) {
        for(U j=0;j<p->used;) {
            if(cancelled(stop)) return 0;
            Entry *e=(Entry*)(void*)(p->bytes+j);
            j+=e->stride;
            if(e->flags&ENTRY_TOMBSTONE) continue;
            if(!matches(e->path+e->offset,term,1)) continue;
            (*totalHits)++;
            if(out && added<maxAdd) {
                W drive[3]={e->path[0],':',0}, size[28]={0}, modified[42];
                if(e->flags&ENTRY_DIR) copy(size,ENDOF(size),S_("<文件夹>"));
                else number(size,ENDOF(size),((Q)e->high<<32)|e->low,0);
                format_file_time(modified,ENDOF(modified),&e->write);
                add(out,(const S[]){e->path+e->offset,drive,e->path,term,size,modified});
                added++;
            }
        }
    }
    return 1;
}
static FindExProc resolve_find_ex(void) {
    H k32=GetModuleHandleW(S_("kernel32.dll"));
    return k32 ? (FindExProc)GetProcAddress(k32,"FindFirstFileExW") : 0;
}
static I open_frame(Frame *frame,S path,W *queryBuf,size_t queryCap,SearchRoot *root,LiveSearch *live,I checkAttrs,FindExProc findEx) {
    size_t size=length(path);
    if(checkAttrs && size>3) {
        S probe=path;
        if(size>=248 && extend_local_path(path,queryBuf,queryCap)) probe=queryBuf;
        U attrs=GetFileAttributesW(probe);
        if(attrs==INVALID_ATTRIBUTES || !(attrs&FILE_ATTRIBUTE_DIRECTORY)) {
            __atomic_add_fetch(&root->denied,1,__ATOMIC_RELAXED);
            if(live) __atomic_add_fetch(&live->denied,1,__ATOMIC_RELAXED);
            return 0;
        }
        if(attrs&SKIP_FLAGS) {
            __atomic_add_fetch(&root->skipped,1,__ATOMIC_RELAXED);
            if(live) __atomic_add_fetch(&live->skipped,1,__ATOMIC_RELAXED);
            return 0;
        }
    }
    I slash=path[size-1]=='\\';
    if(size+(slash?1u:2u)+4u>=queryCap) {
        __atomic_add_fetch(&root->tooLong,1,__ATOMIC_RELAXED);
        if(live) __atomic_add_fetch(&live->tooLong,1,__ATOMIC_RELAXED);
        return 0;
    }
    U prefixLen=0;
    if(size+(slash?1u:2u)>=248 && path[1]==':' && path[2]=='\\') {
        queryBuf[0]='\\'; queryBuf[1]='\\'; queryBuf[2]='?'; queryBuf[3]='\\';
        prefixLen=4;
    }
    memcpy(queryBuf+prefixLen,path,size*sizeof(W));
    size_t pos=prefixLen+size;
    if(!slash) queryBuf[pos++]='\\';
    queryBuf[pos++]='*';
    queryBuf[pos]=0;
    if(findEx) {
        /* FindExInfoBasic (1) skips 8.3 short names; FIND_FIRST_EX_LARGE_FETCH (2) batches kernel directory reads. */
        frame->cursor=findEx(queryBuf,1u,&frame->entry,0u,0,2u);
        if(frame->cursor==BAD_HANDLE) {
            U err=GetLastError();
            if(err==87u || err==50u) frame->cursor=FindFirstFileW(queryBuf,&frame->entry);
        }
    } else {
        frame->cursor=FindFirstFileW(queryBuf,&frame->entry);
    }
    if(frame->cursor==BAD_HANDLE) {
        U error=GetLastError();
        if(error!=NOT_FOUND && error!=18u) {
            __atomic_add_fetch(&root->denied,1,__ATOMIC_RELAXED);
            if(live) __atomic_add_fetch(&live->denied,1,__ATOMIC_RELAXED);
        }
        return 0;
    }
    frame->length=size;
    frame->first=1;
    return 1;
}
I snapshot_refresh_dir(S dir,const U *stop) {
    if(!ready || !use_snapshot) return 0;
    W *cleanDir=alloc(LONG_PATH_CAP*sizeof(W));
    W *path=alloc(LONG_PATH_CAP*sizeof(W));
    W *queryBuf=alloc((LONG_PATH_CAP+8)*sizeof(W));
    Frame *frames=alloc(MAX_DEPTH*sizeof(*frames));
    if(!cleanDir || !path || !queryBuf || !frames) {
        release(cleanDir); release(path); release(queryBuf); release(frames);
        return 0;
    }
    I isDir=0;
    if(!verify_local_item(dir,cleanDir,LONG_PATH_CAP,&isDir) || !isDir) {
        release(cleanDir); release(path); release(queryBuf); release(frames);
        return 0;
    }
    size_t cleanLen=length(cleanDir);
    Slot *target=0;
    for(U i=0;i<ready;i++) {
        size_t sLen=length(slots[i].scope);
        if(path_under(cleanDir,slots[i].scope,sLen)) { target=&slots[i]; break; }
    }
    if(!target) {
        release(cleanDir); release(path); release(queryBuf); release(frames);
        return 0;
    }
    for(Block *p=target->head;p;p=p->next) {
        for(U j=0;j<p->used;) {
            Entry *e=(Entry*)(void*)(p->bytes+j);
            if(!(e->flags&ENTRY_TOMBSTONE) && path_under(e->path,cleanDir,cleanLen))
                e->flags|=ENTRY_TOMBSTONE;
            j+=e->stride;
        }
    }
    SearchRoot dummy={0};
    FindExProc findEx=resolve_find_ex();
    copy(path,LONG_PATH_CAP,cleanDir);
    I depth=open_frame(frames,path,queryBuf,LONG_PATH_CAP+8,&dummy,0,1,findEx) ? 0 : -1;
    while(depth>=0 && !cancelled(stop)) {
        Frame *frame=&frames[depth];
        path[frame->length]=0;
        if(!frame->first && !FindNextFileW(frame->cursor,&frame->entry)) {
            FindClose(frame->cursor);
            depth--;
            continue;
        }
        if(cancelled(stop)) break;
        frame->first=0;
        const FIND_DATA *item=&frame->entry;
        if(!item->name[0] || dot(item->name)) continue;
        if(item->attrs&SKIP_FLAGS) continue;
        size_t part=length(item->name);
        I slash=path[frame->length-1]=='\\';
        if(part+frame->length+(slash?0u:1u)>=LONG_PATH_CAP) continue;
        U offset=(U)frame->length;
        if(!slash) path[offset++]='\\';
        memcpy(path+offset,item->name,(part+1)*sizeof(W));
        if(item->attrs&FILE_ATTRIBUTE_DIRECTORY) {
            if(is_cloud_path(path)) continue;
            remember(target,item,path,(U)(offset+part),offset);
            if(depth+1<MAX_DEPTH && open_frame(&frames[depth+1],path,queryBuf,LONG_PATH_CAP+8,&dummy,0,0,findEx)) depth++;
        } else {
            remember(target,item,path,(U)(offset+part),offset);
        }
    }
    I ok=depth<0 && !target->failed && !cancelled(stop);
    while(depth>=0) FindClose(frames[depth--].cursor);
    if(ok) { current_moment(&snapshotStart); snapshotTick=GetTickCount64(); }
    release(cleanDir); release(path); release(queryBuf); release(frames);
    return ok;
}
static void scan_subtree(SearchBatch *batch,SearchRoot *root,S startDir,I checkStartAttrs,Slot *slot,I expandDepth) {
    const FileSearchRequest *request=batch->request;
    const U *stop=request->stop;
    LiveSearch *live=request->live;
    if(cancelled(stop)) { __atomic_store_n(&root->interrupted,1,__ATOMIC_RELAXED); return; }
    W *path=alloc(LONG_PATH_CAP*sizeof(W));
    W *queryBuf=alloc((LONG_PATH_CAP+8)*sizeof(W));
    Frame *frames=alloc(MAX_DEPTH*sizeof(*frames));
    size_t conditionCap=FILE_INPUT_LIMIT+1;
    W *conditions=alloc(conditionCap*sizeof(W));
    if(!path || !queryBuf || !frames || !conditions) {
        __atomic_store_n(&root->limited,1,__ATOMIC_RELAXED);
        release(conditions); release(frames); release(path); release(queryBuf);
        return;
    }
    if(checkStartAttrs) {
        I directory=0;
        if(!verify_local_item(startDir,path,LONG_PATH_CAP,&directory) || !directory) {
            __atomic_add_fetch(&root->denied,1,__ATOMIC_RELAXED);
            if(live) __atomic_add_fetch(&live->denied,1,__ATOMIC_RELAXED);
            release(conditions); release(frames); release(path); release(queryBuf);
            return;
        }
    } else {
        copy(path,LONG_PATH_CAP,startDir);
    }

    U steps=0, mode=request->targetMode;
    Q startTick=GetTickCount64();
    I depth=open_frame(frames,path,queryBuf,LONG_PATH_CAP+8,root,live,checkStartAttrs,batch->findEx) ? 0 : -1;
    while(depth>=0 && !cancelled(stop)) {
        ++steps;
        if(low_impact && !(steps&511u)) Sleep(12);
        else if(slow_search && !(steps&4095u)) Sleep(1);
        else if(!slow_search && root->driveType==DRIVE_FIXED && steps==512 && !__atomic_load_n(&root->ioTier,__ATOMIC_RELAXED)) {
            Q elapsed=GetTickCount64()-startTick;
            __atomic_store_n(&root->ioTier,elapsed<=64 ? 3u : elapsed<=256 ? 2u : 1u,__ATOMIC_RELAXED);
        } else if(!slow_search && __atomic_load_n(&root->ioTier,__ATOMIC_RELAXED)==1u && !(steps&2047u)) {
            Sleep(1);
        }
        Frame *frame=&frames[depth];
        path[frame->length]=0;
        if(!frame->first && !FindNextFileW(frame->cursor,&frame->entry)) {
            if(cancelled(stop)) break;
            if(GetLastError()!=18u) {
                __atomic_add_fetch(&root->denied,1,__ATOMIC_RELAXED);
                if(live) __atomic_add_fetch(&live->denied,1,__ATOMIC_RELAXED);
            }
            FindClose(frame->cursor);
            depth--;
            continue;
        }
        if(cancelled(stop)) break;
        frame->first=0;
        const FIND_DATA *item=&frame->entry;
        if(!item->name[0] || dot(item->name)) continue;
        if(item->attrs&SKIP_FLAGS) {
            __atomic_add_fetch(&root->skipped,1,__ATOMIC_RELAXED);
            if(live) __atomic_add_fetch(&live->skipped,1,__ATOMIC_RELAXED);
            continue;
        }
        size_t part=length(item->name);
        I slash=path[frame->length-1]=='\\';
        if(part+frame->length+(slash?0u:1u)>=LONG_PATH_CAP) {
            __atomic_add_fetch(&root->tooLong,1,__ATOMIC_RELAXED);
            if(live) __atomic_add_fetch(&live->tooLong,1,__ATOMIC_RELAXED);
            continue;
        }
        U offset=(U)frame->length;
        if(!slash) path[offset++]='\\';
        memcpy(path+offset,item->name,(part+1)*sizeof(W));
        size_t fullLen=offset+part;
        if(item->attrs&FILE_ATTRIBUTE_DIRECTORY) {
            if(is_cloud_fast(batch,path,fullLen)) {
                __atomic_add_fetch(&root->skipped,1,__ATOMIC_RELAXED);
                if(live) __atomic_add_fetch(&live->skipped,1,__ATOMIC_RELAXED);
            } else if(is_excluded_fast(batch,path,fullLen)) {
                __atomic_add_fetch(&root->excluded,1,__ATOMIC_RELAXED);
                if(live) __atomic_add_fetch(&live->excluded,1,__ATOMIC_RELAXED);
            } else {
                if(slot && use_snapshot) remember(slot,item,path,(U)fullLen,offset);
                if(mode==SEARCH_DIRS_ONLY || mode==SEARCH_FILES_AND_DIRS)
                    file_row(batch,root,item->name,part,0,0,&item->write,path,1,conditions,conditionCap);
                if(expandDepth>0 && depth==0 && push_subtask(batch,root,path,fullLen,0,expandDepth-1)) {
                    /* Enqueued for parallel worker stealing. */
                } else if(depth+1>=MAX_DEPTH) {
                    __atomic_add_fetch(&root->tooLong,1,__ATOMIC_RELAXED);
                    if(live) __atomic_add_fetch(&live->tooLong,1,__ATOMIC_RELAXED);
                } else if(open_frame(&frames[depth+1],path,queryBuf,LONG_PATH_CAP+8,root,live,0,batch->findEx)) depth++;
            }
        } else {
            if(slot && use_snapshot) remember(slot,item,path,(U)fullLen,offset);
            if(mode==SEARCH_FILES_ONLY || mode==SEARCH_FILES_AND_DIRS)
                file_row(batch,root,item->name,part,item->high,item->low,&item->write,path,0,conditions,conditionCap);
        }
    }
    if(depth>=0) __atomic_store_n(&root->interrupted,1,__ATOMIC_RELAXED);
    while(depth>=0) FindClose(frames[depth--].cursor);
    release(conditions);
    release(frames);
    release(path);
    release(queryBuf);
}

static void search_root(SearchBatch *batch,SearchRoot *root) {
    const FileSearchRequest *request=batch->request;
    const U *stop=request->stop;
    root->results.cols=FILE_COLUMNS;
    root->results.maxRows=batch->maxSave ? batch->maxSave : MAX_FILE_ROWS;
    if(cancelled(stop)) { root->interrupted=1; return; }
    Slot *slot=&slots[root-batch->roots];
    if(batch->reuse) {
        size_t conditionCap=FILE_INPUT_LIMIT+1;
        W *conditions=alloc(conditionCap*sizeof(W));
        if(!conditions) { root->limited=1; return; }
        root->historical=1;
        replay(batch,root,slot,conditions,conditionCap);
        release(conditions);
        return;
    }
    scan_subtree(batch,root,root->root,1,use_snapshot ? slot : 0,0);
}

static U CALLBACK search_worker(void *context) {
    SearchBatch *batch=context;
    const FileSearchRequest *request=batch->request;
    (void)request;
    if(!low_impact) SetThreadPriority(GetCurrentThread(),-1);
    if(batch->tasks && batch->taskCount) {
        for(;;) {
            SubTask st;
            I hasTask=0, waitSplit=0;
            batch_lock(batch);
            if(batch->taskNext<batch->taskCount) {
                st=batch->tasks[batch->taskNext++];
                hasTask=1;
            } else if(batch->pendingSplits) {
                waitSplit=1;
            }
            batch_unlock(batch);
            if(!hasTask) {
                if(!waitSplit || cancelled(request->stop)) break;
                Sleep(1);
                continue;
            }
            scan_subtree(batch,st.root,st.dir,st.checkAttrs,0,st.splitDepth);
            if(st.splitDepth>0) {
                batch_lock(batch);
                if(batch->pendingSplits) batch->pendingSplits--;
                batch_unlock(batch);
            }
        }
        return 0;
    }
    for(;;) {
        U index=__atomic_fetch_add(&batch->next,1,__ATOMIC_RELAXED);
        if(index>=batch->count) break;
        SearchRoot *root=&batch->roots[index];
        #if !CORE_BUILD
        if(request->live) {
            W c=root->root[0];
            if(c>='a' && c<='z') c=(W)(c-32);
            if(c>='A' && c<='Z') __atomic_or_fetch(&request->live->activeDrives,1u<<(c-'A'),__ATOMIC_RELAXED);
        }
        if(request->owner && !cancelled(request->stop))
            PostMessageW(request->owner,request->progressMessage,root->root[0],1);
        #endif
        search_root(batch,root);
        #if !CORE_BUILD
        if(request->live) {
            W c=root->root[0];
            if(c>='a' && c<='z') c=(W)(c-32);
            if(c>='A' && c<='Z') __atomic_and_fetch(&request->live->activeDrives,~(1u<<(c-'A')),__ATOMIC_RELAXED);
        }
        if(request->owner)
            PostMessageW(request->owner,request->progressMessage,root->root[0],0);
        #endif
    }
    return 0;
}
static void record_scope(Dataset *report,SearchRoot *root,I merged) {
    W tested[28]={0},hits[28]={0},saved[28]={0},denied[28]={0},skipped[28]={0},longPath[28]={0};
    number(tested,ENDOF(tested),root->scanned,0);
    number(hits,ENDOF(hits),root->hits,0);
    number(saved,ENDOF(saved),merged?root->results.used:0,0);
    number(denied,ENDOF(denied),root->denied,0);
    number(skipped,ENDOF(skipped),root->skipped+root->excluded,0);
    number(longPath,ENDOF(longPath),root->tooLong,0);
    I partial=root->denied || root->tooLong || root->limited || !merged;
    S status=root->interrupted ? S_("已取消") : partial ? S_("部分搜索") : root->historical ? S_("历史快照") : S_("已完成");
    add(&report->sections[SEARCH_SCOPE],(const S[]){root->root,status,tested,hits,saved,denied,skipped,longPath});
    report->searchScanned+=root->scanned;
    report->searchHits+=root->hits;
    report->searchDenied+=root->denied;
    report->searchExcluded+=root->excluded;
    if(partial || root->interrupted) report->partial=1;
    if(root->interrupted) report->cancelled=1;
}
Dataset *search_files(const FileSearchRequest *request) {
    Dataset *report=alloc(sizeof(*report));
    SearchRoot *roots=alloc(26*sizeof(*roots));
    CloudCache *clouds=alloc(sizeof(*clouds));
    if(!report || !roots) { release(report); release(roots); release(clouds); return 0; }
    if(clouds) load_cloud_roots(clouds);
    SearchBatch batch={.request=request,.roots=roots,.clouds=clouds,.findEx=resolve_find_ex(),
        .maxSave=request->maxResults?request->maxResults:MAX_FILE_ROWS};
    if(request->directory[0]) {
        copy(roots[0].root,ENDOF(roots[0].root),request->directory);
        batch.count=1;
    } else for(U i=0;i<26;i++) {
        if(!(request->drives&(1u<<i))) continue;
        W drive[4]={(W)('A'+i),':','\\',0};
        copy(roots[batch.count++].root,ENDOF(roots[0].root),drive);
    }
    if(!batch.count || !request->used) { release(report); release(roots); release(clouds); return 0; }
    U capacity=ENDOF(report->computer);
    if(!GetComputerNameW(report->computer,&capacity)) copy(report->computer,ENDOF(report->computer),S_("Computer"));
    report->audit=REPORT_FILES;
    Q ticks=begin_snapshot(report);
    report->searchTerms=alloc((FILE_INPUT_LIMIT+320)*sizeof(W));
    if(report->searchTerms) {
        copy(report->searchTerms,FILE_INPUT_LIMIT+320,request->contains ? S_("包含匹配 · ") : S_("完整文件名匹配 · "));
        append(report->searchTerms,FILE_INPUT_LIMIT+320,
            request->targetMode==SEARCH_DIRS_ONLY ? S_("仅文件夹 · ") :
            request->targetMode==SEARCH_FILES_AND_DIRS ? S_("文件与文件夹 · ") : S_("仅文件 · "));
        append(report->searchTerms,FILE_INPUT_LIMIT+320,S_("支持 * 和 ?"));
        if(request->excludeCount) {
            append(report->searchTerms,FILE_INPUT_LIMIT+320,S_(" · 排除目录 "));
            number(report->searchTerms,FILE_INPUT_LIMIT+320,request->excludeCount,0);
            append(report->searchTerms,FILE_INPUT_LIMIT+320,S_(" 个"));
        }
        for(U i=0;i<request->used;i++) {
            append(report->searchTerms,FILE_INPUT_LIMIT+320,S_("\r\n"));
            append(report->searchTerms,FILE_INPUT_LIMIT+320,request->terms[i]);
        }
    }
    // Precompile term lengths, wildcard flags, simple suffix globs, and exclude path lengths once.
    for(U i=0;i<request->used;i++) {
        S q=request->terms[i];
        U len=0; B wild=0;
        for(;q[len];len++) if(q[len]=='*' || q[len]=='?') wild=1;
        batch.termLen[i]=len;
        batch.hasWild[i]=wild;
        if(q[0]=='*' && len>1) {
            U n=1;
            while(q[n] && q[n]!='?' && q[n]!='*') n++;
            if(!q[n]) batch.suffix[i]=n-1;
        }
    }
    for(U i=0;i<request->excludeCount && i<MAX_EXCLUDES;i++) {
        size_t exLen=length(request->excludeDirs[i]);
        while(exLen>3 && request->excludeDirs[i][exLen-1]=='\\') exLen--;
        batch.excludeLen[i]=(U)exLen;
    }
    batch.reuse=use_snapshot && same_scope(&batch);
    if(use_snapshot && !batch.reuse) clear_snapshot();
    I bgMode=0;
    if(low_impact) {
        bgMode=SetThreadPriority(GetCurrentThread(),0x00010000);
        if(!bgMode) SetThreadPriority(GetCurrentThread(),-1);
    } else {
        SetThreadPriority(GetCurrentThread(),-1);
    }
    U workers=1;
    I allFixed=1, anyFixed=0;
    for(U k=0;k<batch.count;k++) {
        W vol[4]={roots[k].root[0],':','\\',0};
        roots[k].driveType=GetDriveTypeW(vol);
        roots[k].results.cols=FILE_COLUMNS;
        roots[k].results.maxRows=batch.maxSave ? batch.maxSave : MAX_FILE_ROWS;
        if(roots[k].driveType==DRIVE_FIXED) anyFixed=1;
        else allFixed=0;
    }
    /* Gentle CPU/RAM cap: max 2 workers (2-3 CPUs) or 3 workers (>=4 CPUs) when RAM < 70%, Below-Normal priority. */
    if(!low_impact && !slow_search && (anyFixed || batch.reuse)) {
        SYSINFO system={0}; MEMSTAT mem={.length=sizeof(MEMSTAT)};
        GetNativeSystemInfo(&system);
        if(system.processors>=2 && GlobalMemoryStatusEx(&mem) && mem.load<70) {
            if(use_snapshot || batch.reuse) {
                if(batch.count>1 && (allFixed || batch.reuse)) workers=2;
            } else {
                workers=system.processors>=4 ? 3u : 2u;
            }
        }
    }
    /* For live (non-snapshot) fixed-volume searches with >1 worker, expand top 2 directory levels into a bounded SubTask queue. */
    if(workers>1 && !use_snapshot && !batch.reuse && anyFixed) {
        batch.tasks=alloc(MAX_SUBTASKS*sizeof(*batch.tasks));
        if(batch.tasks) {
            #if !CORE_BUILD
            for(U k=0;k<batch.count;k++) {
                if(request->live) {
                    W c=roots[k].root[0];
                    if(c>='a' && c<='z') c=(W)(c-32);
                    if(c>='A' && c<='Z') __atomic_or_fetch(&request->live->activeDrives,1u<<(c-'A'),__ATOMIC_RELAXED);
                }
                if(request->owner && !cancelled(request->stop))
                    PostMessageW(request->owner,request->progressMessage,roots[k].root[0],1);
            }
            #endif
            for(U k=0;k<batch.count;k++) {
                if(cancelled(request->stop)) { roots[k].interrupted=1; continue; }
                if(roots[k].driveType==DRIVE_FIXED) {
                    scan_subtree(&batch,&roots[k],roots[k].root,1,0,2);
                } else if(!push_subtask(&batch,&roots[k],roots[k].root,length(roots[k].root),1,0)) {
                    scan_subtree(&batch,&roots[k],roots[k].root,1,0,0);
                }
            }
            if(batch.taskCount==1 && batch.tasks[0].splitDepth>0 && !cancelled(request->stop)) {
                SubTask only=batch.tasks[batch.taskNext++];
                if(batch.pendingSplits) batch.pendingSplits--;
                scan_subtree(&batch,only.root,only.dir,only.checkAttrs,0,only.splitDepth);
            }
            U avail=batch.taskCount>batch.taskNext ? batch.taskCount-batch.taskNext : 0u;
            if(avail<workers) workers=avail ? avail : 1u;
        } else {
            workers=(batch.count>1 && allFixed) ? 2u : 1u;
        }
    } else if(workers>batch.count) {
        workers=batch.count;
    }
    H helpers[2]={0};
    U spawned=0;
    if(!batch.tasks || batch.taskCount>batch.taskNext) {
        for(U t=1;t<workers;t++) {
            H h=CreateThread(0,0,search_worker,&batch,0,0);
            if(h) helpers[spawned++]=h;
        }
        search_worker(&batch);
        for(U t=0;t<spawned;t++) {
            WaitForSingleObject(helpers[t],0xffffffffu);
            CloseHandle(helpers[t]);
        }
    }
    if(batch.tasks) {
        for(U idx=batch.taskNext;idx<batch.taskCount;idx++)
            batch.tasks[idx].root->interrupted=1;
    }
    #if !CORE_BUILD
    if(batch.tasks) {
        for(U k=0;k<batch.count;k++) {
            if(request->live) {
                W c=roots[k].root[0];
                if(c>='a' && c<='z') c=(W)(c-32);
                if(c>='A' && c<='Z') __atomic_and_fetch(&request->live->activeDrives,~(1u<<(c-'A')),__ATOMIC_RELAXED);
            }
            if(request->owner)
                PostMessageW(request->owner,request->progressMessage,roots[k].root[0],0);
        }
    }
    #endif
    release(batch.tasks);
    if(bgMode) SetThreadPriority(GetCurrentThread(),0x00020000);
    if(request->live) __atomic_store_n(&request->live->finished,1,__ATOMIC_RELEASE);
    Section *scope=&report->sections[SEARCH_SCOPE],*files=&report->sections[FILES];
    *scope=(Section){.id=S_("search-scope"),.title=S_("搜索范围"),.cols=8,
        .headers={S_("范围"),S_("状态"),S_("已搜索对象"),S_("命中数"),S_("已留档"),S_("读取失败"),S_("跳过/排除"),S_("路径过长")}};
    *files=(Section){.id=S_("file-search"),.title=S_("文件搜索"),.cols=FILE_COLUMNS,.maxRows=batch.maxSave,
        .headers={S_("文件名称"),S_("盘符"),S_("完整路径"),S_("命中条件"),S_("大小（字节）"),S_("修改时间")}};
    size_t rowBytes=0;
    files->rows=(batch.stored && batch.stored<=batch.maxSave && !__builtin_mul_overflow((size_t)batch.stored,sizeof(*files->rows),&rowBytes)) ? alloc(rowBytes) : 0;
    I merged=!batch.stored || files->rows!=0;
    for(U i=0;i<batch.count;i++) {
        SearchRoot *root=&roots[i];
        record_scope(report,root,merged);
        if(merged && root->results.used) {
            memcpy(files->rows+files->used,root->results.rows,root->results.used*sizeof(*files->rows));
            files->used+=root->results.used;
            release(root->results.rows);
        } else free_section(&root->results);
    }
    files->capacity=files->used;
    if(batch.reuse) {
        report->snapshot=1;
        W stamp[64]; format_moment(stamp,ENDOF(stamp),&snapshotStart);
        if(report->searchTerms) {
            append(report->searchTerms,FILE_INPUT_LIMIT+320,S_(" · 快照起始 "));
            append(report->searchTerms,FILE_INPUT_LIMIT+320,stamp);
        }
    } else if(use_snapshot) {
        I ok=!report->cancelled && !request->excludeCount;
        slotDrives=0;
        for(U i=0;i<batch.count;i++) {
            SearchRoot *r=&roots[i];
            if(slots[i].failed || r->denied || r->tooLong || r->limited) ok=0;
            copy(slots[i].scope,PATH_CAP,r->root);
            record_slot_device(&slots[i]);
            slots[i].skipped=r->skipped;
        }
        if(ok) {
            ready=batch.count; snapshotStart=report->started; snapshotTick=GetTickCount64();
            if(report->searchTerms) append(report->searchTerms,FILE_INPUT_LIMIT+320,S_(" · 已缓存本次范围"));
        } else {
            clear_snapshot();
            if(report->searchTerms) append(report->searchTerms,FILE_INPUT_LIMIT+320,S_(" · 未缓存，下次重新扫描"));
        }
    }
    if(scope->note[0] || !report->searchTerms) report->partial=1;
    if(report->partial) {
        if(report->searchScanned) {
            W msg[240]={0};
            copy(msg,ENDOF(msg),S_("部分搜索：已扫描 "));
            number(msg,ENDOF(msg),report->searchScanned,0);
            append(msg,ENDOF(msg),S_(" 项，命中 "));
            number(msg,ENDOF(msg),report->searchHits,0);
            append(msg,ENDOF(msg),S_(" 条，受限 "));
            number(msg,ENDOF(msg),report->searchDenied,0);
            append(msg,ENDOF(msg),S_(" 项。请查看搜索范围表确认受限、路径过长、取消或留档上限明细"));
            note(files,msg);
        } else {
            note(files,S_("请查看搜索范围表。未能成功读取任何目标目录"));
        }
    }
    finish_snapshot(report,ticks);
    diag_log(S_("filefind"),report->cancelled?S_("搜索已取消"):report->snapshot?S_("命中快照复用"):S_("实时搜索完成"));
    release(clouds);
    release(roots);
    return report;
}
