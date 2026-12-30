#include "model.h"

void *memset(void *target,int byte,size_t count) {
    B *p=target;
    for(size_t i=0;i<count;i++) p[i]=(B)byte;
    return target;
}
void *memcpy(void *target,const void *source,size_t count) {
    B *out=target;
    const B *in=source;
    for(size_t i=0;i<count;i++) out[i]=in[i];
    return target;
}
void *alloc(size_t size) { return HeapAlloc(heap,HEAP_ZERO,size); }
void release(void *ptr) { if(ptr) HeapFree(heap,0,ptr); }
I cancelled(const U *stop) { return stop && __atomic_load_n(stop,__ATOMIC_ACQUIRE); }

size_t length(S str) {
    if(!str) return 0;
    size_t n=0;
    while(str[n]) n++;
    return n;
}
I prefix(S str,S value) {
    while(*value) { if(*str++!=*value++) return 0; }
    return 1;
}
void copy(W *dst,size_t limit,S str) {
    if(!limit) return;
    size_t at=0;
    if(str) while(at+1<limit) { W c=str[at]; if(!c) break; dst[at++]=c; }
    dst[at]=0;
}
void append(W *dst,size_t limit,S str) {
    size_t at=length(dst);
    if(at<limit) copy(dst+at,limit-at,str);
}
void append_char(W *dst,size_t limit,W c) {
    size_t at=length(dst);
    if(at+1<limit) { dst[at]=c; dst[at+1]=0; }
}
void number(W *dst,size_t limit,Q n,U pad) {
    W tmp[24], output[25];
    U used=0;
    do { tmp[used++]=(W)('0'+n%10); n/=10; } while(n);
    while(used<pad && used<24) tmp[used++]='0';
    U at=0;
    while(used) output[at++]=tmp[--used];
    output[at]=0;
    append(dst,limit,output);
}
void note(Section *s,S message) {
    if(s->note[0]) append(s->note,ENDOF(s->note),S_("；"));
    append(s->note,ENDOF(s->note),message);
}
static W *clone(S str) {
    size_t n=length(str);
    if(n>=SIZE_MAX/sizeof(W)) return 0;
    size_t bytes=(n+1)*sizeof(W);
    W *dest=alloc(bytes);
    if(dest && str) memcpy(dest,str,bytes);
    return dest;
}
void add(Section *s,const S *row) {
    if(s->cols>MAX_COLS) {note(s,S_("异常列数，已跳过记录"));return;}
    U limit=s->maxRows ? s->maxRows : MAX_ROWS;
    if(s->used>=limit) {
        if(s->used==limit && !s->note[0]) note(s,S_("记录达到本版容量上限"));
        return;
    }
    if(s->used==s->capacity) {
        U size=s->capacity ? (s->capacity<4096u ? s->capacity*2u : s->capacity+4096u) : 32u;
        if(size>limit) size=limit;
        size_t allocBytes=0;
        if(__builtin_mul_overflow((size_t)size,sizeof(Record),&allocBytes)) { if(!s->note[0]) note(s,S_("可用内存不足")); return; }
        void *next=s->rows ? HeapReAlloc(heap,HEAP_ZERO,s->rows,allocBytes):alloc(allocBytes);
        if(!next) { if(!s->note[0]) note(s,S_("可用内存不足")); return; }
        s->rows=next; s->capacity=size;
    }
    Record *record=&s->rows[s->used];
    record->detail=0;
    record->links=0;
    record->linkCount=0;
    for(U col=0;col<s->cols;col++) {
        record->values[col]=clone(row[col]);
        if(!record->values[col]) {
            for(U i=0;i<col;i++) { release(record->values[i]); record->values[i]=0; }
            if(!s->note[0]) note(s,S_("可用内存不足"));
            return;
        }
    }
    s->used++;
}

void add_detail(Section *s,const S *row,S detail) {
    U index=s->used;
    add(s,row);
    if(s->used>index && detail && *detail) {
        s->rows[index].detail=clone(detail);
        if(!s->rows[index].detail && !s->note[0]) note(s,S_("部分详情未保存"));
    }
}

static I reg_string(H key,S path,S name,W *value,U slots) {
    U bytes=slots*sizeof(W);
    value[0]=0;
    I result=RegGetValueW(key,path,name,RRF_SZ,0,value,&bytes);
    if(result) value[0]=0;
    else value[slots-1]=0;
    return result;
}
static I reg_number(H key,S path,S name,U *value) {
    U bytes=sizeof(*value);
    return RegGetValueW(key,path,name,RRF_DWORD,0,value,&bytes);
}
static void property(Section *section,S group,S key,S value) {
    add(section,(const S[]){group,key,value});
}
static void memory_size(W *out,size_t len,Q bytes) {
    const Q gib=UINT64_C(1073741824);
    number(out,len,bytes/gib,0);
    append_char(out,len,'.');
    number(out,len,(bytes%gib)*10/gib,1);
    append(out,len,S_(" GiB"));
}
static void hardware(Dataset *data) {
    Section *s=&data->sections[HARDWARE];
    W value[260];
    property(s,S_("主机"),S_("计算机名"),data->computer);
    S bios=S_("HARDWARE\\DESCRIPTION\\System\\BIOS");
    if(reg_string(HKLM,bios,S_("SystemManufacturer"),value,ENDOF(value))) {
        memcpy(value,S_("未读取"),sizeof(L"未读取"));
        note(s,S_("整机厂商读取失败"));
    }
    property(s,S_("主机"),S_("厂商"),value);
    if(reg_string(HKLM,bios,S_("SystemProductName"),value,ENDOF(value))) {
        memcpy(value,S_("未读取"),sizeof(L"未读取"));
        note(s,S_("整机型号读取失败"));
    }
    property(s,S_("主机"),S_("整机型号"),value);
    if(reg_string(HKLM,S_("HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0"),
                 S_("ProcessorNameString"),value,ENDOF(value))) {
        memcpy(value,S_("未读取"),sizeof(L"未读取"));
        note(s,S_("CPU 型号读取失败"));
    }
    property(s,S_("处理器"),S_("CPU"),value);
    SYSINFO info={0};
    GetNativeSystemInfo(&info);
    value[0]=0;
    number(value,ENDOF(value),info.processors,0);
    property(s,S_("处理器"),S_("逻辑处理器"),value);
    MEMSTAT memory={0};
    memory.length=sizeof(memory);
    value[0]=0;
    if(GlobalMemoryStatusEx(&memory)) memory_size(value,ENDOF(value),memory.totalPhys);
    else { memcpy(value,S_("未读取"),sizeof(L"未读取")); note(s,S_("物理内存读取失败")); }
    property(s,S_("内存"),S_("可用物理内存总量"),value);
    U driveBits=GetLogicalDrives();
    if(!driveBits) note(s,S_("无法读取本机盘符"));
    for(U i=0;i<26;i++) {
        if(!(driveBits&(1u<<i))) continue;
        W disk[4]={(W)('A'+i),':','\\',0}, device[260];
        W name[3]={disk[0],':',0};
        if(!QueryDosDeviceW(name,device,ENDOF(device)) || !prefix(device,S_("\\Device\\HarddiskVolume"))) continue;
        if(GetDriveTypeW(disk)!=DRIVE_FIXED) continue;
        Q total=0,freeBytes=0;
        if(!GetDiskFreeSpaceExW(disk,0,&total,&freeBytes)) {
            property(s,S_("固定磁盘"),disk,S_("容量读取失败"));
            note(s,S_("个别磁盘容量读取失败"));
            continue;
        }
        copy(value,ENDOF(value),S_("总量 "));
        memory_size(value,ENDOF(value),total);
        append(value,ENDOF(value),S_(" / 剩余 "));
        memory_size(value,ENDOF(value),freeBytes);
        property(s,S_("固定磁盘"),disk,value);
    }
}

