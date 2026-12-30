#define _GNU_SOURCE
#include <elf.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <ucontext.h>
#include <unistd.h>

#define CHECK(c) do { if(!(c)) { fprintf(stderr,"x86 loader: %s\n",#c); exit(1); } } while(0)

static __attribute__((noreturn)) void compat_enter(void *sp,uintptr_t ip) {
    __asm__ volatile("mov $0x2b,%%eax; mov %%ax,%%ds; mov %%ax,%%es; mov %0,%%rsp; pushq $0x23; pushq %1; lretq"
                     ::"r"(sp),"r"(ip):"rax","memory");
    __builtin_unreachable();
}
static void report_signal(int sig,siginfo_t *info,void *opaque) {
    ucontext_t *ctx=opaque;
    dprintf(2,"x86 guest signal %d at %p, IP=%lx SP=%lx CS=%lx\n",sig,info->si_addr,
        (long)ctx->uc_mcontext.gregs[REG_RIP],(long)ctx->uc_mcontext.gregs[REG_RSP],
        (long)ctx->uc_mcontext.gregs[REG_CSGSFS]);
    _exit(128+sig);
}
int main(int argc,char **argv) {
    CHECK(argc==4);
    struct sigaction signals={0};
    signals.sa_sigaction=report_signal;
    signals.sa_flags=SA_SIGINFO;
    CHECK(sigaction(SIGSEGV,&signals,NULL)==0 && sigaction(SIGILL,&signals,NULL)==0);
    int fd=open(argv[1],O_RDONLY);
    struct stat stat;
    CHECK(fd>=0 && fstat(fd,&stat)==0 && stat.st_size>=sizeof(Elf32_Ehdr));
    unsigned char *raw=mmap(NULL,stat.st_size,PROT_READ,MAP_PRIVATE,fd,0);
    CHECK(raw!=MAP_FAILED);
    const Elf32_Ehdr *e=(const Elf32_Ehdr*)raw;
    CHECK(!memcmp(e->e_ident,ELFMAG,SELFMAG) && e->e_ident[EI_CLASS]==ELFCLASS32 && e->e_machine==EM_386);
    const Elf32_Phdr *ph=(const Elf32_Phdr*)(raw+e->e_phoff);
    CHECK(e->e_phoff+(size_t)e->e_phnum*sizeof(*ph)<=(size_t)stat.st_size);
    size_t begin=UINT32_MAX,end=0;
    for(unsigned i=0;i<e->e_phnum;i++) {
        if(ph[i].p_type!=PT_LOAD) continue;
        if(ph[i].p_vaddr<begin) begin=ph[i].p_vaddr;
        if((size_t)ph[i].p_vaddr+ph[i].p_memsz>end) end=(size_t)ph[i].p_vaddr+ph[i].p_memsz;
    }
    begin&=~4095u;
    end=(end+4095)&~4095u;
    CHECK(begin==0x20000000 && end>begin && end-begin<16*1024*1024 && e->e_entry>=begin && e->e_entry<end);
    void *guest=mmap((void*)begin,end-begin,PROT_READ|PROT_WRITE|PROT_EXEC,
        MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    CHECK(guest==(void*)begin);
    for(unsigned i=0;i<e->e_phnum;i++) {
        if(ph[i].p_type!=PT_LOAD) continue;
        CHECK((size_t)ph[i].p_offset+ph[i].p_filesz<=(size_t)stat.st_size && ph[i].p_filesz<=ph[i].p_memsz);
        memcpy((void*)(uintptr_t)ph[i].p_vaddr,raw+ph[i].p_offset,ph[i].p_filesz);
    }
    char *stack=mmap(NULL,1024*1024,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);
    CHECK(stack!=MAP_FAILED);
    char *top=stack+1024*1024;
    uint32_t args[4]={3,0,0,0};
    for(unsigned i=1;i<=3;i++) {
        size_t length=strlen(argv[i])+1;
        top-=length;
        memcpy(top,argv[i],length);
        args[i]=(uint32_t)(uintptr_t)top;
    }
    top=(char*)((uintptr_t)top&~15u)-sizeof(args);
    memcpy(top,args,sizeof(args));
    compat_enter(top,e->e_entry);
}
