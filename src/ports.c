#include "model.h"

enum { TCP4, TCP6, UDP4, UDP6, TABLE_COUNT, MAX_TABLE_BYTES=16*1024*1024, PORT_COLS=8, PORT_SAMPLE=12 };
typedef struct { U state; B address[4]; U port; B remote[4]; U remotePort,pid; } Tcp4;
typedef struct { B address[16]; U scope,port; B remote[16]; U remoteScope,remotePort,state,pid; } Tcp6;
typedef struct { B address[4]; U port,pid; } Udp4;
typedef struct { B address[16]; U scope,port,pid; } Udp6;
_Static_assert(sizeof(Tcp4)==24 && sizeof(Tcp6)==56 && sizeof(Udp4)==12 && sizeof(Udp6)==28,"IP Helper port row sizes");
typedef struct { B *bytes; U count; } Endpoints;
typedef struct { Endpoints sets[TABLE_COUNT]; Moment moment; Section processes; W *names; Q observed; } PortSnapshot;
static const U common_tcp[]={22,53,80,135,139,443,445,3389,8080,8443};
static const U common_udp[]={53,123,137,138,161,3389,5353};

I parse_port(S text,U *port) {
    while(*text==' ' || *text=='\t') text++;
    U value=0, digits=0;
    for(;*text>='0' && *text<='9';text++) {
        if(++digits>5) return 0;
        value=value*10+(U)(*text-'0');
    }
    while(*text==' ' || *text=='\t') text++;
    if(*text || !value || value>65535) return 0;
    *port=value;
    return 1;
}
static U stride(U table) {
    static const U sizes[]={sizeof(Tcp4),sizeof(Tcp6),sizeof(Udp4),sizeof(Udp6)};
    return sizes[table];
}
static void read_table(Endpoints *store,U table) {
    U size=4;
    U family=(table==TCP6 || table==UDP6) ? AF_INET6 : AF_INET;
    for(U attempt=0;attempt<4 && size>=4 && size<=MAX_TABLE_BYTES;attempt++) {
        U cap=size;
        B *bytes=alloc(cap);
        if(!bytes) return;
        U result=table<=TCP6 ? GetExtendedTcpTable(bytes,&size,0,family,3u,0) :
                               GetExtendedUdpTable(bytes,&size,0,family,1u,0);
        if(!result) {
            U count=0;
            memcpy(&count,bytes,sizeof(count));
            if(count<=(cap-4)/stride(table)) {
                store->bytes=bytes;
                store->count=count;
                return;
            }
        }
        release(bytes);
        if(result!=INSUFFICIENT_BUFFER || size<=cap) return;
    }
}
static I port_process(void *context,const PROCESS_ENTRY *entry) {
    Section *processes=context;
    U index=processes->used;
    add(processes,(const S[]){entry->executable});
    if(processes->used==index) return 0;
    processes->rows[index].processId=entry->pid;
    return 1;
}
static void begin_ports(PortSnapshot *snapshot) {
    current_moment(&snapshot->moment);
    FILETIME fromLocal;
    if(SystemTimeToFileTime(&snapshot->moment.local,&fromLocal)) {
        Q ticks=((Q)fromLocal.high<<32)|fromLocal.low;
        snapshot->observed=(Q)((int64_t)ticks-(int64_t)snapshot->moment.offsetMinutes*INT64_C(600000000));
    }
    for(U i=0;i<TABLE_COUNT;i++) read_table(&snapshot->sets[i],i);
    snapshot->names=alloc(PORT_SAMPLE*264u*sizeof(W));
    snapshot->processes.cols=1;
    if(snapshot->names) visit_processes(port_process,&snapshot->processes);
}
static void end_ports(PortSnapshot *snapshot) {
    for(U i=0;i<TABLE_COUNT;i++) release(snapshot->sets[i].bytes);
    release(snapshot->names);
    free_section(&snapshot->processes);
}
static U host_port(U port) { return ((port&255u)<<8)|((port>>8)&255u); }
static I endpoint(const B *raw,U table,U target,W *text,size_t cap,U *pid) {
    const B *address;
    U scope=0, port;
    switch(table) {
        case TCP4: {
            const Tcp4 *r=(const Tcp4*)raw;
            if(r->state!=2u) return 0;
            address=r->address; port=r->port; *pid=r->pid; break;
        }
        case TCP6: {
            const Tcp6 *r=(const Tcp6*)raw;
            if(r->state!=2u) return 0;
            address=r->address; scope=r->scope; port=r->port; *pid=r->pid; break;
        }
        case UDP4: {
            const Udp4 *r=(const Udp4*)raw;
            address=r->address; port=r->port; *pid=r->pid; break;
        }
        default: {
            const Udp6 *r=(const Udp6*)raw;
            address=r->address; scope=r->scope; port=r->port; *pid=r->pid; break;
        }
    }
    if(host_port(port)!=target) return 0;
    B socket[28]={0};
    I is6=table==TCP6 || table==UDP6;
    socket[0]=(B)(is6 ? AF_INET6 : AF_INET);
    memcpy(socket+(is6?8:4),address,is6?16:4);
    if(is6) memcpy(socket+24,&scope,4);
    format_ip((SOCKADDRREF){socket,is6?28:16},text,cap);
    return 1;
}
static void port_row(Section *s,const PortSnapshot *snap,U port,I isUdp,S source) {
    W addresses[740]={0}, owners[260]={0}, address[96], portText[10]={0}, when[42];
    U found=0, first=isUdp?UDP4:TCP4, complete=0;
    W *names=snap->names;
    const U namesCap=PORT_SAMPLE*264u;
    if(names) *names=0;
    for(U index=first;index<first+2;index++) {
        const Endpoints *table=&snap->sets[index];
        if(!table->bytes) continue;
        complete++;
        for(U row=0;row<table->count;row++) {
            U pid=0;
            if(!endpoint(table->bytes+4+row*stride(index),index,port,address,ENDOF(address),&pid)) continue;
            if(++found<=PORT_SAMPLE) {
                if(found>1) { append(addresses,ENDOF(addresses),S_("；")); append(owners,ENDOF(owners),S_("；")); }
                append(addresses,ENDOF(addresses),address);
                number(owners,ENDOF(owners),pid,0);
                if(names) {
                    if(found>1) append(names,namesCap,S_("；"));
                    S process=S_("待核实");
                    for(U i=0;pid && i<snap->processes.used;i++) {
                        const Record *item=&snap->processes.rows[i];
                        if(item->processId!=pid || !item->values[0][0]) continue;
                        Q started=0;
                        if(snap->observed && read_process_start(pid,&started)>0 && started<=snap->observed)
                            process=item->values[0];
                        break;
                    }
                    append(names,namesCap,process);
                }
            }
        }
    }
    if(found>PORT_SAMPLE) {
        append(addresses,ENDOF(addresses),S_("；另有 "));
        number(addresses,ENDOF(addresses),found-PORT_SAMPLE,0);
        append(addresses,ENDOF(addresses),S_(" 项"));
    }
    S state=found ? (isUdp ? (complete==2 ? S_("已绑定") : S_("已绑定，部分待核实")) :
                             (complete==2 ? S_("监听中") : S_("监听中，部分待核实"))) :
         (complete<2 ? S_("待核实") : isUdp ? S_("未发现绑定") : S_("未发现监听"));
    if(complete<2 && !s->note[0]) note(s,S_("部分本机端口表读取失败，请查看行状态"));
    number(portText,ENDOF(portText),port,0);
    format_moment(when,ENDOF(when),&snap->moment);
    add(s,(const S[]){portText,isUdp?S_("UDP"):S_("TCP"),state,addresses,owners,when,source,names?names:S_("")});
}
void read_ports(Section *s) {
    static S const headers[]={S_("端口"),S_("协议"),S_("本机状态"),S_("本机绑定地址"),S_("PID"),S_("查询时间"),S_("来源"),S_("进程名称（快照）")};
    s->id=S_("ports"); s->title=S_("端口状态"); s->cols=PORT_COLS;
    for(U i=0;i<ENDOF(headers);i++) s->headers[i]=headers[i];
    PortSnapshot snapshot={0};
    begin_ports(&snapshot);
    for(U i=0;i<ENDOF(common_tcp);i++) port_row(s,&snapshot,common_tcp[i],0,S_("常用端口"));
    for(U i=0;i<ENDOF(common_udp);i++) port_row(s,&snapshot,common_udp[i],1,S_("常用端口"));
    end_ports(&snapshot);
}
void query_port(Section *s,U port) {
    for(U i=0;i<s->used;) {
        U old=0;
        if(!parse_port(s->rows[i].values[0],&old) || old!=port) { i++; continue; }
        for(U k=0;k<s->cols;k++) release(s->rows[i].values[k]);
        release(s->rows[i].detail);
        for(U next=i+1;next<s->used;next++) s->rows[next-1]=s->rows[next];
        s->used--;
    }
    PortSnapshot snapshot={0};
    begin_ports(&snapshot);
    port_row(s,&snapshot,port,0,S_("手动查询"));
    port_row(s,&snapshot,port,1,S_("手动查询"));
    end_ports(&snapshot);
}
