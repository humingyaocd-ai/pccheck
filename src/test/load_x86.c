#include "../win.h"

#define CHECK(condition) do { if(!(condition)) fail(#condition); } while(0)
static B image[2*1024*1024] __attribute__((aligned(4096)));
static B file[1024*1024];
static B arena[4*1024*1024] __attribute__((aligned(16)));
static B defaultCalls[256][8] __attribute__((aligned(4096)));
static size_t nextAlloc;
static const char *exportPath;
static WndProc window;
static U step,pending,regReads,finished,pickerShows;
static IP pendingValue;
static W directory[260], computer[81];

extern I syscall3(U number,UP a,UP b,UP c);
static void die(I code) __attribute__((noreturn));
static void die(I code) { syscall3(1,(UP)code,0,0); for(;;) {} }
static size_t ascii_length(const char *s) { size_t n=0; while(s[n]) n++; return n; }
static void fail(const char *condition) __attribute__((noreturn));
static void fail(const char *condition) {
    syscall3(4,2,(UP)condition,ascii_length(condition));
    syscall3(4,2,(UP)"\n",1);
    die(1);
}
static I equal(const char *a,const char *b) {
    while(*a && *a==*b) { a++; b++; }
    return *a==*b;
}
static I same(S a,S b) {
    while(*a && *a==*b) { a++; b++; }
    return *a==*b;
}
static size_t copy_wide(W *out,S source,U limit) {
    U i=0;
    while(i+1<limit && source[i]) { out[i]=source[i]; i++; }
    out[i]=0;
    return i;
}
static void bytes(void *dst,const void *src,size_t size) {
    for(size_t i=0;i<size;i++) ((B*)dst)[i]=((const B*)src)[i];
}
static void clear(void *dst,size_t size) {
    for(size_t i=0;i<size;i++) ((B*)dst)[i]=0;
}
static U get32(const B *p) { U n; bytes(&n,p,4); return n; }
static US get16(const B *p) { US n; bytes(&n,p,2); return n; }
static void put32(B *p,U n) { bytes(p,&n,4); }

