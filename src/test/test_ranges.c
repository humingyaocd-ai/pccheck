#include <assert.h>
#include <stdio.h>
#include "../model.h"
#include "../filters.inc"
size_t length(S s){size_t n=0;while(s[n])n++;return n;}
void copy(W *d,size_t n,S s){while(n>1&&*s){*d++=*s++;n--;} *d=0;}
int main(void) {
    Q n;Range v;
    assert(unsigned_value(S_("18446744073709551615"),&n)&&n==UINT64_MAX);
    assert(!unsigned_value(S_("18446744073709551616"),&n));
    assert(!day_value(S_("2025-02-29"))&&day_value(S_("2024-02-29"))==20240229);
    FileSearchRequest r={.used=5,.terms={L">=10",L"*.txt",L"<=11",L">=2026-01-01",L"<=2026-12-31"}};
    assert(ranges(&r,&v)&&r.used==1&&r.terms[0][0]=='*');
    W *fields[FILE_COLUMNS]={[FILE_SIZE]=(W*)S_("10"),[FILE_MODIFIED]=(W*)S_("2026-12-31 12:05:10")};
    assert(in_range(&v,fields));fields[FILE_SIZE]=(W*)S_("12");assert(!in_range(&v,fields));
    fields[FILE_SIZE]=(W*)S_("11");fields[FILE_MODIFIED]=(W*)S_("未读取");assert(!in_range(&v,fields));
    fields[FILE_MODIFIED]=(W*)S_("2025-12-31");assert(!in_range(&v,fields));
    r.used=2;copy(r.terms[0],20,S_(">=2025-02-29"));assert(!ranges(&r,&v));
    copy(r.terms[0],20,S_(">=20"));copy(r.terms[1],20,S_("<=19"));assert(!ranges(&r,&v));
    puts("PASS range bounds, calendar, missing dates, uint64 overflow, inverted constraints");
}
