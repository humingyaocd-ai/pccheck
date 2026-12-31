#define _GNU_SOURCE
#define WIN extern __attribute__((ms_abi))
#include "../win.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#include <pthread.h>

#define ABI __attribute__((ms_abi))
typedef IP (ABI *WinProc)(H,U,UP,IP);
typedef U (ABI *WinThread)(void*);
static jmp_buf exit_point;
static U exit_status, state, queue_count, action_at, active_tab, wmi_queries;
static _Thread_local U last_error __attribute__((tls_model("initial-exec")));
static U exported, forbidden_probe, bad_path, wmi_failure, test_mode, process_at, scope_selected, renames, system_selected, software_selected, group_mask, software_mask, audit_chosen, detail_shown;
static WinProc wndproc;
static U saw_warning, saw_ip, save_call, port_event, native_picks, drive_places;
static U navigation_step, evidence_caret, evidence_end, system_routes, feature_opens, task_opens;
static U copied_evidence, expected_feature, process_replaced, privacy_marked;
static U role_offset,role_active,role_launched;
static U treeOpened,treeClosed,treeCursor[3],searchThreads,searchLocated,searchCopied,driveItems;
static U dpiStep,scaledButton;
static pthread_t realFileHelper[4];
static U helperUsed;
static pthread_mutex_t mockQueue=PTHREAD_MUTEX_INITIALIZER;
static struct { WinThread fn; void *arg; } helperArgs[4];
static void *dialog_events;
static W system_hint[240];
static I selected_row;
static W shown_details[12000];
static W port_edit[16], find_edit[128];
static struct { U msg; UP wp; IP data; } queue[64];
static W edit[260], name_edit[81], query_edit[2500];
static W file_edit[2500],folder_edit[260];
static char temp_name[640], target_name[640];
static U case_no, wall_samples, monotonic_samples, save_samples;
static UP pe_entry;
static void caught(int sig,siginfo_t *si,void *ptr) {
    ucontext_t *ctx=ptr;
    UP rip=(UP)ctx->uc_mcontext.gregs[REG_RIP];
    dprintf(2,"signal=%d addr=%p rip=%lx entry=%lx delta=%ld rax=%llx rcx=%llx rsp=%llx state=%u queued=%u\n",
        sig,si->si_addr,rip,pe_entry,(long)(rip-pe_entry),
        (unsigned long long)ctx->uc_mcontext.gregs[REG_RAX],
        (unsigned long long)ctx->uc_mcontext.gregs[REG_RCX],
        (unsigned long long)ctx->uc_mcontext.gregs[REG_RSP],state,queue_count);
    _exit(128+sig);
}

