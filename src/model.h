#ifndef MODEL_H
#define MODEL_H
#include "win.h"

enum { HARDWARE, SYSTEM, SOFTWARE, DRIVERS, NETWORK, FEATURES, SERVICES, PATHS, PORTS, PROCESSES, ROLES, FILES, SEARCH_SCOPE, POLICY, SECTIONS };
enum { MAX_COLS=9, MAX_ROWS=20000, MAX_FILE_ROWS=200000, MAX_NAME=80, MAX_TERMS=24, TERM_INPUT_LIMIT=2400 };
enum { FILE_NAME_CAP=256, FILE_INPUT_LIMIT=MAX_TERMS*(FILE_NAME_CAP+2), LONG_PATH_CAP=4096, MAX_EXCLUDES=16 };
enum { SEARCH_FILES_ONLY=0, SEARCH_DIRS_ONLY=1, SEARCH_FILES_AND_DIRS=2 };
#define SOFTWARE_CONFIRMED S_("有文件依据")
#define SOFTWARE_PENDING S_("仅有安装登记")
#define SOFTWARE_RESIDUE S_("疑似卸载残留")
#define SOFTWARE_PORTABLE S_("绿色便携线索")
#define SOFTWARE_STORE S_("Store 应用")
enum { SW_NAME, SW_VERSION, SW_VENDOR, SW_SCOPE, SW_DATE, SW_STATUS, SW_PATH, SW_EVIDENCE, SW_COLUMNS };
enum { NET_NAME, NET_STATE, NET_MAC, NET_IPV4, NET_PREFIX, NET_GATEWAY, NET_DNS, NET_DHCP, NET_IPV6, NET_COLUMNS };
enum { FILE_NAME, FILE_DRIVE, FILE_PATH, FILE_MATCHES, FILE_SIZE, FILE_MODIFIED, FILE_COLUMNS };
enum { REPORT_BASE, REPORT_AUDIT, REPORT_FILES };
extern I slow_search,allow_roles,allow_copy,diag_enabled,low_impact,removable_only,no_pe_inspect;
void security_start(void);
void diag_log(S tag,S message);
void diag_clear(void);
size_t diag_copy(W *out,size_t cap);
I save_diag_log(S dir,W *result,size_t cap);
#define APP_NAME S_("电脑基础信息核查软件")
#define VERIFY_NOTICE S_("本软件采集结果基于计算机当前状态，仅供参考，请结合实际情况进行人工核查。")
#define COPYRIGHT_TEXT S_("版权所有 © 胡明尧")
#define COLLECTOR_VERSION ((S)COLLECTOR_VERSION_WIDE)
#if defined(__i386__)
#define COLLECTOR_ARCH S_("x86")
#else
#define COLLECTOR_ARCH S_("x64")
#endif
typedef struct { U start,end,section,row; } EvidenceLink;
typedef struct {
    W *values[MAX_COLS];
    W *detail;
    EvidenceLink *links;
    U linkCount, processId;
    Q processStart;
} Record;
typedef struct {
    S id, title;
    U cols;
    S headers[MAX_COLS];
    Record *rows;
    U used,capacity,maxRows;
    Q durationMs;
    W note[512];
} Section;
typedef struct { STIME local; I offsetMinutes; } Moment;
typedef struct Dataset {
    W computer[64];
    Moment started, finished;
    Q durationMs;
    Q searchScanned, searchHits, searchDenied, searchExcluded;
    I audit, partial, cancelled, snapshot; W refreshed[SECTIONS][48];
    U auditArea, hitCount;
    W *searchTerms;
    struct Dataset *evidence;
    Section sections[SECTIONS];
} Dataset;

typedef struct {
    volatile B lock;
    U activeDrives, notifyPending, finished;
    Q scanned, hits, saved, denied, skipped, excluded, tooLong;
    Q lastNotifyTick;
    Section preview;
} LiveSearch;

enum { MOD_PENDING=0, MOD_RUNNING=1, MOD_DONE=2, MOD_PARTIAL=3, MOD_CANCELLED=4 };
typedef struct {
    U doneCount, totalCount, notifyPending;
    U state[SECTIONS];
    Q elapsedMs[SECTIONS];
    H owner;
    U progressMessage;
} CollectProgress;

