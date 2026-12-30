#include "model.h"

enum { ROLE_BYTES=512*1024, ROLE_TIMEOUT=60000, PIPE_CLOSED=109, WAIT_TIMEOUT=258 };

I server_powershell(W *path,size_t capacity) {
    U size=GetWindowsDirectoryW(path,(U)capacity);
    if(!size || size>=capacity || size+55>=capacity) return 0;
#if defined(__i386__)
    append(path,capacity,host_arch()==0 ? S_("\\System32") : S_("\\Sysnative"));
#else
    append(path,capacity,S_("\\System32"));
#endif
    append(path,capacity,S_("\\WindowsPowerShell\\v1.0\\powershell.exe"));
    return 1;
}

static S role_status(S raw) {
    if(CompareStringOrdinal(raw,-1,S_("Installed"),-1,1)==2) return S_("已安装");
    if(CompareStringOrdinal(raw,-1,S_("Available"),-1,1)==2) return S_("未安装");
    if(CompareStringOrdinal(raw,-1,S_("Removed"),-1,1)==2) return S_("有效负载已移除");
    return S_("状态未知");
}

static I read_rows(Section *section,W *data,U count) {
    U first=(count && data[0]==0xfeff) ? 1u : 0u;
    I complete=(first<count);
    for(U at=first;at<count;at++) {
        if(data[at]!='\n') continue;
        U end=at;
        if(end>first && data[end-1]=='\r') end--;
        data[end]=0;
        if(end>first) {
            W *name=data+first, *display=0, *status=0;
            for(W *p=name;*p;p++) {
                if(*p!='\t') continue;
                *p=0;
                if(!display) display=p+1;
                else if(!status) status=p+1;
                else { status=0; break; }
            }
            if(!*name || !display || !status || !*status) complete=0;
            else add(section,(const S[]){name,display,role_status(status)});
        }
        first=at+1;
    }
    return complete && first==count && section->used;
}

enum { PIPE_ERROR, PIPE_OK, PIPE_TIMEOUT, PIPE_LIMIT, PIPE_CANCEL };
static I pipe_output(H process,H input,W *output,U *taken,const U *stop) {
    Q start=GetTickCount64();
    I exited=0;
    while(GetTickCount64()-start<ROLE_TIMEOUT) {
        if(cancelled(stop)) return PIPE_CANCEL;
        U available=0;
        if(!PeekNamedPipe(input,0,0,0,&available,0)) {
            if(GetLastError()!=PIPE_CLOSED) return PIPE_ERROR;
            return WaitForSingleObject(process,1000)==0 ? PIPE_OK : PIPE_ERROR;
        }
        if(available) {
            U room=ROLE_BYTES-*taken;
            if(!room) return PIPE_LIMIT;
            U got=0;
            if(!ReadFile(input,(B*)output+*taken,available<room ? available : room,&got,0) || !got) return PIPE_ERROR;
            *taken+=got;
            continue;
        }
        if(exited) return PIPE_OK;
        U wait=WaitForSingleObject(process,50);
        if(wait==0) exited=1;
        else if(wait!=WAIT_TIMEOUT) return PIPE_ERROR;
    }
    return PIPE_TIMEOUT;
}

void read_server_roles(Section *section,const U *stop) {
    section->id=S_("server-roles");
    section->title=S_("服务器角色和功能");
    section->cols=3;
    section->headers[0]=S_("角色或功能 ID");
    section->headers[1]=S_("显示名称");
    section->headers[2]=S_("安装状态");
    if(!windows_server()) { note(section,S_("此分组适用于 Windows Server")); return; }
    if(!allow_roles) { note(section,S_("未采集：已关闭 PowerShell 服务器角色查询")); return; }

    W executable[260], command[1060];
    W *buffer=alloc(ROLE_BYTES+sizeof(W));
    H input=0, output=0, nullDevice=BAD_HANDLE;
    PROCESS_INFO child={0};
    U captured=0, code=1;
    I okay=0;
    S failure=S_("无法启动本机 ServerManager 查询，请核查模块与权限");
    SECURITY_ATTRS attributes={sizeof(attributes),0,1};
    STARTUP_INFO startup={0};
    if(cancelled(stop)) { failure=S_("服务器角色查询已取消"); goto done; }
    if(!buffer || !server_powershell(executable,ENDOF(executable))) goto done;

    copy(command,ENDOF(command),S_("\""));
    append(command,ENDOF(command),executable);
    append(command,ENDOF(command),S_("\" -NoLogo -NoProfile -NonInteractive -Command \""
        "$ErrorActionPreference='Stop';$ProgressPreference='SilentlyContinue';"
        "Import-Module ($PSHOME+'\\Modules\\ServerManager\\ServerManager.psd1');"
        "[Console]::OutputEncoding=[Text.Encoding]::Unicode;"
        "ServerManager\\Get-WindowsFeature | ForEach-Object {"
        "[Console]::WriteLine($_.Name+[char]9+($_.DisplayName -replace '[\\r\\n\\t]',' ')+[char]9+$_.InstallState)"
        "}\""));
    if(!CreatePipe(&input,&output,&attributes,0) || !SetHandleInformation(input,1,0)) goto done;
    nullDevice=CreateFileW(S_("NUL"),0xc0000000u,3,&attributes,3,FILE_ATTRIBUTE_NORMAL,0);
    if(nullDevice==BAD_HANDLE) goto done;
    startup.size=sizeof(startup);
    startup.flags=0x100;
    startup.input=startup.error=nullDevice;
    startup.output=output;
    W workingDir[260];
    U windowsSize=GetWindowsDirectoryW(workingDir,ENDOF(workingDir));
    if(!windowsSize || windowsSize>=ENDOF(workingDir) ||
       !CreateProcessW(executable,command,0,0,1,0x08000000u,0,workingDir,&startup,&child)) goto done;
    CloseHandle(output); output=0;
    CloseHandle(child.thread);
    I pipe=pipe_output(child.process,input,buffer,&captured,stop);
    if(pipe!=PIPE_OK && WaitForSingleObject(child.process,250)==WAIT_TIMEOUT) {
        TerminateProcess(child.process,1);
        WaitForSingleObject(child.process,1000);
    }
    okay=pipe==PIPE_OK && GetExitCodeProcess(child.process,&code) && !code;
    failure=pipe==PIPE_TIMEOUT ? S_("服务器角色查询超过 60 秒，结果可能不完整") :
        pipe==PIPE_CANCEL ? S_("服务器角色查询已取消") :
        pipe==PIPE_LIMIT ? S_("服务器角色输出达到容量上限") :
        pipe==PIPE_ERROR ? S_("服务器角色输出读取失败") :
        !okay ? S_("ServerManager 查询返回失败，请核查模块与权限") :
        S_("服务器角色返回的结构化记录不完整");
    CloseHandle(child.process);

done:
    if(input) CloseHandle(input);
    if(output) CloseHandle(output);
    if(nullDevice!=BAD_HANDLE) CloseHandle(nullDevice);
    I parsed=captured && read_rows(section,buffer,captured/sizeof(*buffer));
    release(buffer);
    if(!okay || !parsed || (captured&1u))
        note(section,failure);
}