static void windows(Section *s) {
    S registry=S_("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion");
    W value[300], version[80];
    RTLVER versionInfo={0};
    versionInfo.size=sizeof(versionInfo);
    I read=RtlGetVersion(&versionInfo)==0;
    if(read && versionInfo.productType==1 && versionInfo.build>=22000) copy(value,ENDOF(value),S_("Windows 11"));
    else if(read && versionInfo.productType==1 && versionInfo.build>=10240) copy(value,ENDOF(value),S_("Windows 10"));
    else if(reg_string(HKLM,registry,S_("ProductName"),value,ENDOF(value))) memcpy(value,S_("未读取"),sizeof(L"未读取"));
    property(s,S_("Windows"),S_("操作系统"),value);
    if(!reg_string(HKLM,registry,S_("DisplayVersion"),version,ENDOF(version)) ||
       !reg_string(HKLM,registry,S_("ReleaseId"),version,ENDOF(version))) {
        if(version[0]) property(s,S_("Windows"),S_("功能版本"),version);
    }
    if(!reg_string(HKLM,registry,S_("EditionID"),value,ENDOF(value)))
        property(s,S_("Windows"),S_("版本类型"),value);
    if(!reg_string(HKLM,registry,S_("InstallationType"),value,ENDOF(value)))
        property(s,S_("Windows"),S_("安装类型"),value);
    value[0]=0;
    if(read) {
        number(value,ENDOF(value),versionInfo.major,0); append_char(value,ENDOF(value),'.');
        number(value,ENDOF(value),versionInfo.minor,0); append_char(value,ENDOF(value),'.');
        number(value,ENDOF(value),versionInfo.build,0);
        U ubr=0;
        if(!reg_number(HKLM,registry,S_("UBR"),&ubr)) {
            append_char(value,ENDOF(value),'.'); number(value,ENDOF(value),ubr,0);
        } else note(s,S_("缺少 Windows 更新修订号"));
    } else {
        memcpy(value,S_("未读取"),sizeof(L"未读取"));
        note(s,S_("完整内部版本读取失败"));
    }
    property(s,S_("Windows"),S_("完整内部版本"),value);
    property(s,S_("Windows"),S_("系统架构"),architecture_name(host_arch()));
    property(s,S_("Windows"),S_("采集程序架构"),COLLECTOR_ARCH);
}

I windows_server(void) {
    RTLVER version={0};
    version.size=sizeof(version);
    return RtlGetVersion(&version)==0 && (version.productType==2 || version.productType==3);
}
U host_arch(void) {
    H kernel=GetModuleHandleW(S_("kernel32.dll"));
    typedef I (CALLBACK *IsWow64Process2Fn)(H,US*,US*);
    IsWow64Process2Fn native=kernel ? (IsWow64Process2Fn)GetProcAddress(kernel,"IsWow64Process2") : 0;
    US process=0, machine=0;
    if(native && native((H)(IP)-1,&process,&machine)) {
        if(machine==0x14c) return 0;
        if(machine==0x8664) return 9;
        if(machine==0xaa64) return 12;
    }
    SYSINFO system={0};
    GetNativeSystemInfo(&system);
    return system.arch;
}
S architecture_name(U architecture) {
    return architecture==9 ? S_("x64") : architecture==12 ? S_("ARM64") :
        architecture==0 ? S_("x86") : S_("其他");
}

enum { SOFTWARE_PATH_CAP=512 };
enum { PATH_UNCHECKED, PATH_MISSING, PATH_FILE, PATH_FOLDER };
typedef struct { W location[SOFTWARE_PATH_CAP], icon[SOFTWARE_PATH_CAP], uninstall[SOFTWARE_PATH_CAP], executable[SOFTWARE_PATH_CAP], reason[320]; } InstallFields;

