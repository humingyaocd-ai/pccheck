enum { GROUPS=18 };
static S const names25[GROUPS]={
 S_("硬件信息"),S_("操作系统"),S_("系统补丁"),S_("已安装软件"),S_("设备驱动"),S_("网络配置"),S_("路由配置"),S_("端口状态"),S_("运行进程"),S_("系统服务"),S_("系统组件"),S_("环境变量"),S_("启动项目"),S_("计划任务"),S_("用户权限"),S_("安全配置"),S_("共享配置"),S_("服务器及容器")};
static const I origin[GROUPS]={HARDWARE,SYSTEM,-1,SOFTWARE,DRIVERS,NETWORK,-1,PORTS,PROCESSES,SERVICES,FEATURES,PATHS,-1,-1,-1,-1,-1,ROLES};
static void drop_groups(Section *g){
 if(!g)return;
 for(U i=0;i<GROUPS;i++) if(origin[i]<0) free_section(&g[i]);
 release(g);
}
static Section *map_groups(const Dataset *data){
 Section *g=alloc(GROUPS*sizeof(*g));
 if(!g)return 0;
 for(U i=0;i<GROUPS;i++){
    if(origin[i]>=0) g[i]=data->sections[origin[i]];
    else {
        g[i].cols=3;
        g[i].headers[0]=S_("类别");g[i].headers[1]=S_("对象");g[i].headers[2]=S_("本机信息");
        const Section *s=&data->sections[i==2?SYSTEM:POLICY];
        if(s->note[0])note(&g[i],s->note);
    }
    if(!g[i].cols){
        g[i].cols=3;g[i].headers[0]=S_("标识");g[i].headers[1]=S_("名称");g[i].headers[2]=S_("状态");
        note(&g[i],S_("不适用：当前系统无服务器角色查询"));
    }
    g[i].title=names25[i];
 }
 for(U k=0;k<2;k++){
    const Section *s=&data->sections[k?POLICY:SYSTEM];
    for(U j=0;j<s->used;j++){
        const Record *r=&s->rows[j]; S key=r->values[0];
        if(!k && !prefix(key,S_("补丁 KB")))continue;
        U n=!k?2:prefix(key,S_("IPv4"))?6:prefix(key,S_("启动项"))?12:
            prefix(key,S_("计划任务"))?13:prefix(key,S_("本地账号"))?14:prefix(key,S_("共享"))?16:15;
        U before=g[n].used;
        add(&g[n],(const S[]){key,r->values[1],r->values[2]});
        if(g[n].used==before){drop_groups(g);return 0;}
    }
 }
 return g;
}
static S status25(const Section *s){
 if(prefix(s->note,S_("不适用")))return S_("不适用");
 if(prefix(s->note,S_("未采集")))return S_("未采集");
 if(prefix(s->note,S_("部分搜索")))return s->used?S_("部分搜索"):S_("部分搜索（无命中）");
 if(s->note[0])return s->used?S_("部分采集"):S_("采集失败");
 return s->used?S_("已完成"):S_("无记录");
}