static size_t wide_len(S s) { size_t n=0; while (s[n]) n++; return n; }
static I eq(S a,S b) { while (*a && *a==*b) { a++; b++; } return *a==*b; }
static I file_test(void) { return test_mode==28 || test_mode==29 || test_mode==33 || test_mode==39 || test_mode==41 || test_mode==42; }
static S searched_path(void) { if(test_mode==28) return S_("D:\\文档.txt"); return test_mode==33 ? S_("D:\\work\\TOOL.EXE") : S_("C:\\tool.exe"); }
static I wide_contains(S sample,S text);
static U detail_offset(S text) {
    size_t chars=wide_len(text);
    for(U i=0;i+chars<=wide_len(shown_details);i++)
        if(!memcmp(shown_details+i,text,chars*sizeof(W))) return i;
    assert(0 && "Expected evidence text was not displayed");
    return 0;
}
static void cp(W *out,S in,U n) {
    U i=0;
    while(i+1<n && in[i]) { out[i]=in[i]; i++; }
    out[i]=0;
}
static I value(S string,void *out,U *bytes) {
    U need=(wide_len(string)+1)*2;
    if(!out) { *bytes=need; return 0; }
    if(*bytes<need) { *bytes=need; return MORE_DATA; }
    memcpy(out,string,need);
    *bytes=need;
    return 0;
}
IP ABI unused_api(void) { return 0; }
H ABI GetProcessHeap(void) { return (H)1; }
void *ABI HeapAlloc(H h,U f,size_t n) { (void)h;(void)f;return calloc(1,n); }
void *ABI HeapReAlloc(H h,U f,void *v,size_t n) { (void)h;(void)f;return realloc(v,n); }
I ABI HeapFree(H h,U f,void *v) { (void)h;(void)f;free(v);return 1; }
H ABI GetModuleHandleW(S s) { (void)s;return (H)1; }
I ABI InitCommonControlsEx(const ICC *p) { return p->size==8 && p->flags==9; }
US ABI RegisterClassExW(const WNDCLASSEXW *p) {
    assert(eq(p->className,S_("NativeOfflineCollectorV1")) && p->icon && p->smallIcon);
    wndproc=(WinProc)p->proc;
    return p->cbSize==80;
}
H ABI CreateWindowExW(U e,S k,S n,U s,I x,I y,I w,I h,H p,H id,H i,void *v) {
    (void)e;(void)k;(void)n;(void)s;(void)x;(void)y;(void)w;(void)h;(void)i;(void)v;
    if(eq(n,S_("本软件采集结果基于计算机当前状态，仅供参考，请结合实际情况进行人工核查。"))) saw_warning=1;
    if(!p) {
#ifndef TEST_APP_TITLE
#define TEST_APP_TITLE L"电脑基础信息核查软件 V2.5.3"
#endif
        assert(eq(n,(S)TEST_APP_TITLE));
        assert(wndproc((H)0x1000,WM_CREATE,0,0)==0); return (H)0x1000;
    }
    return id ? (H)((UP)id+0x100u) : (H)0x2000;
}
I ABI GetClientRect(H h,RECT *r) { (void)h;r->left=0;r->top=0;r->right=1040;r->bottom=680;return 1; }
I ABI MoveWindow(H h,I x,I y,I w,I height,I redraw) {
    (void)y; (void)height; (void)redraw;
    if(test_mode==32 && dpiStep && h==(H)(0x100+101)) {
        assert(x==21 && w==179);
        scaledButton++;
    }
    return 1;
}
static W *input(H h) {
    switch((UP)h-0x100u) {
        case 105: return edit;
        case 106: return name_edit;
        case 107: return query_edit;
        case 111: return port_edit;
        case 117: return file_edit;
        case 119: return folder_edit;
        case 128: return find_edit;
        default: assert(0); return NULL;
    }
}
I ABI SetWindowTextW(H h,S s) {
    if((UP)h==0x100+105u) cp(edit,s,260);
    if((UP)h==0x100+106u) cp(name_edit,s,81);
    if((UP)h==0x100+128u) cp(find_edit,s,128);
    if(test_mode==10 && audit_chosen && eq(s,S_("选择一行查看完整字段。"))) detail_shown=0;
    else if(test_mode==10 && audit_chosen && s[0]=='W' && s[1]=='i' && s[2]=='n') detail_shown=1;
    if(test_mode==17 && (UP)h==0x100+114u) {
        cp(shown_details,s,ENDOF(shown_details));
        evidence_caret=evidence_end=0;
    }
    if(test_mode==17 && (UP)h==0x2000 && s[0]) cp(system_hint,s,ENDOF(system_hint));
    return 1;
}
I ABI GetWindowTextW(H h,W *out,I c) { cp(out,input(h),(U)c);return (I)wide_len(out); }
I ABI GetWindowTextLengthW(H h) { return (I)wide_len(input(h)); }
IP ABI SendMessageW(H h,U m,UP w,IP l) {
    (void)h;(void)l;
    if(m==LVM_SETITEMCOUNT && w>0 && (test_mode==16 || test_mode==8)) {
        W buf[256];
        for(U i=0;i<(U)w && i<64;i++) {
            NMLVDISPINFOW di={0};
            di.hdr=(NMHDR){h,104,(U)LVN_GETDISPINFOW};
            di.item.mask=LVIF_TEXT;
            di.item.item=(I)i;
            di.item.text=buf;
            di.item.maxText=256;
            if(test_mode==16 && active_tab==4) {
                di.item.sub=3;
                wndproc((H)0x1000,WM_NOTIFY,104,(IP)&di);
                if(eq(buf,S_("192.0.2.10"))) saw_ip=1;
            }
            if(test_mode==8 && active_tab==2) {
                di.item.sub=0;
                wndproc((H)0x1000,WM_NOTIFY,104,(IP)&di);
                if(eq(buf,S_("Cherry Studio"))) software_mask|=2;
                if(eq(buf,S_("Anaconda3 2026"))) software_mask|=1;
            }
        }
        return 1;
    }
    if(m==TCM_INSERTITEMW) return (IP)w;
    if(m==TCM_GETCURSEL) return active_tab;
    if(file_test() && (UP)h==0x100+118) {
        if(m==LB_RESETCONTENT) { driveItems=0;return 0; }
        if(m==LB_ADDSTRING) {
            assert(eq((S)l,S_("C:\\")) || eq((S)l,S_("D:\\")));
            return driveItems++;
        }
        if(m==LB_GETSEL) return w<driveItems;
    }
    if(file_test() && m==LVM_GETNEXTITEM) return selected_row;
    if((test_mode==33 || test_mode==41 || test_mode==42) && m==BM_GETCHECK) return 1;
    if(m==CB_GETCURSEL) {
        if((UP)h==0x100+131) return test_mode==41 ? 2 : 0;
        return (UP)h==0x100+109 ? system_selected : (UP)h==0x100+110 ? software_selected : scope_selected;
    }
    if(m==CB_SETCURSEL) {
        if((UP)h==0x100+109) system_selected=(U)w;
        else if((UP)h==0x100+110) software_selected=(U)w;
        else if((UP)h==0x100+131) {}
        else scope_selected=(U)w;
    }
    if(m==LVM_INSERTCOLUMNW && test_mode==6 && active_tab==1 && w==0) {
        S caption=((LVCOLUMNW*)l)->text;
        if(eq(caption,S_("功能名"))) group_mask|=1;
        if(eq(caption,S_("服务名"))) group_mask|=2;
        if(eq(caption,S_("来源"))) group_mask|=4;
    }
    if(m==LVM_GETNEXTITEM && test_mode==10 && audit_chosen) return 0;
    if(test_mode==17) {
        if(m==LVM_DELETEALLITEMS || m==LVM_SETITEMCOUNT) { selected_row=-1; return 1; }
        if(m==LVM_GETNEXTITEM) return selected_row;
        if(m==EM_GETSEL) { *(U*)w=evidence_caret; return 0; }
        if(m==EM_SETSEL) { evidence_caret=(U)w; evidence_end=(U)l; return 0; }
    }
    if(m==LVM_INSERTITEMW) return ((LVITEMW*)l)->item;
    return 0;
}
I ABI PostMessageW(H h,U m,UP w,IP l) {
    (void)h;
    pthread_mutex_lock(&mockQueue);
    assert(queue_count<ENDOF(queue));
    queue[queue_count].msg=m; queue[queue_count].wp=w; queue[queue_count++].data=l;
    pthread_mutex_unlock(&mockQueue);
    return 1;
}
I ABI GetMessageW(MSG *m,H h,U a,U b) {
    (void)h;(void)a;(void)b;
    memset(m,0,sizeof(*m));m->hwnd=(H)0x1000;
    if(action_at<queue_count) {
        m->message=queue[action_at].msg;m->wParam=queue[action_at].wp;m->lParam=queue[action_at++].data;return 1;
    }
    static NMHDR notice;
    static NMITEM doubleClick;
    static RECT scaled={0,0,1370,800};
    static MINMAXINFO minimum;
    if(test_mode==32 && !dpiStep) {
        dpiStep=1; m->message=WM_DPICHANGED; m->wParam=144; m->lParam=(IP)&scaled; return 1;
    }
    if(test_mode==32 && dpiStep==1) {
        assert(scaledButton);
        dpiStep=2; m->message=WM_GETMINMAXINFO; m->lParam=(IP)&minimum; return 1;
    }
    if(test_mode==32 && dpiStep==2) {
        assert(minimum.minTrack.x==1170 && minimum.minTrack.y==750);
        dpiStep=3;
    }
    if((test_mode==8 || test_mode==28 || test_mode==29 || test_mode==33 || test_mode==17 || test_mode==19) && !state && !dpiStep) {dpiStep=1; m->message=WM_COMMAND;m->wParam=124;return 1;}
    if(test_mode==28 && dpiStep==1){dpiStep=2;m->message=WM_COMMAND;m->wParam=124;return 1;}
    if(test_mode==33 && state==2 && dpiStep==1) { dpiStep=2; cp(file_edit,S_("ool"),ENDOF(file_edit)); m->message=WM_COMMAND; m->wParam=101; return 1; }
    if(test_mode==28 && state==2 && dpiStep==2) {
        dpiStep=3; cp(file_edit,S_("*.txt\r\n>=128\r\n<=128\r\n>=2026-12-10\r\n<=2026-12-10"),ENDOF(file_edit));
        m->message=WM_COMMAND; m->wParam=126; return 1;
    }
    if(test_mode==8 && state==1 && port_event && dpiStep==1){dpiStep=2;m->message=WM_COMMAND;m->wParam=124;return 1;}
    if(test_mode==28 && state==3 && dpiStep==3){dpiStep=4;m->message=WM_COMMAND;m->wParam=124;return 1;}
    if(file_test() && state<7) {
        U at=state++;
        if(at==0 || at==2) {
            if(at==0) {
                active_tab=6;
                cp(file_edit,test_mode==33 ? S_("no-match") : S_("tool.exe\r\n*.exe\r\n文档.txt"),ENDOF(file_edit));
                cp(folder_edit,test_mode==33 ? S_("D:\\work") : S_(""),ENDOF(folder_edit));
            }
            else selected_row=0;
            notice=(NMHDR){0,at==0?103u:104u,(U)(at==0?TCN_SELCHANGE:LVN_ITEMCHANGED)};
            m->message=WM_NOTIFY; m->lParam=(IP)&notice; return 1;
        }
        if(at==6) { m->message=WM_DESTROY; return 1; }
        if(at==3) {
            doubleClick=(NMITEM){{0,104,(U)NM_DBLCLK},0,0};
            m->message=WM_NOTIFY; m->lParam=(IP)&doubleClick; return 1;
        }
        static const U cmds[]={0,101,0,113,115,102};
        if(at==5) save_call=1;
        m->message=WM_COMMAND; m->wParam=cmds[at]; return 1;
    }
    if(file_test()) return 0;
    static const struct { I row; U cmd; S choice; } navigation[]={
        {0,0,0},{-1,113,0},{-1,115,S_("NetFx4-AdvSrvs")},{-1,113,S_("NetFx4-AdvSrvs")},
        {-1,115,S_("NetFx3")},{-1,113,S_("NetFx3")},
        {1,0,0},{-1,113,0},{-1,113,0},
        {2,0,0},{-1,113,0},{3,0,0},{-1,113,0},
        {4,0,0},{-1,113,0},{5,0,0},{-1,113,0},
        {6,0,0},{-1,113,0},{7,0,0},{-1,113,0},
        {8,0,0},{-1,113,S_("系统 PATH")}
    };
    if(test_mode==17 && state==1 && navigation_step<ENDOF(navigation)) {
        U step=navigation_step++;
        assert(active_tab==5);
        if(step==2) assert(!system_routes && !feature_opens);
        if(step==4) assert(feature_opens==1 && copied_evidence==1);
        if(step==6) assert(feature_opens==2 && copied_evidence==2);
        if(step==8) { assert(task_opens==1); process_replaced=1; }
        if(step==9) assert(task_opens==1 && eq(system_hint,S_("该进程已退出或 PID 已被复用。请重新排查。")));
        if(navigation[step].row>=0) {
            selected_row=navigation[step].row;
            notice=(NMHDR){(H)0x168,104,(U)LVN_ITEMCHANGED};
            m->message=WM_NOTIFY;
            m->lParam=(IP)&notice;
        } else {
            if(navigation[step].choice) evidence_caret=detail_offset(navigation[step].choice);
            if(navigation[step].cmd==115) expected_feature=step==2 ? 4 : 3;
            m->message=WM_COMMAND;
            m->wParam=navigation[step].cmd;
        }
        return 1;
    }
    if(test_mode==10 && state==1 && !audit_chosen) {
        audit_chosen=1;
        notice=(NMHDR){(H)0x168,104,(U)LVN_ITEMCHANGED};
        m->message=WM_NOTIFY;m->lParam=(IP)&notice;
        return 1;
    }
    if((test_mode==8 || test_mode==16) && state==1 && !port_event) {
        port_event=1; active_tab=test_mode==8 ? 2 : 4;
        notice=(NMHDR){(H)0x167,103,(U)TCN_SELCHANGE};
        m->message=WM_NOTIFY;m->lParam=(IP)&notice;return 1;
    }
    if((test_mode==14 || test_mode==18) && state==1 && !port_event) {
        port_event=1;m->message=WM_COMMAND;m->wParam=110;return 1;
    }
    if(test_mode==15 && state==1 && !port_event) {
        port_event=1;active_tab=1;system_selected=4;
        cp(port_edit,S_("45678"),ENDOF(port_edit));
        m->message=WM_COMMAND;m->wParam=112;
        return 1;
    }
    if(test_mode==6 && state>=1 && state<=4) {
        U step=state++;
        if(step==1) {
            active_tab=1;
            notice=(NMHDR){(H)0x167,103,(U)TCN_SELCHANGE};
            m->message=WM_NOTIFY;m->lParam=(IP)&notice;
        } else {
            system_selected=step-1;
            m->message=WM_COMMAND;m->wParam=109u|(1u<<16);
        }
        return 1;
    }
    if(state==5 && test_mode==6) {
        state=6;m->message=WM_COMMAND;m->wParam=102;save_call=1;return 1;
    }
    if(state==6 && test_mode==6) {
        state=7;m->message=WM_DESTROY;return 1;
    }
    if(test_mode==11 && state==2) {
        state=3;
        m->message=WM_COMMAND;m->wParam=102;save_call=1;return 1;
    }
    if(test_mode==11 && state==3) {
        state=4;m->message=WM_DESTROY;return 1;
    }
    switch(state++) {
        case 0:
            if(test_mode==3 || test_mode==4 || test_mode==10 || test_mode==17 || test_mode==30) {
                active_tab=5;
                scope_selected=test_mode==4 ? 3 : test_mode==30 ? 5 : 0;
                cp(query_edit,test_mode==17 ? S_("NetFx\r\npython\r\nW3SVC\r\n虚构网卡\r\n记事测试\r\nCherry Studio\r\nLocal; Tools\r\n%ANACONDA_HOME%\r\nserver\\Tools") :
                    test_mode==10 || test_mode==30 ? S_("IIS") : test_mode==4 ? S_("W3SVC") :
                    S_(" Anaconda \r\npython\r\nW3SVC\r\nSMB1Protocol\r\nnot-present\r\nCherry Studio\r\nIIS\r\n77"),2500);
            }
            m->message=WM_COMMAND;m->wParam=101;return 1;
        case 1:
            if(test_mode==0) cp(name_edit,S_("  测试区/PC:01  "),81);
            if(test_mode==2 || test_mode==5) cp(name_edit,S_("  "),81);
            if(test_mode==12) cp(name_edit,S_("=1+1"),81);
            if(test_mode==13) cp(name_edit,S_("CON.lab"),81);
            m->message=WM_COMMAND;m->wParam=102;save_call=1;return 1;
        case 2: m->message=WM_DESTROY;return 1;
        default: return 0;
    }
}
IP ABI DispatchMessageW(const MSG *m) { return wndproc(m->hwnd,m->message,m->wParam,m->lParam); }
I ABI DestroyWindow(H h) { (void)h; return 1; }
static int workerDepth;
static void *run_helper(void *context) {
    U idx=(U)(UP)context;
    helperArgs[idx].fn(helperArgs[idx].arg);
    return NULL;
}
H ABI CreateThread(void *s,size_t n,ThreadProc p,void *x,U f,U *id) {
    (void)s;(void)n;(void)f;(void)id;
    if(file_test() || test_mode==8) __atomic_add_fetch(&searchThreads,1,__ATOMIC_RELAXED);
    if(workerDepth>0 && (test_mode==28 || test_mode==8) && helperUsed<4) {
        U slot=__atomic_fetch_add(&helperUsed,1,__ATOMIC_ACQ_REL);
        if(slot<4) {
            helperArgs[slot].fn=(WinThread)p;
            helperArgs[slot].arg=x;
            assert(pthread_create(&realFileHelper[slot],0,run_helper,(void*)(UP)slot)==0);
            return (H)(UP)(606+slot);
        }
    }
    workerDepth++;
    ((WinThread)p)(x);
    workerDepth--;
    return (H)1;
}
U ABI GetModuleFileNameW(H h,W *w,U len) {
    (void)h;
    cp(w,bad_path ? S_("\\\\server\\share\\Collector.exe") : S_("C:\\Collected\\Collector.exe"),len);
    return (U)wide_len(w);
}
U ABI GetComputerNameW(W *w,U *n) { cp(w,S_("LAB-01"),*n);*n=6;return 1; }
void ABI GetNativeSystemInfo(SYSINFO *s) { s->arch=9;s->processors=12; }
I ABI GlobalMemoryStatusEx(MEMSTAT *s) { assert(s->length==64);s->totalPhys=UINT64_C(17179869184);return 1; }
U ABI GetLogicalDrives(void) { return (1u<<2)|(1u<<25)|((test_mode==14 || file_test()) ? 1u<<3 : 0); }
U ABI QueryDosDeviceW(S n,W *out,U slots) {
    if(eq(n,S_("D:")) && (test_mode==14 || file_test())) cp(out,S_("\\Device\\HarddiskVolume43"),slots);
    else if(eq(n,S_("C:"))) cp(out,S_("\\Device\\HarddiskVolume42"),slots);
    else if(eq(n,S_("Z:"))) cp(out,S_("\\Device\\Mup\\ServerShare"),slots);
    else { forbidden_probe++;return 0; }
    return (U)wide_len(out)+2;
}
U ABI GetDriveTypeW(S n) { if(!eq(n,S_("C:\\")) && !((test_mode==14 || file_test()) && eq(n,S_("D:\\")))) forbidden_probe++;return DRIVE_FIXED; }
I ABI GetDiskFreeSpaceExW(S n,Q *a,Q *t,Q *f) {
    if(!eq(n,S_("C:\\")) && !(test_mode==14 && eq(n,S_("D:\\")))) forbidden_probe++;
    if(a) *a=5000;*t=UINT64_C(137438953472);*f=UINT64_C(68719476736);return 1;
}
void ABI GetSystemTime(STIME *t) {
    U ws=__atomic_load_n(&wall_samples,__ATOMIC_RELAXED);
    if(((test_mode==20 || test_mode==37) && ws>=4) || ((test_mode==21 || test_mode==24 || test_mode>=38) && ws>=2)) save_call=1;
    if(save_call) *t=(STIME){2026,12,4,10,10,(US)(20+__atomic_fetch_add(&save_samples,1,__ATOMIC_RELAXED)),33,7};
    else *t=(STIME){2026,12,4,10,7,8,(US)(9+5*__atomic_fetch_add(&wall_samples,1,__ATOMIC_RELAXED)),7};
}
I ABI SystemTimeToTzSpecificLocalTimeEx(const void *zone,const STIME *utc,STIME *local) {
    assert(!zone);
    *local=*utc;
    local->hour+=8;
    return 1;
}
I ABI SystemTimeToFileTime(const STIME *t,FILETIME *file) {
    Q value=UINT64_C(134000000000000000)+(((Q)t->hour*60+t->minute)*60+t->second)*10000000+t->millisecond*10000u;
    file->low=(U)value;
    file->high=(U)(value>>32);
    return 1;
}
I ABI FileTimeToSystemTime(const FILETIME *stamp,STIME *time) {
    assert(file_test() && stamp->low==1 && stamp->high==1);
    *time=(STIME){2026,12,4,10,9,9,0,0};
    return 1;
}
Q ABI GetTickCount64(void) {
    static const Q marks[]={10000,12000,15000,15000,20000,25000};
    U w=wall_samples;
    return w<ENDOF(marks) ? marks[w] : 25000+5000*(Q)(w-5);
}
U ABI GetCurrentProcessId(void) { return 42; }
U ABI GetLastError(void) { return last_error; }
void ABI SetLastError(U code) { last_error=code; }
U ABI GetEnvironmentVariableW(S name,W *out,U capacity) {
    if(test_mode==36 && eq(name,S_("COLLECTOR_BLOCKED_ROOT"))) {
        cp(out,S_("C:\\Collected"),capacity);return 12;
    }
    if(!eq(name,S_("Path"))) {
        if(test_mode!=14 || !eq(name,S_("OneDriveCommercial"))) return 0;
        S root=S_("C:\\OneDrive - Org");
        cp(out,root,capacity);
        return (U)wide_len(root);
    }
    S path=S_("C:\\Windows\\System32;C:\\Tools\\Miniconda3\\Scripts;\\\\server\\Tools");
    U len=(U)wide_len(path);
    if(capacity<=len) return len+1;
    cp(out,path,capacity);return len;
}
H ABI OpenSCManagerW(S machine,S db,U access) {
    assert(!machine && !db && (access==1 || access==4));
    if(test_mode==4 || test_mode==7) { last_error=5;return (H)0; }
    return access==4 ? (H)52 : (H)50;
}
H ABI OpenServiceW(H manager,S name,U access) {
    assert(manager==(H)50 && access==4);
    if(eq(name,S_("W3SVC"))) return (H)51;
    assert(eq(name,S_("WAS")));
    last_error=1060;return (H)0;
}
I ABI QueryServiceStatus(H handle,SERVICE_STATUS *out) {
    assert(handle==(H)51);out->state=test_mode==3 ? 1 : 4;return 1;
}
I ABI CloseServiceHandle(H handle) { return handle==(H)50 || handle==(H)51 || handle==(H)52; }
I ABI EnumServicesStatusExW(H h,U info,U types,U state,B *buffer,U size,U *needed,U *returned,U *resume,S group) {
    assert(h==(H)52 && info==0 && types==0x30 && state==3 && size>=112 && !*resume && !group);
    *needed=0;*returned=2;
    SERVICE_ENTRY *items=(SERVICE_ENTRY*)buffer;
    items[0]=(SERVICE_ENTRY){0};items[0].name=MUT_("W3SVC");items[0].display=MUT_("Web 发布服务");items[0].process.base.state=1;
    items[1]=(SERVICE_ENTRY){0};items[1].name=MUT_("Other");items[1].display=MUT_("其他服务");items[1].process.base.state=4;
    return 1;
}
H ABI CreateToolhelp32Snapshot(U flags,U pid) { assert(flags==2 && !pid);return (H)66; }
I ABI Process32FirstW(H h,PROCESS_ENTRY *e) {
    assert(h==(H)66 && e->size==sizeof(*e));
    e->pid=777;cp(e->executable,S_("python.exe"),260);process_at=0;return 1;
}
I ABI Process32NextW(H h,PROCESS_ENTRY *e) {
    assert(h==(H)66 && e->size==sizeof(*e));
    U position=process_at++;
    if(position==0) { e->pid=888;cp(e->executable,S_("explorer.exe"),260);return 1; }
    if(position==1) { e->pid=101;cp(e->executable,S_("web-server.exe"),260);return 1; }
    last_error=18;
    return 0;
}
U ABI GetWindowsDirectoryW(W *p,U size) { cp(p,S_("C:\\Windows"),size);return (U)wide_len(p); }
U ABI GetSystemDirectoryW(W *p,U size) { cp(p,S_("C:\\Windows\\System32"),size);return (U)wide_len(p); }
U ABI GetFileAttributesW(S p) {
    if(eq(p,S_("C:\\Collected\\baseline.txt"))) return INVALID_ATTRIBUTES;
    if(test_mode>=38 && (eq(p,S_("C:\\Collected\\check.txt")) || eq(p,S_("C:\\Collected\\files.txt")))) return FILE_ATTRIBUTE_NORMAL;
    if(wide_contains(p,S_("\\Reports")) && p[0]=='C') return INVALID_ATTRIBUTES;
    if(file_test() && eq(p,searched_path())) return FILE_ATTRIBUTE_NORMAL;
    if(file_test() && (eq(p,S_("C:\\Denied")) || eq(p,S_("D:\\work")))) return FILE_ATTRIBUTE_DIRECTORY;
    if(eq(p,S_("C:\\Junction"))) return FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT;
    if(test_mode==14 && eq(p,S_("D:\\Reports"))) return FILE_ATTRIBUTE_DIRECTORY;
    if(test_mode==17 && (eq(p,S_("C:\\Local; Tools")) || eq(p,S_("C:\\Local; Tools\\Bin")))) return FILE_ATTRIBUTE_DIRECTORY;
    if(test_mode==17 && eq(p,S_("C:\\Missing"))) return INVALID_ATTRIBUTES;
    if(eq(p,S_("C:\\Collected")) || eq(p,S_("C:\\Collected\\Reports")) || eq(p,S_("C:\\Apps")) ||
        eq(p,S_("C:\\Apps\\Notebook")) || eq(p,S_("C:\\Apps\\Anaconda3")) ||
        eq(p,S_("C:\\Apps\\Cherry Studio"))) return FILE_ATTRIBUTE_DIRECTORY;
    if(eq(p,S_("C:\\Apps\\Notebook\\notebook.exe")) || eq(p,S_("C:\\Apps\\Anaconda3\\conda.exe"))) return FILE_ATTRIBUTE_NORMAL;
    if(eq(p,S_("C:\\Apps\\Cherry Studio\\Cherry Studio.exe"))) {
        last_error=test_mode==9 ? ACCESS_DENIED : NOT_FOUND;
        return INVALID_ATTRIBUTES;
    }
    if(eq(p,S_("C:\\Apps\\Old Tool"))) {
        last_error=NOT_FOUND;
        return INVALID_ATTRIBUTES;
    }
    forbidden_probe++;
    return INVALID_ATTRIBUTES;
}
static I directory_item(U tree,U entry,FIND_DATA *out) {
    static const struct { S name; U attrs; } fixtures[][5]={
        {{S_("tool.exe"),FILE_ATTRIBUTE_NORMAL},{S_("Denied"),FILE_ATTRIBUTE_DIRECTORY},
         {S_("Link"),FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT},{S_("readme.tmp"),FILE_ATTRIBUTE_NORMAL},{0,0}},
        {{S_("文档.txt"),FILE_ATTRIBUTE_NORMAL},{S_("work"),FILE_ATTRIBUTE_DIRECTORY},{0,0}},
        {{S_("TOOL.EXE"),FILE_ATTRIBUTE_NORMAL},{0,0}}
    };
    if(!fixtures[tree][entry].name) { last_error=18;return 0; }
    *out=(FIND_DATA){.attrs=fixtures[tree][entry].attrs,.low=128,.write={1,1}};
    cp(out->name,fixtures[tree][entry].name,ENDOF(out->name));
    return 1;
}
H ABI FindFirstFileW(S mask,FIND_DATA *entry) {
    assert(file_test());
    if(eq(mask,S_("C:\\Denied\\*"))) { last_error=ACCESS_DENIED; return BAD_HANDLE; }
    U tree=eq(mask,S_("C:\\*")) ? 0 : eq(mask,S_("D:\\*")) ? 1 : 2;
    if(tree==2) assert(eq(mask,S_("D:\\work\\*")));
    assert(!(__atomic_fetch_or(&treeOpened,1u<<tree,__ATOMIC_RELAXED)&(1u<<tree)));
    treeCursor[tree]=0;
    assert(directory_item(tree,0,entry));
    return (H)(UP)(75+tree);
}
I ABI FindNextFileW(H h,FIND_DATA *entry) {
    U tree=(U)(UP)h-75;
    assert(tree<3);
    if(test_mode==29 && !tree && !treeCursor[tree]) {
        wndproc((H)0x1000,WM_COMMAND,116,0);
        last_error=18;
        return 0;
    }
    return directory_item(tree,++treeCursor[tree],entry);
}
I ABI FindClose(H h) { U tree=(U)(UP)h-75;assert(tree<3); __atomic_fetch_or(&treeClosed,1u<<tree,__ATOMIC_RELAXED);return 1; }

