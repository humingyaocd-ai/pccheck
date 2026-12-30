#include "model.h"

S const audit_areas[FIND_AREAS]={
    S_("全部范围"),S_("已安装软件"),S_("运行进程"),S_("Windows 服务"),
    S_("设备驱动"),S_("Windows 功能"),S_("PATH"),S_("服务器角色和功能")
};
static const U evidence_sections[FIND_AREAS]={
    [FIND_SOFTWARE]=SOFTWARE,[FIND_PROCESSES]=PROCESSES,[FIND_SERVICES]=SERVICES,
    [FIND_DRIVERS]=DRIVERS,[FIND_FEATURES]=FEATURES,[FIND_PATH]=PATHS,[FIND_ROLES]=ROLES
};
static W lower(W value) { return value>='A' && value<='Z' ? (W)(value+32) : value; }
static I equal(S a,S b) {
    while(*a && lower(*a)==lower(*b)) { a++; b++; }
    return lower(*a)==lower(*b);
}
static I contains(S text,S keyword) {
    for(;*text;text++) {
        S left=text,right=keyword;
        while(*left && *right && lower(*left)==lower(*right)) { left++; right++; }
        if(!*right) return 1;
    }
    return 0;
}
static I whitespace(W c) { return c==' ' || c=='\t' || c==0x3000; }
I prepare_audit(AuditRequest *r,S text,U area) {
    if(area>=FIND_AREAS) return 0;
    r->area=area;
    return parse_terms(text,&r->terms,MAX_NAME+1,&r->used);
}
I parse_terms(S text,void *terms,U width,U *used) {
    *used=0;
    while(*text) {
        while(*text=='\n' || *text=='\r' || whitespace(*text)) text++;
        S end=text;
        while(*end && *end!='\r' && *end!='\n') end++;
        S trimmed=end;
        while(trimmed>text && whitespace(trimmed[-1])) trimmed--;
        size_t len=(size_t)(trimmed-text);
        if(len) {
            if(len>=width) return 0;
            I repeated=0;
            for(U i=0;i<*used;i++){
                S prev=(S)((B*)terms+i*width*sizeof(W));
                if(length(prev)==len && CompareStringOrdinal(prev,(I)len,text,(I)len,1)==2) repeated=1;
            }
            if(repeated){text=end;continue;}
            if(*used>=MAX_TERMS) return 0;
            W *term=(W*)((B*)terms+(*used)*width*sizeof(W));
            memcpy(term,text,len*sizeof(W));
            term[len]=0;
            (*used)++;
        }
        text=end;
    }
    return *used!=0;
}

I read_process_start(U pid,Q *stamp) {
    if(!pid) return -1;
    H process=OpenProcess(0x101000,0,pid);
    if(!process) return GetLastError()==87u ? 0 : -1;
    U state=WaitForSingleObject(process,0);
    FILETIME creation,exit,kernel,user;
    I result=state==0 ? 0 : -1;
    if(state==258u && GetProcessTimes(process,&creation,&exit,&kernel,&user)) {
        *stamp=((Q)creation.high<<32)|creation.low;
        result=1;
    }
    CloseHandle(process);
    return result;
}
I visit_processes(ProcessVisitor visitor,void *context) {
    H snap=CreateToolhelp32Snapshot(2u,0);
    if(snap==BAD_HANDLE) return -1;
    PROCESS_ENTRY entry={0};
    entry.size=sizeof(entry);
    I more=Process32FirstW(snap,&entry);
    while(more && visitor(context,&entry)) more=Process32NextW(snap,&entry);
    I complete=!more && GetLastError()==18u;
    CloseHandle(snap);
    return complete;
}
typedef struct { Section *items; const U *stop; } ProcessList;
static I process_evidence(void *context,const PROCESS_ENTRY *entry) {
    ProcessList *view=context;
    if(cancelled(view->stop)) return 0;
    Section *items=view->items;
    W pid[40]={0};
    append(pid,ENDOF(pid),S_("PID "));
    number(pid,ENDOF(pid),entry->pid,0);
    U index=items->used;
    add(items,(const S[]){entry->executable,pid});
    if(items->used==index) return 0;
    Record *row=&items->rows[index];
    row->processId=entry->pid;
    Q started=0;
    if(read_process_start(entry->pid,&started)>0) row->processStart=started;
    return 1;
}
void native_processes(Section *items,const U *stop) {
    items->cols=2;
    items->title=S_("运行进程");
    items->headers[0]=S_("进程名称");
    items->headers[1]=S_("进程 ID");
    ProcessList view={items,stop};
    I result=visit_processes(process_evidence,&view);
    if(result<0) note(items,S_("当前进程清单读取失败"));
    else if(!result && !items->note[0]) note(items,S_("进程清单未完整读取"));
}
static void detail(W *dest,size_t size,S field,S value) {
    if(!value || !*value) return;
    if(*dest) append(dest,size,S_("；"));
    append(dest,size,field);
    append(dest,size,value);
}
static I digits_only(S query) {
    if(!*query) return 0;
    for(;*query;query++) if(*query<'0' || *query>'9') return 0;
    return 1;
}

