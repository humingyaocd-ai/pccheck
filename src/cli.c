#include "model.h"

H heap;
enum { ARG_MAX=2*MAX_TERMS+10, COMMAND_MAX=8191 };
typedef struct {
    I argc;
    W *args[ARG_MAX];
    W command[COMMAND_MAX+1];
    AuditRequest request;
    S output,name,folder;
    I list;
    U port, targetMode, excludeCount;
    S excludes[MAX_EXCLUDES];
} Options;

static void console(U stream,S text) {
    H handle=GetStdHandle(stream);
    if(!handle || handle==BAD_HANDLE) return;
    U wrote=0, count=(U)length(text);
    if(WriteConsoleW(handle,text,count,&wrote,0)) return;
    I bytes=WideCharToMultiByte(65001,0,text,(I)count,0,0,0,0);
    if(bytes<=0) return;
    char *utf8=alloc((size_t)bytes);
    if(!utf8) return;
    if(WideCharToMultiByte(65001,0,text,(I)count,utf8,bytes,0,0)==bytes)
        WriteFile(handle,utf8,(U)bytes,&wrote,0);
    release(utf8);
}
static I whitespace(W c) { return c==' ' || c=='\t'; }
static I same(S a,S b) {
    while(*a && *a==*b) { a++; b++; }
    return *a==*b;
}
static I split_args(Options *options,S command) {
    if(!*command || length(command)>COMMAND_MAX) return 0;
    W *out=options->command;
    options->args[options->argc++]=out;
    I quoted=0;
    while(*command && (quoted || !whitespace(*command))) {
        if(*command=='"') quoted=!quoted;
        else *out++=*command;
        command++;
    }
    if(quoted) return 0;
    *out++=0;
    while(*command) {
        while(whitespace(*command)) command++;
        if(!*command) break;
        if((U)options->argc>=ENDOF(options->args)) return 0;
        options->args[options->argc++]=out;
        quoted=0;
        while(*command && (quoted || !whitespace(*command))) {
            size_t slashes=0;
            while(*command=='\\') { slashes++; command++; }
            if(*command=='"') {
                for(size_t i=0;i<slashes/2;i++) *out++='\\';
                if(slashes%2) { *out++='"'; command++; }
                else if(quoted && command[1]=='"') { *out++='"'; command+=2; }
                else { quoted=!quoted; command++; }
            } else {
                while(slashes) { *out++='\\'; slashes--; }
                if(!*command || (!quoted && whitespace(*command))) break;
                *out++=*command++;
            }
        }
        if(quoted) return 0;
        *out++=0;
    }
    return 1;
}
static I read_options(Options *options) {
    static S const scopes[]={S_("all"),S_("software"),S_("processes"),S_("services"),S_("drivers"),
        S_("features"),S_("path"),S_("roles")};
    I scopeSet=0;
    for(I i=1;i<options->argc;i++) {
        S argument=options->args[i];
        if(same(argument,S_("--list"))) {options->list=1; continue;}
        if(same(argument,S_("--no-powershell"))) { allow_roles=0; continue; }
        if(same(argument,S_("--with-roles"))) { allow_roles=1; continue; }
        if(same(argument,S_("--diag-log"))) { diag_enabled=1; continue; }
        if(same(argument,S_("--low-impact"))) { low_impact=1; slow_search=1; parallel_software=0; allow_roles=0; continue; }
        if(same(argument,S_("--removable-only"))) { removable_only=1; continue; }
        if(same(argument,S_("--no-pe-inspect"))) { no_pe_inspect=1; continue; }
        if(++i>=options->argc) return 0;
        S value=options->args[i];
        if(!*value || (value[0]=='-' && value[1]=='-')) return 0;
        if(same(argument,S_("--output")) && !options->output) options->output=value;
        else if(same(argument,S_("--files"))) options->folder=value;
        else if(same(argument,S_("--target"))) {
            if(same(value,S_("files"))) options->targetMode=SEARCH_FILES_ONLY;
            else if(same(value,S_("dirs"))) options->targetMode=SEARCH_DIRS_ONLY;
            else if(same(value,S_("all"))) options->targetMode=SEARCH_FILES_AND_DIRS;
            else return 0;
        } else if(same(argument,S_("--exclude"))) {
            if(options->excludeCount>=MAX_EXCLUDES) return 0;
            options->excludes[options->excludeCount++]=value;
        }
        else if(same(argument,S_("--name")) && !options->name && length(value)<=MAX_NAME) options->name=value;
        else if(same(argument,S_("--port")) && !options->port && parse_port(value,&options->port)) {}
        else if(same(argument,S_("--scope")) && !scopeSet) {
            U scope=0;
            while(scope<ENDOF(scopes) && !same(value,scopes[scope])) scope++;
            if(scope==ENDOF(scopes)) return 0;
            options->request.area=scope;
            scopeSet=1;
        } else if(same(argument,S_("--search"))) {
            if(options->request.used>=MAX_TERMS || length(value)>MAX_NAME) return 0;
            while(whitespace(*value) || *value==0x3000) value++;
            if(!*value) return 0;
            for(S p=value;*p;p++) if(*p=='\r' || *p=='\n') return 0;
            W *term=options->request.terms[options->request.used++];
            copy(term,MAX_NAME+1,value);
            size_t size=length(term);
            while(size && (whitespace(term[size-1]) || term[size-1]==0x3000)) term[--size]=0;
        } else return 0;
    }
    if(options->folder && (options->list || options->request.used || options->port || scopeSet)) return 0;
    if(options->list) {
        W *v=alloc((TERM_INPUT_LIMIT+1)*sizeof(W));
        I ok=!options->request.used && v && read_list(0,v,TERM_INPUT_LIMIT+1) &&
            prepare_audit(&options->request,v,options->request.area);
        release(v); if(!ok) return 0;
    }
    return options->output && !(scopeSet && !options->request.used) &&
        !(options->port && options->request.used);
}
static void usage(U stream) {
    console(stream,APP_NAME);
    console(stream,S_(" · Windows Server Core 命令行版\r\n"
        "清单  --list 读取 check.txt，--files <本地目录> [--target files|dirs|all] [--exclude <目录>] 按 files.txt 搜索。\r\n"
        "用法  --output <本地目录> [--name <识别名>] [--port <1–65535>] [--with-roles] [--diag-log]\r\n"
        "无侵略 [--low-impact 后台低扰动] [--removable-only 仅允许保存至移动盘] [--no-pe-inspect 跳过PE头读取]\r\n"
        "排查  --output <本地目录> --search <关键字> [--search <关键字>] [--scope <范围>]\r\n"
        "范围  all / software / processes / services / drivers / features / path / roles\r\n"
        "示例  电脑基础信息核查软件-Core-x64.exe --output \"E:\\采集报告\" --low-impact --removable-only --no-pe-inspect\r\n"
        "返回值  0 已保存，1 参数错误，2 采集或保存失败，3 已保存部分采集报告，5 安全初始化失败。\r\n"));
}
#include "menu.inc"
__attribute__((no_stack_protector)) void start(void) {
    security_start();
    heap=GetProcessHeap();
    Options *options=heap ? alloc(sizeof(*options)) : 0;
    if(!options) ExitProcess(2);
    if(!split_args(options,GetCommandLineW())) { usage((U)-12); release(options); ExitProcess(1); }
    I help=options->argc==1 || (options->argc==2 && same(options->args[1],S_("--help")));
    if(help) { usage((U)-11); release(options); ExitProcess(0); }
    if(options->argc==2 && same(options->args[1],S_("--version"))) {
        console((U)-11,COLLECTOR_VERSION);
        console((U)-11,S_("\r\n"));
        release(options); ExitProcess(0);
    }
    I loop=options->argc==2 && same(options->args[1],S_("--menu"));
    static W last[330];
    for(;;){
    if(loop){
        memset(options,0,sizeof(*options));allow_roles=0;
        I act=interactive(options);
        if(act==3){console((U)-11,*last?last:S_("本次运行尚无报告"));continue;}
        if(act==2)continue;
        if(!act){console((U)-12,S_("输入或清单无效。"));continue;}
    } else if(!read_options(options)){usage((U)-12);release(options);ExitProcess(1);}

    W verified[260], output[330];
    if(!normalize_local_dir(options->output,verified,ENDOF(verified))) {
        console((U)-12,S_("请指定存在的本地磁盘目录。网络位置、云同步目录和重定向目录不可用。\r\n"));
        if(loop)continue;
        release(options); ExitProcess(2);
    }
    Dataset *report=0;
    if(options->folder){
        FileSearchRequest *r=alloc(sizeof(*r));
        W *v=alloc((FILE_INPUT_LIMIT+1)*sizeof(W));
        if(r && v && normalize_local_dir(options->folder,r->directory,260) &&
            read_list(1,v,FILE_INPUT_LIMIT+1) && prepare_file_search(r,v)) {
            r->contains=1;
            r->targetMode=options->targetMode;
            for(U ei=0;ei<options->excludeCount;ei++) {
                if(normalize_local_dir(options->excludes[ei],r->excludeDirs[r->excludeCount],260))
                    r->excludeCount++;
            }
            report=search_files(r);
        }
        release(v);release(r);
    } else report=options->request.used ? audit(&options->request) : collect();
    if(!report) {
        console((U)-12,S_("无法创建本次采集报告。\r\n"));
        if(loop)continue;
        release(options); ExitProcess(2);
    }
    if(options->port) {
        query_port(&report->sections[PORTS],options->port);
        if(report->sections[PORTS].note[0]) report->partial=1;
    }
    I saved=save(report,options->name ? options->name : S_(""),verified,output,ENDOF(output));
    if(diag_enabled && saved) {
        W diagOut[330];
        if(save_diag_log(verified,diagOut,ENDOF(diagOut))) {
            console((U)-11,diagOut);
            console((U)-11,S_("\r\n"));
        }
    }
    if(report->partial && saved) console((U)-11,S_("已保存部分采集报告。请查看「报告概览」和「专项排查」中的说明。\r\n"));
    console(saved ? (U)-11 : (U)-12,output);
    console(saved ? (U)-11 : (U)-12,S_("\r\n"));
    U result=saved ? (report->partial ? 3u : 0u) : 2u;
    free_dataset(report);
    if(loop){if(saved)copy(last,330,output);continue;}
    release(options);
    ExitProcess(result);
    }
}