static U netport(U port) { return ((port&255u)<<8)|((port>>8)&255u); }
static U mock_endpoint(void *memory,U *size,U family,I tcp) {
    if(!tcp && family==AF_INET6 && test_mode==7) return ACCESS_DENIED;
    U count=(tcp && family==AF_INET) ? 2u : (tcp || family==AF_INET) ? 1u : 0u;
    U row=tcp ? (family==AF_INET ? 24u : 56u) : (family==AF_INET ? 12u : 28u);
    U needed=4+count*row;
    if(*size<needed) { *size=needed; return INSUFFICIENT_BUFFER; }
    U *out=memory;
    out[0]=count;
    if(tcp && family==AF_INET) {
        out[1]=2; out[2]=0; out[3]=netport(80); out[6]=101;
        out[7]=2; out[8]=0x0100007f; out[9]=netport(45678); out[12]=987;
    } else if(tcp) {
        out[6]=netport(443); out[13]=2; out[14]=202;
    } else if(family==AF_INET) {
        out[1]=0x0100007f; out[2]=netport(53); out[3]=303;
    }
    return 0;
}
U ABI GetExtendedTcpTable(void *p,U *size,I order,U family,U which,U reserved) {
    assert(!order && which==3 && !reserved);return mock_endpoint(p,size,family,1);
}
U ABI GetExtendedUdpTable(void *p,U *size,I order,U family,U which,U reserved) {
    assert(!order && which==1 && !reserved);return mock_endpoint(p,size,family,0);
}
I ABI RtlGetVersion(RTLVER *v) {
    assert(v->size==284);v->major=10;v->minor=0;v->build=26100;v->productType=((test_mode>=19 && test_mode<=24) || test_mode==37) ? 3 : 1;return 0;
}
I ABI RegGetValueW(H h,S path,S key,U f,U *t,void *d,U *n) {
    (void)t;
    if(f==RRF_DWORD && (eq(key,S_("EnableFirewall")) || eq(key,S_("ProxyEnable")) || eq(key,S_("fDenyTSConnections")) || eq(key,S_("UEFISecureBootEnabled")))){ *(U*)d=1; *n=4;return 0;}
    if(h==(H)555) return value(S_("sample-task"),d,n);
    if(eq(key,S_("Path"))) {
        assert(f==(RRF_SZ|RRF_EXPAND_SZ|RRF_NOEXPAND));
        if(h==HKLM) {
            assert(eq(path,S_("SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment")));
            return value(S_("C:\\Windows\\System32;%ANACONDA_HOME%\\Scripts;\\\\server\\Tools"),d,n);
        }
        assert(h==HKCU && eq(path,S_("Environment")));
        return value(S_("\"C:\\Local; Tools\\Bin\";;C:\\Tools\\ordinary"),d,n);
    }
    if(eq(key,S_("VersionString"))) return value(S_("Version 10.0"),d,n);
    if(eq(key,S_("Release"))) { *(U*)d=533325;*n=4;return 0; }
    if(eq(key,S_("SystemManufacturer"))) return value(S_("示例厂商"),d,n);
    if(eq(key,S_("SystemProductName"))) return value(S_("试点电脑"),d,n);
    if(eq(key,S_("ProcessorNameString"))) return value(S_("Example Processor"),d,n);
    if(eq(key,S_("EditionID"))) return value(S_("Professional"),d,n);
    if(eq(key,S_("InstallationType"))) return value(test_mode==19 ? S_("Server") : test_mode==20 ? S_("Server Core") : S_("Client"),d,n);
    if(eq(key,S_("ProductName")) && test_mode>=19 && test_mode<=24) return value(S_("Windows Server 2025"),d,n);
    if(eq(key,S_("DisplayVersion")) && h==HKLM) return value(S_("24H2"),d,n);
    if(eq(key,S_("DisplayName"))) {
        static S titles[]={S_("记事测试 \"A\""),S_("Anaconda3 2026"),S_("Cherry Studio"),S_("External Tool"),S_("Old Tool")};
        assert((UP)h>=3 && (UP)h<=7);
        return value(titles[(UP)h-3],d,n);
    }
    if(eq(key,S_("DisplayIcon"))) {
        assert(f==(RRF_SZ|RRF_EXPAND_SZ));
        if(h==(H)3) return value(S_("C:\\Apps\\Notebook\\notebook.exe,0"),d,n);
        if(h==(H)4) return value(S_("C:\\Apps\\Anaconda3\\conda.exe"),d,n);
        if(h==(H)5) return value(S_("\"C:\\Apps\\Cherry Studio\\Cherry Studio.exe\",0"),d,n);
        if(h==(H)6) return value(S_("\\\\server\\Software\\External.exe"),d,n);
    }
    if(eq(key,S_("InstallLocation")) && h==(H)5) return value(S_("C:\\Apps\\Cherry Studio"),d,n);
    if(eq(key,S_("UninstallString")) && h==(H)7) return value(S_("\"C:\\Apps\\Old Tool\\Uninstall.exe\" /silent"),d,n);
    if(eq(key,S_("InstallDate"))) {
        if(h==(H)3) return value(S_("20240229"),d,n);
        if(h==(H)5) return value(S_("20250229"),d,n);
        if(h==(H)7) return ACCESS_DENIED;
        return NOT_FOUND;
    }
    if(eq(key,S_("DisplayVersion"))) return value(S_("1.2.3"),d,n);
    if(eq(key,S_("Publisher"))) return value(S_("Example"),d,n);
    if(eq(key,S_("UBR"))) { *(U*)d=132;*n=4;return 0; }
    return NOT_FOUND;
}
I ABI RegOpenKeyExW(H key,S path,U r,U f,H *out) {
    (void)r;(void)path;
    if(wide_contains(path,S_("TaskCache"))) {*out=(H)555;return 0;}
    if(key==(H)2) { assert(path[0]=='S' && path[1]>='1' && path[1]<='5'); *out=(H)(UP)(path[1]-'1'+3);return 0; }
    if(key==HKLM && (f&WOW64_64KEY)) { *out=(H)2;return 0; }
    return NOT_FOUND;
}
I ABI RegEnumKeyExW(H key,U idx,W *n,U *size,U *reserved,W *cls,U *len,void *ft) {
    (void)key;(void)reserved;(void)cls;(void)len;(void)ft;
    if(idx>4) return NO_MORE_ITEMS;
    assert(*size>=3);n[0]='S';n[1]=(W)('1'+idx);n[2]=0;*size=2;return 0;
}
I ABI RegCloseKey(H key) { (void)key;return 0; }
U ABI GetAdaptersAddresses(U f,U flags,void *r,ADAPTER *a,U *size) {
    (void)r;assert(f==AF_UNSPEC && flags==GAA_FLAGS);
    if(*size<30000) { *size=30000;return BUFFER_OVERFLOW; }
    static UNI ipv4,ipv6;
    static ADR dns,gw;
    static ADAPTER other;
    static B sock4[16]={2,0,0,0,192,0,2,10},sock6[28]={23,0,0,0,0,0,0,0,0x20,1,0x0d,0xb8,0,0,0,0,0,0,0,0,0,0,0,1};
    static B sockdns[16]={2,0,0,0,192,0,2,53},sockgw[16]={2,0,0,0,192,0,2,1};
    *a=(ADAPTER){0};a->length=sizeof(*a);a->friendlyName=MUT_("以太网");a->flags=4;a->opStatus=1;a->hardwareLength=6;
    a->hardwareAddress[0]=2;a->hardwareAddress[5]=5;
    ipv4=(UNI){0};ipv4.aligned=sizeof(ipv4);ipv4.socket=(SOCKADDRREF){sock4,16};ipv4.prefix=24;
    ipv6=(UNI){0};ipv6.aligned=sizeof(ipv6);ipv6.socket=(SOCKADDRREF){sock6,28};ipv6.prefix=64;
    ipv4.next=&ipv6;a->unicast=&ipv4;
    gw=(ADR){0};gw.socket=(SOCKADDRREF){sockgw,16};a->gateways=&gw;
    dns=(ADR){0};dns.socket=(SOCKADDRREF){sockdns,16};a->dns=&dns;
    other=(ADAPTER){0};other.length=sizeof(other);other.friendlyName=MUT_("WLAN");other.ifType=71;other.opStatus=2;
    a->next=&other;
    return 0;
}