enum { FOUND, INACTIVE, PENDING, RESIDUE, CONFIGURED, RESULTS };
enum { FEATURE_LIMIT=2, EVIDENCE_LIMIT=4, FILE_EVIDENCE_LIMIT=12, DETAIL_CAP=12000 };
typedef struct {
    U tally[RESULTS], shown, skipped;
    I partial;
    S note;
} CategoryResult;
typedef struct {
    CategoryResult categories[FIND_AREAS];
    W details[DETAIL_CAP];
    EvidenceLink links[(FIND_AREAS-1)*EVIDENCE_LIMIT+FILE_EVIDENCE_LIMIT];
    U linkCount;
    Q cached; U cachedRows; I cacheMissing; W cacheTime[48];
} InquirySummary;

static I read_match(const Record *row,U area,S query,U *kind,S *name,S *value,W *evidence,size_t size) {
    W *const *v=row->values;
    evidence[0]=0;
    *kind=FOUND;
    *name=v[0];
    *value=evidence;
    switch(area) {
        case FIND_SOFTWARE:
            if(!contains(v[SW_NAME],query) && !contains(v[SW_VENDOR],query)) return 0;
            if(equal(v[SW_STATUS],SOFTWARE_RESIDUE)) *kind=RESIDUE;
            else if(!equal(v[SW_STATUS],SOFTWARE_CONFIRMED)) *kind=PENDING;
            detail(evidence,size,S_(""),v[SW_STATUS]);
            detail(evidence,size,S_("登记版本 "),v[SW_VERSION]);
            detail(evidence,size,S_(""),v[SW_EVIDENCE]);
            detail(evidence,size,S_("位置 "),v[SW_PATH]);
            return 1;
        case FIND_PROCESSES:
            if(digits_only(query)) {
                if(length(v[1])<5 || !equal(v[1]+4,query)) return 0;
            } else if(!contains(v[0],query) && !contains(v[1],query)) return 0;
            *value=v[1];
            return 1;
        case FIND_SERVICES:
            if(!contains(v[0],query) && !contains(v[1],query)) return 0;
            if(equal(v[2],S_("已停止")) || equal(v[2],S_("已暂停"))) *kind=INACTIVE;
            else if(!equal(v[2],S_("正在运行"))) *kind=PENDING;
            detail(evidence,size,S_("显示名称 "),v[1]);
            detail(evidence,size,S_("状态 "),v[2]);
            return 1;
        case FIND_DRIVERS:
            if(!contains(v[0],query) && !contains(v[1],query) && !contains(v[4],query)) return 0;
            detail(evidence,size,S_("厂商 "),v[1]);
            detail(evidence,size,S_("版本 "),v[2]);
            detail(evidence,size,S_("INF "),v[4]);
            return 1;
        case FIND_FEATURES:
        case FIND_ROLES:
            if(!contains(v[0],query) && !contains(v[1],query)) return 0;
            if(equal(v[2],S_("已禁用")) || equal(v[2],S_("系统报告不存在")) ||
               equal(v[2],S_("未安装")) || equal(v[2],S_("有效负载已移除"))) *kind=INACTIVE;
            else if(!equal(v[2],S_("已启用")) && !equal(v[2],S_("已安装"))) *kind=PENDING;
            detail(evidence,size,S_("显示名称 "),v[1]);
            detail(evidence,size,S_("状态 "),v[2]);
            return 1;
        case FIND_PATH:
            if(equal(v[1],S_("读取结果")) || !contains(v[2],query)) return 0;
            *kind=CONFIGURED;
            *value=v[2];
            return 1;
        default:
            return 0;
    }
}

