// Linux harness for the same cache and matcher used by the Windows application.
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <time.h>
#include "../filefind.c"
void *alloc(size_t n){return calloc(1,n);}
void release(void *p){free(p);}
I cancelled(const U *flag){return flag && *flag;}
void format_moment(W *out,size_t n,const Moment *stamp){out[0]=0;}
size_t length(S p){size_t n=0;while(p[n])n++;return n;}
I CompareStringOrdinal(S a,I n,S b,I m,I ignore){return *a==*b?2:1;}
int main(void){
    W path[]=L"D:\\demo\\000000.dat", stamp[48];
    FIND_DATA data={0};Q hits;
    const size_t n=ENDOF(path)-1;
    use_snapshot=1;
    clock_t a=clock();
    for(U i=0;i<1000000;i++){
        U value=i;for(int j=0;j<6;j++){path[13-j]='0'+value%10;value/=10;}
        remember(slots,&data,path,n,8);
    }
    assert(!slots->failed);ready=1;
    clock_t b=clock();
    assert(snapshot_count(S_("123456.dat"),0,&hits,stamp)&&hits==1);
    clock_t c=clock();
    assert(snapshot_count(S_("*999.dat"),0,&hits,stamp)&&hits==1000);
    clock_t d=clock();
    U stopped=1;assert(!snapshot_count(S_("*"),&stopped,&hits,stamp));
    printf("1M metadata rows, %u blocks, CPU seconds: build %.4f, substring %.4f, glob %.4f\n",blocks,(double)(b-a)/CLOCKS_PER_SEC,(double)(c-b)/CLOCKS_PER_SEC,(double)(d-c)/CLOCKS_PER_SEC);
    clear_snapshot();assert(!blocks&&!ready&&!slots->head);
    blocks=MAX_BLOCKS;remember(slots,&data,path,n,8);assert(slots->failed&&!slots->head);
    clear_snapshot();puts("PASS counts, cancellation, clear, budget fallback");
}
