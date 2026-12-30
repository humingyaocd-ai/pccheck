// Linux x86_64 fallback.  Store-only ZIP, bounded input, inline text cells.
#define _GNU_SOURCE
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <sys/statfs.h>
#include <sys/stat.h>
#include <errno.h>
#include <sys/random.h>
#include <zlib.h>
#include <ctype.h>
#include <wchar.h>
#include <locale.h>
static const char *titles[]={"报告概览","硬件信息","操作系统","系统补丁","已安装软件","设备驱动","网络配置","路由配置","端口状态","运行进程","系统服务","系统组件","环境变量","启动项目","计划任务","用户权限","安全配置","共享配置","服务器及容器","采集完整性"};
static struct {char name[70];unsigned crc,compSize,rawSize,pos,method;} parts[24];
static FILE *out,*sheet[20];
static char *data[20],term[24][256];static size_t size[20];
static int count[20],nt,items,cut,entries;
static void le(unsigned n,int width){while(width--){fputc(n&255,out);n>>=8;}}
static void header(int i,int central){
 typeof(*parts)*p=parts+i;
 le(central?0x02014b50:0x04034b50,4);if(central)le(20,2);
 le(20,2);le(0,2);le(p->method,2);le(0,2);le(33,2);le(p->crc,4);le(p->compSize,4);le(p->rawSize,4);
 le(strlen(p->name),2);le(0,2);if(central){le(0,4);le(0,2);le(0,4);le(p->pos,4);}fputs(p->name,out);
}
static int part(const char *name,const char *buf,size_t n){
 size_t nlen=strlen(name);
 if(entries>=24||nlen>=sizeof(parts[0].name)||n>0x7fffffffu)return 0;
 long cur=ftell(out);if(cur<0||(unsigned long)cur>0xfffffffful)return 0;
 typeof(*parts)*p=parts+entries;
 memcpy(p->name,name,nlen+1);p->crc=crc32(0,(const Bytef*)buf,(uInt)n);p->rawSize=(unsigned)n;p->pos=(unsigned)cur;
 p->method=0;p->compSize=(unsigned)n;
 const void *payload=buf;
 unsigned char *zbuf=NULL;
 if(n>64){
  uLong bound=compressBound((uLong)n)+16;
  if(bound<=0x7fffffffu)zbuf=malloc(bound);
  if(zbuf){
   z_stream zs={0};
   if(deflateInit2(&zs,Z_DEFAULT_COMPRESSION,Z_DEFLATED,-15,8,Z_DEFAULT_STRATEGY)==Z_OK){
    zs.next_in=(Bytef*)buf;zs.avail_in=(uInt)n;
    zs.next_out=zbuf;zs.avail_out=(uInt)bound;
    if(deflate(&zs,Z_FINISH)==Z_STREAM_END && zs.total_out<n){
     p->method=8;p->compSize=(unsigned)zs.total_out;payload=zbuf;
    }
    deflateEnd(&zs);
   }
  }
 }
 header(entries++,0);
 int ok=fwrite(payload,1,p->compSize,out)==p->compSize;
 free(zbuf);
 return ok;
}
#define REL "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
#define PKG "http://schemas.openxmlformats.org/package/2006/"
#define MAIN "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
#define TYPE "application/vnd.openxmlformats-officedocument.spreadsheetml."
static void cell(FILE*f,const char*s){
 fputs("<c t=\"inlineStr\"><is><t xml:space=\"preserve\">",f);
 size_t left=strlen(s);
 while(left){
  wchar_t c;int l=mbrtowc(&c,s,left,NULL);
  if(l<1){mbrtowc(NULL,NULL,0,NULL);fputc('?',f);l=1;}
  else if(c=='&')fputs("&amp;",f);else if(c=='<')fputs("&lt;",f);else if(c=='>')fputs("&gt;",f);
  else if(c<32||c==65534||c==65535||c>0x10ffff||c==0x200e||c==0x200f||(c>=0x202a&&c<=0x202e)||(c>=0x2066&&c<=0x2069))fputc(' ',f);
  else if(c=='_'&&left>=7&&(s[1]=='x'||s[1]=='X')&&s[6]=='_')fputs("_x005F_",f);
  else fwrite(s,1,l,f);
  left-=l;s+=l;
 }
 fputs("</t></is></c>",f);
}
static void row(int i,const char*a,const char*b){
 FILE*f=sheet[i];fputs("<row>",f);cell(f,a);cell(f,b);fputs("</row>",f);count[i]++;
}
static int workbook(void){
 char *t=NULL,*w=NULL,*r=NULL;size_t a,b,c;
 FILE *x=open_memstream(&t,&a),*y=open_memstream(&w,&b),*z=open_memstream(&r,&c);
 if(!x||!y||!z)return 0;
 fputs("<Types xmlns=\"" PKG "content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Override PartName=\"/xl/workbook.xml\" ContentType=\"" TYPE "sheet.main+xml\"/>",x);
 fputs("<workbook xmlns=\"" MAIN "\" xmlns:r=\"" REL "\"><sheets>",y);
 fputs("<Relationships xmlns=\"" PKG "relationships\">",z);
 for(int i=0;i<20;i++){
  char path[64];snprintf(path,sizeof path,"xl/worksheets/sheet%d.xml",i+1);
  fprintf(x,"<Override PartName=\"/%s\" ContentType=\"" TYPE "worksheet+xml\"/>",path);
  fprintf(y,"<sheet name=\"%s\" sheetId=\"%d\" r:id=\"r%d\"/>",titles[i],i+1,i+1);
  fprintf(z,"<Relationship Id=\"r%d\" Type=\"" REL "/worksheet\" Target=\"%s\"/>",i+1,path+3);
  fputs("</sheetData></worksheet>",sheet[i]);if(ferror(sheet[i])||fclose(sheet[i]))return 0;if(!part(path,data[i],size[i]))return 0;
 }
 fputs("</Types>",x);fputs("</sheets></workbook>",y);fputs("</Relationships>",z);
 if(ferror(x)||ferror(y)||ferror(z)||fclose(x)||fclose(y)||fclose(z))return 0;
 if(!part("[Content_Types].xml",t,a)||!part("xl/workbook.xml",w,b)||!part("xl/_rels/workbook.xml.rels",r,c))return 0;
 const char *root="<Relationships xmlns=\"" PKG "relationships\"><Relationship Id=\"r1\" Type=\"" REL "/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>";
 if(!part("_rels/.rels",root,strlen(root)))return 0;
 long pos=ftell(out);if(pos<0||(unsigned long)pos>0xfffffffful)return 0;
 for(int i=0;i<entries;i++)header(i,1);
 long endPos=ftell(out);if(endPos<pos||(unsigned long)(endPos-pos)>0xfffffffful)return 0;
 unsigned n=(unsigned)(endPos-pos);le(0x06054b50,4);le(0,4);le(entries,2);le(entries,2);le(n,4);le((unsigned)pos,4);le(0,2);return 1;
}
static int local(int fd){
 struct statfs fs;if(fstatfs(fd,&fs))return 0;
 switch((unsigned)fs.f_type){case 0xef53:case 0x794c7630:case 0x4d44:case 0x2011bab0:case 0x01021994:case 0x9123683e:case 0x58465342:case 0x5346544e:return 1;}return 0;
}
static int ours(int parent,const char *name,const struct stat *orig){
 struct stat now;
 return fstatat(parent,name,&now,AT_SYMLINK_NOFOLLOW)==0 &&
        S_ISREG(now.st_mode) && now.st_dev==orig->st_dev &&
        now.st_ino==orig->st_ino && now.st_nlink==1;
}
int main(int argc,char **argv){
 umask(077);if(!setlocale(LC_CTYPE,"C.UTF-8")&&!setlocale(LC_CTYPE,"en_US.UTF-8"))return 2;
 int base=open("..",O_DIRECTORY|O_RDONLY);if(base<0||!local(base))return 2;
 char line[4096];
 if(argc>1&&!strcmp(argv[1],"check")){
  int f=openat(base,"check.txt",O_RDONLY|O_NONBLOCK|O_NOFOLLOW);struct stat st;
  if(f<0||!local(f)||fstat(f,&st)||!S_ISREG(st.st_mode)||st.st_size>65536)return 2;
  FILE *fp=fdopen(f,"r");if(!fp){close(f);return 2;}
  while(fgets(line,sizeof line,fp)){
   line[strcspn(line,"\r\n")]=0;char *s=line+(!strncmp(line,"\xef\xbb\xbf",3)?3:0);
   if(!*s||*s=='#')continue;
   size_t slen=strlen(s);
   if(nt==24||slen>255)return 2;
   memcpy(term[nt++],s,slen+1);
  }
  if(ferror(fp)){fclose(fp);return 2;}fclose(fp);if(!nt){puts("请先填写 check.txt");return 2;}
 }
 char host[256]={0},stamp[64],name[400],tmp[60];time_t now=time(NULL);
 struct tm lt={0};if(!localtime_r(&now,&lt))return 2;
 gethostname(host,255);strftime(stamp,sizeof stamp,"%Y%m%d_%H%M%S",&lt);
 for(int i=0;i<20;i++){
  sheet[i]=open_memstream(&data[i],&size[i]);if(!sheet[i])return 2;
  fputs("<worksheet xmlns=\"" MAIN "\"><cols><col min=\"1\" max=\"1\" width=\"32\" customWidth=\"1\"/><col min=\"2\" max=\"2\" width=\"90\" customWidth=\"1\"/></cols><sheetData>",sheet[i]);row(i,"来源或项目","记录或说明");
 }
 row(0,"电脑基础信息核查软件","2.5.2 Linux 精简模式 © 胡明尧");row(0,"主机",host);row(0,"本地时间",stamp);
 row(0,"范围",nt?"仅保留含关键词的记录，空表不能证明不存在":"仅本机可读线索，缺少命令或权限可能漏项，请人工核查");
 for(int i=0;i<nt;i++)row(0,"关键词",term[i]);
 int done=0;size_t bytes=0;
 while(fgets(line,sizeof line,stdin)){
  if(!strchr(line,'\n')){int ch;while((ch=getchar())!=EOF&&ch!='\n');cut=1;continue;}
  line[strcspn(line,"\n")]=0;if(!strcmp(line,"END")){done=1;break;}
  char *s=line,*id=strsep(&s,"\t"),*key=strsep(&s,"\t"),*endp=NULL;
  long iv=id&&*id?strtol(id,&endp,10):-1;
  if(!key||!s||!endp||*endp||iv<1||iv>18)continue;
  int i=(int)iv;
  int ok=!nt;for(int j=0;j<nt;j++)if(strcasestr(key,term[j])||strcasestr(s,term[j]))ok=1;
  if(!ok)continue;
  if(items>=60000||count[i]>20000||bytes>12000000){cut=1;continue;}
  bytes+=strlen(s)+strlen(key);row(i,key,s);items++;
 }
 if(!done)return 2;
 if(cut)row(0,"注意","记录上限或超长行，已跳过部分数据");
 for(int i=1;i<19;i++){snprintf(line,sizeof line,"%d 行，精简采集，需复核",count[i]-1);row(19,titles[i],line);}
 for(char*p=host;*p;p++)if(!isalnum((unsigned char)*p)&&*p!='-')*p='_';
 host[100]=0;
 mkdirat(base,"Reports",0700);
 int d=openat(base,"Reports",O_DIRECTORY|O_RDONLY|O_NOFOLLOW);if(d<0||!local(d))return 2;
 uint64_t randomID;
 if(getrandom(&randomID,sizeof randomID,0)!=sizeof randomID)return 2;
 snprintf(tmp,sizeof tmp,".pc-%016llx.tmp",(unsigned long long)randomID);
 int fd=openat(d,tmp,O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW,0600);if(fd<0)return 2;
 struct stat orig;if(fstat(fd,&orig))return 2;
 out=fdopen(fd,"wb");
 if(!out){if(ours(d,tmp,&orig))unlinkat(d,tmp,0);close(fd);return 2;}
 int fail=!workbook()||fflush(out)||ferror(out)||fsync(fd);if(fclose(out))fail=1;
 if(!fail)for(int j=1;j<=100;j++){
  snprintf(name,sizeof name,"%s_%s_%s_%d.xlsx",host,stamp,nt?"专项精简":"基础精简",j);
  if(!ours(d,tmp,&orig))return 2;
  if(!renameat2(d,tmp,d,name,RENAME_NOREPLACE)){printf("已保存至 Reports/%s，请人工复核。\n",name);return 0;}
  if(errno!=EEXIST)break;
 }
 if(!ours(d,tmp,&orig)||unlinkat(d,tmp,0))fputs("保存失败，临时报告可能残留，请检查授权目录。\n",stderr);
 return 2;
}