static I path_space(W c) { return c==' ' || c=='\t'; }
static W ascii_lower(W c) { return c>='A' && c<='Z' ? (W)(c+32) : c; }
static I path_same(S a,S b) {
    while(*a && ascii_lower(*a)==ascii_lower(*b)) { a++; b++; }
    return ascii_lower(*a)==ascii_lower(*b);
}
static I path_prefix(S a,S b) {
    while(*b) if(ascii_lower(*a++)!=ascii_lower(*b++)) return 0;
    return 1;
}
static I local_drive_letter(W c) {
    c=ascii_lower(c);
    return c>='a' && c<='z';
}
static I safe_path_char(W c) {
    return c>=32 && c!='<' && c!='>' && c!='"' && c!='|' && c!='?' && c!='*' && c!=':' && c!='/';
}
static I check_local_path(S path) {
    size_t len=length(path);
    if(is_cloud_path(path) || len<3 || len>=SOFTWARE_PATH_CAP || !local_drive_letter(path[0]) ||
      path[1]!=':' || path[2]!='\\') return PATH_UNCHECKED;
    W drive[3]={path[0],':',0}, target[260], current[SOFTWARE_PATH_CAP];
    if(!QueryDosDeviceW(drive,target,ENDOF(target)) || !path_prefix(target,S_("\\Device\\HarddiskVolume")))
        return PATH_UNCHECKED;
    size_t begin=3;
    for(size_t i=3;i<len;i++) {
        if(path[i]=='\\') {
            if(i==begin || path[i-1]=='.' || path_space(path[i-1])) return PATH_UNCHECKED;
            begin=i+1;
        } else if(!safe_path_char(path[i])) return PATH_UNCHECKED;
    }
    if(path[len-1]=='.' || path_space(path[len-1])) return PATH_UNCHECKED;
    memcpy(current,path,(len+1)*sizeof(W));
    while(len>3 && current[len-1]=='\\') current[--len]=0;
    if(len==3) return PATH_FOLDER;
    for(size_t i=3;i<=len;i++) {
        if(current[i] && current[i]!='\\') continue;
        W saved=current[i];
        current[i]=0;
        U attrs=GetFileAttributesW(current);
        if(attrs==INVALID_ATTRIBUTES) {
            U error=GetLastError();
            return error==2 || error==3 ? PATH_MISSING : PATH_UNCHECKED;
        }
        if(attrs&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_RECALL_ON_OPEN|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS)) return PATH_UNCHECKED;
        if(!saved) return attrs&FILE_ATTRIBUTE_DIRECTORY ? PATH_FOLDER : PATH_FILE;
        if(!(attrs&FILE_ATTRIBUTE_DIRECTORY)) return PATH_UNCHECKED;
        current[i]=saved;
    }
    return PATH_UNCHECKED;
}
static void copy_path_value(W *out,S first,S end) {
    while(first<end && path_space(*first)) first++;
    while(end>first && path_space(end[-1])) end--;
    size_t n=(size_t)(end-first);
    if(n>=SOFTWARE_PATH_CAP) { out[0]=0; return; }
    for(size_t i=0;i<n;i++) out[i]=first[i]=='/' ? '\\' : first[i];
    out[n]=0;
}
static I exe_suffix(S text,size_t n) {
    return n>=4 && text[n-4]=='.' && ascii_lower(text[n-3])=='e' &&
      ascii_lower(text[n-2])=='x' && ascii_lower(text[n-1])=='e';
}
static void icon_path(W *out,S raw) {
    while(path_space(*raw)) raw++;
    if(*raw=='@') raw++;
    while(path_space(*raw)) raw++;
    S end=raw+length(raw), begin=raw;
    if(*begin=='"') {
        begin++;
        end=begin;
        while(*end && *end!='"') end++;
        if(!*end) { out[0]=0; return; }
    } else {
        while(end>begin && path_space(end[-1])) end--;
        S suffix=end;
        while(suffix>begin && suffix[-1]>='0' && suffix[-1]<='9') suffix--;
        if(suffix<end) {
            if(suffix>begin && (suffix[-1]=='-' || suffix[-1]=='+')) suffix--;
            if(suffix>begin && suffix[-1]==',') end=suffix-1;
        }
    }
    copy_path_value(out,begin,end);
    if(!exe_suffix(out,length(out))) out[0]=0;
}
static void uninstall_parent(W *out,S raw) {
    while(path_space(*raw)) raw++;
    S end=raw, begin=raw;
    if(*begin=='"') {
        begin++;
        end=begin;
        while(*end && *end!='"') end++;
        if(!*end) { out[0]=0; return; }
    } else {
        while(*end) {
            if(exe_suffix(begin,(size_t)(end-begin)) && path_space(*end)) break;
            end++;
        }
    }
    copy_path_value(out,begin,end);
    if(!exe_suffix(out,length(out))) { out[0]=0; return; }
    W *name=out;
    for(W *p=out;*p;p++) if(*p=='\\') name=p+1;
    if(name==out || (!path_prefix(name,S_("uninstall")) && !path_prefix(name,S_("unins")))) {
        out[0]=0; return;
    }
    name[-1]=0;
}
static I app_executable(S path,S windowsDir) {
    size_t n=length(windowsDir);
    if(n && path_prefix(path,windowsDir) && path[n]=='\\') return 0;
    S name=path;
    for(S i=path;*i;i++) if(*i=='\\') name=i+1;
    return !path_prefix(name,S_("uninst")) && !path_prefix(name,S_("unins")) &&
        !path_same(name,S_("msiexec.exe")) && !path_same(name,S_("rundll32.exe")) &&
        !path_same(name,S_("cmd.exe")) && !path_same(name,S_("setup.exe")) &&
        !path_same(name,S_("powershell.exe")) && !path_same(name,S_("explorer.exe"));
}
static void install_registry_path(H item,S key,W *out) {
    U bytes=SOFTWARE_PATH_CAP*sizeof(W);
    if(RegGetValueW(item,0,key,RRF_SZ|RRF_EXPAND_SZ,0,out,&bytes)) out[0]=0;
    else out[SOFTWARE_PATH_CAP-1]=0;
}
static I software_evidence(H item,InstallFields *fields,S windowsDir,S *path,S *reason) {
    install_registry_path(item,S_("InstallLocation"),fields->icon);
    S begin=fields->icon;
    S end=begin+length(begin);
    while(begin<end && path_space(*begin)) begin++;
    while(end>begin && path_space(end[-1])) end--;
    if(end-begin>=2 && *begin=='"' && end[-1]=='"') { begin++; end--; }
    copy_path_value(fields->location,begin,end);
    install_registry_path(item,S_("DisplayIcon"),fields->icon);
    icon_path(fields->executable,fields->icon);
    I eligible=fields->executable[0] && app_executable(fields->executable,windowsDir);
    I executable=eligible ? check_local_path(fields->executable) : PATH_UNCHECKED;
    *path=fields->location;
    if(executable==PATH_FILE) {
        *path=fields->executable;
        *reason=S_("登记指向的本机程序文件存在");
        return 1;
    }
    I location=check_local_path(fields->location);
    if(executable==PATH_MISSING && location==PATH_FOLDER) {
        *reason=S_("安装目录仍在，登记图标程序缺失，无法确认是否卸载");
        return 0;
    }
    if(eligible && executable==PATH_UNCHECKED && location==PATH_MISSING) {
        *reason=S_("安装目录缺失，登记程序路径未能核验");
        return 0;
    }
    if(executable==PATH_MISSING || location==PATH_MISSING) {
        if(executable==PATH_MISSING) *path=fields->executable;
        *reason=executable==PATH_MISSING ? S_("登记指向的程序文件不存在") : S_("登记的安装目录不存在");
        return -1;
    }
    if(!fields->location[0] && !eligible) {
        install_registry_path(item,S_("UninstallString"),fields->uninstall);
        uninstall_parent(fields->location,fields->uninstall);
        if(check_local_path(fields->location)==PATH_MISSING) {
            *reason=S_("卸载入口指向的本机目录不存在");
            return -1;
        }
    }
    if(eligible) *path=fields->executable;
    *reason=location==PATH_FOLDER ? S_("登记目录存在，缺少可确认的程序文件") : S_("缺少可核实的本机程序文件");
    return 0;
}
static void installation_date(H item,W *out,size_t cap) {
    W raw[24];
    I status=reg_string(item,0,S_("InstallDate"),raw,ENDOF(raw));
    if(status || !raw[0]) {
        copy(out,cap,(!status || status==NOT_FOUND) ? S_("未登记") : S_("读取失败"));
        return;
    }
    U digits[8], used=0;
    size_t size=length(raw);
    I iso=size==10 && raw[4]=='-' && raw[7]=='-';
    I valid=size==8 || iso;
    for(U i=0;valid && i<size;i++) {
        if(iso && (i==4 || i==7)) continue;
        if(raw[i]<'0' || raw[i]>'9') valid=0;
        else digits[used++]=(U)(raw[i]-'0');
    }
    if(valid && used==8) {
        U year=digits[0]*1000+digits[1]*100+digits[2]*10+digits[3];
        U month=digits[4]*10+digits[5], day=digits[6]*10+digits[7];
        static const U last[]={31,28,31,30,31,30,31,31,30,31,30,31};
        U leap=year%4==0 && (year%100!=0 || year%400==0);
        if(year && month>=1 && month<=12 && day>=1 && day<=last[month-1]+(month==2?leap:0)) {
            out[0]=0;
            number(out,cap,year,4); append_char(out,cap,'-');
            number(out,cap,month,2); append_char(out,cap,'-');
            number(out,cap,day,2);
            return;
        }
    }
    copy(out,cap,S_("登记格式异常"));
}
static void software_source(Section *section,H hive,U view,S where,const U *stop) {
    if(cancelled(stop)) return;
    H path=0;
    S uninstall=S_("SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall");
    I status=RegOpenKeyExW(hive,uninstall,0,KEY_READ|view,&path);
    if(status) {
        if(status!=NOT_FOUND) note(section,S_("部分软件登记项读取失败或权限不足"));
        return;
    }
    InstallFields *files=alloc(sizeof(*files));
    if(!files) { RegCloseKey(path); note(section,S_("可用内存不足")); return; }
    W windowsDir[260]={0};
    U windowsLength=GetWindowsDirectoryW(windowsDir,ENDOF(windowsDir));
    if(!windowsLength || windowsLength>=ENDOF(windowsDir)) windowsDir[0]=0;
    for(U i=0;i<MAX_ROWS && !cancelled(stop);i++) {
        W key[256], display[480], version[120], vendor[220], installDate[30];
        U chars=ENDOF(key);
        I er=RegEnumKeyExW(path,i,key,&chars,0,0,0,0);
        if(er==NO_MORE_ITEMS) break;
        if(er) { note(section,S_("部分软件条目无法枚举")); break; }
        H item=0;
        er=RegOpenKeyExW(path,key,0,KEY_READ|view,&item);
        if(er) { if(er!=NOT_FOUND) note(section,S_("部分软件登记项读取失败")); continue; }
        I read=reg_string(item,0,S_("DisplayName"),display,ENDOF(display));
        if(read && read!=NOT_FOUND) note(section,S_("部分软件名称读取失败"));
        if(!read && display[0]) {
            U hidden=0;
            reg_number(item,0,S_("SystemComponent"),&hidden);
            if(!hidden) {
                I versionRead=reg_string(item,0,S_("DisplayVersion"),version,ENDOF(version));
                if(versionRead) copy(version,ENDOF(version),versionRead==NOT_FOUND ? S_("未登记") : S_("读取失败"));
                reg_string(item,0,S_("Publisher"),vendor,ENDOF(vendor));
                installation_date(item,installDate,ENDOF(installDate));
                S evidencePath,reason;
                I proven=software_evidence(item,files,windowsDir,&evidencePath,&reason);
                S evidence=proven>0 ? SOFTWARE_CONFIRMED : proven<0 ? SOFTWARE_RESIDUE : SOFTWARE_PENDING;
                copy(files->reason,ENDOF(files->reason),reason);
                if(!no_pe_inspect && proven>0 && evidencePath[0]) {
                    PeInfo *pe=alloc(sizeof(*pe));
                    if(pe && pe_inspect(evidencePath,pe)) {
                        if(pe->hasVersion && pe->fileVersion[0]) {
                            if(CompareStringOrdinal(version,-1,S_("未登记"),-1,1)==2) {
                                copy(version,ENDOF(version),pe->fileVersion);
                                append(files->reason,ENDOF(files->reason),S_("；PE版本已补全"));
                            } else if(!prefix(pe->fileVersion,version) && !prefix(version,pe->fileVersion)) {
                                append(files->reason,ENDOF(files->reason),S_("；PE文件版本 "));
                                append(files->reason,ENDOF(files->reason),pe->fileVersion);
                            }
                        }
                        if(pe->hasSignature) {
                            append(files->reason,ENDOF(files->reason),S_("；数字签名 "));
                            append(files->reason,ENDOF(files->reason),pe->signer[0]?pe->signer:S_("已含签名块"));
                        }
                    }
                    release(pe);
                }
                add(section,(const S[]){display,version,vendor,where,installDate,evidence,evidencePath,files->reason});
            }
        }
        RegCloseKey(item);
        if(i+1==MAX_ROWS) note(section,S_("软件登记项达到读取上限"));
    }
    release(files);
    RegCloseKey(path);
}
static void store_software_source(Section *section,const U *stop) {
    if(cancelled(stop)) return;
    H root=0;
    S regPath=S_("Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages");
    if(RegOpenKeyExW(HKCU,regPath,0,KEY_READ,&root)) return;
    W *folder=alloc(SOFTWARE_PATH_CAP*sizeof(W));
    if(!folder) { RegCloseKey(root); return; }
    for(U i=0;i<MAX_ROWS && !cancelled(stop);i++) {
        W fullName[256], disp[160], ver[64];
        U chars=ENDOF(fullName);
        I er=RegEnumKeyExW(root,i,fullName,&chars,0,0,0,0);
        if(er==NO_MORE_ITEMS) break;
        if(er) break;
        /* Format: PackageName_Version_Arch_ResourceId_PublisherId */
        S u1=fullName;
        while(*u1 && *u1!='_') u1++;
        if(!*u1) continue;
        size_t nLen=(size_t)(u1-fullName);
        if(!nLen || nLen>=ENDOF(disp)) continue;
        memcpy(disp,fullName,nLen*sizeof(W)); disp[nLen]=0;
        if(path_prefix(disp,S_("Microsoft.VCLibs")) || path_prefix(disp,S_("Microsoft.UI.Xaml")) ||
           path_prefix(disp,S_("Microsoft.NET.Native")) || path_prefix(disp,S_("Microsoft.Services.Store"))) continue;
        S vStart=u1+1, vEnd=vStart;
        while(*vEnd && *vEnd!='_') vEnd++;
        size_t vLen=(size_t)(vEnd-vStart);
        if(vLen && vLen<ENDOF(ver)) { memcpy(ver,vStart,vLen*sizeof(W)); ver[vLen]=0; }
        else copy(ver,ENDOF(ver),S_("未登记"));
        folder[0]=0;
        H item=0;
        if(!RegOpenKeyExW(root,fullName,0,KEY_READ,&item)) {
            install_registry_path(item,S_("PackageRootFolder"),folder);
            RegCloseKey(item);
        }
        I exists=folder[0] && check_local_path(folder)==PATH_FOLDER;
        add(section,(const S[]){disp,ver,S_("Microsoft Store"),S_("Store 应用"),S_("未登记"),
            exists ? SOFTWARE_STORE : SOFTWARE_PENDING,folder,
            exists ? S_("AppX 包登记与本机目录存在") : S_("AppX 包登记，目录未核实")});
    }
    release(folder);
    RegCloseKey(root);
}
static void mark_duplicate_software(Section *s) {
    if(!s || s->used<2) return;
    for(U i=0;i<s->used;i++) {
        S nameA=s->rows[i].values[SW_NAME];
        S scopeA=s->rows[i].values[SW_SCOPE];
        if(!nameA || !*nameA) continue;
        for(U j=i+1;j<s->used;j++) {
            if(CompareStringOrdinal(nameA,-1,s->rows[j].values[SW_NAME],-1,1)!=2) continue;
            if(CompareStringOrdinal(scopeA,-1,s->rows[j].values[SW_SCOPE],-1,1)!=2) continue;
            if(CompareStringOrdinal(s->rows[i].values[SW_VERSION],-1,s->rows[j].values[SW_VERSION],-1,1)==2) continue;
            for(U k=0;k<2;k++) {
                Record *r=&s->rows[k?j:i];
                if(r->values[SW_EVIDENCE] && !prefix(r->values[SW_EVIDENCE],S_("同范围多版本"))) {
                    size_t need=length(r->values[SW_EVIDENCE])+40;
                    W *grown=alloc(need*sizeof(W));
                    if(grown) {
                        copy(grown,need,r->values[SW_EVIDENCE]);
                        append(grown,need,S_("；同范围存在多版本记录，请核对旧版残留"));
                        release(r->values[SW_EVIDENCE]);
                        r->values[SW_EVIDENCE]=grown;
                    }
                }
            }
            break;
        }
    }
}
U correlate_portable_software(Dataset *base,const Dataset *files) {
    if(!base || !files) return 0;
    Section *sw=&base->sections[SOFTWARE];
    const Section *fl=&files->sections[FILES];
    if(!sw->title || !fl->used) return 0;
    W windowsDir[260]={0};
    U wLen=GetWindowsDirectoryW(windowsDir,ENDOF(windowsDir));
    if(!wLen || wLen>=ENDOF(windowsDir)) windowsDir[0]=0;
    U added=0;
    PeInfo *pe=alloc(sizeof(*pe));
    for(U i=0;i<fl->used && added<500;i++) {
        S name=fl->rows[i].values[FILE_NAME];
        S path=fl->rows[i].values[FILE_PATH];
        S sizeStr=fl->rows[i].values[FILE_SIZE];
        S modStr=fl->rows[i].values[FILE_MODIFIED];
        if(!name || !path || (sizeStr && CompareStringOrdinal(sizeStr,-1,S_("<文件夹>"),-1,1)==2)) continue;
        if(!exe_suffix(name,length(name)) || !app_executable(path,windowsDir)) continue;
        I known=0;
        for(U j=0;j<sw->used;j++) {
            S regPath=sw->rows[j].values[SW_PATH];
            if(!regPath || !*regPath) continue;
            size_t rLen=length(regPath);
            if(path_same(path,regPath) || (rLen>=3 && path_prefix(path,regPath) && (path[rLen]=='\\' || regPath[rLen-1]=='\\'))) {
                known=1; break;
            }
        }
        if(known) continue;
        W ver[64], vendor[160], date[24], reason[320];
        copy(ver,ENDOF(ver),S_("未读取"));
        copy(vendor,ENDOF(vendor),S_("未知（未登记）"));
        copy(date,ENDOF(date),S_("未登记"));
        if(modStr && length(modStr)>=10) {
            memcpy(date,modStr,10*sizeof(W)); date[10]=0;
        }
        copy(reason,ENDOF(reason),S_("来自已选文件搜索结果，未匹配卸载登记（疑似绿色免安装/便携程序）"));
        if(pe && pe_inspect(path,pe)) {
            if(pe->hasVersion && pe->fileVersion[0]) copy(ver,ENDOF(ver),pe->fileVersion);
            if(pe->hasSignature && pe->signer[0]) {
                copy(vendor,ENDOF(vendor),pe->signer);
                append(reason,ENDOF(reason),S_("；数字签名 "));
                append(reason,ENDOF(reason),pe->signer);
            }
        }
        U before=sw->used;
        add(sw,(const S[]){name,ver,vendor,S_("文件搜索关联"),date,SOFTWARE_PORTABLE,path,reason});
        if(sw->used>before) added++;
    }
    release(pe);
    return added;
}

