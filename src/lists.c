#include "model.h"
static I equal_list(S a,S b) {return CompareStringOrdinal(a,-1,b,-1,1)==2;}

I diag_enabled;
enum { DIAG_LINES=256, DIAG_LINE_CAP=160 };
static volatile B diagLock;
static W diagRing[DIAG_LINES][DIAG_LINE_CAP];
static U diagHead, diagCount;

void diag_clear(void) {
    while(__atomic_test_and_set(&diagLock,__ATOMIC_ACQUIRE)) __asm__ volatile("pause");
    diagHead=diagCount=0;
    __atomic_clear(&diagLock,__ATOMIC_RELEASE);
}
static I is_unsafe_display_char(W c) {
    return c<32 || (c>=0x7f && c<=0x9f) || c==0x200e || c==0x200f ||
           (c>=0x202a && c<=0x202e) || (c>=0x2066 && c<=0x2069) || c==0xfffe || c==0xffff;
}
static void append_sanitized(W *dst,size_t cap,S src) {
    if(!src) return;
    size_t at=length(dst);
    for(;*src && at+1<cap;src++) dst[at++]=is_unsafe_display_char(*src) ? ' ' : *src;
    dst[at]=0;
}
void diag_log(S tag,S message) {
    if(!diag_enabled || !message) return;
    Moment now={0};
    current_moment(&now);
    W stamp[40];
    format_moment(stamp,ENDOF(stamp),&now);
    while(__atomic_test_and_set(&diagLock,__ATOMIC_ACQUIRE)) __asm__ volatile("pause");
    W *slot=diagRing[diagHead];
    copy(slot,DIAG_LINE_CAP,stamp);
    append(slot,DIAG_LINE_CAP,S_(" ["));
    append_sanitized(slot,DIAG_LINE_CAP,tag?tag:S_("app"));
    append(slot,DIAG_LINE_CAP,S_("] "));
    append_sanitized(slot,DIAG_LINE_CAP,message);
    diagHead=(diagHead+1)%DIAG_LINES;
    if(diagCount<DIAG_LINES) diagCount++;
    __atomic_clear(&diagLock,__ATOMIC_RELEASE);
}
size_t diag_copy(W *out,size_t cap) {
    if(!out || !cap) return 0;
    out[0]=0;
    while(__atomic_test_and_set(&diagLock,__ATOMIC_ACQUIRE)) __asm__ volatile("pause");
    U start=diagCount<DIAG_LINES ? 0 : diagHead;
    for(U i=0;i<diagCount;i++) {
        if(i) append(out,cap,S_("\r\n"));
        append(out,cap,diagRing[(start+i)%DIAG_LINES]);
    }
    __atomic_clear(&diagLock,__ATOMIC_RELEASE);
    return length(out);
}

/* Fixed UTF-8 lists only, no shell evaluation. */
I shared_path(W *dst,U cap,S item) {
    W dir[260]; initial_dir(dir,260);
    U n=(U)length(dir);
    if(n>3) {
        U p=n;
        while(p && dir[p-1]!='\\') p--;
        if(equal_list(dir+p,S_("Windows")) || equal_list(dir+p,S_("ServerCore")))
            dir[p==3?3:p-1]=0;
    }
    if(!normalize_local_dir(dir,dst,cap) || length(dst)+length(item)+2>cap) return 0;
    if(dst[length(dst)-1]!='\\') append_char(dst,cap,'\\');
    append(dst,cap,item);
    return 1;
}
static I read_utf8_list_file(S filename,W *out,U cap) {
    W path[260],verified[260]; I folder=0;
    if(!shared_path(path,260,filename) ||
       !verify_local_item(path,verified,260,&folder) || folder) return 0;
    H f=CreateFileW(verified,0x80000000u,1,0,3,0x00200000u,0);
    if(f==BAD_HANDLE) return 0;
    B *buf=alloc(65537); W *text=alloc(65538*sizeof(W));
    U size=0;I ok=buf && text && GetFileType(f)==1 && ReadFile(f,buf,65537,&size,0) && size && size<=65536;
    CloseHandle(f);
    I n=ok?MultiByteToWideChar(65001,8,(const char*)buf,(I)size,text,65536):0;
    release(buf);
    out[0]=0;
    for(I k=0;k<n;k++) if(!text[k]) n=0;
    for(I i=n && text[0]==0xfeff?1:0;i<n;) {
        while(i<n && (text[i]==' '||text[i]=='\t'||text[i]=='\r'||text[i]=='\n')) i++;
        I start=i;
        while(i<n && text[i]!='\n' && text[i]!='\r') i++;
        if(start==i || text[start]=='#') continue;
        I end=i;
        while(end>start && (text[end-1]==' '||text[end-1]=='\t')) end--;
        if(length(out)+(U)(end-start)+3>cap) {out[0]=0;break;}
        text[end]=0; i++;
        if(*out) append(out,cap,S_("\r\n"));
        append(out,cap,text+start);
    }
    release(text);
    return *out!=0;
}
I read_list(I files,W *out,U cap) {
    return read_utf8_list_file(files?S_("files.txt"):S_("check.txt"),out,cap);
}
I read_baseline(W *out,U cap) {
    return read_utf8_list_file(S_("baseline.txt"),out,cap);
}