static void examine(InquirySummary *summary,const Section *source,U area,S query,const U *stop) {
    CategoryResult *category=&summary->categories[area];
    if(!source || source->used>=MAX_ROWS || source->note[0]) {
        category->partial=1;
        if(!category->note)
            category->note=source && source->note[0] ? source->note : S_("对应数据源未完整返回");
    }
    if(!source) return;
    for(U i=0;i<source->used && !cancelled(stop);i++) {
        W evidence[840];
        S name,value;
        U kind;
        if(!read_match(&source->rows[i],area,query,&kind,&name,&value,evidence,ENDOF(evidence))) continue;
        category->tally[kind]++;
        if((area==FIND_FEATURES && kind==INACTIVE && category->tally[INACTIVE]>FEATURE_LIMIT) ||
            category->shown>=EVIDENCE_LIMIT) {
            category->skipped++;
            continue;
        }
        if(!category->shown++) {
            if(summary->details[0]) append(summary->details,DETAIL_CAP,S_("\r\n\r\n"));
            append(summary->details,DETAIL_CAP,audit_areas[area]);
        }
        U before=(U)length(summary->details);
        if(before+4>=DETAIL_CAP) continue;
        append(summary->details,DETAIL_CAP,S_("\r\n  "));
        append(summary->details,DETAIL_CAP,name);
        if(value[0]) {
            append(summary->details,DETAIL_CAP,S_("  |  "));
            append(summary->details,DETAIL_CAP,value);
        }
        summary->links[summary->linkCount++]=(EvidenceLink){
            before+2,(U)length(summary->details),evidence_sections[area],i
        };
    }
}
static void count_text(W *text,size_t size,S label,U count) {
    if(!count) return;
    if(text[0]) append(text,size,S_("；"));
    append(text,size,label);
    append_char(text,size,' ');
    number(text,size,count,0);
    append(text,size,S_(" 项"));
}
static void finish_category(InquirySummary *summary,U area) {
    CategoryResult *r=&summary->categories[area];
    if(r->skipped) {
        append(summary->details,DETAIL_CAP,S_("\r\n  另有 "));
        number(summary->details,DETAIL_CAP,r->skipped,0);
        append(summary->details,DETAIL_CAP,S_(" 项，已计入摘要"));
    }
    if(r->partial) {
        append(summary->details,DETAIL_CAP,summary->details[0] ? S_("\r\n") : S_(""));
        append(summary->details,DETAIL_CAP,audit_areas[area]);
        append(summary->details,DETAIL_CAP,S_("  |  "));
        append(summary->details,DETAIL_CAP,r->note);
    }
}
static void result_row(Section *output,InquirySummary *summary,S term) {
    const CategoryResult *software=&summary->categories[FIND_SOFTWARE];
    const CategoryResult *process=&summary->categories[FIND_PROCESSES];
    const CategoryResult *services=&summary->categories[FIND_SERVICES];
    const CategoryResult *drivers=&summary->categories[FIND_DRIVERS];
    const CategoryResult *features=&summary->categories[FIND_FEATURES];
    const CategoryResult *path=&summary->categories[FIND_PATH];
    const CategoryResult *roles=&summary->categories[FIND_ROLES];
    W text[740]={0};
    count_text(text,ENDOF(text),S_("软件有文件依据"),software->tally[FOUND]);
    count_text(text,ENDOF(text),S_("运行进程"),process->tally[FOUND]);
    count_text(text,ENDOF(text),S_("服务运行中"),services->tally[FOUND]);
    count_text(text,ENDOF(text),S_("Windows 功能已启用"),features->tally[FOUND]);
    count_text(text,ENDOF(text),S_("驱动登记匹配"),drivers->tally[FOUND]);
    count_text(text,ENDOF(text),S_("服务器角色或功能已安装"),roles->tally[FOUND]);
    I found=text[0]!=0;
    count_text(text,ENDOF(text),S_("软件疑似残留"),software->tally[RESIDUE]);
    count_text(text,ENDOF(text),S_("软件登记待核实"),software->tally[PENDING]);
    count_text(text,ENDOF(text),S_("服务未运行"),services->tally[INACTIVE]);
    count_text(text,ENDOF(text),S_("Windows 功能未启用"),features->tally[INACTIVE]);
    count_text(text,ENDOF(text),S_("服务器角色或功能未安装"),roles->tally[INACTIVE]);
    count_text(text,ENDOF(text),S_("状态待核实"),features->tally[PENDING]+services->tally[PENDING]+roles->tally[PENDING]);
    count_text(text,ENDOF(text),S_("PATH 线索"),path->tally[CONFIGURED]);
    U partial=0;
    for(U i=1;i<FIND_AREAS;i++) partial+=(U)summary->categories[i].partial;
    if(partial) {
        if(text[0]) append(text,ENDOF(text),S_("；"));
        append(text,ENDOF(text),S_("来源待核实："));
        I first=1;
        for(U i=1;i<FIND_AREAS;i++) {
            if(!summary->categories[i].partial) continue;
            if(!first) append(text,ENDOF(text),S_("、"));
            append(text,ENDOF(text),audit_areas[i]);
            first=0;
        }
    }
    if(summary->cacheTime[0] || summary->cacheMissing) {
        if(text[0]) append(text,ENDOF(text),S_("；"));
        if(summary->cacheMissing) { partial++; append(text,ENDOF(text),S_("文件快照未核查")); }
        else {
            append(text,ENDOF(text),S_("历史快照 "));append(text,ENDOF(text),summary->cacheTime);
            append(text,ENDOF(text),S_(" 文件名命中 "));number(text,ENDOF(text),summary->cached,0);
        }
    }
    S outcome=found ? S_("有发现") :
        summary->cached ? S_("历史快照有文件线索") : software->tally[RESIDUE] ? S_("疑似卸载残留") :
        software->tally[PENDING] || services->tally[PENDING] || features->tally[PENDING] || roles->tally[PENDING] || partial ? S_("待核实") :
        features->tally[INACTIVE] && !services->tally[INACTIVE] && !path->tally[CONFIGURED] && !roles->tally[INACTIVE] ? S_("匹配功能未启用") :
        roles->tally[INACTIVE] ? S_("有未安装角色或功能") :
        services->tally[INACTIVE] || features->tally[INACTIVE] ? S_("有未启用或未运行项") :
        path->tally[CONFIGURED] ? S_("有路径线索") : S_("本次未发现");
    if(!text[0]) copy(text,ENDOF(text),S_("所选范围内未匹配到该关键字"));
    U index=output->used;
    add_detail(output,(const S[]){term,outcome,text},summary->details);
    if(index==output->used || !output->rows[index].detail || !summary->linkCount) return;
    Record *row=&output->rows[index];
    size_t bytes=summary->linkCount*sizeof(*row->links);
    row->links=alloc(bytes);
    if(!row->links) {
        if(!output->note[0]) note(output,S_("部分证据定位信息未保存"));
        return;
    }
    memcpy(row->links,summary->links,bytes);
    row->linkCount=summary->linkCount;
}

