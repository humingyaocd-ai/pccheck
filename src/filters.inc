// Applied to retained rows only. Names are ORed, constraints are ANDed.
typedef struct { Q low,high; U from,to; } Range;
static I unsigned_value(S s,Q *out) {
    Q n=0;
    if(!s || !*s) return 0;
    for(;*s;s++) {
        U d=(U)(*s-'0');
        if(d>9 || n>(UINT64_MAX-d)/10) return 0;
        n=n*10+d;
    }
    *out=n;
    return 1;
}
static U day_value(S s) {
    U n=0;
    for(U i=0;i<10;i++) {
        if(i==4 || i==7) { if(s[i]!='-') return 0; }
        else { if(s[i]<'0'||s[i]>'9') return 0; n=n*10+s[i]-'0'; }
    }
    static const U days[]={0,31,28,31,30,31,30,31,31,30,31,30,31};
    U y=n/10000,m=n/100%100,d=n%100;
    if(!y || !m || m>12 || !d || d>days[m]+(m==2 && !(y%4) && (y%100 || !(y%400)))) return 0;
    return n;
}
static I ranges(FileSearchRequest *r,Range *v) {
    *v=(Range){0,UINT64_MAX,0,99991231};
    U out=0;
    for(U i=0;i<r->used;i++) {
        S s=r->terms[i];
        if((*s=='>' || *s=='<') && s[1]=='=') {
            I lower=*s=='>';
            s+=2;
            if(length(s)==10 && s[4]=='-') {
                U n=day_value(s); if(!n)return 0;
                if(lower && n>v->from)v->from=n;
                if(!lower && n<v->to)v->to=n;
            } else {
                Q n;if(!unsigned_value(s,&n))return 0;
                if(lower && n>v->low)v->low=n;
                if(!lower && n<v->high)v->high=n;
            }
        } else {
            for(S t=s;*t;t++) if(*t=='>'||*t=='<')return 0;
            if(out!=i) copy(r->terms[out],FILE_NAME_CAP,s);
            out++;
        }
    }
    r->used=out;
    return v->low<=v->high && v->from<=v->to;
}
static I in_range(const Range *v,W *const *fields) {
    Q size;
    if((v->low || v->high!=UINT64_MAX) && (!unsigned_value(fields[FILE_SIZE],&size) || size<v->low || size>v->high)) return 0;
    if(v->from || v->to!=99991231) {
        U date=day_value(fields[FILE_MODIFIED]);
        if(!date || date<v->from || date>v->to)return 0;
    }
    return 1;
}