static U rd16(const B *p) { return (U)p[0]|((U)p[1]<<8); }
static U rd32(const B *p) { return rd16(p)|(rd16(p+2)<<16); }

static void decode_asn1_string(const B *data,U len,U tag,W *out,size_t cap) {
    if(!out || !cap) return;
    out[0]=0;
    if(!len) return;
    if(tag==0x1e) { /* BMPString (UTF-16BE) */
        size_t at=0;
        for(U i=0;i+1<len && at+1<cap;i+=2) {
            W c=(W)(((U)data[i]<<8)|data[i+1]);
            out[at++]=is_unsafe_display_char(c) ? ' ' : c;
        }
        out[at]=0;
        return;
    }
    if(tag==0x0c) { /* UTF8String */
        I n=MultiByteToWideChar(65001,0,(const char*)data,(I)len,out,(I)(cap-1));
        if(n>0) {
            out[n]=0;
            for(I k=0;k<n;k++) if(is_unsafe_display_char(out[k])) out[k]=' ';
            return;
        }
    }
    size_t at=0;
    for(U i=0;i<len && at+1<cap;i++) {
        B c=data[i];
        out[at++]=(c>=32 && c<127) ? (W)c : '?';
    }
    out[at]=0;
}
static void scan_pkcs7_names(const B *buf,U len,PeInfo *info) {
    /* Scan ASN.1 DER for id-at-commonName (2.5.4.3 = 06 03 55 04 03)
       and id-at-organizationName (2.5.4.10 = 06 03 55 04 0A). */
    W lastCn[160]={0}, firstCn[160]={0}, lastOrg[160]={0};
    for(U i=0;i+7<len;i++) {
        if(buf[i]!=0x06 || buf[i+1]!=0x03 || buf[i+2]!=0x55 || buf[i+3]!=0x04) continue;
        B attr=buf[i+4];
        if(attr!=0x03 && attr!=0x0a) continue;
        U tag=buf[i+5];
        if(tag!=0x0c && tag!=0x13 && tag!=0x14 && tag!=0x16 && tag!=0x1e) continue;
        U slen=buf[i+6], off=i+7;
        if(slen&0x80u) {
            U nb=slen&0x7fu;
            if(!nb || nb>2 || off+nb>len) continue;
            slen=0;
            for(U k=0;k<nb;k++) slen=(slen<<8)|buf[off++];
        }
        if(!slen || slen>240 || off>len || slen>len-off) continue;
        W tmp[160];
        decode_asn1_string(buf+off,slen,tag,tmp,ENDOF(tmp));
        if(!tmp[0]) continue;
        if(attr==0x03) {
            if(!firstCn[0]) copy(firstCn,ENDOF(firstCn),tmp);
            copy(lastCn,ENDOF(lastCn),tmp);
        } else if(attr==0x0a) {
            copy(lastOrg,ENDOF(lastOrg),tmp);
        }
    }
    if(lastCn[0]) copy(info->signer,ENDOF(info->signer),lastCn);
    else if(lastOrg[0]) copy(info->signer,ENDOF(info->signer),lastOrg);
    if(firstCn[0] && CompareStringOrdinal(firstCn,-1,info->signer,-1,1)!=2)
        copy(info->issuer,ENDOF(info->issuer),firstCn);
    else if(lastOrg[0] && CompareStringOrdinal(lastOrg,-1,info->signer,-1,1)!=2)
        copy(info->issuer,ENDOF(info->issuer),lastOrg);
}
static void format_ver4(W *out,size_t cap,U ms,U ls) {
    out[0]=0;
    number(out,cap,ms>>16,0); append_char(out,cap,'.');
    number(out,cap,ms&65535u,0); append_char(out,cap,'.');
    number(out,cap,ls>>16,0); append_char(out,cap,'.');
    number(out,cap,ls&65535u,0);
}
static void scan_vs_fixed_version(const B *buf,U len,PeInfo *info) {
    /* Locate VS_FIXEDFILEINFO magic 0xFEEF04BD (little-endian: BD 04 EF FE). */
    for(U i=0;i+52<=len;i+=4) {
        if(buf[i]==0xbd && buf[i+1]==0x04 && buf[i+2]==0xef && buf[i+3]==0xfe) {
            U fms=rd32(buf+i+8), fls=rd32(buf+i+12);
            U pms=rd32(buf+i+16), pls=rd32(buf+i+20);
            format_ver4(info->fileVersion,ENDOF(info->fileVersion),fms,fls);
            format_ver4(info->productVersion,ENDOF(info->productVersion),pms,pls);
            info->hasVersion=1;
            return;
        }
    }
}
static I read_at(H file,int64_t offset,void *buf,U bytes,U *got) {
    *got=0;
    if(offset<0 || !SetFilePointerEx(file,offset,0,0)) return 0;
    return ReadFile(file,buf,bytes,got,0);
}
/* Offline, read-only PE version + Authenticode certificate inspector. Zero network, zero WinVerifyTrust. */
I pe_inspect(S input,PeInfo *info) {
    if(!info) return 0;
    memset(info,0,sizeof(*info));
    W *verified=alloc(LONG_PATH_CAP*sizeof(W));
    W *openPath=alloc((LONG_PATH_CAP+8)*sizeof(W));
    B *hdr=alloc(4096);
    if(!verified || !openPath || !hdr) {
        release(verified); release(openPath); release(hdr);
        return 0;
    }
    I folder=0;
    if(!verify_local_item(input,verified,LONG_PATH_CAP,&folder) || folder ||
       !extend_local_path(verified,openPath,LONG_PATH_CAP+8)) {
        release(verified); release(openPath); release(hdr);
        return 0;
    }
    H f=CreateFileW(openPath,0x80000000u,1,0,3,0x00200000u,0);
    release(verified); release(openPath);
    if(f==BAD_HANDLE) { release(hdr); return 0; }
    I ok=0;
    U got=0;
    if(GetFileType(f)==1 && ReadFile(f,hdr,4096,&got,0) && got>=64 && hdr[0]=='M' && hdr[1]=='Z') {
        U peOff=rd32(hdr+60);
        if(peOff>=64 && peOff<2048 && peOff+26<=got && hdr[peOff]=='P' && hdr[peOff+1]=='E' && !hdr[peOff+2] && !hdr[peOff+3]) {
            U sections=rd16(hdr+peOff+6);
            U optSize=rd16(hdr+peOff+20);
            U optOff=peOff+24;
            U magic=rd16(hdr+optOff);
            U minOpt=magic==0x20b ? 112u : 96u;
            if((magic==0x10b || magic==0x20b) && optSize>=minOpt && optSize<=2048 && optOff+optSize<=got) {
                ok=1;
                U ddOff=optOff+minOpt;
                U numRva=rd32(hdr+ddOff-4);
                /* DataDirectory[4] = IMAGE_DIRECTORY_ENTRY_SECURITY (file offset, size) */
                if(numRva>4 && numRva<=16 && ddOff+40<=optOff+optSize) {
                    U secOff=rd32(hdr+ddOff+32), secSize=rd32(hdr+ddOff+36);
                    if(secOff>=64 && secOff<=512u*1024u*1024u && secSize>=16 && secSize<=2u*1024u*1024u) {
                        info->hasSignature=1;
                        U cap=secSize>65536u ? 65536u : secSize;
                        B *cert=alloc(cap);
                        U cgot=0;
                        if(cert && read_at(f,(int64_t)secOff,cert,cap,&cgot) && cgot>=16) {
                            U wLen=rd32(cert), wRev=rd16(cert+4), wType=rd16(cert+6);
                            if(wLen>=16 && wLen<=secSize && (wRev==0x0100 || wRev==0x0200) && wType==0x0002) {
                                info->sigValidFormat=1;
                                scan_pkcs7_names(cert+8,cgot-8,info);
                            }
                        }
                        release(cert);
                    }
                }
                /* Find .rsrc section to extract VS_FIXEDFILEINFO version */
                U secTab=optOff+optSize;
                for(U i=0;i<sections && i<32 && secTab+(i+1)*40<=got;i++) {
                    const B *sh=hdr+secTab+i*40;
                    if(sh[0]=='.' && sh[1]=='r' && sh[2]=='s' && sh[3]=='r' && sh[4]=='c') {
                        U rawSize=rd32(sh+16), rawPtr=rd32(sh+20);
                        if(rawPtr>=64 && rawPtr<=512u*1024u*1024u && rawSize>=64) {
                            U cap=rawSize>262144u ? 262144u : rawSize;
                            B *rsrc=alloc(cap);
                            U rgot=0;
                            if(rsrc && read_at(f,(int64_t)rawPtr,rsrc,cap,&rgot) && rgot>=64)
                                scan_vs_fixed_version(rsrc,rgot,info);
                            release(rsrc);
                        }
                        break;
                    }
                }
            }
        }
    }
    CloseHandle(f);
    release(hdr);
    return ok;
}