typedef struct { void **func; U type, consumed; } Obj;
static void *loc_v[4],*service_v[21],*list_v[5],*item_v[5];
static Obj loc={loc_v,0,0}, svc={service_v,0,0}, list={list_v,0,0}, item={item_v,0,0};
U ABI dec(void *o) { (void)o;return 0; }
I ABI Connect(void *o,W *name,W *u,W *p,W *lang,I f,W *auth,void *ctx,void **out) {
    (void)o;(void)ctx;assert(eq(name,S_("ROOT\\CIMV2")) && !u && !p && !lang && !auth && f==0x80);
    *out=&svc;return 0;
}
I ABI Execute(void *o,W *kind,W *query,I flags,void *ctx,void **out) {
    (void)o;(void)ctx;(void)query;
    assert(eq(kind,S_("WQL")) && flags==0x30);wmi_queries++;
    list.type=wide_contains(query,S_("Win32_OptionalFeature")) ? 1 : wide_contains(query,S_("Win32_QuickFixEngineering")) ? 2 : wide_contains(query,S_("PnPSignedDriver"))?3:4;
    list.consumed=0;
    *out=&list;return 0;
}
I ABI Next(void *o,I timeout,U n,void **out,U *returned) {
    (void)o;assert((timeout==8000 || timeout==250) && n==1);
    U at=list.consumed++;
    if(at>=(list.type==1 ? 52u : 1u)) { *returned=0;*out=NULL;return 1; }
    item.type=list.type;item.consumed=at;*out=&item;*returned=1;return 0;
}
I ABI Prop(void *o,S name,I f,VARIANT *out,I *type,I *flavor) {
    (void)o;(void)f;(void)type;(void)flavor;
    out->type=8;
    if(item.type==4){out->value.ptr=MUT_("sample");return 0;}
    if(item.type==1) {
        if(item.consumed>=50) {
            I advanced=item.consumed==51;
            if(eq(name,S_("Name"))) out->value.ptr=advanced ? MUT_("NetFx4-AdvSrvs") : MUT_("NetFx3");
            else if(eq(name,S_("Caption"))) out->value.ptr=advanced ? MUT_("NET Framework 4.8 Advanced Services") : MUT_("NET Framework 3.5");
            else {
                assert(eq(name,S_("InstallState")));
                out->type=19;
                out->value.number=advanced ? 1 : 2;
            }
            return 0;
        }
        static S names[]={S_("IIS-WebServerRole"),S_("IIS-WebServer"),S_("IIS-ASPNET"),S_("IIS-ASPNET45"),S_("SMB1Protocol"),S_("Feature-Example")};
        static S captions[]={S_("Web 服务器角色"),S_("Web 服务"),S_("ASP.NET 3.5"),S_("ASP.NET 4.x"),S_("SMB 1.0"),S_("其他系统功能")};
        static U states[]={1,1,3,2,2,4};
        static W dynamic[24];
        if(item.consumed>=6) {
            cp(dynamic,S_("IIS-Example"),24);
            dynamic[11]=(W)('0'+item.consumed/10);
            dynamic[12]=(W)('0'+item.consumed%10);
            dynamic[13]=0;
        }
        if(eq(name,S_("Name"))) out->value.ptr=item.consumed<6 ? (void*)names[item.consumed] : dynamic;
        else if(eq(name,S_("Caption"))) out->value.ptr=item.consumed<6 ? (void*)captions[item.consumed] : dynamic;
        else {
            assert(eq(name,S_("InstallState")));
            out->type=19;
            out->value.number=item.consumed<6 ? (test_mode==10 && item.consumed<2 ? 2 : states[item.consumed]) : 2;
        }
        return 0;
    }
    if(eq(name,S_("HotFixID"))) out->value.ptr=MUT_("KB5051234");
    else if(eq(name,S_("Description"))) out->value.ptr=MUT_("Security Update");
    else if(eq(name,S_("InstalledOn"))) out->value.ptr=MUT_("2026-12-09");
    else if(eq(name,S_("DeviceName"))) out->value.ptr=MUT_("虚构网卡");
    else if(eq(name,S_("DriverProviderName"))) out->value.ptr=MUT_("Example Networks");
    else if(eq(name,S_("DriverVersion"))) out->value.ptr=MUT_("1.2.3.4");
    else if(eq(name,S_("DriverDate"))) out->value.ptr=MUT_("20261130120000.000000+000");
    else if(eq(name,S_("InfName"))) out->value.ptr=MUT_("oem10.inf");
    else out->value.ptr=NULL;
    return 0;
}
I ABI GetSystemMetrics(I metric) {
    assert(metric==11 || metric==12 || metric==49 || metric==50);
    return metric>=49 ? 16 : 32;
}
H ABI LoadImageW(H module,S name,U image,I w,I h,U flags) {
    assert(module==(H)1 && (UP)name==1 && image==1 && w==h && (w==16 || w==32) && flags==0x8000);
    return (H)(UP)w;
}
I ABI CompareStringOrdinal(S a,I count,S b,I other,I ignore) {
    assert(count==other && ignore==1);
    if(count==-1) {
        if(wide_len(a)!=wide_len(b)) return 1;
        count=(I)wide_len(a);
    }
    for(I i=0;i<count;i++) {
        W left=a[i],right=b[i];
        if(left>='A' && left<='Z') left+=32;
        if(right>='A' && right<='Z') right+=32;
        if(left!=right) return left<right ? 1 : 3;
    }
    return 2;
}
U ABI ExpandEnvironmentStringsW(S input,W *out,U size) {
    S expanded=eq(input,S_("%ANACONDA_HOME%\\Scripts")) ? S_("C:\\Missing\\Scripts") : input;
    U slots=(U)wide_len(expanded)+1;
    if(slots<=size) cp(out,expanded,size);
    return slots;
}