static H CALLBACK heap_handle(void) { return (H)1; }
static void *CALLBACK allocate(H h,U flags,size_t size) {
    CHECK(h==(H)1 && flags==HEAP_ZERO && nextAlloc+size+32<sizeof(arena));
    U *header=(U*)(arena+nextAlloc);
    *header=size;
    nextAlloc+=(size+31)&~15u;
    void *memory=(B*)header+16;
    clear(memory,size);
    return memory;
}
static void *CALLBACK reallocate(H h,U flags,void *old,size_t size) {
    U previous=*(U*)((B*)old-16);
    void *memory=allocate(h,flags,size);
    bytes(memory,old,previous<size?previous:size);
    return memory;
}
static I CALLBACK release_memory(H h,U flags,void *old) { CHECK(h==(H)1 && !flags && old); return 1; }
static H CALLBACK module(S name) { (void)name; return (H)1; }
static US CALLBACK register_window(const WNDCLASSEXW *info) {
    CHECK(info->cbSize==48 && info->proc && info->instance==(H)1);
    window=info->proc;
    return 1;
}
static I CALLBACK init_controls(const ICC *controls) {
    CHECK(controls->flags==9 && controls->size==8);
    return 1;
}
static H CALLBACK create_window(U extra,S kind,S title,U style,I x,I y,I w,I h,H owner,H id,H instance,void *data) {
    (void)extra;(void)kind;(void)title;(void)style;(void)x;(void)y;(void)w;(void)h;(void)instance;(void)data;
    if(owner) return (H)(0x2000+(UP)id);
    CHECK(window((H)0x1000,WM_CREATE,0,0)==0);
    window((H)0x1000,WM_SIZE,0,(700<<16)|1040);
    return (H)0x1000;
}
static I CALLBACK get_rect(H hwnd,RECT *r) { (void)hwnd; *r=(RECT){0,0,1040,700};return 1; }
static IP CALLBACK send(H hwnd,U message,UP w,IP l) {
    (void)hwnd;(void)w;
    if(message==LVM_INSERTITEMW) return ((LVITEMW*)l)->item;
    if(message==LVM_SETITEMCOUNT) return 1;
    if(message==LVM_GETNEXTITEM) return -1;
    return 0;
}
static I CALLBACK set_text(H control,S text) {
    if(control==(H)(0x2000+105)) copy_wide(directory,text,ENDOF(directory));
    if(control==(H)(0x2000+106)) copy_wide(computer,text,ENDOF(computer));
    return 1;
}
static I CALLBACK get_text(H control,W *out,I limit) {
    return (I)copy_wide(out,control==(H)(0x2000+105)?directory:computer,(U)limit);
}
static I CALLBACK text_length(H control) { return control==(H)(0x2000+105) ? 12 : 7; }
static I CALLBACK post(H hwnd,U message,UP wp,IP lp) {
    if(message==WM_APP+6) return 1;
    CHECK(hwnd==(H)0x1000 && !wp && !pending);
    pending=message; pendingValue=lp; return 1;
}
static I CALLBACK get_message(MSG *message,H hwnd,U start,U end) {
    CHECK(!hwnd && !start && !end);
    clear(message,sizeof(*message));
    message->hwnd=(H)0x1000;
    if(pending) {
        message->message=pending; message->lParam=pendingValue; pending=0;
        return 1;
    }
    static const U commands[]={101,110,102};
    if(step<ENDOF(commands)) { message->message=WM_COMMAND; message->wParam=commands[step++];return 1; }
    if(step++==ENDOF(commands)) { message->message=WM_DESTROY;return 1; }
    return 0;
}
static IP CALLBACK dispatch(const MSG *message) {
    return window(message->hwnd,message->message,message->wParam,message->lParam);
}
static H CALLBACK thread(void *attr,size_t size,ThreadProc proc,void *p,U flags,U *id) {
    CHECK(!attr && !size && !flags && !id);
    proc(p); return (H)1;
}
static U CALLBACK get_computer(W *out,U *size) { *size=(U)copy_wide(out,S_("LAB-X86"),*size); return 1; }
static U CALLBACK module_path(H h,W *out,U size) { CHECK(!h);return (U)copy_wide(out,S_("C:\\Collected\\Inventory.exe"),size); }
static U CALLBACK windows_path(W *out,U size) { return (U)copy_wide(out,S_("C:\\Windows"),size); }
static I CALLBACK rtl_version(RTLVER *info) {
    CHECK(info->size==284);
    info->major=10; info->build=19045; info->productType=1;
    return 0;
}
static void CALLBACK native_info(SYSINFO *info) { info->arch=0; info->processors=4; }
static I CALLBACK stat_memory(MEMSTAT *stat) { CHECK(stat->length==64);stat->totalPhys=3221225472ULL;return 1; }
static U CALLBACK last_error(void) { return 203; }
static void CALLBACK system_time(STIME *clock) { *clock=(STIME){2026,12,5,11,12,13,14,0}; }
static Q CALLBACK uptime(void) { static U calls;return 0x100000000ULL+5000ULL*calls++; }
static U CALLBACK device(S name,W *out,U slots) {
    CHECK(same(name,S_("C:")));return (U)copy_wide(out,S_("\\Device\\HarddiskVolume3"),slots)+1;
}
static U CALLBACK drives(void) { return 1u<<2; }
static U CALLBACK drive_type(S root) { CHECK(same(root,S_("C:\\")));return DRIVE_FIXED; }
static U CALLBACK attrib(S path) {
    if(same(path,S_("C:\\Collected\\Reports")) || same(path,S_("C:\\Collected\\baseline.txt"))) return INVALID_ATTRIBUTES;
    CHECK(same(path,S_("C:\\Collected")) || same(path,S_("C:\\Collected\\报告")));return FILE_ATTRIBUTE_DIRECTORY;
}
static I CALLBACK registry_open(H root,S path,U reserved,U access,H *out) {
    CHECK(!reserved);
    if(root==HKLM && same(path,S_("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Schedule\\TaskCache\\Tasks"))) return 2;
    if(root==HKLM) {
        CHECK(access==KEY_READ);
        *out=(H)71; regReads++; return 0;
    }
    if(root==(H)71 && same(path,S_("Sample32"))) { *out=(H)72; return 0; }
    return 2;
}
static I CALLBACK registry_keys(H key,U index,W *name,U *size,U *reserved,W *className,U *length,void *time) {
    (void)reserved;(void)className;(void)length;(void)time;
    CHECK(key==(H)71);
    if(index) return 259;
    *size=(U)copy_wide(name,S_("Sample32"),*size);
    return 0;
}
static I CALLBACK registry_get(H key,S path,S name,U flags,U *type,void *out,U *size) {
    (void)path;(void)flags;(void)type;
    if(key!=(H)72) return 2;
    if(same(name,S_("DisplayName"))) { copy_wide(out,S_("32 位示例软件"),*size/2); return 0; }
    if(same(name,S_("DisplayVersion"))) { copy_wide(out,S_("2.2"),*size/2); return 0; }
    return 2;
}
static U CALLBACK adapters(U family,U flags,void *reserved,ADAPTER *adapter,U *size) {
    CHECK(family==AF_UNSPEC && *size>=sizeof(*adapter) && flags==GAA_FLAGS && !reserved);
    static B addr[16]={2,0,0,0,192,0,2,22};
    static UNI uni;
    adapter->length=sizeof(*adapter);
    adapter->friendlyName=MUT_("测试网卡");
    adapter->opStatus=1;
    adapter->hardwareLength=6;
    adapter->hardwareAddress[5]=6;
    uni.aligned=sizeof(uni);
    uni.socket=(SOCKADDRREF){addr,16};
    uni.prefix=24;
    adapter->unicast=&uni;
    return 0;
}
static U CALLBACK tcp(void *block,U *size,I order,U family,U kind,U reserved) {
    (void)order;(void)kind;(void)reserved;
    if(family!=AF_INET) return 0;
    if(*size<28) { *size=28;return 122; }
    U row[]={1,2,0x0100007f,0x5000,0,0,281};
    bytes(block,row,sizeof(row));
    return 0;
}
static H CALLBACK create_output(S filePath,U access,U share,void *security,U create,U flags,H template) {
    if(create==3) {CHECK(access==0x80 && flags==0x02200000);return (H)17;}
    CHECK(filePath[0]=='C' && access==(GENERIC_WRITE|0x10000u) && !share && !security && create==CREATE_NEW && flags==FILE_ATTRIBUTE_NORMAL && !template);
    CHECK(same(directory,S_("C:\\Collected\\报告")));
    I descriptor=syscall3(5,(UP)exportPath,577,0600);
    CHECK(descriptor>=0);
    return (H)(UP)(descriptor+128);
}
static I CALLBACK write_output(H h,const void *data,U size,U *written,void *overlapped) {
    CHECK(!overlapped && (UP)h>=128);
    I n=syscall3(4,(UP)h-128,(UP)data,size);
    CHECK(n>=0);
    *written=(U)n;
    return 1;
}
static I CALLBACK seek_output(H h,int64_t offset,int64_t *position,U origin) {
    CHECK(!position && !origin && (UP)h>=128 && offset>=0 && offset<1000000);
    return syscall3(19,(UP)h-128,(UP)offset,origin)==offset;
}
static I CALLBACK close_handle(H h) {
    if((UP)h>=128) CHECK(syscall3(6,(UP)h-128,0,0)==0);
    return 1;
}
static I CALLBACK flush_output(H h) { CHECK((UP)h>=128);return 1; }
static I CALLBACK compare_paths(S a,I na,S b,I nb,I fold) {return same(a,b)?2:1;}
static U CALLBACK final_path(H h,W *out,U cap,U flags) {
    S s=S_("\\\\?\\C:\\Collected\\报告\\demo.tmp");
    U n=0;while(s[n]) {out[n]=s[n];n++;}
    out[n]=0;return n;
}
static I CALLBACK install_subclass(H h,SubclassProc p,UP id,UP data) {return 1;}
static I CALLBACK finish_output(H file,U kind,void *data,U size) {
    CHECK(kind==3 && size>=532 && *(U*)data==0 && ((W*)data)[6]=='C');
    finished++;
    return 1;
}
static I CALLBACK default_dirs(U flags) {CHECK(flags==0x800);return 1;}
static void *CALLBACK lookup(H kernel,const char *name) {
    return equal(name,"SetDefaultDllDirectories") ? default_dirs : 0;
}
static B CALLBACK random_bytes(void *out,U n) {
    for(U i=0;i<n;i++) ((B*)out)[i]=42;
    return 1;
}
static void CALLBACK exit_process(U code) { CHECK(!code && finished==1 && regReads==1 && pickerShows==1);die(0); }

