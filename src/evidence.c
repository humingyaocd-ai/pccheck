#include "model.h"

enum { CLIPBOARD_UNICODE=13, GLOBAL_MOVEABLE=2 };

static I shell_open(H owner,S action,S item,S arguments,S directory) {
    if(CoInitializeEx(0,2u|4u)<0) return 0;
    I opened=(IP)ShellExecuteW(owner,action,item,arguments,directory,SW_SHOW)>32;
    CoUninitialize();
    return opened;
}
static I open_system_tool(H owner,S exe,S snapin) {
    W system[260], path[280], argument[290];
    U size=GetSystemDirectoryW(system,ENDOF(system));
    if(!size || size>=ENDOF(system)) return 0;
    copy(path,ENDOF(path),system);
    append_char(path,ENDOF(path),'\\');
    append(path,ENDOF(path),exe);
    if(snapin) {
        copy(argument,ENDOF(argument),S_("\""));
        append(argument,ENDOF(argument),system);
        append_char(argument,ENDOF(argument),'\\');
        append(argument,ENDOF(argument),snapin);
        append_char(argument,ENDOF(argument),'"');
    }
    return shell_open(owner,S_("open"),path,snapin?argument:0,system);
}
static I locate_file(S path) {
    if(CoInitializeEx(0,2u|4u)<0) return 0;
    void *item=0;
    I opened=SHParseDisplayName(path,0,&item,0,0)>=0 && item &&
        SHOpenFolderAndSelectItems(item,0,0,0)>=0;
    CoTaskMemFree(item);
    CoUninitialize();
    return opened;
}
static I select_local_any(S input,I allowDir) {
    W *path=alloc(LONG_PATH_CAP*sizeof(W));
    if(!path) return 0;
    I directory=0;
    I ok=verify_local_item(input,path,LONG_PATH_CAP,&directory) && (allowDir || !directory) && locate_file(path);
    release(path);
    return ok;
}
I select_local_file(S input) {
    return select_local_any(input,1);
}
static I open_path_folder(H owner,S input) {
    size_t size=length(input);
    while(size && (*input==' ' || *input=='\t')) { input++; size--; }
    while(size && (input[size-1]==' ' || input[size-1]=='\t')) size--;
    if(size>=2 && *input=='"' && input[size-1]=='"') { input++; size-=2; }
    W raw[260], expanded[260], path[260];
    if(!size || size>=ENDOF(raw)) return 0;
    for(U i=0;i<size;i++) raw[i]=input[i]=='/' ? '\\' : input[i];
    raw[size]=0;
    U needed=ExpandEnvironmentStringsW(raw,expanded,ENDOF(expanded));
    I directory=0;
    if(!needed || needed>ENDOF(expanded) || !verify_local_item(expanded,path,ENDOF(path),&directory) || !directory) return 0;
    return shell_open(owner,S_("explore"),path,0,path);
}
static S open_software_evidence(H owner,const Record *row) {
    if(select_local_any(row->values[SW_PATH],0))
        return S_("已在文件资源管理器中选中登记指向的文件。");
    if(shell_open(owner,S_("open"),S_("ms-settings:appsfeatures"),0,0))
        return S_("已打开「已安装的应用」。请按软件名称核查。");
    if(open_system_tool(owner,S_("control.exe"),S_("appwiz.cpl")))
        return S_("已打开「程序和功能」。请按软件名称核查。");
    return S_("无法打开应用列表。请打开 Windows 设置中的「已安装的应用」。");
}
static I open_server_role(H owner,S id) {
    if(!allow_roles) return 0;
    size_t size=length(id);
    if(!size || size>160) return 0;
    for(size_t i=0;i<size;i++) {
        W c=id[i];
        if((c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9') || c=='-' || c=='_' || c=='.') continue;
        return 0;
    }
    W executable[260], arguments[520];
    if(!server_powershell(executable,ENDOF(executable))) return 0;
    copy(arguments,ENDOF(arguments),S_("-NoLogo -NoProfile -NoExit -Command \""
        "$ErrorActionPreference='Stop';"
        "Import-Module ($PSHOME+'\\Modules\\ServerManager\\ServerManager.psd1');"
        "ServerManager\\Get-WindowsFeature -Name '"));
    append(arguments,ENDOF(arguments),id);
    append(arguments,ENDOF(arguments),S_("' | Format-List Name,DisplayName,InstallState\""));
    return shell_open(owner,S_("open"),executable,arguments,0);
}
S locate_native_evidence(H owner,U section,const Record *row) {
    S exe=0, snapin=0, opened=0, failed=0;
    switch(section) {
        case FILES:
            return select_local_file(row->values[FILE_PATH]) ?
                S_("已在文件资源管理器中定位该文件（已复核实时存在）。") :
                S_("快照记录的文件已移动、删除或不可访问，请重新实时搜索。");
        case SOFTWARE:
            return open_software_evidence(owner,row);
        case FEATURES:
            exe=S_("OptionalFeatures.exe");
            opened=S_("已打开 Windows 功能。请按显示名称核查对应功能。");
            failed=S_("无法打开 Windows 功能。请在开始菜单搜索「启用或关闭 Windows 功能」。");
            break;
        case ROLES:
            if(!allow_roles) return S_("已关闭 PowerShell 查询，请手动核查角色。");
            return open_server_role(owner,row->values[0]) ?
                S_("已打开 PowerShell 查询本机指定角色或功能。") :
                S_("无法打开本机角色查询。可复制角色或功能 ID 后人工核查。");
        case SERVICES:
            exe=S_("mmc.exe"); snapin=S_("services.msc");
            opened=S_("已打开本机服务管理器。请按服务名或显示名称核查。");
            failed=S_("无法打开服务管理器。请手动打开「服务」并核查名称。");
            break;
        case DRIVERS:
            exe=S_("mmc.exe"); snapin=S_("devmgmt.msc");
            opened=S_("已打开设备管理器。请查找设备并核对驱动程序信息。");
            failed=S_("无法打开设备管理器。请手动打开并核对设备与驱动信息。");
            break;
        case PROCESSES: {
            Q start=0;
            I state=read_process_start(row->processId,&start);
            if(!state || (state>0 && row->processStart && row->processStart!=start))
                return S_("该进程已退出或 PID 已被复用。请重新排查。");
            exe=S_("Taskmgr.exe");
            opened=state>0 && row->processStart ?
                S_("已打开任务管理器。请在「详细信息」按进程名和 PID 核查。") :
                S_("已打开任务管理器。原进程身份待核实，请核对进程名和 PID。");
            failed=S_("无法打开任务管理器。请手动打开并核对进程名和 PID。");
            break;
        }
        case PATHS:
            if(open_path_folder(owner,row->values[2])) return S_("已打开 PATH 指向的本地目录，变量按本程序的当前环境展开。");
            exe=S_("SystemPropertiesAdvanced.exe");
            opened=S_("已打开高级系统设置。请进入「环境变量」核查 PATH。");
            failed=S_("无法打开高级系统设置。可手动打开「环境变量」核查 PATH。");
            break;
        default:
            return S_("这条证据没有对应的系统位置。");
    }
    return open_system_tool(owner,exe,snapin) ? opened : failed;
}

static H clipboard_storage(const void *data,size_t bytes) {
    H memory=GlobalAlloc(GLOBAL_MOVEABLE,bytes);
    if(!memory) return 0;
    void *target=GlobalLock(memory);
    if(!target) { GlobalFree(memory); return 0; }
    memcpy(target,data,bytes);
    GlobalUnlock(memory);
    return memory;
}
I copy_evidence(H owner,const Section *section,const Record *record,const Moment *captured) {
    W moment[40];
    format_moment(moment,ENDOF(moment),captured);
    size_t capacity=length(section->title)+length(moment)+24;
    for(U i=0;i<section->cols;i++)
        capacity+=length(section->headers[i])+length(record->values[i])+8;
    W *text=alloc(capacity*sizeof(W));
    if(!text) return 0;
    copy(text,capacity,section->title);
    append(text,capacity,S_("\r\n排查时间  "));
    append(text,capacity,moment);
    for(U i=0;i<section->cols;i++) {
        append(text,capacity,S_("\r\n"));
        append(text,capacity,section->headers[i]);
        append(text,capacity,S_("  "));
        append(text,capacity,record->values[i]);
    }
    I copied=copy_local_text(owner,text);
    release(text);
    return copied;
}
I copy_local_text(H owner,S text) {
    if(!allow_copy) return 0;
    U marker=1;
    U privateFormat=RegisterClipboardFormatW(S_("ExcludeClipboardContentFromMonitorProcessing"));
    H privacy=privateFormat ? clipboard_storage(&marker,sizeof(marker)) : 0;
    H contents=clipboard_storage(text,(length(text)+1)*sizeof(W));
    I copied=0;
    if(privacy && contents && OpenClipboard(owner)) {
        if(EmptyClipboard() && SetClipboardData(privateFormat,privacy)) {
            privacy=0;
            if(SetClipboardData(CLIPBOARD_UNICODE,contents)) {
                contents=0;
                copied=1;
            }
        }
        CloseClipboard();
    }
    if(privacy) GlobalFree(privacy);
    if(contents) GlobalFree(contents);
    return copied;
}
