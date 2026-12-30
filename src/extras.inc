static void extra(void *ctx,void *obj,S item,S key,S field) {
    W a[260],b[512];
    wmi_value(obj,key,a,260);
    wmi_value(obj,field,b,512);
    if(!a[0]) {note(ctx,S_("部分标识未读取"));return;}
    add(ctx,(const S[]){item,a,b[0]?b:S_("未取得")});
}
static void shares(void *c,void *o){extra(c,o,S_("共享名称与路径"),S_("Name"),S_("Path"));}
static void startup(void *c,void *o){extra(c,o,S_("启动项与来源"),S_("Name"),S_("Location"));}
static void route(void *c,void *o){extra(c,o,S_("IPv4 目标与下一跳"),S_("Destination"),S_("NextHop"));}
static void bios(void *c,void *o){extra(c,o,S_("BIOS 厂商与版本"),S_("Manufacturer"),S_("SMBIOSBIOSVersion"));}
static void boots(void *c,void *o){extra(c,o,S_("安装与上次启动时间（DMTF）"),S_("InstallDate"),S_("LastBootUpTime"));}
static void users(void *c,void *o){
    W name[256]; wmi_value(o,S_("Name"),name,256);
    VARIANT v={0}; I hr=((GetProperty)vtable(o)[4])(o,S_("Disabled"),0,&v,0,0);
    S status=hr>=0 && v.type==11?(v.value.number?S_("禁用"):S_("启用")):S_("未取得");
    VariantClear(&v);
    add(c,(const S[]){S_("本地账号"),name,status});
}
static void flags(Section *s) {
    static const struct {S name,path,key;I inverse;} rules[]={
        {S_("远程桌面允许连接"),S_("SYSTEM\\CurrentControlSet\\Control\\Terminal Server"),S_("fDenyTSConnections"),1},
        {S_("防火墙 · 域"),S_("SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy\\DomainProfile"),S_("EnableFirewall"),0},
        {S_("防火墙 · 专用"),S_("SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy\\StandardProfile"),S_("EnableFirewall"),0},
        {S_("防火墙 · 公用"),S_("SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy\\PublicProfile"),S_("EnableFirewall"),0},
        {S_("安全启动"),S_("SYSTEM\\CurrentControlSet\\Control\\SecureBoot\\State"),S_("UEFISecureBootEnabled"),0},
        {S_("当前用户代理"),S_("Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings"),S_("ProxyEnable"),0}};
    for(U i=0;i<ENDOF(rules);i++){
        U val=0,n=4;
        I ok=!RegGetValueW(i==5?HKCU:HKLM,rules[i].path,rules[i].key,RRF_DWORD,0,&val,&n) && val<=1 && n==4;
        add(s,(const S[]){S_("本地登记，策略可能覆盖"),rules[i].name,ok?((val!=0)^rules[i].inverse?S_("是"):S_("否")):S_("未取得")});
        if(!ok && !s->note[0]) note(s,S_("部分配置未登记或受限"));
    }
}
static void task_names(Section *s,const U *stop) {
    H tasks=0;
    S path=S_("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Schedule\\TaskCache\\Tasks");
    if(RegOpenKeyExW(HKLM,path,0,KEY_READ|(host_arch()?WOW64_64KEY:0),&tasks)) {
        note(s,S_("计划任务缓存不可用"));return;
    }
    U missing=0;
    for(U i=0;!cancelled(stop);i++){
        W guid[80],name[512];U n=80;
        I rc=RegEnumKeyExW(tasks,i,guid,&n,0,0,0,0);
        if(rc==NO_MORE_ITEMS) break;
        if(rc || i>=MAX_ROWS){missing++;break;}
        U bytes=sizeof(name);
        if(RegGetValueW(tasks,guid,S_("Path"),RRF_SZ,0,name,&bytes)) {missing++;continue;}
        name[511]=0;
        add(s,(const S[]){S_("计划任务登记"),name,S_("仅缓存名称，状态待核实")});
    }
    RegCloseKey(tasks);
    if(missing) note(s,S_("部分计划任务无法读取"));
}
static void service_checks(Dataset *d) {
    static S const names[]={S_("WinDefend"),S_("MpsSvc"),S_("wuauserv"),S_("TermService"),S_("LanmanServer"),S_("vmcompute"),S_("docker")};
    Section *sv=&d->sections[SERVICES];
    for(U k=0;k<ENDOF(names);k++) for(U i=0;i<sv->used;i++){
        Record *r=sv->rows+i;
        if(CompareStringOrdinal(r->values[0],-1,names[k],-1,1)==2)
            add(&d->sections[POLICY],(const S[]){S_("服务状态（非策略）"),r->values[0],r->values[2]});
    }
}
static U patch_baseline_check(Dataset *d) {
    W *raw=alloc(4096*sizeof(W));
    if(!raw) return 0;
    if(!read_baseline(raw,4096)) { release(raw); return 0; }
    Section *sys=&d->sections[SYSTEM], *pol=&d->sections[POLICY];
    U total=0, matched=0, missing=0;
    S p=raw;
    while(*p) {
        while(*p=='\r' || *p=='\n' || *p==' ' || *p=='\t') p++;
        S start=p;
        while(*p && *p!='\r' && *p!='\n') p++;
        S end=p;
        while(end>start && (end[-1]==' ' || end[-1]=='\t')) end--;
        size_t len=(size_t)(end-start);
        if(len>=3 && len<40) {
            W kb[40];
            memcpy(kb,start,len*sizeof(W)); kb[len]=0;
            I found=0;
            for(U i=0;i<sys->used;i++) {
                if(prefix(sys->rows[i].values[0],S_("补丁 KB")) &&
                   CompareStringOrdinal(sys->rows[i].values[1],-1,kb,-1,1)==2) {
                    found=1; break;
                }
            }
            total++;
            if(found) matched++; else missing++;
            add(pol,(const S[]){S_("离线补丁基线"),kb,found ? S_("已安装（符合基线）") : S_("缺失（高风险待核查）")});
        }
    }
    if(total) {
        W summary[128]={0};
        copy(summary,ENDOF(summary),S_("基线 "));
        number(summary,ENDOF(summary),total,0);
        append(summary,ENDOF(summary),S_(" 项 · 已满足 "));
        number(summary,ENDOF(summary),matched,0);
        append(summary,ENDOF(summary),S_(" 项 · 缺失 "));
        number(summary,ENDOF(summary),missing,0);
        append(summary,ENDOF(summary),S_(" 项"));
        add(pol,(const S[]){S_("离线补丁基线"),S_("基线对照汇总"),summary});
    }
    release(raw);
    return missing;
}
static void security_assessment(Dataset *d,U missingPatches) {
    Section *pol=&d->sections[POLICY], *ports=&d->sections[PORTS];
    U riskScore=0, attention=0;
    W findings[360]={0};
    I fwOff=0, rdpOn=0, sbOff=0, defStopped=0;
    for(U i=0;i<pol->used;i++) {
        S k=pol->rows[i].values[1], v=pol->rows[i].values[2];
        if(prefix(k,S_("防火墙")) && CompareStringOrdinal(v,-1,S_("否"),-1,1)==2) fwOff++;
        if(CompareStringOrdinal(k,-1,S_("远程桌面允许连接"),-1,1)==2 && CompareStringOrdinal(v,-1,S_("是"),-1,1)==2) rdpOn=1;
        if(CompareStringOrdinal(k,-1,S_("安全启动"),-1,1)==2 && CompareStringOrdinal(v,-1,S_("否"),-1,1)==2) sbOff=1;
        if(CompareStringOrdinal(k,-1,S_("WinDefend"),-1,1)==2 && CompareStringOrdinal(v,-1,S_("正在运行"),-1,1)!=2) defStopped=1;
    }
    if(fwOff) {
        riskScore+=2;
        append(findings,ENDOF(findings),S_("存在关闭的防火墙配置；"));
    }
    if(defStopped) {
        riskScore+=2;
        append(findings,ENDOF(findings),S_("WinDefend 未处于运行状态；"));
    }
    if(rdpOn) {
        attention++;
        append(findings,ENDOF(findings),S_("已允许远程桌面连接（RDP）；"));
    }
    if(sbOff) {
        attention++;
        append(findings,ENDOF(findings),S_("安全启动未启用；"));
    }
    static const U riskyPorts[]={21,23,445,3389,6379,27017};
    W exposed[120]={0};
    U exposedCount=0;
    for(U i=0;i<ports->used;i++) {
        if(CompareStringOrdinal(ports->rows[i].values[2],-1,S_("监听中"),-1,1)!=2) continue;
        U p=0;
        if(!parse_port(ports->rows[i].values[0],&p)) continue;
        for(U k=0;k<ENDOF(riskyPorts);k++) if(p==riskyPorts[k]) {
            if(exposed[0]) append(exposed,ENDOF(exposed),S_("、"));
            number(exposed,ENDOF(exposed),p,0);
            exposedCount++;
            break;
        }
    }
    if(exposedCount) {
        riskScore+=exposedCount>=2 ? 2u : 1u;
        append(findings,ENDOF(findings),S_("监听关注端口 "));
        append(findings,ENDOF(findings),exposed);
        append(findings,ENDOF(findings),S_("；"));
    }
    if(missingPatches) {
        riskScore+=2;
        append(findings,ENDOF(findings),S_("离线补丁基线存在缺失项；"));
    }
    S level=riskScore>=3 ? S_("高风险待核查") : (riskScore>=1 || attention>=2) ? S_("需关注") : S_("基础配置正常（仅供参考）");
    add(pol,(const S[]){S_("安全状态综合评估"),S_("综合评级"),level});
    add(pol,(const S[]){S_("安全状态综合评估"),S_("关注项摘要"),findings[0]?findings:S_("未发现明显基础配置异常，请结合终端策略人工复核")});
    if(exposedCount) add(pol,(const S[]){S_("安全状态综合评估"),S_("监听关注端口"),exposed});
}