typedef struct { void **methods; S path; } Item;
typedef struct { void **methods; void *events; } Picker;
static void *item_methods[6],*picker_methods[22];
static Item startItem={item_methods,S_("C:\\Collected")};
static Item diskItem={item_methods,S_("C:\\")};
static Item chosenItem={item_methods,S_("C:\\Collected\\报告")};
static Picker picker={picker_methods,0};
static U CALLBACK release_com(void *object) { CHECK(object); return 0; }
static I CALLBACK item_name(Item *item,U kind,W **name) {
    CHECK(kind==0x80058000u);
    *name=allocate((H)1,HEAP_ZERO,520);
    copy_wide(*name,item->path,260);
    return 0;
}
static I CALLBACK create_item(S path,void *bind,const GUID *iid,void **out) {
    CHECK(!bind && iid->d1==0x43826d1e);
    CHECK(same(path,startItem.path) || same(path,diskItem.path));
    *out=same(path,startItem.path) ? &startItem : &diskItem;
    return 0;
}
static I CALLBACK advise(Picker *p,void *events,U *cookie) {
    CHECK(p==&picker && !p->events);
    p->events=events;
    *cookie=9;
    void **methods=*(void***)events;
    CHECK(((U (CALLBACK*)(void*))methods[1])(events)==2);
    return 0;
}
static I CALLBACK unadvise(Picker *p,U cookie) {
    CHECK(p==&picker && p->events && cookie==9);
    void **methods=*(void***)p->events;
    CHECK(((U (CALLBACK*)(void*))methods[2])(p->events)==1);
    p->events=0;
    return 0;
}
static I CALLBACK set_options(Picker *p,U flags) { CHECK(p==&picker && (flags&0x2160868u)==0x2160868u);return 0; }
static I CALLBACK get_options(Picker *p,U *flags) { CHECK(p==&picker);*flags=0;return 0; }
static I CALLBACK set_folder(Picker *p,Item *item) { CHECK(p==&picker && item==&startItem);return 0; }
static I CALLBACK picker_text(Picker *p,S text) { CHECK(p==&picker && text && *text);return 0; }
static I CALLBACK result(Picker *p,Item **item) { CHECK(p==&picker);*item=&chosenItem;return 0; }
static I CALLBACK place(Picker *p,Item *item,I where) { CHECK(p==&picker && item==&diskItem && where==0);return 0; }
static I CALLBACK show_picker(Picker *p,H owner) {
    CHECK(p==&picker && p->events && owner==(H)0x1000);
    void **methods=*(void***)p->events;
    CHECK(((I (CALLBACK*)(void*,Picker*,Item*))methods[4])(p->events,p,&chosenItem)==0);
    CHECK(((I (CALLBACK*)(void*,Picker*))methods[3])(p->events,p)==0);
    pickerShows++;
    return 0;
}
static I CALLBACK create_com(const GUID *classId,void *outer,U context,const GUID *iid,void **out) {
    CHECK(!outer && context==1);
    *out=0;
    if(classId->d1!=0xdc1c5a9c) return -1;
    CHECK(iid->d1==0x42f85136);
    item_methods[2]=release_com; item_methods[5]=item_name;
    picker_methods[2]=release_com; picker_methods[3]=show_picker;
    picker_methods[7]=advise; picker_methods[8]=unadvise; picker_methods[9]=set_options;
    picker_methods[10]=get_options; picker_methods[12]=set_folder; picker_methods[17]=picker_text;
    picker_methods[18]=picker_text; picker_methods[20]=result; picker_methods[21]=place;
    *out=&picker;
    return 0;
}

