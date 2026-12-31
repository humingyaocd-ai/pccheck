#include "model.h"

H heap;
static H app,tab,table,details,command,saveButton,dirText,dirEdit,status,hint,font;
static H nameText,nameEdit,nameHint,copyrightText,queryText,queryEdit,scopeText,scopeCombo,systemText,systemCombo,pickButton,verifyNotice,portEdit,portButton,portText;
static H importList,onlyHits,resetHits;
static H findLabel,findEdit,findNextBtn,findClearBtn,targetCombo;
// Dynamic view mapping for virtual ListView (supports sorting, universal search, and >20k file results).
static U *viewOrder, viewCap, viewCount;
static I narrowed, sortCol=-1, sortAsc=1;
static W tableFind[128];
static U excludeCount;
static W excludeDirs[MAX_EXCLUDES][260];

static H settingsButton,versionText;
static H evidenceButton,copyEvidenceButton;
static H cancelButton,fileLabel,fileEdit,driveLabel,driveList,folderLabel,folderEdit,folderButton,matchButton,prevButton,nextButton;
static H fontControls[80],ownedFont;
static U fontCount,dpi=96,taskStopped,filePage,driveCount,driveSlots[26],activeSearchDrives;
static Dataset *current,*audit_result,*file_result;
static LiveSearch *activeLive;
static CollectProgress activeProgress;
static I fetching, updating, saving, closePending;
static U pendingPort,viewedPort;
enum { COLLECT_CMD=101, SAVE_CMD=102, TABS=103, TABLE=104, DIR=105, COMPUTER_NAME=106, QUERY=107, SCOPE=108, SYSTEM_SCOPE=109, CHOOSE_DIR=110, PORT_INPUT=111, PORT_QUERY=112,
    EVIDENCE_CMD=113, DETAILS_CTL=114, COPY_EVIDENCE=115, CANCEL_CMD=116, FILE_QUERY=117, DRIVE_LIST=118,
    SEARCH_FOLDER=119, PICK_FOLDER=120, MATCH_CONTAINS=121, PREV_FILES=122, NEXT_FILES=123, SETTINGS_CMD=124,
    IMPORT_LIST=125, FILTER_HITS=126, RESET_HITS=127, FIND_EDIT=128, FIND_NEXT=129, FIND_CLEAR=130, TARGET_COMBO=131,
    APP_ICON=1,
    READY=WM_APP+1, SAVED=WM_APP+2, AUDIT_READY=WM_APP+3, FILE_READY=WM_APP+4, FILE_PROGRESS=WM_APP+5, COLLECT_PROGRESS=WM_APP+6,
    AUDIT_TAB=FEATURES, FILE_TAB=FEATURES+1, TAB_COUNT=FEATURES+2, AUDIT_PROFILE=SECTIONS, FILE_PAGE_SIZE=5000 };
typedef struct { const Dataset *data; W name[MAX_NAME+1],dir[260],result[330]; I ok; } SaveJob;

static S const tabs[TAB_COUNT]={S_("硬件"),S_("操作系统"),S_("已安装软件"),S_("设备驱动"),S_("网络配置"),S_("专项排查"),S_("文件搜索")};
static const I system_groups[]={SYSTEM,FEATURES,SERVICES,PATHS,PORTS,PROCESSES,POLICY,ROLES};
static S const system_labels[]={S_("系统概况"),S_("Windows 功能"),S_("Windows 服务"),S_("PATH"),S_("端口状态"),S_("运行进程"),S_("安全与系统配置"),S_("服务器角色和功能")};
static S const target_labels[]={S_("仅文件"),S_("仅文件夹"),S_("文件与文件夹")};
static void label(H element,S value) { SetWindowTextW(element,value); }
static I px(I value) { return (I)((value*(I)dpi+48)/96); }
static I dip(I value) { return (I)((value*96+(I)dpi/2)/(I)dpi); }
static void place(H element,I x,I y,I w,I h) { MoveWindow(element,px(x),px(y),px(w),px(h),1); }
static void ui_font(void) {
    H library=GetModuleHandleW(S_("user32.dll"));
    typedef I (CALLBACK *DpiParams)(U,U,void*,U,U);
    DpiParams getMetrics=library ? (DpiParams)GetProcAddress(library,"SystemParametersInfoForDpi") : 0;
    NONCLIENT_METRICS metrics={0};
    metrics.size=sizeof(metrics);
    I read=getMetrics ? getMetrics(0x29,metrics.size,&metrics,0,dpi) :
        SystemParametersInfoW(0x29,metrics.size,&metrics,0);
    H old=ownedFont;
    ownedFont=read ? CreateFontIndirectW(&metrics.message) : 0;
    font=ownedFont ? ownedFont : GetStockObject(DEFAULT_GUI_FONT);
    for(U i=0;i<fontCount;i++) SendMessageW(fontControls[i],WM_SETFONT,(UP)font,1);
    if(old) DeleteObject(old);
}
static H child(S kind,S title,U extra,U style,I id) {
    H win=CreateWindowExW(extra,kind,title,WS_CHILD|WS_VISIBLE|style,0,0,0,0,app,(H)(IP)id,GetModuleHandleW(0),0);
    if(win) {
        SendMessageW(win,WM_SETFONT,(UP)font,1);
        if(fontCount<ENDOF(fontControls)) fontControls[fontCount++]=win;
    }
    return win;
}
static I selected_page(void) {
    I page=(I)SendMessageW(tab,TCM_GETCURSEL,0,0);
    return page>=0 && page<TAB_COUNT ? page : HARDWARE;
}
static Dataset *active_report(void) {
    I page=selected_page();
    return page==AUDIT_TAB ? audit_result : page==FILE_TAB ? file_result : current;
}
static I active_profile(void) {
    I page=selected_page();
    if(page==AUDIT_TAB) return AUDIT_PROFILE;
    if(page==FILE_TAB) return FILES;
    if(page!=SYSTEM || !systemCombo) return page;
    I group=(I)SendMessageW(systemCombo,CB_GETCURSEL,0,0);
    return group>=0 && (U)group<ENDOF(system_groups) ? system_groups[group] : SYSTEM;
}
static const Section *active_section(void) {
    if(selected_page()==FILE_TAB && fetching==2 && activeLive) return &activeLive->preview;
    Dataset *data=active_report();
    return data ? &data->sections[data->audit==REPORT_AUDIT ? 0 : active_profile()] : 0;
}
static I ensure_view_cap(U needed) {
    if(needed<=viewCap) return 1;
    if(needed>2000000u) return 0;
    U next=viewCap ? viewCap*2u : 1024u;
    while(next<needed) {
        U step=next<65536u ? next : 65536u;
        if(next>UINT32_MAX-step) { next=needed; break; }
        next+=step;
    }
    size_t bytes=0;
    if(__builtin_mul_overflow((size_t)next,sizeof(U),&bytes)) return 0;
    U *grown=viewOrder ? HeapReAlloc(heap,HEAP_ZERO,viewOrder,bytes) : alloc(bytes);
    if(!grown) return 0;
    viewOrder=grown; viewCap=next;
    return 1;
}
static U visible_total(void) {
    if(selected_page()==FILE_TAB && fetching==2 && activeLive) {
        live_lock(activeLive);
        U n=activeLive->preview.used;
        live_unlock(activeLive);
        return n;
    }
    return viewCount;
}
static void action_buttons(void) {
    I page=selected_page(),inquiry=page==AUDIT_TAB,files=page==FILE_TAB;
    label(command,inquiry ? S_("开始排查") : files ? S_("开始搜索") : S_("开始采集"));
    label(saveButton,inquiry ? S_("保存排查 Excel") : files ? S_("保存搜索 Excel") : S_("保存 Excel"));
    label(evidenceButton,files ? S_("定位文件") : S_("定位证据"));
    label(copyEvidenceButton,files ? S_("复制路径") : S_("复制核查信息"));
    EnableWindow(settingsButton,!fetching && !saving);
    EnableWindow(command,!fetching && !saving);
    EnableWindow(saveButton,!fetching && !saving && active_report()!=0);
    EnableWindow(portButton,!fetching && !saving);
    EnableWindow(pickButton,!saving);
    EnableWindow(cancelButton,fetching && !cancelled(&taskStopped));
    ShowWindow(cancelButton,fetching?SW_SHOW:0);
    EnableWindow(folderButton,!fetching && !saving);
    U total=visible_total();
    EnableWindow(prevButton,!fetching && file_result && filePage>0);
    EnableWindow(nextButton,!fetching && file_result && (filePage+1)*FILE_PAGE_SIZE<total);
}
static I selected_record(void) {
    I index=(I)SendMessageW(table,LVM_GETNEXTITEM,(UP)(IP)-1,LVNI_SELECTED);
    if(index<0) return -1;
    if(selected_page()==FILE_TAB && fetching==2 && activeLive) return index;
    U pos=(U)index + (active_profile()==FILES ? filePage*FILE_PAGE_SIZE : 0u);
    if(pos>=viewCount) return -1;
    return (I)viewOrder[pos];
}
static I text_contains_ci(S hay,S needle) {
    if(!needle || !*needle) return 1;
    if(!hay || !*hay) return 0;
    size_t nLen=length(needle), hLen=length(hay);
    if(nLen>hLen) return 0;
    for(size_t i=0;i+nLen<=hLen;i++)
        if(CompareStringOrdinal(hay+i,(I)nLen,needle,(I)nLen,1)==2) return 1;
    return 0;
}
static I parse_uint64_text(S s,Q *out) {
    if(!s || !*s) return 0;
    Q v=0;
    for(;*s;s++) {
        if(*s<'0' || *s>'9') return 0;
        U d=(U)(*s-'0');
        if(v>(UINT64_MAX-d)/10) return 0;
        v=v*10+d;
    }
    *out=v;
    return 1;
}
static I compare_records(const Section *s,U ia,U ib,U col,I asc) {
    S a=col<s->cols && s->rows[ia].values[col] ? s->rows[ia].values[col] : S_("");
    S b=col<s->cols && s->rows[ib].values[col] ? s->rows[ib].values[col] : S_("");
    Q na=0, nb=0;
    I cmp=0;
    if(parse_uint64_text(a,&na) && parse_uint64_text(b,&nb)) cmp=na<nb ? -1 : na>nb ? 1 : 0;
    else {
        I r=CompareStringOrdinal(a,-1,b,-1,1);
        cmp=r==2 ? 0 : r==1 ? -1 : 1;
    }
    if(!cmp) cmp=ia<ib ? -1 : ia>ib ? 1 : 0;
    return asc ? cmp : -cmp;
}
static void sort_view_order(const Section *s) {
    if(!s || sortCol<0 || (U)sortCol>=s->cols || viewCount<2) return;
    U col=(U)sortCol, n=viewCount;
    /* Iterative in-place heapsort: O(N log N), zero recursion stack risk. */
    for(U start=n/2;start>0;) {
        U root=--start;
        for(;;) {
            U left=root*2+1;
            if(left>=n) break;
            U swapIdx=root;
            if(compare_records(s,viewOrder[swapIdx],viewOrder[left],col,sortAsc)<0) swapIdx=left;
            if(left+1<n && compare_records(s,viewOrder[swapIdx],viewOrder[left+1],col,sortAsc)<0) swapIdx=left+1;
            if(swapIdx==root) break;
            U t=viewOrder[root]; viewOrder[root]=viewOrder[swapIdx]; viewOrder[swapIdx]=t;
            root=swapIdx;
        }
    }
    for(U end=n-1;end>0;end--) {
        U t=viewOrder[end]; viewOrder[end]=viewOrder[0]; viewOrder[0]=t;
        U root=0;
        for(;;) {
            U left=root*2+1;
            if(left>=end) break;
            U swapIdx=root;
            if(compare_records(s,viewOrder[swapIdx],viewOrder[left],col,sortAsc)<0) swapIdx=left;
            if(left+1<end && compare_records(s,viewOrder[swapIdx],viewOrder[left+1],col,sortAsc)<0) swapIdx=left+1;
            if(swapIdx==root) break;
            U tmp=viewOrder[root]; viewOrder[root]=viewOrder[swapIdx]; viewOrder[swapIdx]=tmp;
            root=swapIdx;
        }
    }
}
static I row_matches_find(const Record *r,U cols,S needle) {
    if(!needle || !*needle) return 1;
    for(U c=0;c<cols;c++) if(text_contains_ci(r->values[c],needle)) return 1;
    if(r->detail && text_contains_ci(r->detail,needle)) return 1;
    return 0;
}
#include "filters.inc"
static I has_file_filter;
static FileSearchRequest savedFileFilter;
static Range savedFileRange;