Dataset *audit(const AuditRequest *r) {
    Dataset *result=alloc(sizeof(*result));
    if(!result) return 0;
    result->audit=REPORT_AUDIT;
    result->auditArea=r->area;
    Q ticks=begin_snapshot(result);
    U hostname=ENDOF(result->computer);
    if(!GetComputerNameW(result->computer,&hostname)) copy(result->computer,ENDOF(result->computer),S_("Computer"));
    Section *output=&result->sections[0];
    output->id=S_("audit"); output->title=S_("专项排查"); output->cols=3;
    output->headers[0]=S_("关键字"); output->headers[1]=S_("结论"); output->headers[2]=S_("摘要");
    I targeted=r->area!=FIND_ALL;
    Dataset *base=targeted ? alloc(sizeof(*base)) : collect_until(r->stop);
    result->evidence=base;
    if(base && !cancelled(r->stop)) {
        if(r->area==FIND_PROCESSES) native_processes(&base->sections[PROCESSES],r->stop);
        else if(r->area!=FIND_ALL) collect_audit_scope(base,r->area,r->stop);
    }
    if(link_snapshot && r->area==FIND_ALL) {
        result->searchTerms=alloc(400*sizeof(W));
        if(result->searchTerms) {
            describe_scope(result->searchTerms,400);
            if(!result->searchTerms[0])copy(result->searchTerms,400,S_("未建立可用快照"));
        } else note(output,S_("缺少历史快照范围记录"));
    }
    InquirySummary *summary=alloc(sizeof(*summary));
    if(!summary) note(output,S_("可用内存不足"));
    else {
        I includeRoles=r->area==FIND_ROLES || windows_server();
        for(U key=0;key<r->used && !cancelled(r->stop);key++) {
            memset(summary,0,sizeof(*summary));
            for(U area=1;area<FIND_AREAS;area++) {
                if(r->area!=FIND_ALL && r->area!=area) continue;
                const Section *source=base ? &base->sections[evidence_sections[area]] : 0;
                if(area==FIND_ROLES && !includeRoles) continue;
                examine(summary,source,area,r->terms[key],r->stop);
                if(summary->categories[area].partial) result->partial=1;
                finish_category(summary,area);
            }
            U index=output->used;
            if(link_snapshot && r->area==FIND_ALL) {
                Q hits=0; W stamp[48];
                Section *fileSec=base ? &base->sections[FILES] : 0;
                if(fileSec && !fileSec->cols) {
                    fileSec->id=S_("file-search"); fileSec->title=S_("文件快照证据");
                    fileSec->cols=FILE_COLUMNS; fileSec->maxRows=MAX_FILE_ROWS;
                    fileSec->headers[0]=S_("文件名称"); fileSec->headers[1]=S_("盘符");
                    fileSec->headers[2]=S_("完整路径"); fileSec->headers[3]=S_("命中条件");
                    fileSec->headers[4]=S_("大小（字节）"); fileSec->headers[5]=S_("修改时间");
                }
                U startRow=fileSec ? fileSec->used : 0;
                if(snapshot_collect_matches(r->terms[key],r->stop,fileSec,200,&hits,stamp)) {
                    U addedRows=fileSec ? (fileSec->used-startRow) : 0;
                    append(summary->details,DETAIL_CAP,summary->details[0]?S_("\r\n\r\n"):S_(""));
                    append(summary->details,DETAIL_CAP,S_("历史文件快照（非实时） "));
                    append(summary->details,DETAIL_CAP,stamp);
                    if(result->searchTerms) {
                        append(summary->details,DETAIL_CAP,S_(" · "));
                        append(summary->details,DETAIL_CAP,result->searchTerms);
                    }
                    append(summary->details,DETAIL_CAP,S_(" · 文件名匹配 "));
                    number(summary->details,DETAIL_CAP,hits,0);
                    append(summary->details,DETAIL_CAP,S_(" 项"));
                    U shownFiles=0;
                    for(U fi=0;fi<addedRows && shownFiles<FILE_EVIDENCE_LIMIT && summary->linkCount<ENDOF(summary->links);fi++) {
                        const Record *fr=&fileSec->rows[startRow+fi];
                        U before=(U)length(summary->details);
                        if(before+8>=DETAIL_CAP) break;
                        append(summary->details,DETAIL_CAP,S_("\r\n  "));
                        append(summary->details,DETAIL_CAP,fr->values[FILE_NAME]);
                        append(summary->details,DETAIL_CAP,S_("  |  "));
                        append(summary->details,DETAIL_CAP,fr->values[FILE_PATH]);
                        summary->links[summary->linkCount++]=(EvidenceLink){
                            before+2,(U)length(summary->details),FILES,startRow+fi
                        };
                        shownFiles++;
                    }
                    if(hits>shownFiles) {
                        append(summary->details,DETAIL_CAP,S_("\r\n  另有 "));
                        number(summary->details,DETAIL_CAP,hits-shownFiles,0);
                        append(summary->details,DETAIL_CAP,S_(" 项文件线索，可在 Excel 命中明细中查看"));
                    }
                    summary->cached=hits; summary->cachedRows=addedRows; copy(summary->cacheTime,48,stamp);
                } else { summary->cacheMissing=1; result->partial=1; if(!output->note[0]) note(output,S_("快照不可用，未核查文件名")); }
            }
            result_row(output,summary,r->terms[key]);
            if(output->used>index) {
                for(U area=1;area<FIND_AREAS;area++)
                    for(U kind=0;kind<RESULTS;kind++) result->hitCount+=summary->categories[area].tally[kind];
                result->hitCount+=summary->cachedRows;
            }
        }
        release(summary);
    }
    result->cancelled=cancelled(r->stop);
    if(output->note[0] || result->cancelled) result->partial=1;
    finish_snapshot(result,ticks);
    return result;
}