static const GUID locatorClass={0x4590f811,0x1d3a,0x11d0,{0x89,0x1f,0x00,0xaa,0x00,0x4b,0x2e,0x24}};
static const GUID locatorInterface={0xdc12a687,0x737f,0x11cf,{0x88,0x4d,0x00,0xaa,0x00,0x4b,0x2e,0x24}};
typedef I (CALLBACK *ConnectServer)(void*,W*,W*,W*,W*,I,W*,void*,void**);
typedef I (CALLBACK *ExecQuery)(void*,W*,W*,I,void*,void**);
typedef I (CALLBACK *NextObject)(void*,I,U,void**,U*);
typedef I (CALLBACK *GetProperty)(void*,S,I,VARIANT*,I*,I*);
typedef U (CALLBACK *ReleaseObject)(void*);
static void **vtable(void *object) { return *(void ***)object; }
static void com_release(void *object) { if(object) ((ReleaseObject)vtable(object)[2])(object); }

static void wmi_value(void *object,S name,W *out,U size) {
    VARIANT value={0};
    out[0]=0;
    I result=((GetProperty)vtable(object)[4])(object,name,0,&value,0,0);
    if(result>=0 && value.type==8 && value.value.ptr) copy(out,size,value.value.ptr);
    VariantClear(&value);
}
static void hotfix_row(void *target,void *object) {
    Section *s=target;
    W kb[32], description[128], date[128], context[280];
    wmi_value(object,S_("HotFixID"),kb,ENDOF(kb));
    if(!kb[0]) return;
    wmi_value(object,S_("Description"),description,ENDOF(description));
    wmi_value(object,S_("InstalledOn"),date,ENDOF(date));
    copy(context,ENDOF(context),description);
    if(date[0]) {
        if(context[0]) append(context,ENDOF(context),S_(" / "));
        append(context,ENDOF(context),date);
    }
    property(s,S_("补丁 KB"),kb,context);
}
static void driver_row(void *context,void *object) {
    Section *s=context;
    W device[220], provider[180], version[72], date[48], inf[100];
    wmi_value(object,S_("DeviceName"),device,ENDOF(device));
    if(!device[0]) wmi_value(object,S_("FriendlyName"),device,ENDOF(device));
    wmi_value(object,S_("DriverProviderName"),provider,ENDOF(provider));
    wmi_value(object,S_("DriverVersion"),version,ENDOF(version));
    wmi_value(object,S_("DriverDate"),date,ENDOF(date));
    wmi_value(object,S_("InfName"),inf,ENDOF(inf));
    if(!device[0] && !inf[0]) return;
    if(length(date)>=14) {
        I digits=1;
        for(U i=0;i<8;i++) if(date[i]<'0' || date[i]>'9') digits=0;
        if(digits) {
            W formatted[]={date[0],date[1],date[2],date[3],'-',date[4],date[5],'-',date[6],date[7],0};
            copy(date,ENDOF(date),formatted);
        }
    }
    add(s,(const S[]){device,provider,version,date,inf});
}
static I wmi_query(void *service,S query,void (*consume)(void*,void*),void *context,const U *stop) {
    if(cancelled(stop)) return -2;
    W *lang=SysAllocString(S_("WQL")), *text=SysAllocString(query);
    void *items=0;
    I hr=-1, result=0;
    if(lang && text)
        hr=((ExecQuery)vtable(service)[20])(service,lang,text,0x30,0,&items);
    SysFreeString(lang);
    SysFreeString(text);
    if(hr<0 || !items) { com_release(items); return 0; }
    for(U i=0;i<MAX_ROWS && !cancelled(stop);i++) {
        void *item=0;
        U count=0;
        for(U retry=0;retry<(stop?32u:1u);retry++) {
            hr=((NextObject)vtable(items)[4])(items,stop?250:8000,1,&item,&count);
            if(hr!=0x40004 || count || cancelled(stop)) break;
            com_release(item);
            item=0;
        }
        if(hr<0 || hr==0x40004) {
            com_release(item);
            result=hr==0x40004 ? -1 : 0;
            break;
        }
        if(!count || !item) { com_release(item); result=1; break; }
        consume(context,item);
        com_release(item);
    }
    com_release(items);
    return cancelled(stop) ? -2 : result;
}