H ABI OpenProcess(U access,I inherit,U pid) {
    assert(access==0x101000 && !inherit && (pid==777 || pid==888 || pid==101));
    return (H)(UP)pid;
}
U ABI WaitForSingleObject(H process,U timeout) {
    if(process==(H)604) { assert(timeout==50 || timeout==1000 || !timeout); return 0; }
    if(process==(H)1) { assert(timeout==0xffffffffu);return 0; }
    if((UP)process>=606 && (UP)process<610) {
        U slot=(U)((UP)process-606);
        assert((test_mode==28 || test_mode==8) && timeout==0xffffffffu && pthread_join(realFileHelper[slot],0)==0);
        return 0;
    }
    assert((process==(H)777 || process==(H)888 || process==(H)101) && !timeout);
    return 258;
}
static I ABI mock_host_machine(H process,US *running,US *machine) {
    assert(process==(H)(IP)-1);
    *running=test_mode==26 ? 0x8664 : 0;
    *machine=test_mode==26 ? 0xaa64 : 0x8664;
    return 1;
}
I ABI SystemTimeToTzSpecificLocalTime(const void *zone,const STIME *utc,STIME *local) {
    return SystemTimeToTzSpecificLocalTimeEx(zone,utc,local);
}
static U report_open, cleanup_called, report_write;
I ABI SetWindowSubclass(H w,SubclassProc p,UP id,UP data) {return 1;}
U ABI GetFinalPathNameByHandleW(H file,W *out,U cap,U flags) {
    S path=test_mode==14 ? S_("\\\\?\\D:\\Reports\\demo.tmp") :
        test_mode==35 ? S_("\\\\?\\C:\\Other\\demo.tmp") : S_("\\\\?\\C:\\Collected\\demo.tmp");
    cp(out,path,cap);return (U)wide_len(path);
}
static I ABI restrict_dll(U flags) {assert(flags==0x800);return 1;}
static I ABI drop_current(S path) {assert(!*path);return 1;}
B ABI SystemFunction036(void *p,U len) {memset(p,0x61,len);return 1;}
H ABI CreatePopupMenu(void) {return (H)600;}
I ABI AppendMenuW(H menu,U flags,UP id,S text) {return menu && text && id && flags<=8;}
I ABI TrackPopupMenu(H menu,U flags,I x,I y,I z,H owner,const RECT *r) {return test_mode==8 ? (dpiStep==1?8:11) : test_mode==33 ? 6 : test_mode==28 ? (dpiStep==1 ? 0:dpiStep==4?10:3) : test_mode==19?2:3;}
I ABI DestroyMenu(H h) {return 1;}
I ABI GetWindowRect(H h,RECT *r) {memset(r,0,sizeof(*r));return 1;}
H ABI GetCurrentThread(void) {return (H)12;}
I ABI SetThreadPriority(H h,I priority) {assert(h==(H)12 && priority==-1);return 1;}
void ABI Sleep(U ms) {assert(ms<=8);}
static I ABI mock_properties(H owner,U kind,S local,S page){
    assert(test_mode==28 && kind==2 && eq(local,searched_path()) && !page);dpiStep=5;return 1;
}
static H ABI mock_find_first_ex(S mask,U infoLevel,void *data,U searchOp,void *filter,U flags) {
    assert(infoLevel==1u && searchOp==0u && !filter && flags==2u);
    return FindFirstFileW(mask,(FIND_DATA*)data);
}
void *ABI GetProcAddress(H kernel,const char *name) {
    assert(kernel==(H)1);
    if(!strcmp(name,"SHObjectProperties")) return mock_properties;
    if(!strcmp(name,"FindFirstFileExW")) return test_mode==25 ? NULL : mock_find_first_ex;
    if(!strcmp(name,"SetDefaultDllDirectories")) return test_mode==25 ? NULL : restrict_dll;
    if(!strcmp(name,"SetDllDirectoryW")) return drop_current;
    if(!strcmp(name,"IsWow64Process2")) return test_mode==25 ? NULL : mock_host_machine;
    if(!strcmp(name,"GetDpiForWindow") || !strcmp(name,"SystemParametersInfoForDpi")) return NULL;
    assert(!strcmp(name,"SystemTimeToTzSpecificLocalTimeEx"));
    return test_mode==25 ? NULL : SystemTimeToTzSpecificLocalTimeEx;
}
static int step25,hash25,seen25;
I ABI ReadConsoleW(H h,W *line,U cap,U *n,void *ctrl){
 S seq[]={S_("7\r\n"),S_("8\r\n"),S_("C:\\Collected\\check.txt\r\n"),S_("A\r\n"),S_("0\r\n")};
 assert(step25<5);cp(line,seq[step25++],cap);*n=wide_len(line);return 1;
}
U ABI GetFileType(H f){assert(f==(H)605);return 1;}
I ABI CryptAcquireContextW(UP *p,S a,S b,U type,U flags){assert(type==24 && flags==0xf0000000u);*p=1;return 1;}
I ABI CryptCreateHash(UP p,U alg,UP k,U flags,UP *v){assert(p==1&&alg==0x800c);*v=2;return 1;}
I ABI CryptHashData(UP h,const B *data,U n,U flags){assert(h==2&&n==6);hash25++;return 1;}
I ABI CryptGetHashParam(UP h,U key,B *d,U *len,U flags){assert(hash25==1&&key==2&&*len==32);memset(d,0xab,32);return 1;}
I ABI CryptDestroyHash(UP h){return 1;}
I ABI CryptReleaseContext(UP p,U flags){return 1;}
S ABI GetCommandLineW(void) {
    switch(test_mode) {
        case 40: return S_("Core.exe --menu");
        case 20: return S_("\"C:\\Collected\\Core x64.exe\" --output \"C:\\Collected\" --with-roles --name \"采集 A\" --port 45678");
        case 21: return S_("Core.exe --output C:\\Collected --with-roles --scope roles --search NET-Framework");
        case 22: return S_("Core.exe --output \"\\\\server\\share\"");
        case 23: return S_("Core.exe --help");
        case 24: return S_("Core.exe --output C:\\Collected --with-roles --scope roles --search Web-Server");
        case 38: return S_("Core.exe --output C:\\Collected --scope features --list");
        case 39: return S_("Core.exe --output C:\\Collected --files D:\\work");
        case 37: return S_("Core.exe --output C:\\Collected");
        case 27: return S_("Core.exe --output C:\\Collected --scope features --search \"");
        default: assert(0); return S_("");
    }
}
H ABI GetStdHandle(U stream) { assert(stream==(U)-10 || stream==(U)-11 || stream==(U)-12); return (H)611; }
I ABI WriteConsoleW(H out,const void *data,U chars,U *written,void *reserved) {
    assert(out==(H)611 && data && chars && !reserved);
    if(test_mode==40 && chars==64 && wide_contains(data,S_("abababab")))seen25=1;
    *written=chars;
    return 1;
}
I ABI CreatePipe(H *read,H *write,SECURITY_ATTRS *attr,U size) {
    assert(test_mode>=19 && test_mode<=24 && attr->length==sizeof(*attr) && attr->inherit && !size);
    *read=(H)601;
    *write=(H)602;
    return 1;
}
I ABI SetHandleInformation(H h,U mask,U flags) { assert(h==(H)601 && mask==1 && !flags); return 1; }
I ABI CreateProcessW(S exe,W *cmd,void *pa,void *ta,I inherit,U flags,void *env,S dir,STARTUP_INFO *start,PROCESS_INFO *process) {
    assert(eq(exe,S_("C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe")));
    assert(!pa && !ta && inherit && flags==0x08000000 && !env && (!dir || eq(dir,S_("C:\\Windows"))));
    assert(wide_contains(cmd,S_("-NoProfile")) && wide_contains(cmd,S_("ServerManager\\Get-WindowsFeature")));
    assert(!wide_contains(cmd,S_("-ComputerName")) && !wide_contains(cmd,S_("ExecutionPolicy")));
    assert(start->size==sizeof(*start) && start->input==(H)603 && start->output==(H)602 && start->error==(H)603);
    process->process=(H)604;
    process->thread=(H)605;
    role_offset=0;
    role_active=1;
    role_launched++;
    return 1;
}
static S const fixture_roles=S_("\ufeffWeb-Server\tWeb 服务器\tInstalled\r\n"
    "NET-Framework-Core\t.NET Framework 3.5\tAvailable\r\nTelnet-Client\tTelnet 客户端\tRemoved\r\n");