#define API(name,implementation) {#name,(void*)implementation}
static const struct { const char *name; void *func; } callbacks[]={
    API(GetProcessHeap,heap_handle),API(HeapAlloc,allocate),API(HeapReAlloc,reallocate),API(HeapFree,release_memory),
    API(GetModuleHandleW,module),API(RegisterClassExW,register_window),API(InitCommonControlsEx,init_controls),
    API(CreateWindowExW,create_window),API(GetClientRect,get_rect),API(SendMessageW,send),
    API(SetWindowTextW,set_text),API(GetWindowTextW,get_text),API(GetWindowTextLengthW,text_length),API(PostMessageW,post),
    API(GetMessageW,get_message),API(DispatchMessageW,dispatch),API(CreateThread,thread),API(GetComputerNameW,get_computer),
    API(GetModuleFileNameW,module_path),API(GetWindowsDirectoryW,windows_path),API(RtlGetVersion,rtl_version),
    API(GetNativeSystemInfo,native_info),API(GlobalMemoryStatusEx,stat_memory),API(GetLastError,last_error),
    API(GetSystemTime,system_time),API(GetTickCount64,uptime),API(QueryDosDeviceW,device),
    API(GetLogicalDrives,drives),API(GetDriveTypeW,drive_type),
    API(GetFileAttributesW,attrib),API(RegOpenKeyExW,registry_open),API(RegEnumKeyExW,registry_keys),
    API(RegGetValueW,registry_get),API(GetAdaptersAddresses,adapters),API(GetExtendedTcpTable,tcp),
    API(CreateFileW,create_output),API(WriteFile,write_output),API(SetFilePointerEx,seek_output),API(CloseHandle,close_handle),
    API(CompareStringOrdinal,compare_paths),API(SetWindowSubclass,install_subclass),API(GetFinalPathNameByHandleW,final_path),API(SetFileInformationByHandle,finish_output),API(SystemFunction036,random_bytes),API(GetProcAddress,lookup),API(FlushFileBuffers,flush_output),API(ExitProcess,exit_process),
    API(CoCreateInstance,create_com),API(SHCreateItemFromParsingName,create_item)
};
static const struct {const char *name; U argumentBytes;} win_api[]={
#include "x86_exports.inc"
};
static void *callback(const char *name) {
    for(U i=0;i<ENDOF(callbacks);i++) if(equal(name,callbacks[i].name)) return callbacks[i].func;
    for(U i=0;i<ENDOF(win_api);i++) {
        if(!equal(name,win_api[i].name)) continue;
        CHECK(i<ENDOF(defaultCalls));
        B *stub=defaultCalls[i];
        stub[0]=0x31;stub[1]=0xc0;       /* xor eax,eax */
        stub[2]=0x31;stub[3]=0xd2;       /* xor edx,edx */
        stub[4]=0xc2;stub[5]=(B)win_api[i].argumentBytes;stub[6]=0;
        return stub;
    }
    fail(name);
}