static S feature_state(U state) {
    switch(state) {
        case 1: return S_("已启用");
        case 2: return S_("已禁用");
        case 3: return S_("系统报告不存在");
        default: return S_("状态未知");
    }
}
static void feature_row(void *context,void *object) {
    Section *s=context;
    W name[160], caption[256];
    wmi_value(object,S_("Name"),name,ENDOF(name));
    if(!name[0]) {
        if(!s->note[0]) note(s,S_("部分 Windows 功能的名称读取失败"));
        return;
    }
    wmi_value(object,S_("Caption"),caption,ENDOF(caption));
    VARIANT value={0};
    I hr=((GetProperty)vtable(object)[4])(object,S_("InstallState"),0,&value,0,0);
    U state=(hr>=0 && (value.type==3 || value.type==19)) ? (U)value.value.number : 4;
    VariantClear(&value);
    add(s,(const S[]){name,caption,feature_state(state)});
}
#include "extras.inc"
static void windows_inventory(Dataset *data,U mask,const U *stop) {
    static const struct { U group; S query; void (*read)(void*,void*); S unavailable; } kinds[]={
        {FEATURES,S_("SELECT Name,Caption,InstallState FROM Win32_OptionalFeature"),feature_row,S_("Windows 功能")},
        {SYSTEM,S_("SELECT HotFixID,Description,InstalledOn FROM Win32_QuickFixEngineering"),hotfix_row,S_("补丁 KB")},
        {DRIVERS,S_("SELECT DeviceName,FriendlyName,DriverProviderName,DriverVersion,DriverDate,InfName FROM Win32_PnPSignedDriver"),driver_row,S_("驱动清单")},
        {POLICY,S_("SELECT Name,Disabled FROM Win32_UserAccount WHERE LocalAccount=True"),users,S_("本地账号")},
        {POLICY,S_("SELECT Name,Path FROM Win32_Share"),shares,S_("共享")},
        {POLICY,S_("SELECT Name,Location FROM Win32_StartupCommand"),startup,S_("启动项")},
        {POLICY,S_("SELECT Destination,NextHop FROM Win32_IP4RouteTable"),route,S_("路由")},
        {POLICY,S_("SELECT Manufacturer,SMBIOSBIOSVersion FROM Win32_BIOS"),bios,S_("固件")},
        {POLICY,S_("SELECT InstallDate,LastBootUpTime FROM Win32_OperatingSystem"),boots,S_("时间")}
    };
    if(cancelled(stop)) return;
    void *locator=0,*service=0;
    I initialized=CoInitializeEx(0,0)>=0;
    if(initialized) {
        CoInitializeSecurity(0,-1,0,0,0,3,0,0,0);
        I hr=CoCreateInstance(&locatorClass,0,1,&locatorInterface,&locator);
        if(hr>=0 && locator) {
            W *name=SysAllocString(S_("ROOT\\CIMV2"));
            if(name) {
                hr=((ConnectServer)vtable(locator)[3])(locator,name,0,0,0,0x80,0,0,&service);
                SysFreeString(name);
            } else hr=-1;
            if(hr>=0 && service && CoSetProxyBlanket(service,10,0,0,3,3,0,0)>=0) {
                for(U i=0;i<ENDOF(kinds) && !cancelled(stop);i++) {
                    U group=kinds[i].group;
                    if(!(mask&(1u<<group))) continue;
                    I result=wmi_query(service,kinds[i].query,kinds[i].read,&data->sections[group],stop);
                    if(result==1) continue;
                    W message[100];
                    copy(message,ENDOF(message),kinds[i].unavailable);
                    append(message,ENDOF(message),result==-2 ? S_("查询已取消") : result==-1 ? S_("查询超时") : S_("查询失败"));
                    note(&data->sections[group],message);
                }
                goto done;
            }
        }
    }
    for(U i=0;i<ENDOF(kinds);i++) {
        U group=kinds[i].group;
        if(!(mask&(1u<<group))) continue;
        W message[100];
        copy(message,ENDOF(message),S_("无法通过本机 WMI 读取 "));
        append(message,ENDOF(message),kinds[i].unavailable);
        note(&data->sections[group],message);
    }
done:
    com_release(service);
    com_release(locator);
    if(initialized) CoUninitialize();
}

static U read16(const B *p) { return (U)p[0]|(U)p[1]<<8; }
static U read32(const B *p) { return read16(p)|read16(p+2)<<16; }
static void hex(W *dst,size_t cap,U value,U places) {
    S digits=S_("0123456789ABCDEF");
    W tail[12];
    U used=0;
    do { tail[used++]=digits[value&15]; value>>=4; } while(value);
    while(used<places) tail[used++]='0';
    while(used) append_char(dst,cap,tail[--used]);
}
void format_ip(SOCKADDRREF ref,W *out,size_t len) {
    const B *p=ref.address;
    out[0]=0;
    if(!p || ref.length<2) return;
    U family=read16(p);
    if(family==AF_INET && ref.length>=16) {
        for(U i=0;i<4;i++) {
            if(i) append_char(out,len,'.');
            number(out,len,p[4+i],0);
        }
    } else if(family==AF_INET6 && ref.length>=28) {
        U blocks[8], bestStart=0,best=0,current=0;
        for(U i=0;i<8;i++) {
            blocks[i]=(U)p[8+2*i]<<8|p[9+2*i];
            current=blocks[i] ? 0 : current+1;
            if(current>=2 && current>best) { best=current; bestStart=i+1-current; }
        }
        for(U i=0;i<8;) {
            if(best && i==bestStart) {
                append(out,len,S_("::"));
                i+=best;
            } else {
                if(i && (!best || i!=bestStart+best)) append_char(out,len,':');
                hex(out,len,blocks[i++],1);
            }
        }
        U scope=read32(p+24);
        if(scope) { append_char(out,len,'%'); number(out,len,scope,0); }
    }
}
static void address_add(Section *s,W *out,size_t max,S address) {
    if(!address[0]) return;
    if(length(out)+length(address)+(out[0]?2:0)>=max) {
        if(!s->note[0]) note(s,S_("个别接口地址列表超过显示上限"));
        return;
    }
    if(out[0]) append(out,max,S_("；"));
    append(out,max,address);
}
static void address_list(Section *s,ADR *entry,W *out,size_t cap) {
    W addr[100];
    for(U n=0;entry && n<1000;entry=entry->next,n++) {
        format_ip(entry->socket,addr,ENDOF(addr));
        address_add(s,out,cap,addr);
    }
}
static S connection(U value) {
    switch(value) {
        case 1: return S_("已连接");
        case 2: return S_("未连接");
        case 3: return S_("测试中");
        case 5: return S_("休眠");
        case 6: return S_("未就绪");
        case 7: return S_("下层断开");
        default: return S_("未知");
    }
}
typedef struct { W name[512], mac[48], ipv4[1200], prefixes[720], ipv6[1200], gateways[720], dns[720]; } AdapterText;
static void network(Section *s) {
    U size=16000;
    ADAPTER *head=0;
    U rc=BUFFER_OVERFLOW;
    for(U i=0;i<4 && rc==BUFFER_OVERFLOW;i++) {
        release(head);
        if(size>8u*1024u*1024u) { head=0; break; }
        head=alloc(size);
        if(!head) break;
        rc=GetAdaptersAddresses(AF_UNSPEC,GAA_FLAGS,0,head,&size);
    }
    if(rc==NO_DATA) { release(head); return; }
    if(!head || rc) {
        note(s,S_("本机 IP Helper 网卡查询失败"));
        release(head);
        return;
    }
    AdapterText *b=alloc(sizeof(*b));
    if(!b) { note(s,S_("可用内存不足")); release(head); return; }
    for(ADAPTER *a=head;a;a=a->next) {
        if(a->length<offsetof(ADAPTER,gateways)+sizeof(a->gateways)) {
            if(!s->note[0]) note(s,S_("系统返回的网卡数据字段不完整"));
            continue;
        }
        memset(b,0,sizeof(*b));
        copy(b->name,ENDOF(b->name),a->friendlyName && *a->friendlyName ? a->friendlyName : a->description);
        if(!b->name[0]) copy(b->name,ENDOF(b->name),S_("未命名接口"));
        if(a->ifType==24) append(b->name,ENDOF(b->name),S_("（回环）"));
        else if(a->ifType==131) append(b->name,ENDOF(b->name),S_("（隧道）"));
        else if(a->ifType==71) append(b->name,ENDOF(b->name),S_("（无线）"));
        for(U i=0;i<a->hardwareLength && i<ENDOF(a->hardwareAddress);i++) {
            if(i) append_char(b->mac,ENDOF(b->mac),'-');
            hex(b->mac,ENDOF(b->mac),a->hardwareAddress[i],2);
        }
        for(UNI *u=a->unicast;u;u=u->next) {
            W address[120];
            format_ip(u->socket,address,ENDOF(address));
            if(address[0]) {
                U family=read16(u->socket.address);
                I prefixKnown=(U)u->aligned>=offsetof(UNI,prefix)+1;
                if(family==AF_INET) {
                    W prefixText[8]={0};
                    if(prefixKnown && u->prefix<=32) number(prefixText,ENDOF(prefixText),u->prefix,0);
                    else copy(prefixText,ENDOF(prefixText),S_("—"));
                    address_add(s,b->ipv4,ENDOF(b->ipv4),address);
                    address_add(s,b->prefixes,ENDOF(b->prefixes),prefixText);
                } else if(family==AF_INET6) {
                    if(prefixKnown && u->prefix<=128) {
                        append_char(address,ENDOF(address),'/');
                        number(address,ENDOF(address),u->prefix,0);
                    }
                    address_add(s,b->ipv6,ENDOF(b->ipv6),address);
                }
            }
        }
        address_list(s,a->gateways,b->gateways,ENDOF(b->gateways));
        address_list(s,a->dns,b->dns,ENDOF(b->dns));
        S dhcp=(a->flags&4u) ? S_("已启用") : a->ifType==24 ? S_("不适用") : S_("未启用");
        add(s,(const S[]){b->name,connection(a->opStatus),b->mac,b->ipv4,b->prefixes,b->gateways,b->dns,dhcp,b->ipv6});
    }
    release(b);
    release(head);
}

