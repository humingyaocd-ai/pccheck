// Exclusive search job. One writer per root. Only the block budget is shared.
enum { BLOCK_BYTES=65536, MAX_BLOCKS=2048, ENTRY_DIR=1u, ENTRY_TOMBSTONE=2u };
typedef struct Block {
    struct Block *next;
    U used;
    unsigned char bytes[BLOCK_BYTES];
} Block;
typedef struct { FILETIME write; U high,low,offset,stride,flags; W path[]; } Entry;
typedef struct { Block *head,*tail; W scope[260],device[128]; Q skipped; I failed; } Slot;
static Slot slots[26];
static U blocks,ready,slotDrives;
static Moment snapshotStart;
static Q snapshotTick;
I use_snapshot;
void clear_snapshot(void) {
    for(U i=0;i<26;i++) {
        Block *p=slots[i].head;
        while(p) { Block *n=p->next; release(p); p=n; }
    }
    memset(slots,0,sizeof(slots));
    blocks=ready=slotDrives=0;
    snapshotTick=0;
}
I snapshot_ready(void) { return ready!=0 && use_snapshot; }
Q snapshot_age_seconds(void) {
    if(!ready || !snapshotTick) return 0;
    Q now=GetTickCount64();
    return now>=snapshotTick ? (now-snapshotTick)/1000 : 0;
}
static void remember(Slot *slot,const FIND_DATA *f,S path,U chars,U offset) {
    if(slot->failed) return;
    U bytes=(U)((sizeof(Entry)+(chars+1)*sizeof(W)+3)&~3u);
    if(bytes>BLOCK_BYTES) { slot->failed=1; return; }
    Block *p=slot->tail;
    if(!p || p->used+bytes>BLOCK_BYTES) {
        if(__atomic_fetch_add(&blocks,1,__ATOMIC_RELAXED)>=MAX_BLOCKS ||
           !(p=alloc(sizeof(Block)))) { slot->failed=1; return; }
        if(slot->tail) slot->tail->next=p;
        else slot->head=p;
        slot->tail=p;
    }
    Entry *e=(Entry*)(void*)(p->bytes+p->used);
    e->write=f->write; e->high=f->high; e->low=f->low;
    e->offset=offset; e->stride=bytes;
    e->flags=(f->attrs&FILE_ATTRIBUTE_DIRECTORY) ? ENTRY_DIR : 0u;
    memcpy(e->path,path,(chars+1)*sizeof(W));
    p->used+=bytes;
}
static I same_volume_devices(void) {
    if(!ready) return 0;
    U drives=GetLogicalDrives();
    if(slotDrives && (drives&slotDrives)!=slotDrives) return 0;
    for(U i=0;i<ready;i++) {
        if(!slots[i].device[0]) continue;
        W drive[3]={slots[i].scope[0],':',0}, current[128];
        if(!QueryDosDeviceW(drive,current,ENDOF(current))) return 0;
        if(CompareStringOrdinal(current,-1,slots[i].device,-1,1)!=2) return 0;
    }
    return 1;
}
static I same_scope(SearchBatch *batch) {
    if(!ready || ready!=batch->count) return 0;
    if(!same_volume_devices()) { clear_snapshot(); return 0; }
    for(U i=0;i<ready;i++) {
        S a=slots[i].scope,b=batch->roots[i].root;
        while(*a && *a==*b) { a++; b++; }
        if(*a!=*b) return 0;
    }
    return 1;
}
static void record_slot_device(Slot *slot) {
    W drive[3]={slot->scope[0],':',0};
    slot->device[0]=0;
    if(QueryDosDeviceW(drive,slot->device,ENDOF(slot->device)))
        slot->device[ENDOF(slot->device)-1]=0;
    W c=slot->scope[0];
    if(c>='a' && c<='z') c=(W)(c-32);
    if(c>='A' && c<='Z') slotDrives|=1u<<(c-'A');
}
static I path_under(S path,S dir,size_t dirLen) {
    size_t n=length(path);
    if(n<dirLen) return 0;
    if(CompareStringOrdinal(path,(I)dirLen,dir,(I)dirLen,1)!=2) return 0;
    return dirLen==3 || n==dirLen || path[dirLen]=='\\';
}
static void replay(SearchBatch *batch,SearchRoot *root,Slot *slot,W *conditions,U cap) {
    root->skipped=slot->skipped;
    U mode=batch->request->targetMode;
    for(Block *p=slot->head;p;p=p->next) {
        for(U j=0;j<p->used;) {
            if(cancelled(batch->request->stop)) { root->interrupted=1; return; }
            Entry *e=(Entry*)(void*)(p->bytes+j);
            j+=e->stride;
            if(e->flags&ENTRY_TOMBSTONE) continue;
            I isDir=(e->flags&ENTRY_DIR)!=0;
            if(is_excluded(batch->request,e->path)) { root->excluded++; continue; }
            if(isDir && mode==SEARCH_FILES_ONLY) continue;
            if(!isDir && mode==SEARCH_DIRS_ONLY) continue;
            file_row(batch,root,e->path+e->offset,length(e->path+e->offset),e->high,e->low,&e->write,e->path,isDir,conditions,cap);
        }
    }
}