I next_audit_hit(const Dataset *data,AuditCursor *cursor,AuditHit *hit) {
    static S const stateLabels[]={S_("有发现"),S_("未启用或未运行"),S_("待核实"),S_("疑似卸载残留"),S_("路径线索")};
    if(!data->evidence) return 0;
    const Section *terms=&data->sections[0];
    while(cursor->keyword<terms->used) {
        if(!cursor->area) cursor->area=1;
        hit->query=terms->rows[cursor->keyword].values[0];
        for(;cursor->area<FIND_AREAS;cursor->area++,cursor->row=0) {
            U area=cursor->area;
            if(data->auditArea!=FIND_ALL && area!=data->auditArea) continue;
            const Section *source=&data->evidence->sections[evidence_sections[area]];
            for(;cursor->row<source->used;cursor->row++) {
                U kind=0;
                const Record *record=&source->rows[cursor->row];
                if(!read_match(record,area,hit->query,&kind,&hit->name,&hit->value,hit->buffer,ENDOF(hit->buffer))) continue;
                cursor->row++;
                hit->area=audit_areas[area];
                hit->state=area==FIND_SOFTWARE ? record->values[SW_STATUS] :
                    (area==FIND_SERVICES || area==FIND_FEATURES || area==FIND_ROLES) ? record->values[2] : stateLabels[kind];
                if(area==FIND_PATH) hit->value=record->values[2];
                return 1;
            }
        }
        if(cursor->area==FIND_AREAS && data->auditArea==FIND_ALL) {
            const Section *fileSec=&data->evidence->sections[FILES];
            for(;cursor->row<fileSec->used;cursor->row++) {
                const Record *record=&fileSec->rows[cursor->row];
                if(CompareStringOrdinal(record->values[FILE_MATCHES],-1,hit->query,-1,1)!=2) continue;
                cursor->row++;
                hit->area=S_("文件快照（非实时）");
                hit->name=record->values[FILE_NAME];
                hit->state=record->values[FILE_SIZE];
                hit->value=record->values[FILE_PATH];
                return 1;
            }
        }
        cursor->keyword++;
        cursor->area=cursor->row=0;
    }
    return 0;
}