I ABI PeekNamedPipe(H h,void *out,U size,U *read,U *available,U *pending) {
    assert(h==(H)601 && !out && !size && !read && !pending);
    U remaining=(U)wide_len(fixture_roles)*2-role_offset;
    *available=remaining>31 ? 31 : remaining;
    if(remaining) return 1;
    last_error=109;
    return 0;
}
I ABI MultiByteToWideChar(U code,U flags,const char *src,I size,W *dst,I capacity) {
    assert(code==65001 && flags==8 && capacity>=size);for(I i=0;i<size;i++) dst[i]=src[i];return size;
}
I ABI ReadFile(H h,void *out,U count,U *read,void *overlapped) {
    if(h==(H)605 && hash25){*read=0;return 1;}
    if(h==(H)605){const char *src=test_mode==38?"# comment\r\nIIS\r\n":"*.exe\n";*read=strlen(src);memcpy(out,src,*read);return 1;}
    assert(h==(H)601 && count<=31 && !overlapped);
    memcpy(out,(const B*)fixture_roles+role_offset,count);
    role_offset+=count;
    *read=count;
    return 1;
}
I ABI GetExitCodeProcess(H process,U *code) {
    assert(process==(H)604);
    *code=test_mode==24 ? 5 : 0;
    return 1;
}
I ABI GetProcessTimes(H process,FILETIME *created,FILETIME *exited,FILETIME *kernel,FILETIME *user) {
    (void)exited;(void)kernel;(void)user;
    *created=(FILETIME){(U)(UP)process+process_replaced,1};
    return 1;
}
H ABI ShellExecuteW(H owner,S verb,S path,S argument,S directory,I show) {
    assert(test_mode==17 && owner==(H)0x1000 && show==SW_SHOW);
    if(eq(path,S_("C:\\Windows\\System32\\OptionalFeatures.exe"))) {
        assert(!argument); feature_opens++; system_routes|=1;
    } else if(eq(path,S_("C:\\Windows\\System32\\Taskmgr.exe"))) {
        assert(!argument); task_opens++; system_routes|=2;
    } else if(eq(path,S_("C:\\Windows\\System32\\mmc.exe"))) {
        assert(argument);
        if(eq(argument,S_("\"C:\\Windows\\System32\\services.msc\""))) system_routes|=4;
        else { assert(eq(argument,S_("\"C:\\Windows\\System32\\devmgmt.msc\""))); system_routes|=8; }
    } else if(eq(path,S_("ms-settings:appsfeatures"))) {
        assert(!argument && !directory); system_routes|=32;
    } else if(eq(path,S_("C:\\Local; Tools\\Bin"))) {
        assert(eq(verb,S_("explore")) && eq(directory,path) && !argument); system_routes|=64;
        return (H)33;
    } else {
        assert(eq(path,S_("C:\\Windows\\System32\\SystemPropertiesAdvanced.exe")) && !argument);
        system_routes|=128;
    }
    assert(eq(verb,S_("open")));
    return (H)33;
}
I ABI SHParseDisplayName(S path,void *context,void **id,U attributes,U *returned) {
    assert(((test_mode==17 && eq(path,S_("C:\\Apps\\Notebook\\notebook.exe"))) ||
        (file_test() && eq(path,searched_path()))) && !context && !attributes && !returned);
    *id=malloc(1);
    return 0;
}
I ABI SHOpenFolderAndSelectItems(const void *id,U count,const void *children,U flags) {
    assert((test_mode==17 || file_test()) && id && !count && !children && !flags);
    if(file_test()) searchLocated++;
    else system_routes|=16;
    return 0;
}
void ABI CoTaskMemFree(void *p) { free(p); }