static void setup(Section *s,S id,S title,U count,const S *head) {
    s->id=id; s->title=title; s->cols=count;
    for(U i=0;i<count;i++) s->headers[i]=head[i];
}
static S service_state(U state) {
    switch(state) {
        case 1: return S_("已停止");
        case 2: return S_("正在启动");
        case 3: return S_("正在停止");
        case 4: return S_("正在运行");
        case 5: return S_("正在恢复");
        case 6: return S_("正在暂停");
        case 7: return S_("已暂停");
        default: return S_("服务状态未知");
    }
}
void read_services(Section *items) {
    setup(items,S_("services"),S_("Windows 服务"),3,(const S[]){S_("服务名"),S_("显示名称"),S_("运行状态")});
    H manager=OpenSCManagerW(0,0,4u);
    if(!manager) { note(items,S_("本机服务枚举权限不足或服务管理器不可用")); return; }
    U capacity=64u*1024u,resume=0;
    B *block=alloc(capacity);
    if(!block) { CloseServiceHandle(manager); note(items,S_("可用内存不足")); return; }
    I finished=0;
    for(U i=0;i<32;i++) {
        U needed=0,count=0;
        I done=EnumServicesStatusExW(manager,0,0x30u,3u,block,capacity,&needed,&count,&resume,0);
        U error=done ? 0 : GetLastError();
        if(error && error!=MORE_DATA) break;
        SERVICE_ENTRY *returned=(SERVICE_ENTRY*)block;
        for(U j=0;j<count;j++) add(items,(const S[]){returned[j].name,returned[j].display,service_state(returned[j].process.base.state)});
        if(done) { finished=1; break; }
        if(needed>capacity) {
            U requested=needed>256u*1024u ? 256u*1024u : needed;
            if(requested>capacity) {
                void *next=HeapReAlloc(heap,HEAP_ZERO,block,requested);
                if(!next) break;
                block=next;
                capacity=requested;
                continue;
            }
        }
        if(!count) break;
    }
    if(!finished) note(items,S_("本机服务清单未完整读取"));
    release(block);
    CloseServiceHandle(manager);
}

enum { PATH_LIMIT=65536 };
typedef struct { S source; W *value; I state; } PathRead;
static I registered_path(H root,S key,W **out) {
    U size=0;
    U flags=RRF_SZ|RRF_EXPAND_SZ|RRF_NOEXPAND;
    I status=RegGetValueW(root,key,S_("Path"),flags,0,0,&size);
    if(status==NOT_FOUND) return 0;
    if((status && status!=MORE_DATA) || size<2 || (size&1u) || size>PATH_LIMIT*sizeof(W)) return -1;
    W *value=alloc((size_t)size+sizeof(W));
    if(!value) return -1;
    U limit=size;
    if(RegGetValueW(root,key,S_("Path"),flags,0,value,&limit)) { release(value); return -1; }
    value[size/sizeof(W)]=0;
    *out=value;
    return 1;
}
static I process_path(W **out) {
    SetLastError(0);
    U size=GetEnvironmentVariableW(S_("Path"),0,0);
    if(!size) {
        U error=GetLastError();
        if(error==203) return 0;
        if(error) return -1;
        *out=alloc(sizeof(W));
        return *out ? 1 : -1;
    }
    if(size>PATH_LIMIT) return -1;
    W *value=alloc((size_t)size*sizeof(W));
    if(!value) return -1;
    SetLastError(0);
    U count=GetEnvironmentVariableW(S_("Path"),value,size);
    if(count>=size || (!count && GetLastError())) { release(value); return -1; }
    *out=value;
    return 1;
}
static void show_path(Section *s,const PathRead *p) {
    if(p->state<=0) {
        property(s,p->source,S_("读取结果"),p->state ? S_("路径值读取失败") : S_("未设置"));
        if(p->state<0) note(s,S_("部分 PATH 来源读取失败"));
        return;
    }
    W *start=p->value;
    I quoted=0;
    U n=0;
    for(W *end=start;;end++) {
        if(*end=='"') quoted=!quoted;
        if(*end && (*end!=';' || quoted)) continue;
        W delimiter=*end;
        *end=0;
        W row[52];
        row[0]=0;
        number(row,ENDOF(row),++n,0);
        property(s,p->source,row,*start ? start : S_("（空项）"));
        *end=delimiter;
        if(!delimiter) break;
        start=end+1;
    }
    if(quoted) note(s,S_("个别 PATH 的引号不配对，已按原文保留"));
}
void read_paths(Section *s) {
    setup(s,S_("path"),S_("PATH"),3,(const S[]){S_("来源"),S_("序号"),S_("路径条目")});
    PathRead paths[3]={0};
    paths[0].source=S_("系统 PATH");
    paths[1].source=S_("当前用户 PATH");
    paths[2].source=S_("本进程 PATH");
    paths[0].state=registered_path(HKLM,S_("SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment"),&paths[0].value);
    paths[1].state=registered_path(HKCU,S_("Environment"),&paths[1].value);
    paths[2].state=process_path(&paths[2].value);
    for(U i=0;i<ENDOF(paths);i++) {
        show_path(s,&paths[i]);
        release(paths[i].value);
    }
}