void main32(U argc,const char **argv) {
    CHECK(argc==3);
    exportPath=argv[2];
    I fd=syscall3(5,(UP)argv[1],0,0);
    CHECK(fd>=0);
    I size=syscall3(3,(UP)fd,(UP)file,sizeof(file));
    CHECK(size>0 && size<(I)sizeof(file));
    U pe=get32(file+0x3c);
    CHECK(get32(file+pe)==0x4550 && get16(file+pe+4)==0x14c);
    const B *optional=file+pe+24;
    CHECK(get16(optional)==0x10b && get16(optional+68)==2);
    CHECK(get32(optional+56)<sizeof(image) && get32(optional+60)<(U)size);
    bytes(image,file,get32(optional+60));
    const B *section=optional+get16(file+pe+20);
    for(U i=0;i<get16(file+pe+6);i++,section+=40) {
        U rva=get32(section+12), bytes_=get32(section+16), offset=get32(section+20);
        CHECK(rva+bytes_<sizeof(image) && offset+bytes_<=(U)size);
        if(bytes_) bytes(image+rva,file+offset,bytes_);
    }
    U delta=(UP)image-get32(optional+28);
    U rel=get32(optional+96+8*5), end=rel+get32(optional+96+8*5+4);
    while(rel<end) {
        U page=get32(image+rel), length=get32(image+rel+4);
        CHECK(length>=8 && rel+length<=end);
        for(U i=8;i<length;i+=2) {
            U entry=get16(image+rel+i);
            if(!entry) continue;
            CHECK((entry>>12)==3);
            B *value=image+page+(entry&4095);
            put32(value,get32(value)+delta);
        }
        rel+=length;
    }
    for(B *desc=image+get32(optional+96+8);get32(desc);desc+=20) {
        B *input=image+get32(desc),*output=image+get32(desc+16);
        for(;get32(input);input+=4,output+=4) {
            const char *name=(const char*)(image+get32(input)+2);
            put32(output,(UP)callback(name));
        }
    }
    CHECK(syscall3(125,(UP)image,sizeof(image),7)==0);
    CHECK(syscall3(125,(UP)defaultCalls,sizeof(defaultCalls),7)==0);
    ((void (*)(void))(image+get32(optional+16)))();
    fail("Windows entry returned without ExitProcess");
}
__asm__(".text\n.global _start\n_start:\n movl %esp,%eax\n pushl %eax\n addl $4,(%esp)\n pushl (%eax)\n call main32\n");