U ABI RegisterClipboardFormatW(S name) {
    assert((test_mode==17 || file_test()) && eq(name,S_("ExcludeClipboardContentFromMonitorProcessing")));
    return 0xc000;
}
I ABI OpenClipboard(H owner) { assert(owner==(H)0x1000); privacy_marked=0; return 1; }
I ABI CloseClipboard(void) { assert(privacy_marked); return 1; }
I ABI EmptyClipboard(void) { return 1; }
H ABI GlobalAlloc(U flags,size_t bytes) { assert(flags==2); return malloc(bytes); }
H ABI GlobalFree(H data) { free(data); return 0; }
void *ABI GlobalLock(H data) { return data; }
I ABI GlobalUnlock(H data) { assert(data); return 0; }
static I wide_contains(S sample,S text) {
    size_t total=wide_len(sample), size=wide_len(text);
    for(size_t i=0;i+size<=total;i++) if(!memcmp(sample+i,text,size*sizeof(W))) return 1;
    return 0;
}
H ABI SetClipboardData(U format,H data) {
    if(format==0xc000) { assert(*(U*)data==1); privacy_marked=1; }
    else if(file_test()) {
        assert(privacy_marked && format==13 && eq(data,searched_path()));
        searchCopied++;
    }
    else {
        assert(privacy_marked && format==13 && (expected_feature==4 || expected_feature==3));
        assert(wide_contains(data,S_("2026-12-10 15:08:29 +08:00")));
        if(expected_feature==4) {
            assert(wide_contains(data,S_("NetFx4-AdvSrvs")) && wide_contains(data,S_("已启用")));
            assert(!wide_contains(data,S_("NetFx3")));
        } else {
            assert(wide_contains(data,S_("NetFx3")) && wide_contains(data,S_("已禁用")));
            assert(!wide_contains(data,S_("NetFx4-AdvSrvs")));
        }
        copied_evidence++;
    }
    free(data);
    return (H)1;
}
typedef struct { void **api; W path[260]; } FolderItem;
static void *picker_v[22], *folder_item_v[6];
static Obj file_picker={picker_v,0,0};
static FolderItem folder_result={folder_item_v,{0}};
static I ABI folder_name(FolderItem *item,U kind,W **out) {
    assert(kind==0x80058000u && item->path[0]);
    size_t bytes=(wide_len(item->path)+1)*sizeof(W);
    *out=malloc(bytes);
    memcpy(*out,item->path,bytes);
    return 0;
}
static U ABI free_folder(FolderItem *item) { if(item!=&folder_result) free(item); return 0; }
I ABI SHCreateItemFromParsingName(S path,void *bind,const GUID *iid,void **out) {
    assert(!bind && iid->d1==0x43826d1e);
    assert(eq(path,S_("C:\\Collected")) || eq(path,S_("C:\\")) || eq(path,S_("D:\\")));
    FolderItem *item=malloc(sizeof(*item));
    item->api=folder_item_v;
    cp(item->path,path,ENDOF(item->path));
    *out=item;
    return 0;
}
static I ABI picker_advise(Obj *dialog,void *events,U *cookie) {
    assert(dialog==&file_picker && !dialog_events);
    dialog_events=events;
    *cookie=42;
    void **methods=*(void***)events;
    ((U (ABI *)(void*))methods[1])(events);
    return 0;
}
static I ABI picker_unadvise(Obj *dialog,U cookie) {
    assert(dialog==&file_picker && cookie==42 && dialog_events);
    void **methods=*(void***)dialog_events;
    ((U (ABI *)(void*))methods[2])(dialog_events);
    dialog_events=0;
    return 0;
}
static I ABI picker_options(Obj *dialog,U options) {
    assert(dialog==&file_picker && (options&0x2160868u)==0x2160868u);
    return 0;
}
static I ABI picker_get_options(Obj *dialog,U *options) {
    assert(dialog==&file_picker);
    *options=0;
    return 0;
}
static I ABI picker_folder(Obj *dialog,FolderItem *item) {
    assert(dialog==&file_picker && eq(item->path,S_("C:\\Collected")));
    return 0;
}
static I ABI picker_text(Obj *dialog,S text) {
    assert(dialog==&file_picker && (eq(text,S_("选择本地保存目录")) || eq(text,S_("选择文件夹"))));
    return 0;
}
static I ABI picker_result(Obj *dialog,FolderItem **item) {
    assert(dialog==&file_picker);
    *item=&folder_result;
    return 0;
}
static I ABI picker_place(Obj *dialog,FolderItem *item,I location) {
    assert(dialog==&file_picker && location==0 && (eq(item->path,S_("C:\\")) || eq(item->path,S_("D:\\"))));
    drive_places++;
    return 0;
}
static I ABI picker_show(Obj *dialog,H owner) {
    assert(dialog==&file_picker && dialog_events && owner==(H)0x1000);
    native_picks++;
    if(test_mode==18) return (I)0x800704c7u;
    assert(test_mode==14);
    void **methods=*(void***)dialog_events;
    I (ABI *change)(void*,Obj*,FolderItem*)=methods[4];
    I (ABI *okay)(void*,Obj*)=methods[3];
    static S const paths[]={S_("Z:\\Reports"),S_("\\\\server\\Reports"),S_("C:\\ONEDRIVE - ORG\\Reports"),S_("C:\\Junction")};
    for(U i=0;i<ENDOF(paths);i++) {
        cp(folder_result.path,paths[i],ENDOF(folder_result.path));
        assert(change(dialog_events,dialog,&folder_result)<0);
        assert(okay(dialog_events,dialog)==1);
    }
    cp(folder_result.path,S_("D:\\Reports"),ENDOF(folder_result.path));
    assert(change(dialog_events,dialog,&folder_result)==0 && okay(dialog_events,dialog)==0);
    return 0;
}
I ABI CoInitializeEx(void *p,U mode) { assert(!p && (!mode || mode==6));return 0; }
I ABI CoCreateInstance(const GUID *g,void *o,U c,const GUID *iid,void **out) {
    if(g->d1==0xdc1c5a9c) {
        assert(!o && c==1 && iid->d1==0x42f85136);
        folder_item_v[2]=free_folder; folder_item_v[5]=folder_name;
        picker_v[0]=unused_api; picker_v[2]=dec; picker_v[3]=picker_show;
        picker_v[7]=picker_advise; picker_v[8]=picker_unadvise; picker_v[9]=picker_options;
        picker_v[10]=picker_get_options; picker_v[12]=picker_folder; picker_v[17]=picker_text;
        picker_v[18]=picker_text; picker_v[20]=picker_result; picker_v[21]=picker_place;
        *out=&file_picker; return 0;
    }
    assert(g->d1==0x4590f811 && !o && c==1 && iid->d1==0xdc12a687);
    if(wmi_failure) { *out=NULL;return -1; }
    loc_v[2]=dec;loc_v[3]=Connect;service_v[2]=dec;service_v[20]=Execute;
    list_v[2]=dec;list_v[4]=Next;item_v[2]=dec;item_v[4]=Prop;
    *out=&loc;return 0;
}
W *ABI SysAllocString(S s) { return (W*)s; }
I ABI VariantClear(VARIANT *v) { v->type=0;return 0; }