/* Explicitly selected, verified regular file only. No folder recursion. */
I fingerprint(S input,W *hex){
    W *path=alloc(LONG_PATH_CAP*sizeof(W));
    W *openPath=alloc((LONG_PATH_CAP+8)*sizeof(W));
    if(!path || !openPath) { release(path); release(openPath); return 0; }
    I folder=0;
    if(!verify_local_item(input,path,LONG_PATH_CAP,&folder)||folder||!extend_local_path(path,openPath,LONG_PATH_CAP+8)) {
        release(path); release(openPath); return 0;
    }
    H f=CreateFileW(openPath,0x80000000u,1,0,3,0x00200000u,0);
    release(path); release(openPath);
    if(f==BAD_HANDLE)return 0;
    UP provider=0,hash=0;B *buf=alloc(65536),digest[32];U n=0,len=32;
    I ok=buf && GetFileType(f)==1 && CryptAcquireContextW(&provider,0,0,24,0xf0000000u)
        && CryptCreateHash(provider,0x800c,0,0,&hash);
    while(ok){
        ok=ReadFile(f,buf,65536,&n,0);
        if(!ok || !n)break;
        ok=CryptHashData(hash,buf,n,0);
    }
    if(ok)ok=CryptGetHashParam(hash,2,digest,&len,0)&&len==32;
    if(ok){
        S chars=S_("0123456789abcdef");
        for(U i=0;i<32;i++){hex[i*2]=chars[digest[i]>>4];hex[i*2+1]=chars[digest[i]&15];}
        hex[64]=0;
    }
    if(hash)CryptDestroyHash(hash);
    if(provider)CryptReleaseContext(provider,0);
    CloseHandle(f);release(buf);return ok;
}
void selfcheck(S dest,W *msg,U cap){
    W path[260],tmp[64]={0};Q available=0;
    copy(msg,cap,S_("体系架构  ")); append(msg,cap,architecture_name(host_arch()));
    append(msg,cap,S_("\r\n程序架构  "));append(msg,cap,COLLECTOR_ARCH);
    append(msg,cap,S_("\r\n服务器角色查询  "));
    append(msg,cap,!windows_server()?S_("不适用"):allow_roles?S_("已允许，采集时核对权限"):S_("关闭"));
    append(msg,cap,S_("\r\n报告目录  "));
    if(normalize_local_dir(dest,path,260)&&GetDiskFreeSpaceExW(path,&available,0,0)){
        append(msg,cap,path);append(msg,cap,S_("\r\n可用 MiB  "));
        number(tmp,64,available/1048576,0);append(msg,cap,tmp);
    }else append(msg,cap,S_("不可确认，请另选本地目录"));
    for(U i=0;i<2;i++){
        W *v=alloc((FILE_INPUT_LIMIT+1)*sizeof(W));
        append(msg,cap,i?S_("\r\nfiles.txt  "):S_("\r\ncheck.txt  "));
        append(msg,cap,v && read_list(i,v,i?FILE_INPUT_LIMIT+1:TERM_INPUT_LIMIT+1)?S_("已读取"):S_("无有效内容或不可读"));release(v);
    }
    W *base=alloc(4096*sizeof(W));
    append(msg,cap,S_("\r\nbaseline.txt  "));
    append(msg,cap,base && read_baseline(base,4096)?S_("已读取离线补丁基线"):S_("未配置（可选）"));
    release(base);
    append(msg,cap,S_("\r\n未试写。源数据权限与完整性请在采集后核对。"));
}