static void setup_audit_sources(Dataset *d) {
    const S softwareHeaders[]={S_("软件名称"),S_("登记版本"),S_("发布者"),S_("安装范围"),S_("安装时间（登记）"),S_("核查状态"),S_("核查路径"),S_("核查依据")};
    setup(&d->sections[SOFTWARE],S_("software"),S_("已安装软件"),SW_COLUMNS,softwareHeaders);
    setup(&d->sections[DRIVERS],S_("drivers"),S_("设备驱动"),5,(const S[]){S_("设备"),S_("驱动厂商"),S_("版本"),S_("驱动日期"),S_("INF")});
    setup(&d->sections[FEATURES],S_("features"),S_("Windows 功能"),3,
        (const S[]){S_("功能名"),S_("显示名称"),S_("状态")});
}
static void read_software(Section *s,const U *stop) {
    if(host_arch()==0) software_source(s,HKLM,0,S_("本机 32 位"),stop);
    else {
        software_source(s,HKLM,WOW64_64KEY,S_("本机 64 位"),stop);
        software_source(s,HKLM,WOW64_32KEY,S_("本机 32 位"),stop);
    }
    software_source(s,HKCU,0,S_("当前用户"),stop);
    store_software_source(s,stop);
    mark_duplicate_software(s);
}
void collect_audit_scope(Dataset *data,U area,const U *stop) {
    if(cancelled(stop)) return;
    switch(area) {
        case FIND_SOFTWARE:
        case FIND_FEATURES:
        case FIND_DRIVERS:
            setup_audit_sources(data);
            if(area==FIND_SOFTWARE) read_software(&data->sections[SOFTWARE],stop);
            else windows_inventory(data,1u<<(area==FIND_FEATURES ? FEATURES : DRIVERS),stop);
            break;
        case FIND_SERVICES: read_services(&data->sections[SERVICES]); break;
        case FIND_PATH: read_paths(&data->sections[PATHS]); break;
        case FIND_ROLES: read_server_roles(&data->sections[ROLES],stop); break;
    }
}
I parallel_software;
static void mark_progress(CollectProgress *p,U mod,U st,Q ms) {
    if(!p || mod>=SECTIONS) return;
    __atomic_store_n(&p->state[mod],st,__ATOMIC_RELEASE);
    if(st>=MOD_DONE) {
        p->elapsedMs[mod]=ms;
        __atomic_add_fetch(&p->doneCount,1,__ATOMIC_RELAXED);
    }
    #if !CORE_BUILD
    if(p->owner && p->progressMessage && !__atomic_exchange_n(&p->notifyPending,1,__ATOMIC_ACQ_REL))
        PostMessageW(p->owner,p->progressMessage,mod,st);
    #endif
}
#if !CORE_BUILD
typedef struct { Dataset *data; const U *stop; CollectProgress *progress; U completed; } ModuleJob;
static U CALLBACK collect_software_worker(void *arg) {
    ModuleJob *job=arg;
    Q t0=GetTickCount64();
    mark_progress(job->progress,SOFTWARE,MOD_RUNNING,0);
    if(!cancelled(job->stop)) read_software(&job->data->sections[SOFTWARE],job->stop);
    Q dt=GetTickCount64()-t0;
    job->data->sections[SOFTWARE].durationMs=dt;
    mark_progress(job->progress,SOFTWARE,cancelled(job->stop)?MOD_CANCELLED:job->data->sections[SOFTWARE].note[0]?MOD_PARTIAL:MOD_DONE,dt);
    __atomic_store_n(&job->completed,1,__ATOMIC_RELEASE);
    return 0;
}
static U CALLBACK collect_net_ports_worker(void *arg) {
    ModuleJob *job=arg;
    Q t0=GetTickCount64();
    mark_progress(job->progress,NETWORK,MOD_RUNNING,0);
    if(!cancelled(job->stop)) network(&job->data->sections[NETWORK]);
    Q dt=GetTickCount64()-t0;
    job->data->sections[NETWORK].durationMs=dt;
    mark_progress(job->progress,NETWORK,cancelled(job->stop)?MOD_CANCELLED:job->data->sections[NETWORK].note[0]?MOD_PARTIAL:MOD_DONE,dt);
    t0=GetTickCount64();
    mark_progress(job->progress,PORTS,MOD_RUNNING,0);
    if(!cancelled(job->stop)) read_ports(&job->data->sections[PORTS]);
    dt=GetTickCount64()-t0;
    job->data->sections[PORTS].durationMs=dt;
    mark_progress(job->progress,PORTS,cancelled(job->stop)?MOD_CANCELLED:job->data->sections[PORTS].note[0]?MOD_PARTIAL:MOD_DONE,dt);
    __atomic_store_n(&job->completed,1,__ATOMIC_RELEASE);
    return 0;
}
static U CALLBACK collect_sys_worker(void *arg) {
    ModuleJob *job=arg;
    Q t0=GetTickCount64();
    mark_progress(job->progress,SERVICES,MOD_RUNNING,0);
    if(!cancelled(job->stop)) read_services(&job->data->sections[SERVICES]);
    Q dt=GetTickCount64()-t0;
    job->data->sections[SERVICES].durationMs=dt;
    mark_progress(job->progress,SERVICES,cancelled(job->stop)?MOD_CANCELLED:job->data->sections[SERVICES].note[0]?MOD_PARTIAL:MOD_DONE,dt);
    t0=GetTickCount64();
    mark_progress(job->progress,PATHS,MOD_RUNNING,0);
    if(!cancelled(job->stop)) read_paths(&job->data->sections[PATHS]);
    dt=GetTickCount64()-t0;
    job->data->sections[PATHS].durationMs=dt;
    mark_progress(job->progress,PATHS,cancelled(job->stop)?MOD_CANCELLED:job->data->sections[PATHS].note[0]?MOD_PARTIAL:MOD_DONE,dt);
    t0=GetTickCount64();
    mark_progress(job->progress,PROCESSES,MOD_RUNNING,0);
    if(!cancelled(job->stop)) native_processes(&job->data->sections[PROCESSES],job->stop);
    dt=GetTickCount64()-t0;
    job->data->sections[PROCESSES].durationMs=dt;
    mark_progress(job->progress,PROCESSES,cancelled(job->stop)?MOD_CANCELLED:job->data->sections[PROCESSES].note[0]?MOD_PARTIAL:MOD_DONE,dt);
    __atomic_store_n(&job->completed,1,__ATOMIC_RELEASE);
    return 0;
}
#endif
Dataset *collect(void) { return collect_until(0); }
Dataset *collect_until(const U *stop) { return collect_group(stop,-1); }
Dataset *collect_group(const U *stop,I group) { return collect_with_progress(stop,group,0); }
Dataset *collect_with_progress(const U *stop,I group,CollectProgress *progress) {
    Dataset *d=alloc(sizeof(*d));
    if(!d) return 0;
    setup(&d->sections[HARDWARE],S_("hardware"),S_("硬件"),3,(const S[]){S_("类别"),S_("项目"),S_("信息")});
    setup(&d->sections[SYSTEM],S_("system"),S_("操作系统"),3,(const S[]){S_("类别"),S_("项目"),S_("信息")});
    setup(&d->sections[NETWORK],S_("network"),S_("网络配置"),NET_COLUMNS,(const S[]){
        S_("网卡"),S_("状态"),S_("MAC"),S_("IPv4"),S_("子网前缀"),S_("默认网关"),S_("DNS"),S_("IPv4 DHCP"),S_("IPv6 / 前缀")});
    setup_audit_sources(d);
    U computerSize=ENDOF(d->computer);
    if(!GetComputerNameW(d->computer,&computerSize)) {
        copy(d->computer,ENDOF(d->computer),S_("Computer"));
        note(&d->sections[HARDWARE],S_("计算机名读取失败"));
    }
    Q ticks=begin_snapshot(d);
    I bgMode=low_impact ? SetThreadPriority(GetCurrentThread(),0x00010000) : 0;
    if(group>=0) {
        Q t0=GetTickCount64();
        switch(group) {
        case HARDWARE: hardware(d);break;
        case SYSTEM: windows(&d->sections[SYSTEM]);windows_inventory(d,1u<<SYSTEM,stop);break;
        case NETWORK: network(&d->sections[NETWORK]);break;
        case FEATURES: case DRIVERS: windows_inventory(d,1u<<group,stop);break;
        case SOFTWARE: read_software(&d->sections[SOFTWARE],stop);break;
        case SERVICES: read_services(&d->sections[SERVICES]);break;
        case PATHS: read_paths(&d->sections[PATHS]);break;
        case PORTS: read_ports(&d->sections[PORTS]);break;
        case PROCESSES: native_processes(&d->sections[PROCESSES],stop);break;
        case ROLES: if(windows_server()) read_server_roles(&d->sections[ROLES],stop);break;
        case POLICY:
            setup(&d->sections[POLICY],S_("policy"),S_("安全与系统配置"),3,(const S[]){S_("类别"),S_("对象"),S_("本机信息")});
            read_services(&d->sections[SERVICES]);
            if(d->sections[SERVICES].note[0]) note(&d->sections[POLICY],S_("关联服务读取不完整"));
            flags(&d->sections[POLICY]);task_names(&d->sections[POLICY],stop);service_checks(d);
            windows_inventory(d,1u<<POLICY,stop);
            security_assessment(d,patch_baseline_check(d));
            break;
        default: if(bgMode) SetThreadPriority(GetCurrentThread(),0x00020000); free_dataset(d);return 0;
        }
        d->sections[group].durationMs=GetTickCount64()-t0;
        finish_snapshot(d,ticks);
        if(bgMode) SetThreadPriority(GetCurrentThread(),0x00020000);
        return d;
    }
    if(progress) {
        progress->totalCount=windows_server() ? 11u : 10u;
    }
    setup(&d->sections[POLICY],S_("policy"),S_("安全与系统配置"),3,(const S[]){S_("类别"),S_("对象"),S_("本机信息")});
    Q t0=GetTickCount64();
    mark_progress(progress,HARDWARE,MOD_RUNNING,0);
    if(!cancelled(stop)) hardware(d);
    d->sections[HARDWARE].durationMs=GetTickCount64()-t0;
    mark_progress(progress,HARDWARE,cancelled(stop)?MOD_CANCELLED:d->sections[HARDWARE].note[0]?MOD_PARTIAL:MOD_DONE,d->sections[HARDWARE].durationMs);

    t0=GetTickCount64();
    mark_progress(progress,SYSTEM,MOD_RUNNING,0);
    if(!cancelled(stop)) windows(&d->sections[SYSTEM]);

#if !CORE_BUILD
    ModuleJob swJob={d,stop,progress,0};
    ModuleJob netJob={d,stop,progress,0};
    ModuleJob sysJob={d,stop,progress,0};
    I useParallel=parallel_software && !low_impact && !cancelled(stop);
    H swWorker=useParallel?CreateThread(0,0,collect_software_worker,&swJob,0,0):0;
    H netWorker=useParallel?CreateThread(0,0,collect_net_ports_worker,&netJob,0,0):0;
    H sysWorker=useParallel?CreateThread(0,0,collect_sys_worker,&sysJob,0,0):0;
    if(!swWorker)
#endif
    {
        Q ts=GetTickCount64();
        mark_progress(progress,SOFTWARE,MOD_RUNNING,0);
        if(!cancelled(stop)) read_software(&d->sections[SOFTWARE],stop);
        d->sections[SOFTWARE].durationMs=GetTickCount64()-ts;
        mark_progress(progress,SOFTWARE,cancelled(stop)?MOD_CANCELLED:d->sections[SOFTWARE].note[0]?MOD_PARTIAL:MOD_DONE,d->sections[SOFTWARE].durationMs);
    }
#if !CORE_BUILD
    if(!netWorker)
#endif
    {
        Q tn=GetTickCount64();
        mark_progress(progress,NETWORK,MOD_RUNNING,0);
        if(!cancelled(stop)) network(&d->sections[NETWORK]);
        d->sections[NETWORK].durationMs=GetTickCount64()-tn;
        mark_progress(progress,NETWORK,cancelled(stop)?MOD_CANCELLED:d->sections[NETWORK].note[0]?MOD_PARTIAL:MOD_DONE,d->sections[NETWORK].durationMs);
        tn=GetTickCount64();
        mark_progress(progress,PORTS,MOD_RUNNING,0);
        if(!cancelled(stop)) read_ports(&d->sections[PORTS]);
        d->sections[PORTS].durationMs=GetTickCount64()-tn;
        mark_progress(progress,PORTS,cancelled(stop)?MOD_CANCELLED:d->sections[PORTS].note[0]?MOD_PARTIAL:MOD_DONE,d->sections[PORTS].durationMs);
    }
#if !CORE_BUILD
    if(!sysWorker)
#endif
    {
        Q ty=GetTickCount64();
        mark_progress(progress,SERVICES,MOD_RUNNING,0);
        if(!cancelled(stop)) read_services(&d->sections[SERVICES]);
        d->sections[SERVICES].durationMs=GetTickCount64()-ty;
        mark_progress(progress,SERVICES,cancelled(stop)?MOD_CANCELLED:d->sections[SERVICES].note[0]?MOD_PARTIAL:MOD_DONE,d->sections[SERVICES].durationMs);
        ty=GetTickCount64();
        mark_progress(progress,PATHS,MOD_RUNNING,0);
        if(!cancelled(stop)) read_paths(&d->sections[PATHS]);
        d->sections[PATHS].durationMs=GetTickCount64()-ty;
        mark_progress(progress,PATHS,cancelled(stop)?MOD_CANCELLED:d->sections[PATHS].note[0]?MOD_PARTIAL:MOD_DONE,d->sections[PATHS].durationMs);
        ty=GetTickCount64();
        mark_progress(progress,PROCESSES,MOD_RUNNING,0);
        if(!cancelled(stop)) native_processes(&d->sections[PROCESSES],stop);
        d->sections[PROCESSES].durationMs=GetTickCount64()-ty;
        mark_progress(progress,PROCESSES,cancelled(stop)?MOD_CANCELLED:d->sections[PROCESSES].note[0]?MOD_PARTIAL:MOD_DONE,d->sections[PROCESSES].durationMs);
    }
    Q tw=GetTickCount64();
    mark_progress(progress,FEATURES,MOD_RUNNING,0);
    mark_progress(progress,DRIVERS,MOD_RUNNING,0);
    mark_progress(progress,POLICY,MOD_RUNNING,0);
    if(!cancelled(stop)) windows_inventory(d,(1u<<FEATURES)|(1u<<SYSTEM)|(1u<<DRIVERS)|(1u<<POLICY),stop);
    d->sections[SYSTEM].durationMs=GetTickCount64()-t0;
    d->sections[FEATURES].durationMs=GetTickCount64()-tw;
    d->sections[DRIVERS].durationMs=d->sections[FEATURES].durationMs;
    mark_progress(progress,SYSTEM,cancelled(stop)?MOD_CANCELLED:d->sections[SYSTEM].note[0]?MOD_PARTIAL:MOD_DONE,d->sections[SYSTEM].durationMs);
    mark_progress(progress,FEATURES,cancelled(stop)?MOD_CANCELLED:d->sections[FEATURES].note[0]?MOD_PARTIAL:MOD_DONE,d->sections[FEATURES].durationMs);
    mark_progress(progress,DRIVERS,cancelled(stop)?MOD_CANCELLED:d->sections[DRIVERS].note[0]?MOD_PARTIAL:MOD_DONE,d->sections[DRIVERS].durationMs);
    if(!cancelled(stop) && windows_server()) {
        Q tr=GetTickCount64();
        mark_progress(progress,ROLES,MOD_RUNNING,0);
        read_server_roles(&d->sections[ROLES],stop);
        d->sections[ROLES].durationMs=GetTickCount64()-tr;
        mark_progress(progress,ROLES,cancelled(stop)?MOD_CANCELLED:d->sections[ROLES].note[0]?MOD_PARTIAL:MOD_DONE,d->sections[ROLES].durationMs);
    }
#if !CORE_BUILD
    if(sysWorker) {
        WaitForSingleObject(sysWorker,0xffffffffu);
        while(!__atomic_load_n(&sysJob.completed,__ATOMIC_ACQUIRE)) Sleep(8);
        CloseHandle(sysWorker);
    }
    if(netWorker) {
        WaitForSingleObject(netWorker,0xffffffffu);
        while(!__atomic_load_n(&netJob.completed,__ATOMIC_ACQUIRE)) Sleep(8);
        CloseHandle(netWorker);
    }
    if(swWorker) {
        WaitForSingleObject(swWorker,0xffffffffu);
        while(!__atomic_load_n(&swJob.completed,__ATOMIC_ACQUIRE)) Sleep(8);
        CloseHandle(swWorker);
    }
#endif
    if(!cancelled(stop)) {
        flags(&d->sections[POLICY]);
        task_names(&d->sections[POLICY],stop);
        service_checks(d);
        U missingKb=patch_baseline_check(d);
        security_assessment(d,missingKb);
    }
    d->sections[POLICY].durationMs=GetTickCount64()-tw;
    mark_progress(progress,POLICY,cancelled(stop)?MOD_CANCELLED:d->sections[POLICY].note[0]?MOD_PARTIAL:MOD_DONE,d->sections[POLICY].durationMs);
    d->cancelled=d->partial=cancelled(stop);
    for(U i=0;i<SECTIONS;i++) if(d->sections[i].note[0]) d->partial=1;
    finish_snapshot(d,ticks);
    if(bgMode) SetThreadPriority(GetCurrentThread(),0x00020000);
    diag_log(S_("collect"),low_impact?S_("低扰动无侵略基础采集完成"):parallel_software?S_("并行基础采集完成"):S_("标准基础采集完成"));
    return d;
}
void free_dataset(Dataset *d) {
    if(!d) return;
    for(U j=0;j<SECTIONS;j++) free_section(&d->sections[j]);
    free_dataset(d->evidence);
    release(d->searchTerms);
    release(d);
}
void free_section(Section *s) {
    for(U i=0;i<s->used;i++) {
        for(U k=0;k<s->cols;k++) release(s->rows[i].values[k]);
        release(s->rows[i].detail);
        release(s->rows[i].links);
    }
    release(s->rows);
}
