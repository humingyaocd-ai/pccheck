#include "model.h"

static Q file_ticks(const FILETIME *time) {
    return ((Q)time->high<<32)|time->low;
}
static void local_moment(Moment *time,const STIME *utc) {
    STIME local={0};
    FILETIME utcValue={0}, localValue={0};
    typedef I (CALLBACK *LocalTimeFn)(const void*,const STIME*,STIME*);
    H kernel=GetModuleHandleW(S_("kernel32.dll"));
    LocalTimeFn modern=kernel ? (LocalTimeFn)GetProcAddress(kernel,"SystemTimeToTzSpecificLocalTimeEx") : 0;
    I converted=modern ? modern(0,utc,&local) : SystemTimeToTzSpecificLocalTime(0,utc,&local);
    if(converted &&
       SystemTimeToFileTime(utc,&utcValue) && SystemTimeToFileTime(&local,&localValue)) {
        int64_t delta=(int64_t)file_ticks(&localValue)-(int64_t)file_ticks(&utcValue);
        time->local=local;
        time->offsetMinutes=(I)(delta/INT64_C(600000000));
    } else {
        time->local=*utc;
        time->offsetMinutes=0;
    }
}
void current_moment(Moment *time) {
    STIME utc={0};
    GetSystemTime(&utc);
    local_moment(time,&utc);
}
void format_file_time(W *out,size_t cap,const FILETIME *stamp) {
    STIME utc={0};
    Moment time={0};
    if(!(stamp->low || stamp->high) || !FileTimeToSystemTime(stamp,&utc)) copy(out,cap,S_("未读取"));
    else {
        local_moment(&time,&utc);
        format_moment(out,cap,&time);
    }
}
Q begin_snapshot(Dataset *data) {
    Q ticks=GetTickCount64();
    current_moment(&data->started);
    return ticks;
}
void finish_snapshot(Dataset *data,Q ticks) {
    current_moment(&data->finished);
    data->durationMs=GetTickCount64()-ticks;
}
static void date_fields(W *out,size_t cap,const STIME *t,I compact) {
    out[0]=0;
    number(out,cap,t->year,4);
    if(!compact) append_char(out,cap,'-');
    number(out,cap,t->month,2);
    if(!compact) append_char(out,cap,'-');
    number(out,cap,t->day,2);
    append_char(out,cap,compact?'_':' ');
    number(out,cap,t->hour,2);
    if(!compact) append_char(out,cap,':');
    number(out,cap,t->minute,2);
    if(!compact) append_char(out,cap,':');
    number(out,cap,t->second,2);
}
void format_moment(W *out,size_t cap,const Moment *time) {
    date_fields(out,cap,&time->local,0);
    append_char(out,cap,' ');
    I minutes=time->offsetMinutes;
    append_char(out,cap,minutes>=0?'+':'-');
    U magnitude=(U)(minutes<0?-minutes:minutes);
    number(out,cap,magnitude/60,2);
    append_char(out,cap,':');
    number(out,cap,magnitude%60,2);
}
void format_filename_time(W *out,size_t cap,const Moment *time) {
    date_fields(out,cap,&time->local,1);
}
void format_duration(W *out,size_t cap,Q ms) {
    out[0]=0;
    number(out,cap,ms/1000,0);
    append_char(out,cap,'.');
    number(out,cap,ms%1000,3);
    append(out,cap,S_(" 秒"));
}