H ABI CreateFileW(S p,U access,U share,void *s,U create,U flags,H t) {
    if(access==0x80000000u && create==3) {
        if(test_mode>=38 && (eq(p,S_("C:\\Collected\\check.txt")) || eq(p,S_("C:\\Collected\\files.txt")))) return (H)605;
        return BAD_HANDLE;
    }
    if(eq(p,S_("NUL"))) {
        assert(access==0xc0000000u && share==3 && s && create==3 && flags==FILE_ATTRIBUTE_NORMAL && !t);
        return (H)603;
    }
    (void)s;(void)t;if(create==3) {assert(access==0x80 && share==3 && flags==0x02200000u);return (H)602;}
    assert(access==(GENERIC_WRITE|0x10000u) && !share && create==CREATE_NEW && flags==FILE_ATTRIBUTE_NORMAL);
    assert(p[0]==(test_mode==14 ? 'D' : 'C') && p[1]==':' && p[2]=='\\');
    report_open++;
    H f=fopen(temp_name,"wb");return f ? f : BAD_HANDLE;
}
I ABI WriteFile(H h,const void *v,U n,U *written,void *o) { (void)o;report_write++;if(test_mode==34) return 0; *written=(U)fwrite(v,1,n,h);return 1; }
I ABI SetFilePointerEx(H h,int64_t offset,int64_t *new_position,U origin) {
    assert(!new_position && origin==0);
    return fseek(h,(long)offset,SEEK_SET)==0;
}
I ABI CloseHandle(H h) {
    if(h==(H)604) { role_active=0; return 1; }
    return h==(H)1 || h==(H)66 || h==(H)777 || h==(H)888 || h==(H)101 || ((UP)h>=601 && (UP)h<=610) || fclose(h)==0;
}
I ABI FlushFileBuffers(H h) { return fflush(h)==0; }
I ABI SetFileInformationByHandle(H file,U kind,void *data,U size) {
    struct Rename {U replace; H root; U bytes; W name[260];} *op=data;
    assert((UP)file>1024);
    if(kind==4) {cleanup_called++; assert(size==sizeof(int32_t) && *(int32_t*)data==1);return remove(temp_name)==0;}
    assert(kind==3 && size==sizeof(*op) && !op->replace && !op->root);
    S t=op->name;
    assert(op->bytes==2*wide_len(t) && t[0]==(test_mode==14 ? 'D' : 'C'));
    S expected=test_mode==0 ? S_("C:\\Collected\\测试区_PC_01_20261210_150819.xlsx") :
        (test_mode==3 || test_mode==10 || test_mode==17) ? S_("C:\\Collected\\LAB-01_20261210_150829.xlsx") :
        S_("C:\\Collected\\LAB-01_20261210_150819.xlsx");
    if(test_mode==4 || test_mode==30 || test_mode==38 || file_test()) expected=S_("C:\\Collected\\LAB-01_20261210_150814.xlsx");
    if(test_mode==33) expected=S_("C:\\Collected\\LAB-01_20261210_150824.xlsx");
    if(test_mode==14) expected=S_("D:\\Reports\\LAB-01_20261210_150819.xlsx");
    if(test_mode==12) expected=S_("C:\\Collected\\=1+1_20261210_150819.xlsx");
    if(test_mode==13) expected=S_("C:\\Collected\\CON_lab_20261210_150819.xlsx");
    if(test_mode==20) expected=S_("C:\\Collected\\采集 A_20261210_150819.xlsx");
    if(test_mode==21 || test_mode==24) expected=S_("C:\\Collected\\LAB-01_20261210_150814.xlsx");
    if((test_mode==5 && renames++) || (test_mode==11 && renames++>=2)) expected=S_("C:\\Collected\\LAB-01_20261210_150819_2.xlsx");
    W changed[300];cp(changed,expected,300);
    U off=wide_len(changed)-(wide_contains(expected,S_("_2.xlsx"))?7:5);
    cp(changed+off,file_test()?S_("_文件"):(test_mode==3||test_mode==4||test_mode==10||test_mode==17||test_mode==21||test_mode==24||test_mode==30||test_mode==38)?S_("_专项"):S_("_基础"),16);
    cp(changed+off+3,expected+off,12);
    assert(eq(t,changed));
    if((test_mode==5 && renames==1) || (test_mode==11 && renames==2)) { last_error=183;return 0; }
    if(test_mode==11 && exported) {
        char duplicate[680];snprintf(duplicate,sizeof(duplicate),"%s.duplicate.xlsx",target_name);
        exported++;
        return rename(temp_name,duplicate)==0;
    }
    exported++;return rename(temp_name,target_name)==0;
}
void ABI ExitProcess(U code) { exit_status=code;longjmp(exit_point,1); }

int run_mock(void *entry,const char *dir,U bad) {
    struct sigaction handler={0};
    handler.sa_sigaction=caught; handler.sa_flags=SA_SIGINFO;
    sigaction(SIGSEGV,&handler,0);
    sigaction(SIGILL,&handler,0);
    pe_entry=(UP)entry;
    state=queue_count=action_at=active_tab=wmi_queries=exported=forbidden_probe=0;
    test_mode=bad;report_open=cleanup_called=report_write=0;
    bad_path=bad==1;
    wmi_failure=bad==2;
    renames=wall_samples=monotonic_samples=save_samples=saw_warning=saw_ip=save_call=port_event=0;
    native_picks=drive_places=system_routes=feature_opens=task_opens=copied_evidence=process_replaced=privacy_marked=0;
    role_offset=role_active=role_launched=0;
    treeOpened=treeClosed=searchThreads=searchLocated=searchCopied=driveItems=helperUsed=0;
    find_edit[0]=0;
    dpiStep=scaledButton=0;
    dialog_events=0;
    system_selected=group_mask=software_selected=software_mask=audit_chosen=detail_shown=0;
    navigation_step=evidence_caret=evidence_end=0;
    selected_row=-1;
    snprintf(temp_name,sizeof(temp_name),"%s/collector-test-%u.tmp",dir,++case_no);
    snprintf(target_name,sizeof(target_name),"%s/collector-test-%u.xlsx",dir,case_no);
    if(setjmp(exit_point)==0) ((void (ABI *)(void))entry)();
    if(test_mode==34 || test_mode==35 || test_mode==36) {
        assert(!exit_status && !exported && !forbidden_probe);
        assert(report_open==(test_mode!=36) && cleanup_called==report_open && !!report_write==(test_mode==34));
        return 0;
    }
    if(test_mode==6) assert(group_mask==7);
    if(test_mode==28)assert(dpiStep==5);
    if(test_mode==8) assert(searchThreads>=2 && software_mask==3);
    if(test_mode==10) assert(detail_shown);
    if(test_mode==16) assert(saw_ip);
    if(test_mode==32) assert(dpiStep==3 && scaledButton);
    if(test_mode==14 || test_mode==18) assert(native_picks==1 && !dialog_events && drive_places==(test_mode==14 ? 2u : 1u));
    if(test_mode==17) assert(navigation_step==23 && active_tab==5 && selected_row==8 && system_routes==255 && feature_opens==2 && task_opens==1);
    if(test_mode==40){assert(!exit_status && !exported && step25==5 && seen25);return 0;}
    if(test_mode>=38) {assert(!exit_status && exported==1 && !forbidden_probe);return 0;}
    if(file_test()) {
        assert(!exit_status && !wmi_queries && !forbidden_probe && exported==1 && driveItems==2);
        assert(searchThreads==((test_mode==28 || test_mode==33)?3u:2u) && searchLocated==1 && searchCopied==(test_mode!=33));
        assert(treeOpened==(test_mode==33 ? 4u : test_mode==29 ? 1u : 7u) && treeClosed==treeOpened);
        return 0;
    }
    if(test_mode==37) {assert(exported==1 && !role_launched && exit_status==3 && wmi_queries==9);return 0;}
    if((test_mode>=20 && test_mode<=24) || test_mode==27) {
        U wanted=test_mode==22 ? 2 : test_mode==24 ? 3 : test_mode==27 ? 1 : 0;
        U reports=test_mode==20 || test_mode==21 || test_mode==24;
        assert(!saw_warning && exit_status==wanted && exported==reports && !forbidden_probe);
        assert(wmi_queries==(test_mode==20 ? 9u : 0u) && role_launched==reports);
        return 0;
    }
    assert(saw_warning && role_launched==(test_mode==19 ? 1u : 0u));
    assert(exit_status==0 && wmi_queries==(wmi_failure || test_mode==4 ? 0u : test_mode==30 ? 1u : 9u) && forbidden_probe==0 && (exported==(bad_path ? 0u : test_mode==11 ? 2u : 1u)));
    return 0;
}