enum { FIND_ALL, FIND_SOFTWARE, FIND_PROCESSES, FIND_SERVICES, FIND_DRIVERS, FIND_FEATURES, FIND_PATH, FIND_ROLES, FIND_AREAS };
typedef struct { U area,used; const U *stop; W terms[MAX_TERMS][MAX_NAME+1]; } AuditRequest;
typedef struct { U keyword,area,row; } AuditCursor;
typedef struct { S query,area,name,state,value; W buffer[840]; } AuditHit;
typedef struct {
    U used;
    const U *stop;
    W terms[MAX_TERMS][FILE_NAME_CAP];
    U drives;
    I contains;
    U targetMode;
    U maxResults;
    U excludeCount;
    W excludeDirs[MAX_EXCLUDES][260];
    W directory[260];
    H owner;
    U progressMessage;
    LiveSearch *live;
} FileSearchRequest;
typedef struct {
    W fileVersion[64];
    W productVersion[64];
    W signer[160];
    W issuer[160];
    W createdDate[24];
    I hasVersion;
    I hasSignature;
    I sigValidFormat;
} PeInfo;
typedef I (*ProcessVisitor)(void*,const PROCESS_ENTRY*);
extern H heap;
extern S const audit_areas[FIND_AREAS];
void *alloc(size_t size);
void *memset(void *target,int byte,size_t count);
void *memcpy(void *target,const void *source,size_t count);
void release(void *ptr);
size_t length(S str);
I prefix(S str,S value);
void copy(W *dst,size_t limit,S str);
void append(W *dst,size_t limit,S str);
void append_char(W *dst,size_t limit,W c);
void number(W *dst,size_t limit,Q n,U pad);
void note(Section *s,S message);
void add(Section *s,const S *row);
void add_detail(Section *s,const S *row,S detail);
Dataset *collect(void);
Dataset *collect_group(const U *stop,I group);
Dataset *collect_with_progress(const U *stop,I group,CollectProgress *progress);
Dataset *collect_until(const U *stop);
void collect_audit_scope(Dataset *data,U area,const U *stop);
U correlate_portable_software(Dataset *base,const Dataset *files);
I cancelled(const U *stop);
I visit_processes(ProcessVisitor visitor,void *context);
void read_services(Section *section);
void read_paths(Section *section);
void read_server_roles(Section *section,const U *stop);
I windows_server(void);
U host_arch(void);
S architecture_name(U architecture);
void format_ip(SOCKADDRREF address,W *out,size_t capacity);
void read_ports(Section *section);
void query_port(Section *section,U port);
I parse_port(S text,U *port);
I normalize_local_dir(S input,W *dir,size_t capacity);
I local_disk(S root);
I choose_local_folder(H owner,S initial,W *out,size_t capacity);
I verify_local_item(S input,W *out,size_t capacity,I *isDirectory);
I extend_local_path(S input,W *out,size_t capacity);
I is_cloud_path(S path);
I read_process_start(U pid,Q *stamp);
S locate_native_evidence(H owner,U section,const Record *record);
I copy_evidence(H owner,const Section *section,const Record *record,const Moment *captured);
I select_local_file(S path);
I copy_local_text(H owner,S text);
I server_powershell(W *path,size_t capacity);
I prepare_audit(AuditRequest *request,S text,U area);
I parse_terms(S text,void *terms,U width,U *used);
Dataset *audit(const AuditRequest *request);
I next_audit_hit(const Dataset *data,AuditCursor *cursor,AuditHit *hit);
void describe_scope(W *out,size_t cap);
I snapshot_count(S term,const U *stop,Q *hits,W *stamp);
I snapshot_collect_matches(S term,const U *stop,Section *out,U maxAdd,Q *totalHits,W *stamp);
I snapshot_refresh_dir(S dir,const U *stop);
Q snapshot_age_seconds(void);
I snapshot_ready(void);
extern I link_snapshot;
extern I use_snapshot,parallel_software;
void clear_snapshot(void);
void live_lock(LiveSearch *live);
void live_unlock(LiveSearch *live);
void live_free(LiveSearch *live);
Dataset *search_files(const FileSearchRequest *request);
I file_matches_request(const FileSearchRequest *r,S name);
I prepare_file_search(FileSearchRequest *request,S text);
void free_dataset(Dataset *data);
void free_section(Section *section);
I save(const Dataset *data,S name,S dir,W *result,size_t size);
I shared_path(W*,U,S);
I fingerprint(S,W*);
I pe_inspect(S path,PeInfo *info);
I read_baseline(W *out,U cap);
void selfcheck(S,W*,U);
I read_list(I,W*,U);
void native_processes(Section*,const U*);
void initial_dir(W *path,size_t size);
void current_moment(Moment *time);
Q begin_snapshot(Dataset *data);
void finish_snapshot(Dataset *data,Q ticks);
void format_moment(W *out,size_t cap,const Moment *time);
void format_filename_time(W *out,size_t cap,const Moment *time);
void format_duration(W *out,size_t cap,Q ms);
void format_file_time(W *out,size_t cap,const FILETIME *stamp);
I write_xlsx(H file,const Dataset *data,S name,const Moment *saved);
I write_utf8_text(H file,S text);
#endif