static void rebuild_view(void) {
    viewCount=0;
    if(selected_page()==FILE_TAB && fetching==2 && activeLive) return;
    const Section *s=active_section();
    if(!s || !s->used) return;
    I profile=active_profile();
    if(!ensure_view_cap(s->used)) return;
    for(U i=0;i<s->used;i++) {
        if(profile==PORTS && viewedPort) {
            U value=0;
            if(!parse_port(s->rows[i].values[0],&value) || value!=viewedPort) continue;
        }
        if(profile==FILES && narrowed && has_file_filter) {
            if(!in_range(&savedFileRange,s->rows[i].values)) continue;
            if(savedFileFilter.used && !file_matches_request(&savedFileFilter,s->rows[i].values[FILE_NAME])) continue;
        }
        if(tableFind[0] && !row_matches_find(&s->rows[i],s->cols,tableFind)) continue;
        viewOrder[viewCount++]=i;
    }
    sort_view_order(s);
}
static void show_search_scope(void) {
    if(!file_result) return;
    const Section *scope=&file_result->sections[SEARCH_SCOPE];
    W *text=alloc(12000*sizeof(W));
    if(!text) { label(details,S_("保存 Excel 后可查看各搜索范围的状态。")); return; }
    const U capacity=12000;
    copy(text,capacity,S_("搜索范围 · 双击或右键命中行可在资源管理器中定位并查看数字签名\r\n"));
    if(file_result->searchTerms) {
        append(text,capacity,file_result->searchTerms);
        append(text,capacity,S_("\r\n\r\n"));
    }
    for(U i=0;i<scope->used;i++) {
        W *const *values=scope->rows[i].values;
        append(text,capacity,values[0]);
        append(text,capacity,S_("  "));
        append(text,capacity,values[1]);
        append(text,capacity,S_(" · 已查 "));
        append(text,capacity,values[2]);
        append(text,capacity,S_(" · 命中 "));
        append(text,capacity,values[3]);
        append(text,capacity,S_(" · 留档 "));
        append(text,capacity,values[4]);
        append(text,capacity,S_(" · 读取失败 "));
        append(text,capacity,values[5]);
        append(text,capacity,S_(" · 跳过/排除 "));
        append(text,capacity,values[6]);
        append(text,capacity,S_(" · 路径过长 "));
        append(text,capacity,values[7]);
        append(text,capacity,S_("\r\n"));
    }
    label(details,text);
    release(text);
}
static I is_pe_name(S name) {
    size_t n=length(name);
    if(n<4) return 0;
    S ext=name+n-4;
    return CompareStringOrdinal(ext,4,S_(".exe"),4,1)==2 ||
           CompareStringOrdinal(ext,4,S_(".dll"),4,1)==2 ||
           CompareStringOrdinal(ext,4,S_(".sys"),4,1)==2;
}
static void show_detail(void) {
    if(updating) return;
    I inquiry=selected_page()==AUDIT_TAB, files=selected_page()==FILE_TAB;
    if(inquiry || files) {
        EnableWindow(evidenceButton,0);
        EnableWindow(copyEvidenceButton,0);
    }
    const Section *s=active_section();
    if(!s) return;
    I index=selected_record();
    I liveMode=files && fetching==2 && activeLive;
    if(liveMode) live_lock(activeLive);
    if(index<0 || (U)index>=s->used) {
        if(liveMode) live_unlock(activeLive);
        if(files) show_search_scope();
        else label(details,S_("选择一行查看完整字段。"));
        return;
    }
    const Record *row=&s->rows[index];
    if(files) {
        EnableWindow(evidenceButton,!fetching);
        EnableWindow(copyEvidenceButton,allow_copy && !fetching);
    }
    if(row->detail) {
        label(details,row->detail);
        if(inquiry) {
            EnableWindow(evidenceButton,row->linkCount!=0);
            EnableWindow(copyEvidenceButton,allow_copy && row->linkCount!=0);
        }
        if(liveMode) live_unlock(activeLive);
        return;
    }
    size_t chars=512;
    for(U j=0;j<s->cols;j++) chars+=length(s->headers[j])+length(row->values[j])+6;
    W *buffer=alloc(chars*sizeof(W));
    if(!buffer) { if(liveMode) live_unlock(activeLive); return; }
    for(U j=0;j<s->cols;j++) {
        if(j) append(buffer,chars,S_("\r\n"));
        append(buffer,chars,s->headers[j]);
        append(buffer,chars,S_("  "));
        append(buffer,chars,row->values[j][0] ? row->values[j] : S_("—"));
    }
    if(files && !liveMode && is_pe_name(row->values[FILE_NAME])) {
        PeInfo *pe=alloc(sizeof(*pe));
        if(pe && pe_inspect(row->values[FILE_PATH],pe)) {
            if(pe->hasVersion && pe->fileVersion[0]) {
                append(buffer,chars,S_("\r\nPE 文件版本  "));
                append(buffer,chars,pe->fileVersion);
            }
            append(buffer,chars,S_("\r\n数字签名（离线解析）  "));
            if(pe->hasSignature) {
                append(buffer,chars,pe->signer[0]?pe->signer:S_("已包含签名证书块"));
                if(pe->issuer[0]) {
                    append(buffer,chars,S_("（颁发者："));
                    append(buffer,chars,pe->issuer);
                    append(buffer,chars,S_("）"));
                }
                append(buffer,chars,S_(" · 信任链及吊销状态请通过系统属性复核"));
            } else append(buffer,chars,S_("未发现嵌入 Authenticode 签名"));
        }
        release(pe);
    }
    if(liveMode) live_unlock(activeLive);
    label(details,buffer);
    release(buffer);
}
static I column_width(I page,U number,I width) {
    static const I layout[SECTIONS+1][MAX_COLS]={
        [HARDWARE]={130,155,445},
        [SYSTEM]={130,155,445},
        [SOFTWARE]={195,92,120,101,134,136,235,228},
        [DRIVERS]={245,173,125,116,120},
        [NETWORK]={136,75,134,155,83,132,142,91,0},
        [FEATURES]={245,295,155},
        [SERVICES]={202,355,143},
        [PATHS]={150,115,475},
        [PORTS]={62,72,172,210,120,202,106,180},
        [PROCESSES]={400,180},[POLICY]={185,245,325},[ROLES]={235,300,190},
        [FILES]={155,52,370,118,105,195},
        [AUDIT_PROFILE]={138,160,590}
    };
    static const U counts[SECTIONS+1]={
        [HARDWARE]=3,[SYSTEM]=3,[SOFTWARE]=SW_COLUMNS,[DRIVERS]=5,
        [NETWORK]=NET_COLUMNS-1,[FEATURES]=3,[SERVICES]=3,[PATHS]=3,[PORTS]=8,[PROCESSES]=2,[POLICY]=3,[ROLES]=3,[FILES]=FILE_COLUMNS,[AUDIT_PROFILE]=3
    };
    if(page==NETWORK) return layout[page][number];
    I base=0;
    for(U i=0;i<counts[page];i++) base+=layout[page][i];
    I extra=width-48-base;
    I isFlexible=page==AUDIT_PROFILE || page==FILES ? number==2 :
        (page==HARDWARE || page==SYSTEM || page==PATHS) ? number==2 :
        (page==FEATURES || page==SERVICES || page==ROLES) ? number==1 : number==0;
    return layout[page][number]+((extra>0 && isFlexible) ? extra : 0);
}
static void layout_controls(I w,I h) {
    w=dip(w); h=dip(h);
    if(w<100 || h<100) return;
    I compact=h<590;
    const I gap=14, tabY=compact ? 87 : 99;
    I page=selected_page(), inquiry=page==AUDIT_TAB, system=page==SYSTEM;
    I files=page==FILE_TAB;
    I ports=system && active_profile()==PORTS;
    I findBarH=30;
    I extra=(files ? (compact?105:123) : inquiry ? 79 : system ? 43 : 0)+findBarH;
    I extraDetail=inquiry && h>=635 ? 60 : 0;
    I tableY=tabY+34+extra;
    I detailHeight=compact ? 54 : 75+extraDetail;
    I tableH=h-79-detailHeight-42-tableY;
    if(tableH<72) tableH=72;
    place(command,gap,12,119,33);
    place(saveButton,145,12,147,33);
    place(status,307,17,w-420,30);
    place(cancelButton,w-gap-94,12,94,33);
    place(nameText,gap,61,92,25);
    place(nameEdit,gap+92,55,300,28);
    place(nameHint,gap+403,61,w-670,25);
    place(importList,w-gap-234,54,120,30);
    ShowWindow(importList,inquiry||files?SW_SHOW:0);
    place(settingsButton,w-gap-104,54,104,30);
    place(tab,gap,tabY,w-2*gap,32);
    I comboX=w-239;
    place(queryText,gap,tabY+37,w-259,24);
    place(queryEdit,gap,tabY+59,w-259,49);
    place(scopeText,comboX,tabY+37,190,24);
    place(scopeCombo,comboX,tabY+59,225,244);
    ShowWindow(queryText,inquiry?SW_SHOW:0);
    ShowWindow(queryEdit,inquiry?SW_SHOW:0);
    ShowWindow(scopeText,inquiry?SW_SHOW:0);
    ShowWindow(scopeCombo,inquiry?SW_SHOW:0);
    place(systemText,gap,tabY+46,95,23);
    place(systemCombo,gap+100,tabY+40,242,190);
    ShowWindow(systemText,system?SW_SHOW:0);
    ShowWindow(systemCombo,system?SW_SHOW:0);
    place(portText,gap+367,tabY+46,84,24);
    place(portEdit,gap+453,tabY+40,92,28);
    place(portButton,gap+554,tabY+39,106,30);
    ShowWindow(portText,ports?SW_SHOW:0);
    ShowWindow(portEdit,ports?SW_SHOW:0);
    ShowWindow(portButton,ports?SW_SHOW:0);
    I driveWidth=w<720 ? 215 : 328;
    I filterY=tabY+(compact?104:113);
    place(fileLabel,gap,tabY+37,w-driveWidth-220,22);
    place(onlyHits,w-driveWidth-200,tabY+34,96,24);
    place(resetHits,w-driveWidth-101,tabY+34,73,24);
    place(fileEdit,gap,tabY+59,w-driveWidth-42,compact?40:52);
    place(driveLabel,w-gap-driveWidth,tabY+37,driveWidth,24);
    place(driveList,w-gap-driveWidth,tabY+59,driveWidth,compact?40:52);
    place(folderLabel,gap,filterY+4,116,24);
    place(folderEdit,gap+118,filterY,w-520,28);
    place(folderButton,w-384,filterY-1,82,30);
    place(targetCombo,w-296,filterY,132,160);
    place(matchButton,w-156,filterY+1,142,28);
    H fileControls[]={onlyHits,resetHits,fileLabel,fileEdit,driveLabel,driveList,folderLabel,folderEdit,folderButton,targetCombo,matchButton,prevButton,nextButton};
    for(U i=0;i<ENDOF(fileControls);i++) ShowWindow(fileControls[i],files?SW_SHOW:0);
    I findY=tableY-findBarH+2;
    place(findLabel,gap,findY+4,132,22);
    place(findEdit,gap+136,findY,240,24);
    place(findNextBtn,gap+384,findY,68,24);
    place(findClearBtn,gap+458,findY,68,24);
    place(table,gap,tableY,w-2*gap,tableH);
    place(hint,gap,tableY+tableH+8,w-2*gap-(files?399:inquiry?250:0),31);
    place(evidenceButton,w-gap-235,tableY+tableH+5,110,30);
    place(copyEvidenceButton,w-gap-117,tableY+tableH+5,117,30);
    place(prevButton,w-gap-380,tableY+tableH+5,67,30);
    place(nextButton,w-gap-308,tableY+tableH+5,67,30);
    ShowWindow(evidenceButton,inquiry || files?SW_SHOW:0);
    ShowWindow(copyEvidenceButton,allow_copy && (inquiry || files)?SW_SHOW:0);
    place(details,gap,tableY+tableH+42,w-2*gap,detailHeight);
    place(dirText,gap,h-62,90,27);
    place(dirEdit,gap+90,h-67,w-2*gap-209,28);
    place(pickButton,w-gap-109,h-68,109,30);
    place(versionText,gap,h-33,94,25);
    place(verifyNotice,gap+126,h-35,w-2*gap-252,34);
    place(copyrightText,w-gap-124,h-33,124,25);
    const Section *section=active_section();
    if(section) {
        I profile=active_profile();
        for(U j=0;j<(profile==NETWORK ? NET_COLUMNS-1u : section->cols);j++)
            SendMessageW(table,LVM_SETCOLUMNWIDTH,j,px(column_width(profile,j,w)));
    }
}
static void update_headers(const Section *s,I profile,I clientW) {
    H header=(H)SendMessageW(table,LVM_GETHEADER,0,0);
    I oldColumns=(I)SendMessageW(header,HDM_GETITEMCOUNT,0,0);
    for(I i=oldColumns-1;i>=0;i--) SendMessageW(table,LVM_DELETECOLUMN,(UP)i,0);
    if(!s) return;
    U displayed=profile==NETWORK ? NET_COLUMNS-1u : s->cols;
    for(U col=0;col<displayed;col++) {
        W title[80];
        copy(title,ENDOF(title),s->headers[col]);
        if(sortCol==(I)col) append(title,ENDOF(title),sortAsc?S_(" ▲"):S_(" ▼"));
        LVCOLUMNW c={0};
        c.mask=LVCF_FMT|LVCF_WIDTH|LVCF_TEXT;
        c.width=px(column_width(profile,col,dip(clientW)));
        c.text=title;
        SendMessageW(table,LVM_INSERTCOLUMNW,col,(IP)&c);
    }
}
static void refresh_page(void) {
    I p=selected_page(), profile=active_profile();
    const Section *s=active_section();
    EnableWindow(evidenceButton,0);
    EnableWindow(copyEvidenceButton,0);
    RECT area={0};
    GetClientRect(app,&area);
    layout_controls(area.right,area.bottom);
    rebuild_view();
    action_buttons();
    updating=1;
    SendMessageW(table,WM_SETREDRAW,0,0);
    SendMessageW(table,LVM_SETITEMCOUNT,0,0);
    update_headers(s,profile,area.right);
    if(!s) {
        SendMessageW(table,WM_SETREDRAW,1,0);
        InvalidateRect(table,0,1);
        updating=0;
        label(hint,p==AUDIT_TAB ? S_("输入关键字、选择范围，然后点击「开始排查」。") :
            p==FILE_TAB ? S_("每行填一个文件名或目录名，选目标类型与盘符/目录后开始搜索。") : S_("点击「开始采集」读取本机信息。"));
        label(details,S_("选择一行查看完整字段。"));
        return;
    }
    U total=visible_total();
    U first=profile==FILES && !(fetching==2 && activeLive) ? filePage*FILE_PAGE_SIZE : 0;
    if(first>=total && total) { filePage=0; first=0; }
    U pageItems=profile==FILES && !(fetching==2 && activeLive) ?
        (total>first+FILE_PAGE_SIZE ? FILE_PAGE_SIZE : (total>first ? total-first : 0)) : total;
    SendMessageW(table,LVM_SETITEMCOUNT,(UP)pageItems,0);
    SendMessageW(table,WM_SETREDRAW,1,0);
    InvalidateRect(table,0,1);
    updating=0;
    W msg[600];
    msg[0]=0;
    if(p==FILE_TAB && file_result && !(fetching==2 && activeLive)) {
        if(narrowed) {
            append(msg,ENDOF(msg),S_("筛选 "));
            number(msg,ENDOF(msg),viewCount,0);
            append(msg,ENDOF(msg),S_(" 项 · "));
        }
        if(file_result->snapshot) {
            append(msg,ENDOF(msg),S_("历史快照 · 非实时"));
            Q age=snapshot_age_seconds();
            if(age>=60) {
                append(msg,ENDOF(msg),S_("（已建 "));
                number(msg,ENDOF(msg),age/60,0);
                append(msg,ENDOF(msg),S_(" 分钟）"));
            }
            append(msg,ENDOF(msg),S_(" · "));
        }
        number(msg,ENDOF(msg),file_result->searchHits,0);
        append(msg,ENDOF(msg),S_(" 项命中 · 留档 "));
        number(msg,ENDOF(msg),s->used,0);
        append(msg,ENDOF(msg),S_(" 项 · 第 "));
        number(msg,ENDOF(msg),filePage+1,0);
        append(msg,ENDOF(msg),S_(" 页"));
        if(file_result->searchHits>s->used) {
            append(msg,ENDOF(msg),S_(" · 未留档 "));
            number(msg,ENDOF(msg),file_result->searchHits-s->used,0);
        }
        if(file_result->searchDenied) {
            append(msg,ENDOF(msg),S_(" · 读取失败 "));
            number(msg,ENDOF(msg),file_result->searchDenied,0);
            append(msg,ENDOF(msg),S_(" 项"));
        }
    } else {
        number(msg,ENDOF(msg),pageItems,0);
        append(msg,ENDOF(msg),p==AUDIT_TAB ? S_(" 条结论 · 点击结论查看证据，支持双击证据行或右键定位") : S_(" 条记录 · 单击表头排序，Ctrl+F 查找，右键菜单操作"));
    }
    if(tableFind[0]) {
        append(msg,ENDOF(msg),S_(" · 查找「"));
        append(msg,ENDOF(msg),tableFind);
        append(msg,ENDOF(msg),S_("」"));
    }
    if(profile==NETWORK) append(msg,ENDOF(msg),S_(" · 选择网卡查看全部地址和 IPv6"));
    if(profile==PORTS) append(msg,ENDOF(msg),viewedPort ? S_(" · 指定端口 · 清空输入再查询可查看全部端口记录") : S_(" · 本机监听或绑定快照"));
    if(p!=FILE_TAB && s->note[0]) {
        append(msg,ENDOF(msg),s->used ? S_(" · 部分采集：") : S_(" · 采集未完成："));
        append(msg,ENDOF(msg),s->note);
    }
    label(hint,msg);
    if(p==FILE_TAB && !(fetching==2 && activeLive)) show_search_scope();
    else label(details,S_("选择一行查看完整字段。"));
}
static void handle_dispinfo(NMLVDISPINFOW *di) {
    if(!(di->item.mask & LVIF_TEXT) || !di->item.text || di->item.maxText<=0) return;
    di->item.text[0]=0;
    const Section *s=active_section();
    if(!s) return;
    I profile=active_profile();
    I liveMode=selected_page()==FILE_TAB && fetching==2 && activeLive;
    U rowIdx=0;
    if(liveMode) {
        live_lock(activeLive);
        if(di->item.item<0 || (U)di->item.item>=s->used) { live_unlock(activeLive); return; }
        rowIdx=(U)di->item.item;
    } else {
        U pos=(U)di->item.item + (profile==FILES ? filePage*FILE_PAGE_SIZE : 0u);
        if(di->item.item<0 || pos>=viewCount) return;
        rowIdx=viewOrder[pos];
        if(rowIdx>=s->used) return;
    }
    U col=(U)di->item.sub;
    if(col>=s->cols) { if(liveMode) live_unlock(activeLive); return; }
    S val=s->rows[rowIdx].values[col];
    if(!val) val=S_("");
    if(profile==NETWORK && (col==NET_IPV4 || col==NET_PREFIX)) {
        U until=0, cap=(U)di->item.maxText;
        while(val[until] && val[until]!=0xff1b && until+1<cap && until+1<30u) {
            di->item.text[until]=val[until]; until++;
        }
        di->item.text[until]=0;
    } else {
        U cap=(U)di->item.maxText, at=0;
        for(;val[at] && at+1<cap;at++) {
            W c=val[at];
            if(c<32 || c==0x200e || c==0x200f || (c>=0x202a && c<=0x202e) || (c>=0x2066 && c<=0x2069)) c=' ';
            di->item.text[at]=c;
        }
        di->item.text[at]=0;
    }
    if(liveMode) live_unlock(activeLive);
}
static void copy_selected_row(void) {
    if(!allow_copy) {
        label(status,S_("当前隐私设置禁止复制，可在「设置」中开启。"));
        return;
    }
    const Section *s=active_section();
    I idx=selected_record();
    if(!s || idx<0 || (U)idx>=s->used) return;
    const Record *r=&s->rows[idx];
    size_t cap=64;
    for(U c=0;c<s->cols;c++) cap+=length(s->headers[c])+length(r->values[c])+6;
    W *buf=alloc(cap*sizeof(W));
    if(!buf) return;
    for(U c=0;c<s->cols;c++) {
        if(c) append(buf,cap,S_("\t"));
        append(buf,cap,r->values[c]);
    }
    I ok=copy_local_text(app,buf);
    release(buf);
    label(hint,ok ? S_("已按隐私设置复制选中行。") : S_("无法复制到剪贴板。"));
}
static void use_evidence(I copyToClipboard) {
    if(fetching || saving || selected_page()!=AUDIT_TAB || !audit_result || !audit_result->evidence) return;
    const Section *s=&audit_result->sections[0];
    I index=selected_record();
    if(index<0 || (U)index>=s->used) return;
    const Record *row=&s->rows[index];
    U start=0;
    SendMessageW(details,EM_GETSEL,(UP)&start,0);
    const EvidenceLink *target=row->linkCount==1 ? row->links : 0;
    for(U i=0;i<row->linkCount;i++) {
        const EvidenceLink *candidate=&row->links[i];
        if(start>=candidate->start && start<=candidate->end) { target=candidate; break; }
    }
    if(!target) {
        label(hint,S_("请先点击下方需要定位的那一条证据。"));
        return;
    }
    const Section *source=&audit_result->evidence->sections[target->section];
    const Record *record=&source->rows[target->row];
    SendMessageW(details,EM_SETSEL,target->start,(IP)target->end);
    SendMessageW(details,EM_SCROLLCARET,0,0);
    if(copyToClipboard) {
        I copied=copy_evidence(app,source,record,&audit_result->finished);
        label(hint,copied ? S_("已复制所选证据的名称、状态等核查信息。") : S_("无法复制核查信息。请稍后重试。"));
    } else label(hint,locate_native_evidence(app,target->section,record));
}
static IP CALLBACK evidence_edit(H win,U msg,UP wp,IP lp,UP id,UP data) {
    (void)id; (void)data;
    /* Handle explicit copy, Ctrl+C/Ctrl+Insert and the native edit context menu. */
    if(!allow_copy && (msg==0x301 || msg==0x7b || (msg==0x102 && wp==3) ||
        (msg==WM_KEYDOWN && (wp==67 || wp==45)))) return 0;
    IP result=DefSubclassProc(win,msg,wp,lp);
    if(msg==WM_LBUTTONDBLCLK && selected_page()==AUDIT_TAB) use_evidence(0);
    return result;
}
static void file_action(I copyPath) {
    if(fetching || saving || selected_page()!=FILE_TAB || !file_result) return;
    const Section *files=&file_result->sections[FILES];
    I row=selected_record();
    if(row<0 || (U)row>=files->used) return;
    S path=files->rows[row].values[FILE_PATH];
    I done=copyPath ? copy_local_text(app,path) : select_local_file(path);
    label(hint,copyPath ? (done ? S_("已复制完整路径。") : S_("无法复制路径。")) :
        (done ? S_("已在资源管理器中选中目标。") : S_("目标可能已移动、删除或不可访问。")));
}
static void show_file_properties(void) {
    I idx=selected_page()==FILE_TAB?selected_record():-1,dir=0;
    W *local=alloc(LONG_PATH_CAP*sizeof(W));
    typedef I (CALLBACK *Properties)(H,U,S,S);
    H shell=GetModuleHandleW(S_("shell32.dll"));
    Properties props=shell?(Properties)GetProcAddress(shell,"SHObjectProperties"):0;
    if(!local || idx<0 || !file_result || (U)idx>=file_result->sections[FILES].used || !props ||
        !verify_local_item(file_result->sections[FILES].rows[idx].values[FILE_PATH],local,LONG_PATH_CAP,&dir) || dir ||
        !props(app,2,local,0)) label(status,S_("请选中可访问的本地文件，或定位后手动查看属性。"));
    else label(status,S_("已在系统属性中打开文件，离线解析签名同步显示在下方详情区。"));
    release(local);
}
static void hash_selected_file(void) {
    I index=selected_page()==FILE_TAB?selected_record():-1;
    W hex[65];
    if(index<0 || !file_result || (U)index>=file_result->sections[FILES].used)
        label(status,S_("请先在文件搜索结果中选择一个文件。"));
    else if(MessageBoxW(app,S_("将读取所选文件全部内容。大文件可能使窗口暂时无响应，继续吗？"),S_("SHA-256"),4)==6){
        S path=file_result->sections[FILES].rows[index].values[FILE_PATH];
        label(details,fingerprint(path,hex)?hex:S_("校验失败，请复核文件位置及读取权限。"));
    }
}
static void autofit_columns(void) {
    const Section *s=active_section();
    if(!s) return;
    I profile=active_profile();
    U cols=profile==NETWORK ? NET_COLUMNS-1u : s->cols;
    for(U c=0;c<cols;c++) SendMessageW(table,LVM_SETCOLUMNWIDTH,c,LVSCW_AUTOSIZE_USEHEADER);
    label(hint,S_("已自适应调整当前列表列宽。"));
}
static void add_exclude_dir(S path) {
    W norm[260];
    if(excludeCount>=MAX_EXCLUDES) { label(status,S_("排除目录已达上限（16 个）。")); return; }
    if(!normalize_local_dir(path,norm,ENDOF(norm))) { label(status,S_("请选择有效的本地目录作为排除项。")); return; }
    for(U i=0;i<excludeCount;i++)
        if(CompareStringOrdinal(excludeDirs[i],-1,norm,-1,1)==2) { label(status,S_("该目录已在排除列表中。")); return; }
    copy(excludeDirs[excludeCount++],260,norm);
    label(status,S_("已添加排除搜索目录（仅本次会话有效）。"));
}
static void table_context_menu(void) {
    if(fetching || saving) return;
    const Section *s=active_section();
    I idx=selected_record();
    I page=selected_page();
    H menu=CreatePopupMenu();
    if(!menu) return;
    AppendMenuW(menu,0,1,S_("查看完整详情"));
    if(page==FILE_TAB || page==AUDIT_TAB || active_profile()==SOFTWARE)
        AppendMenuW(menu,0,2,page==FILE_TAB ? S_("在资源管理器中定位") : S_("定位证据"));
    if(allow_copy) {
        AppendMenuW(menu,0,3,S_("复制选中行"));
        if(page==FILE_TAB) AppendMenuW(menu,0,4,S_("复制完整路径"));
    }
    if(page==FILE_TAB) {
        AppendMenuW(menu,0,5,S_("查看文件属性与数字签名…"));
        AppendMenuW(menu,0,6,S_("计算文件 SHA-256"));
        AppendMenuW(menu,0,7,S_("排除此文件所在目录"));
    }
    AppendMenuW(menu,0,8,S_("自适应列表列宽"));
    POINT pt={0};
    GetCursorPos(&pt);
    I choice=TrackPopupMenu(menu,0x182,pt.x,pt.y,0,app,0);
    DestroyMenu(menu);
    if(choice==1) show_detail();
    else if(choice==2) {
        if(page==FILE_TAB) file_action(0);
        else if(page==AUDIT_TAB) use_evidence(0);
        else if(active_profile()==SOFTWARE && s && idx>=0 && (U)idx<s->used)
            label(hint,locate_native_evidence(app,SOFTWARE,&s->rows[idx]));
    }
    else if(choice==3) copy_selected_row();
    else if(choice==4 && page==FILE_TAB) file_action(1);
    else if(choice==5 && page==FILE_TAB) show_file_properties();
    else if(choice==6 && page==FILE_TAB) hash_selected_file();
    else if(choice==7 && page==FILE_TAB && file_result && idx>=0 && (U)idx<file_result->sections[FILES].used) {
        S full=file_result->sections[FILES].rows[idx].values[FILE_PATH];
        W dir[260];
        copy(dir,ENDOF(dir),full);
        size_t n=length(dir);
        while(n>3 && dir[n-1]!='\\') n--;
        if(n>3) dir[n-1]=0; else if(n==3) dir[3]=0;
        add_exclude_dir(dir);
    }
    else if(choice==8) autofit_columns();
}
static U selected_drives(void) {
    U drives=0;
    for(U i=0;i<driveCount;i++) if(SendMessageW(driveList,LB_GETSEL,i,0)>0) drives|=1u<<driveSlots[i];
    return drives;
}
static void list_drives(void) {
    U currentDrives=selected_drives(), drives=GetLogicalDrives();
    SendMessageW(driveList,LB_RESETCONTENT,0,0);
    driveCount=0;
    for(U n=0;n<26;n++) {
        W root[4]={(W)('A'+n),':','\\',0};
        if(!(drives&(1u<<n)) || !local_disk(root)) continue;
        I index=(I)SendMessageW(driveList,LB_ADDSTRING,0,(IP)root);
        if(index<0 || index>=26) continue;
        driveSlots[index]=n;
        driveCount=(U)index+1;
        if(currentDrives&(1u<<n)) SendMessageW(driveList,LB_SETSEL,1,index);
    }
}
static void pick_search_folder(void) {
    W initial[260], chosen[260];
    GetWindowTextW(folderEdit,initial,ENDOF(initial));
    if(choose_local_folder(app,initial,chosen,ENDOF(chosen))>0) label(folderEdit,chosen);
}
static U CALLBACK file_worker(void *arg) {
    FileSearchRequest *request=arg;
    Dataset *data=search_files(request);
    release(request);
    if(!PostMessageW(app,FILE_READY,0,(IP)data)) free_dataset(data);
    return 0;
}
static void file_clicked(void) {
    if(fetching || saving) return;
    W *keywords=alloc((FILE_INPUT_LIMIT+1)*sizeof(W));
    FileSearchRequest *request=alloc(sizeof(*request));
    if(!keywords || !request) {
        release(keywords); release(request); label(status,S_("可用内存不足。")); return;
    }
    GetWindowTextW(fileEdit,keywords,FILE_INPUT_LIMIT+1);
    I valid=prepare_file_search(request,keywords);
    release(keywords);
    if(!valid) {
        release(request);
        label(status,S_("每行填一个文件名或通配符，最多 24 条，每条最多 255 个字符。"));
        return;
    }
    W input[260];
    I directory=0;
    GetWindowTextW(folderEdit,input,ENDOF(input));
    if(GetWindowTextLengthW(folderEdit)>=260 ||
        (input[0] && (!verify_local_item(input,request->directory,ENDOF(request->directory),&directory) || !directory))) {
        release(request);
        label(status,S_("请选择可访问的本机目录，或清空目录后选择盘符。"));
        return;
    }
    request->drives=selected_drives();
    if(!request->directory[0] && !request->drives) {
        release(request); label(status,S_("请点击选择至少一个本地盘符或指定目录。")); return;
    }
    request->contains=SendMessageW(matchButton,BM_GETCHECK,0,0)==1;
    I modeSel=targetCombo ? (I)SendMessageW(targetCombo,CB_GETCURSEL,0,0) : 0;
    request->targetMode=(modeSel>=0 && modeSel<=2) ? (U)modeSel : SEARCH_FILES_ONLY;
    for(U i=0;i<excludeCount && i<MAX_EXCLUDES;i++) copy(request->excludeDirs[request->excludeCount++],260,excludeDirs[i]);
    request->maxResults=MAX_FILE_ROWS;
    request->owner=app;
    request->progressMessage=FILE_PROGRESS;
    request->stop=&taskStopped;
    live_free(activeLive);
    activeLive=alloc(sizeof(*activeLive));
    if(activeLive) {
        activeLive->preview=(Section){.id=S_("file-search"),.title=S_("文件搜索"),.cols=FILE_COLUMNS,.maxRows=MAX_FILE_ROWS,
            .headers={S_("文件名称"),S_("盘符"),S_("完整路径"),S_("命中条件"),S_("大小（字节）"),S_("修改时间")}};
        request->live=activeLive;
    }
    __atomic_store_n(&taskStopped,0,__ATOMIC_RELEASE);
    activeSearchDrives=0;
    fetching=2;
    narrowed=0; sortCol=-1;
    action_buttons();
    refresh_page();
    label(status,slow_search ? S_("正在低负载搜索（结果实时刷新）…") : S_("正在标准搜索（结果实时刷新）…"));
    H thread=CreateThread(0,0,file_worker,request,0,0);
    if(thread) CloseHandle(thread);
    else {
        live_free(activeLive); activeLive=0;
        release(request); fetching=0; action_buttons(); label(status,S_("无法启动文件搜索。请重试。"));
    }
}
static void cancel_clicked(void) {
    if(!fetching || cancelled(&taskStopped)) return;
    __atomic_store_n(&taskStopped,1,__ATOMIC_RELEASE);
    action_buttons();
    label(status,S_("正在取消，等待当前系统调用结束…"));
}
static I retryGroup=-1;
static U CALLBACK worker(void *arg) {
    Dataset *data=collect_with_progress(&taskStopped,retryGroup,retryGroup<0 ? &activeProgress : 0);
    if(!PostMessageW((H)arg,READY,0,(IP)data)) free_dataset(data);
    return 0;
}
static U CALLBACK inquiry_worker(void *arg) {
    AuditRequest *request=arg;
    Dataset *result=audit(request);
    release(request);
    if(!PostMessageW(app,AUDIT_READY,0,(IP)result)) free_dataset(result);
    return 0;
}
static void inquiry_clicked(void) {
    if(fetching || saving) return;
    W *keywords=alloc((TERM_INPUT_LIMIT+1)*sizeof(W));
    AuditRequest *request=alloc(sizeof(*request));
    if(!keywords || !request) {
        release(keywords); release(request); label(status,S_("可用内存不足。")); return;
    }
    GetWindowTextW(queryEdit,keywords,TERM_INPUT_LIMIT+1);
    I scope=(I)SendMessageW(scopeCombo,CB_GETCURSEL,0,0);
    I valid=prepare_audit(request,keywords,scope>=0 ? (U)scope : FIND_ALL);
    release(keywords);
    if(!valid) { release(request); label(status,S_("请输入 1–24 个关键字，每行最多 80 个字符。")); return; }
    request->stop=&taskStopped;
    __atomic_store_n(&taskStopped,0,__ATOMIC_RELEASE);
    fetching=1;
    action_buttons();
    label(status,S_("正在专项排查，请稍候…"));
    H thread=CreateThread(0,0,inquiry_worker,request,0,0);
    if(thread) CloseHandle(thread);
    else {
        release(request); fetching=0; action_buttons(); label(status,S_("无法启动排查。请重试。"));
    }
}
static void collect_clicked(void) {
    if(fetching || saving) return;
    __atomic_store_n(&taskStopped,0,__ATOMIC_RELEASE);
    memset(&activeProgress,0,sizeof(activeProgress));
    activeProgress.owner=app;
    activeProgress.progressMessage=COLLECT_PROGRESS;
    fetching=1;
    action_buttons();
    label(status,parallel_software ? S_("正在并行读取本机信息，请稍候…") : S_("正在读取本机信息，请稍候…"));
    H thread=CreateThread(0,0,worker,app,0,0);
    if(thread) CloseHandle(thread);
    else {
        fetching=0;
        action_buttons();
        retryGroup=-1; label(status,S_("无法启动采集。请重试。"));
    }
}
static U CALLBACK export_worker(void *param) {
    SaveJob *job=param;
    job->ok=save(job->data,job->name,job->dir,job->result,ENDOF(job->result));
    if(!PostMessageW(app,SAVED,0,(IP)job)) release(job);
    return 0;
}
static void filter_hits(I reset) {
    if(!file_result) { label(status,S_("请先搜索文件。")); return; }
    if(!reset) {
        W *v=alloc((FILE_INPUT_LIMIT+1)*sizeof(W));
        FileSearchRequest *r=alloc(sizeof(*r));
        Range bounds;
        if(!v || !r || !GetWindowTextW(fileEdit,v,FILE_INPUT_LIMIT+1) || !parse_terms(v,&r->terms,FILE_NAME_CAP,&r->used) || !ranges(r,&bounds)) {
            release(v); release(r);
            label(status,S_("每行一个条件，如 *.txt、>=1024（字节）、<=2026-12-31。")); return;
        }
        r->contains=SendMessageW(matchButton,BM_GETCHECK,0,0)==1;
        savedFileFilter=*r;
        savedFileRange=bounds;
        has_file_filter=1;
        release(v); release(r);
    } else {
        has_file_filter=0;
    }
    narrowed=!reset;
    filePage=0;
    refresh_page();
    label(status,reset?S_("已显示全部留档结果。"):S_("仅筛选已留档记录，未重新扫描。Excel 仍导出全部留档。"));
}
static void apply_table_find(I clear) {
    if(clear) {
        tableFind[0]=0;
        label(findEdit,S_(""));
    } else {
        GetWindowTextW(findEdit,tableFind,ENDOF(tableFind));
    }
    filePage=0;
    refresh_page();
}
static void settings_menu(void) {
    RECT r={0};
    H menu=CreatePopupMenu();
    if(!menu) return;
    if(GetWindowRect(settingsButton,&r) &&
        AppendMenuW(menu,low_impact?8:0,19,S_("低扰动无侵略模式（后台 I/O + 单线程 + 75% 内存退让）")) &&
        AppendMenuW(menu,removable_only?8:0,20,S_("仅允许保存至移动盘（主机硬盘零落盘）")) &&
        AppendMenuW(menu,no_pe_inspect?8:0,21,S_("轻量软件采集（跳过 PE 文件头读取，防杀软扫描风暴）")) &&
        AppendMenuW(menu,slow_search?8:0,1,S_("低负载单线程文件搜索（默认 2–3 线程低优先级并发）")) &&
        AppendMenuW(menu,parallel_software?8:0,8,S_("基础采集多模块并行加速")) &&
        AppendMenuW(menu,allow_roles?8:0,2,S_("允许 PowerShell 查询服务器角色")) &&
        AppendMenuW(menu,allow_copy?8:0,3,S_("允许复制核查证据和路径")) &&
        AppendMenuW(menu,use_snapshot?8:0,6,S_("复用上次文件快照（非实时，最多128 MiB）")) &&
        AppendMenuW(menu,link_snapshot?8:0,9,S_("专项全部范围联动文件快照证据")) &&
        AppendMenuW(menu,0,12,S_("文件筛选条件示例…")) &&
        AppendMenuW(menu,0,10,S_("所选文件属性及数字签名…")) &&
        AppendMenuW(menu,0,11,S_("重新采集当前基础分组")) &&
        AppendMenuW(menu,0,13,S_("按文件搜索结果补充绿色便携软件")) &&
        AppendMenuW(menu,0,14,S_("增量刷新指定目录快照")) &&
        AppendMenuW(menu,0,15,excludeCount?S_("清空已配置的排除搜索目录"):S_("添加排除搜索目录…")) &&
        AppendMenuW(menu,0,7,S_("清空文件索引，下次重新扫描")) &&
        AppendMenuW(menu,diag_enabled?8:0,16,S_("启用本地诊断日志（默认关闭）")) &&
        AppendMenuW(menu,0,17,S_("保存本地诊断日志…")) &&
        AppendMenuW(menu,0,18,S_("自适应调整当前列表列宽")) &&
        AppendMenuW(menu,0,4,S_("运行环境自检")) &&
        AppendMenuW(menu,0,5,S_("计算选中文件的 SHA-256"))) {
        I choice=TrackPopupMenu(menu,0x182,r.right,r.bottom,0,app,0);
        if(choice==19) {
            low_impact=!low_impact;
            if(low_impact) { slow_search=1; parallel_software=0; allow_roles=0; }
            label(status,low_impact ? S_("已开启低扰动无侵略模式（后台 I/O、单线程、禁用 PowerShell）。") : S_("已关闭低扰动无侵略模式。"));
            choice=0;
        }
        if(choice==20) {
            removable_only=!removable_only;
            label(status,removable_only ? S_("已开启移动盘独占落盘（仅允许写入 U 盘等可移动磁盘）。") : S_("已关闭移动盘落盘限制。"));
            choice=0;
        }
        if(choice==21) {
            no_pe_inspect=!no_pe_inspect;
            label(status,no_pe_inspect ? S_("已开启轻量软件采集（跳过打开 EXE 读取 PE 头，避免触发杀软扫描）。") : S_("已恢复标准软件 PE 版本与签名核验。"));
            choice=0;
        }
        if(choice==12) {
            MessageBoxW(app,S_("在文件名框每行写一个条件，再点「筛选结果」。\r\n*.txt\r\n>=1024\r\n<=1048576\r\n>=2026-01-01\r\n<=2026-12-31\r\n数字为字节，日期为修改日，均含边界。多个名字任选其一，范围须同时满足。仅筛选已留档记录。"),S_("筛选示例"),MB_OK);
            choice=0;
        }
        if(choice==11) {
            I id=active_profile();
            if(current && selected_page()<AUDIT_TAB && id>=0 && id<SECTIONS && current->sections[id].title) {
                retryGroup=id;
                collect_clicked();
            } else label(status,S_("请先采集并选择需要刷新的基础分组。"));
            choice=0;
        }
        if(choice==13) {
            if(!current || !file_result) label(status,S_("请先完成基础采集与文件搜索（例如搜索 *.exe），再执行绿色软件关联。"));
            else {
                U added=correlate_portable_software(current,file_result);
                W msg[120];
                copy(msg,ENDOF(msg),S_("按文件搜索结果补充绿色便携软件线索 "));
                number(msg,ENDOF(msg),added,0);
                append(msg,ENDOF(msg),S_(" 项。"));
                label(status,msg);
                if(selected_page()==SOFTWARE) refresh_page();
            }
            choice=0;
        }
        if(choice==14) {
            W chosen[260];
            if(!snapshot_ready()) label(status,S_("当前未建立可复用的文件快照。"));
            else if(choose_local_folder(app,S_(""),chosen,ENDOF(chosen))>0) {
                I ok=snapshot_refresh_dir(chosen,0);
                label(status,ok ? S_("已增量更新该目录的内存快照索引。") : S_("目录不在当前快照范围内或更新受限。"));
            }
            choice=0;
        }
        if(choice==15) {
            if(excludeCount) {
                excludeCount=0;
                label(status,S_("已清空全部排除搜索目录。"));
            } else {
                W chosen[260];
                if(choose_local_folder(app,S_(""),chosen,ENDOF(chosen))>0) add_exclude_dir(chosen);
            }
            choice=0;
        }
        if(choice==16) {
            diag_enabled=!diag_enabled;
            if(diag_enabled) diag_log(S_("app"),S_("已启用本地诊断日志"));
            label(status,diag_enabled ? S_("已启用本地诊断日志（仅记录内存事件，可随时保存）。") : S_("已关闭本地诊断日志。"));
            choice=0;
        }
        if(choice==17) {
            W d[260], out[330];
            GetWindowTextW(dirEdit,d,ENDOF(d));
            I ok=save_diag_log(d,out,ENDOF(out));
            MessageBoxW(app,out,ok ? S_("诊断日志已保存") : S_("保存诊断日志"),ok ? MB_OK : MB_ICONERROR);
            choice=0;
        }
        if(choice==18) { autofit_columns(); choice=0; }
        if(choice==9) {
            link_snapshot=!link_snapshot;
            label(status,link_snapshot?S_("专项全部范围将联动文件快照路径证据并写入明细。"):S_("已关闭专项文件快照联动。"));
            choice=0;
        }
        if(choice==10) { show_file_properties(); choice=0; }
        if(choice==4){
            W d[260],msg[750];GetWindowTextW(dirEdit,d,260);
            selfcheck(d,msg,750);MessageBoxW(app,msg,S_("运行环境自检"),MB_OK);choice=0;
        }
        if(choice==5){ hash_selected_file(); choice=0; }
        if(choice==6 || choice==7) {
            if(choice==6) use_snapshot=!use_snapshot;
            clear_snapshot();
            label(status,use_snapshot?S_("索引已清空，下次扫描后相同范围将复用快照。"):S_("索引已清空，文件搜索将实时扫描。"));
            choice=0;
        }
        if(choice==8) parallel_software=!parallel_software;
        if(choice==1) slow_search=!slow_search;
        if(choice==2) allow_roles=!allow_roles;
        if(choice==3) allow_copy=!allow_copy;
        if(choice) {
            ShowWindow(copyEvidenceButton,allow_copy && (selected_page()==FILE_TAB || selected_page()==AUDIT_TAB)?SW_SHOW:0);
            if(allow_copy) refresh_page();
            label(status,S_("设置仅本次有效，已有结果保留原采集状态。"));
        }
    }
    DestroyMenu(menu);
}
static void retained(const Dataset *previous) {
    if(!previous) { label(status,S_("本次已取消，尚无可用结果。")); return; }
    W stamp[48],msg[96];
    format_moment(stamp,ENDOF(stamp),&previous->finished);
    copy(msg,ENDOF(msg),S_("已取消，保留上次结果 · "));
    append(msg,ENDOF(msg),stamp);
    label(status,msg);
}
static void save_clicked(void) {
    Dataset *report=active_report();
    if(!report || fetching || saving) return;
    I actual=GetWindowTextLengthW(dirEdit);
    if(actual>=260) {
        label(status,S_("保存目录太长。请选择较短的本地目录。"));
        return;
    }
    SaveJob *job=alloc(sizeof(*job));
    if(!job) { label(status,S_("可用内存不足。")); return; }
    job->data=report;
    GetWindowTextW(nameEdit,job->name,ENDOF(job->name));
    GetWindowTextW(dirEdit,job->dir,ENDOF(job->dir));
    saving=1;
    EnableWindow(settingsButton,0);
    EnableWindow(command,0);
    EnableWindow(saveButton,0);
    label(status,S_("正在保存本机采集结果…"));
    H thread=CreateThread(0,0,export_worker,job,0,0);
    if(thread) CloseHandle(thread);
    else {
        release(job);
        saving=0;
        EnableWindow(settingsButton,1);
        EnableWindow(command,1);
        EnableWindow(saveButton,1);
        label(status,S_("无法启动保存。请重试。"));
    }
}
static I controls(void) {
    H library=GetModuleHandleW(S_("user32.dll"));
    typedef U (CALLBACK *WindowDpi)(H);
    WindowDpi dpiForWindow=library ? (WindowDpi)GetProcAddress(library,"GetDpiForWindow") : 0;
    U detected=dpiForWindow ? dpiForWindow(app) : 0;
    if(detected) dpi=detected;
    ui_font();
    command=child(S_("BUTTON"),S_("开始采集"),0,WS_TABSTOP|BS_DEFPUSHBUTTON,COLLECT_CMD);
    saveButton=child(S_("BUTTON"),S_("保存 Excel"),0,WS_TABSTOP|BS_PUSHBUTTON,SAVE_CMD);
    importList=child(S_("BUTTON"),S_("导入任务清单"),0,WS_TABSTOP,IMPORT_LIST);
    settingsButton=child(S_("BUTTON"),S_("设置 ▾"),0,WS_TABSTOP,SETTINGS_CMD);
    versionText=child(S_("STATIC"),S_("V2.5.2"),0,0,0);
    if(!importList || !settingsButton || !versionText) return 0;
    cancelButton=child(S_("BUTTON"),S_("取消任务"),0,WS_TABSTOP,CANCEL_CMD);
    status=child(S_("STATIC"),S_("离线只读采集"),0,0,0);
    nameText=child(S_("STATIC"),S_("计算机名称"),0,0,0);
    nameEdit=child(S_("EDIT"),S_(""),WS_EX_CLIENTEDGE,WS_TABSTOP|ES_AUTOHSCROLL,COMPUTER_NAME);
    nameHint=child(S_("STATIC"),S_("用于报告命名，报告未加密"),0,0,0);
    tab=child(S_("SysTabControl32"),S_(""),0,WS_TABSTOP,TABS);
    queryText=child(S_("STATIC"),S_("排查关键字（每行一条）"),0,0,0);
    queryEdit=child(S_("EDIT"),S_(""),WS_EX_CLIENTEDGE,WS_TABSTOP|ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN|WS_VSCROLL,QUERY);
    scopeText=child(S_("STATIC"),S_("排查范围"),0,0,0);
    scopeCombo=child(S_("COMBOBOX"),S_(""),0,WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,SCOPE);
    systemText=child(S_("STATIC"),S_("基础采集分组"),0,0,0);
    systemCombo=child(S_("COMBOBOX"),S_(""),0,WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,SYSTEM_SCOPE);
    portText=child(S_("STATIC"),S_("指定端口"),0,0,0);
    portEdit=child(S_("EDIT"),S_(""),WS_EX_CLIENTEDGE,WS_TABSTOP|ES_NUMBER|ES_AUTOHSCROLL,PORT_INPUT);
    portButton=child(S_("BUTTON"),S_("查询端口"),0,WS_TABSTOP,PORT_QUERY);
    findLabel=child(S_("STATIC"),S_("列表查找 (Ctrl+F)"),0,0,0);
    findEdit=child(S_("EDIT"),S_(""),WS_EX_CLIENTEDGE,WS_TABSTOP|ES_AUTOHSCROLL,FIND_EDIT);
    findNextBtn=child(S_("BUTTON"),S_("查找"),0,WS_TABSTOP,FIND_NEXT);
    findClearBtn=child(S_("BUTTON"),S_("清空"),0,WS_TABSTOP,FIND_CLEAR);
    table=child(S_("SysListView32"),S_(""),WS_EX_CLIENTEDGE,LVS_REPORT|LVS_OWNERDATA|LVS_SINGLESEL|LVS_SHOWSELALWAYS|WS_TABSTOP,TABLE);
    hint=child(S_("STATIC"),S_("点击「开始采集」读取本机信息。"),0,0,0);
    details=child(S_("EDIT"),S_("选择一行查看完整字段。"),WS_EX_CLIENTEDGE,WS_TABSTOP|ES_READONLY|ES_MULTILINE|ES_AUTOVSCROLL|ES_NOHIDESEL|WS_VSCROLL,DETAILS_CTL);
    evidenceButton=child(S_("BUTTON"),S_("定位证据"),0,WS_TABSTOP,EVIDENCE_CMD);
    copyEvidenceButton=child(S_("BUTTON"),S_("复制核查信息"),0,WS_TABSTOP,COPY_EVIDENCE);
    onlyHits=child(S_("BUTTON"),S_("筛选结果"),0,WS_TABSTOP,FILTER_HITS);
    resetHits=child(S_("BUTTON"),S_("显示全部"),0,WS_TABSTOP,RESET_HITS);
    if(!onlyHits || !resetHits || !findLabel || !findEdit || !findNextBtn || !findClearBtn) return 0;
    fileLabel=child(S_("STATIC"),S_("文件名/文件夹名（每行一条，支持 * 和 ?）"),0,0,0);
    fileEdit=child(S_("EDIT"),S_(""),WS_EX_CLIENTEDGE,WS_TABSTOP|ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN|WS_VSCROLL,FILE_QUERY);
    driveLabel=child(S_("STATIC"),S_("本机盘符（点击可多选）"),0,0,0);
    driveList=child(S_("LISTBOX"),S_(""),WS_EX_CLIENTEDGE,WS_TABSTOP|LBS_MULTIPLESEL|LBS_NOINTEGRALHEIGHT|WS_VSCROLL,DRIVE_LIST);
    folderLabel=child(S_("STATIC"),S_("指定目录（优先）"),0,0,0);
    folderEdit=child(S_("EDIT"),S_(""),WS_EX_CLIENTEDGE,WS_TABSTOP|ES_AUTOHSCROLL,SEARCH_FOLDER);
    folderButton=child(S_("BUTTON"),S_("选目录…"),0,WS_TABSTOP,PICK_FOLDER);
    targetCombo=child(S_("COMBOBOX"),S_(""),0,WS_TABSTOP|CBS_DROPDOWNLIST,TARGET_COMBO);
    matchButton=child(S_("BUTTON"),S_("包含匹配"),0,WS_TABSTOP|BS_AUTOCHECKBOX,MATCH_CONTAINS);
    prevButton=child(S_("BUTTON"),S_("上一页"),0,WS_TABSTOP,PREV_FILES);
    nextButton=child(S_("BUTTON"),S_("下一页"),0,WS_TABSTOP,NEXT_FILES);
    dirText=child(S_("STATIC"),S_("保存目录"),0,0,0);
    dirEdit=child(S_("EDIT"),S_(""),WS_EX_CLIENTEDGE,WS_TABSTOP|ES_AUTOHSCROLL,DIR);
    pickButton=child(S_("BUTTON"),S_("选择目录…"),0,WS_TABSTOP,CHOOSE_DIR);
    verifyNotice=child(S_("STATIC"),VERIFY_NOTICE,0,SS_CENTER,0);
    copyrightText=child(S_("STATIC"),COPYRIGHT_TEXT,0,0,0);
    if(!command||!saveButton||!status||!nameText||!nameEdit||!nameHint||!tab||!queryText||!queryEdit||!scopeText||!scopeCombo||!systemText||!systemCombo||!portText||!portEdit||!portButton||!pickButton||!verifyNotice||!table||!hint||!details||!evidenceButton||!copyEvidenceButton||!dirText||!dirEdit||!copyrightText) return 0;
    if(!cancelButton||!fileLabel||!fileEdit||!driveLabel||!driveList||!folderLabel||!folderEdit||!folderButton||!targetCombo||!matchButton||!prevButton||!nextButton) return 0;
    ShowWindow(cancelButton,0);
    if(!SetWindowSubclass(details,evidence_edit,1,0)) return 0;
    SendMessageW(nameEdit,EM_SETLIMITTEXT,MAX_NAME,0);
    SendMessageW(queryEdit,EM_SETLIMITTEXT,TERM_INPUT_LIMIT,0);
    SendMessageW(fileEdit,EM_SETLIMITTEXT,FILE_INPUT_LIMIT,0);
    SendMessageW(findEdit,EM_SETLIMITTEXT,ENDOF(tableFind)-1,0);
    for(U i=0;i<ENDOF(target_labels);i++)
        SendMessageW(targetCombo,CB_ADDSTRING,0,(IP)target_labels[i]);
    SendMessageW(targetCombo,CB_SETCURSEL,0,0);
    I server=windows_server();
    for(U i=0;i<FIND_AREAS-(server?0u:1u);i++)
        if(SendMessageW(scopeCombo,CB_ADDSTRING,0,(IP)audit_areas[i])<0) return 0;
    SendMessageW(scopeCombo,CB_SETCURSEL,FIND_ALL,0);
    for(U i=0;i<ENDOF(system_labels)-(server?0u:1u);i++)
        if(SendMessageW(systemCombo,CB_ADDSTRING,0,(IP)system_labels[i])<0) return 0;
    SendMessageW(systemCombo,CB_SETCURSEL,0,0);
    SendMessageW(portEdit,EM_SETLIMITTEXT,5,0);
    W computer[64]={0};
    U computerLength=ENDOF(computer);
    if(GetComputerNameW(computer,&computerLength)) label(nameEdit,computer);
    W directory[260];
    initial_dir(directory,ENDOF(directory));
    W reports[260];
    if(shared_path(reports,260,S_("Reports")) && normalize_local_dir(reports,directory,ENDOF(directory))) {}
    else initial_dir(directory,ENDOF(directory));
    label(dirEdit,directory);
    EnableWindow(saveButton,0);
    SendMessageW(table,LVM_SETEXTENDEDLISTVIEWSTYLE,0,LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES|LVS_EX_INFOTIP|LVS_EX_DOUBLEBUFFER);
    for(U i=0;i<TAB_COUNT;i++) {
        TCITEMW item={0};
        item.mask=TCIF_TEXT;
        item.text=(W*)tabs[i];
        if(SendMessageW(tab,TCM_INSERTITEMW,i,(IP)&item)<0) return 0;
    }
    return 1;
}
static void pick_directory(void) {
    W initial[260], chosen[260];
    GetWindowTextW(dirEdit,initial,ENDOF(initial));
    I result=choose_local_folder(app,initial,chosen,ENDOF(chosen));
    if(result>0) label(dirEdit,chosen);
    else if(result<0) label(status,S_("无法打开目录窗口或确认路径。可在保存目录中填写本地路径。"));
}
static void run_port_query(void) {
    if(fetching || saving) return;
    W input[16]={0};
    GetWindowTextW(portEdit,input,ENDOF(input));
    if(!input[0]) { viewedPort=0; refresh_page(); return; }
    U port=0;
    if(GetWindowTextLengthW(portEdit)>=16 || !parse_port(input,&port)) {
        label(status,S_("请输入 1–65535 的端口号。"));
        return;
    }
    if(!current) {
        pendingPort=port;
        collect_clicked();
        return;
    }
    query_port(&current->sections[PORTS],port);
    if(current->sections[PORTS].note[0]) current->partial=1;
    viewedPort=port;
    label(status,S_("已查询指定端口的本机状态。"));
    refresh_page();
}
static void show_completed(const Dataset *data) {
    W msg[220], time[40], until[40];
    format_moment(time,ENDOF(time),&data->finished);
    format_duration(until,ENDOF(until),data->durationMs);
    copy(msg,ENDOF(msg),data->audit==REPORT_FILES ?
        (data->cancelled ? S_("搜索已取消，已保留找到的记录 · ") : data->partial ? S_("搜索完成，部分范围受限 · ") : S_("搜索完成 · ")) :
        data->audit==REPORT_AUDIT ? (data->partial ? S_("专项排查部分完成 · ") : S_("专项排查完成 · ")) : (data->partial ? S_("采集部分完成 · ") : S_("采集完成 · ")));
    append(msg,ENDOF(msg),time);
    append(msg,ENDOF(msg),S_(" · 耗时 "));
    append(msg,ENDOF(msg),until);
    if(!data->audit) {
        U groups=0,notes=0,empty=0;
        for(U i=0;i<SECTIONS;i++) {
            const Section *s=&data->sections[i];
            if(!s->title) continue;
            groups++;
            if(s->note[0]) notes++;
            else if(!s->used) empty++;
        }
        append(msg,ENDOF(msg),S_(" · 数据组 ")); number(msg,ENDOF(msg),groups,0);
        append(msg,ENDOF(msg),S_(" · 有提示 ")); number(msg,ENDOF(msg),notes,0);
        append(msg,ENDOF(msg),S_(" · 无记录 ")); number(msg,ENDOF(msg),empty,0);
    }
    label(status,msg);
}
static I handle_shortcut(const MSG *ev) {
    if(ev->message!=WM_KEYDOWN) return 0;
    I ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
    if(ev->wParam==VK_ESCAPE) {
        if(fetching) { cancel_clicked(); return 1; }
        if(tableFind[0]) { apply_table_find(1); return 1; }
        return 0;
    }
    if(ev->wParam==VK_F5 && !fetching && !saving) {
        I page=selected_page();
        if(page==AUDIT_TAB) inquiry_clicked();
        else if(page==FILE_TAB) file_clicked();
        else if(current) {
            I id=active_profile();
            if(id>=0 && id<SECTIONS && current->sections[id].title) { retryGroup=id; collect_clicked(); }
        } else collect_clicked();
        return 1;
    }
    if(ev->wParam==VK_RETURN && GetFocus()==findEdit) { apply_table_find(0); return 1; }
    if(ev->wParam==VK_F3) { apply_table_find(0); return 1; }
    if(ctrl && ev->wParam=='F') { SetFocus(findEdit); SendMessageW(findEdit,EM_SETSEL,0,(IP)-1); return 1; }
    if(ctrl && ev->wParam=='A') {
        H f=GetFocus();
        if(f==nameEdit || f==queryEdit || f==fileEdit || f==folderEdit || f==dirEdit || f==findEdit || f==details) {
            SendMessageW(f,EM_SETSEL,0,(IP)-1); return 1;
        }
    }
    if(ctrl && ev->wParam=='C' && GetFocus()==table) { copy_selected_row(); return 1; }
    return 0;
}
static IP CALLBACK window(H win,U msg,UP wp,IP lp) {
    switch(msg) {
        case WM_CREATE:
            app=win;
            return controls() ? 0 : -1;
        case WM_SIZE:
            layout_controls((I)(lp&65535),(I)((lp>>16)&65535));
            return 0;
        case WM_DPICHANGED: {
            U updated=(U)wp&65535u;
            const RECT *bounds=(const RECT*)lp;
            if(updated) dpi=updated;
            ui_font();
            if(bounds) MoveWindow(win,bounds->left,bounds->top,bounds->right-bounds->left,bounds->bottom-bounds->top,1);
            RECT area;
            if(GetClientRect(win,&area)) layout_controls(area.right,area.bottom);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            MINMAXINFO *min=(MINMAXINFO*)lp;
            min->minTrack.x=px(780);
            min->minTrack.y=px(500);
            H monitor=MonitorFromWindow(win,2);
            MONITOR_INFO info={.size=sizeof(info)};
            if(monitor && GetMonitorInfoW(monitor,&info)) {
                I width=info.work.right-info.work.left,height=info.work.bottom-info.work.top;
                if(width>0 && width<min->minTrack.x) min->minTrack.x=width;
                if(height>0 && height<min->minTrack.y) min->minTrack.y=height;
            }
            return 0;
        }
        case WM_COMMAND:
            if((wp&65535)==IMPORT_LIST && !fetching && !saving) {
                I files=selected_page()==FILE_TAB;
                U cap=files?FILE_INPUT_LIMIT+1:TERM_INPUT_LIMIT+1;
                W *v=alloc(cap*sizeof(W));
                if(v && read_list(files,v,cap)){
                    label(files?fileEdit:queryEdit,v);
                    label(status,files?S_("已导入 files.txt，请核对再搜索"):S_("已导入 check.txt，请核对再排查"));
                } else label(status,S_("请检查工具包根目录的 UTF-8 清单、内容和长度。"));
                release(v);return 0;
            }
            if((wp&65535)==SETTINGS_CMD) {
                if(!fetching && !saving) settings_menu();
                return 0;
            }
            if((wp&65535)==COPY_EVIDENCE && !allow_copy) return 0;
            if((wp&65535)==COLLECT_CMD) {
                I page=selected_page();
                if(page==AUDIT_TAB) inquiry_clicked();
                else if(page==FILE_TAB) file_clicked();
                else collect_clicked();
                return 0;
            }
            if((wp&65535)==CANCEL_CMD) { cancel_clicked(); return 0; }
            if((wp&65535)==PICK_FOLDER && !fetching && !saving) { pick_search_folder(); return 0; }
            if((wp&65535)==FIND_NEXT) { apply_table_find(0); return 0; }
            if((wp&65535)==FIND_CLEAR) { apply_table_find(1); return 0; }
            if(!fetching && !saving && selected_page()==FILE_TAB && ((wp&65535)==FILTER_HITS || (wp&65535)==RESET_HITS)) {
                filter_hits((wp&65535)==RESET_HITS);return 0;
            }
            if(!fetching && selected_page()==FILE_TAB && file_result) {
                if((wp&65535)==PREV_FILES && filePage) { filePage--; refresh_page(); return 0; }
                if((wp&65535)==NEXT_FILES && (filePage+1)*FILE_PAGE_SIZE<visible_total()) {
                    filePage++; refresh_page(); return 0;
                }
            }
            if((wp&65535)==SAVE_CMD) { save_clicked(); return 0; }
            if((wp&65535)==CHOOSE_DIR && !saving) { pick_directory(); return 0; }
            if((wp&65535)==PORT_QUERY) { run_port_query(); return 0; }
            if((wp&65535)==EVIDENCE_CMD || (wp&65535)==COPY_EVIDENCE) {
                if(selected_page()==FILE_TAB) file_action((wp&65535)==COPY_EVIDENCE);
                else use_evidence((wp&65535)==COPY_EVIDENCE);
                return 0;
            }
            if((wp&65535)==SYSTEM_SCOPE && ((wp>>16)&65535)==CBN_SELCHANGE) { sortCol=-1; refresh_page(); return 0; }
            break;
        case WM_NOTIFY: {
            const NMHDR *n=(const NMHDR*)lp;
            if(n && n->id==TABS && (I)n->code==TCN_SELCHANGE) {
                sortCol=-1;
                if(selected_page()==FILE_TAB) list_drives();
                refresh_page();
            }
            if(n && n->id==TABLE && (I)n->code==LVN_GETDISPINFOW) {
                handle_dispinfo((NMLVDISPINFOW*)lp);
                return 0;
            }
            if(n && n->id==TABLE && (I)n->code==LVN_COLUMNCLICK && !fetching) {
                I col=((const NMITEM*)lp)->sub;
                if(sortCol==col) sortAsc=!sortAsc;
                else { sortCol=col; sortAsc=1; }
                filePage=0;
                refresh_page();
                return 0;
            }
            if(n && n->id==TABLE && (I)n->code==LVN_ITEMCHANGED) show_detail();
            if(n && n->id==TABLE && (I)n->code==NM_DBLCLK && ((const NMITEM*)lp)->item>=0 &&
               selected_page()==FILE_TAB) file_action(0);
            if(n && n->id==TABLE && (I)n->code==NM_RCLICK) { table_context_menu(); return 0; }
            break;
        }
        case COLLECT_PROGRESS: {
            __atomic_store_n(&activeProgress.notifyPending,0,__ATOMIC_RELEASE);
            if(fetching==1 && !cancelled(&taskStopped)) {
                W msg[120];
                copy(msg,ENDOF(msg),S_("正在采集本机信息 · 已完成 "));
                number(msg,ENDOF(msg),__atomic_load_n(&activeProgress.doneCount,__ATOMIC_RELAXED),0);
                append(msg,ENDOF(msg),S_("/"));
                number(msg,ENDOF(msg),activeProgress.totalCount?activeProgress.totalCount:10u,0);
                append(msg,ENDOF(msg),S_(" 模块…"));
                label(status,msg);
            }
            return 0;
        }
        case READY: {
            Dataset *next=(Dataset*)lp;
            fetching=0;
            I id=retryGroup;
            retryGroup=-1;
            if(id>=0) {
                Section *s=next?&next->sections[id]:0;
                if(!cancelled(&taskStopped) && current && s && s->title && !s->note[0]) {
                    if(id==PORTS) viewedPort=0;
                    free_section(&current->sections[id]);
                    current->sections[id]=*s;
                    memset(s,0,sizeof(*s));
                    format_moment(current->refreshed[id],48,&next->finished);
                    current->partial=0;
                    for(U k=0;k<SECTIONS;k++) if(current->sections[k].note[0])current->partial=1;
                    refresh_page();
                    W msg[160]; copy(msg,160,S_("仅更新当前组，其他组保留原时间 · "));
                    append(msg,160,current->refreshed[id]);label(status,msg);
                } else label(status,S_("重试未完整完成，已保留原数据。请检查权限或重新采集。"));
                free_dataset(next);
            } else if(cancelled(&taskStopped)) {
                free_dataset(next);
                retained(current);
            } else if(next) {
                free_dataset(current);
                current=next;
                viewedPort=pendingPort;
                if(pendingPort) {
                    query_port(&current->sections[PORTS],pendingPort);
                    if(current->sections[PORTS].note[0]) current->partial=1;
                }
                show_completed(next);
                refresh_page();
            } else label(status,S_("采集未完成。可用内存不足。"));
            pendingPort=0;
            action_buttons();
            if(closePending) DestroyWindow(win);
            return 0;
        }
        case AUDIT_READY: {
            Dataset *result=(Dataset*)lp;
            fetching=0;
            if(cancelled(&taskStopped)) {
                free_dataset(result);
                retained(audit_result);
            } else if(result) {
                free_dataset(audit_result);
                audit_result=result;
                show_completed(result);
                refresh_page();
            } else label(status,S_("专项排查未完成。可用内存不足。"));
            action_buttons();
            if(closePending) DestroyWindow(win);
            return 0;
        }
        case FILE_READY: {
            Dataset *result=(Dataset*)lp;
            fetching=0;
            live_free(activeLive);
            activeLive=0;
            if(result) {
                free_dataset(file_result);
                file_result=result; narrowed=0; has_file_filter=0;
                filePage=0; sortCol=-1;
                show_completed(result);
                refresh_page();
            } else label(status,S_("无法完成文件搜索，已保留上一次结果。"));
            action_buttons();
            if(closePending) DestroyWindow(win);
            return 0;
        }
        case FILE_PROGRESS:
            if(activeLive) __atomic_store_n(&activeLive->notifyPending,0,__ATOMIC_RELEASE);
            if(fetching==2 && !cancelled(&taskStopped)) {
                if(lp!=2) {
                    U letter=(U)wp;
                    if(letter>='a' && letter<='z') letter-=32;
                    if(letter>='A' && letter<='Z') {
                        U bit=1u<<(letter-'A');
                        if(lp) activeSearchDrives|=bit;
                        else activeSearchDrives&=~bit;
                    }
                }
                W message[180];
                copy(message,ENDOF(message),S_("正在实时搜索"));
                if(activeSearchDrives) {
                    append(message,ENDOF(message),S_(" · "));
                    for(U i=0;i<26;i++) if(activeSearchDrives&(1u<<i)) {
                        append_char(message,ENDOF(message),(W)('A'+i));
                        append(message,ENDOF(message),S_(": "));
                    }
                }
                if(activeLive) {
                    Q sc=__atomic_load_n(&activeLive->scanned,__ATOMIC_RELAXED);
                    Q ht=__atomic_load_n(&activeLive->hits,__ATOMIC_RELAXED);
                    Q dn=__atomic_load_n(&activeLive->denied,__ATOMIC_RELAXED);
                    append(message,ENDOF(message),S_("· 已查 ")); number(message,ENDOF(message),sc,0);
                    append(message,ENDOF(message),S_(" · 命中 ")); number(message,ENDOF(message),ht,0);
                    if(dn) { append(message,ENDOF(message),S_(" · 受限 ")); number(message,ENDOF(message),dn,0); }
                    if(selected_page()==FILE_TAB) {
                        live_lock(activeLive);
                        U liveCount=activeLive->preview.used;
                        live_unlock(activeLive);
                        SendMessageW(table,LVM_SETITEMCOUNT,(UP)liveCount,LVSICF_NOINVALIDATEALL|LVSICF_NOSCROLL);
                    }
                }
                label(status,message);
            }
            return 0;
        case SAVED: {
            SaveJob *job=(SaveJob*)lp;
            saving=0;
            action_buttons();
            if(job->ok) show_completed(job->data);
            else label(status,S_("保存未完成。"));
            MessageBoxW(app,job->result,job->ok ? S_("结果已保存") : S_("保存未完成"),job->ok ? MB_OK : MB_ICONERROR);
            release(job);
            return 0;
        }
        case WM_CLOSE:
            if(saving) { label(status,S_("正在写入结果，完成后可关闭窗口。")); return 0; }
            if(fetching) { closePending=1; cancel_clicked(); return 0; }
            DestroyWindow(win);
            return 0;
        case WM_DESTROY:
            clear_snapshot();
            live_free(activeLive); activeLive=0;
            release(viewOrder); viewOrder=0; viewCap=viewCount=0;
            free_dataset(current);
            free_dataset(audit_result);
            free_dataset(file_result);
            if(ownedFont) DeleteObject(ownedFont);
            current=0;
            audit_result=0;
            file_result=0;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(win,msg,wp,lp);
}
__attribute__((no_stack_protector)) void start(void) {
    security_start();
    parallel_software=use_snapshot=link_snapshot=narrowed=has_file_filter=0;
    viewOrder=0; viewCap=viewCount=filePage=excludeCount=0;
    sortCol=-1; sortAsc=1; tableFind[0]=0; activeLive=0;
    heap=GetProcessHeap();
    ICC controlsSpec={sizeof(controlsSpec),ICC_LISTVIEW_CLASSES|ICC_TAB_CLASSES};
    if(!heap || !InitCommonControlsEx(&controlsSpec)) ExitProcess(1);
    H instance=GetModuleHandleW(0);
    WNDCLASSEXW wc={0};
    wc.cbSize=sizeof(wc);
    wc.proc=window;
    wc.instance=instance;
    wc.icon=LoadImageW(instance,(S)(UP)APP_ICON,1,GetSystemMetrics(11),GetSystemMetrics(12),0x8000u);
    wc.smallIcon=LoadImageW(instance,(S)(UP)APP_ICON,1,GetSystemMetrics(49),GetSystemMetrics(50),0x8000u);
    wc.cursor=LoadCursorW(0,(S)(UP)IDC_ARROW);
    wc.background=(H)(UP)(1+COLOR_WINDOW);
    wc.className=S_("NativeOfflineCollectorV1");
    if(!RegisterClassExW(&wc)) ExitProcess(1);
    W title[96]={0};
    copy(title,ENDOF(title),S_("电脑基础信息核查软件 V"));
    {
        U dots=0,len=length(title);
        for(S v=COLLECTOR_VERSION;*v && len+1<ENDOF(title);v++) {
            if(*v=='.' && ++dots==3) break;
            title[len++]=*v;
        }
        title[len]=0;
    }
    H win=CreateWindowExW(0,wc.className,title,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
        CW_USEDEFAULT,CW_USEDEFAULT,1080,740,0,0,instance,0);
    if(!win) {
        MessageBoxW(0,S_("无法创建采集窗口。"),APP_NAME,MB_ICONERROR);
        ExitProcess(1);
    }
    ShowWindow(win,SW_SHOW);
    UpdateWindow(win);
    MSG event;
    I rc;
    while((rc=GetMessageW(&event,0,0,0))>0) {
        if(!handle_shortcut(&event) && !IsDialogMessageW(win,&event)) {
            TranslateMessage(&event);
            DispatchMessageW(&event);
        }
    }
    ExitProcess(rc<0 ? 1u : (U)event.wParam);
}
