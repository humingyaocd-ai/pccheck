#include "model.h"
#include "report.inc"

#define XML "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
#define MAIN_NS "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
#define PKG_REL "http://schemas.openxmlformats.org/package/2006/relationships"
#define DOC_REL "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
#define SHEET_CONTENT "application/vnd.openxmlformats-officedocument.spreadsheetml."

enum { HIT_PAGES=4, HIT_PAGE_ROWS=1048575, FILE_SHEET_ROWS=50000, MAX_FILE_SHEETS=8, ZIP_PARTS=64, CELL_LIMIT=32767 };
enum { DEF_WIN=32768, DEF_CHUNK=16384, DEF_HASH=4096 };
typedef struct { char name[44]; U offset,compSize,rawSize,crc,method; } ZipPart;
typedef struct {
    H file;
    B outBuf[8192];
    U outUsed,position,partCount,crc,crcTable[256],dataStart,rawPartBytes;
    US date,time;
    I good,insidePart;
    ZipPart parts[ZIP_PARTS];
    /* Streaming RFC 1951 Fixed-Huffman LZ77 DEFLATE encoder state */
    B win[DEF_WIN+DEF_CHUNK];
    U winPos, chunkLen, bitBuf, bitCount;
    I head[DEF_HASH];
} Archive;

static U ascii_count(const char *s) {
    U n=0;
    while(s[n]) n++;
    return n;
}
static I direct_write(H file,const void *bytes,U count) {
    U written=0;
    return WriteFile(file,bytes,count,&written,0) && written==count;
}
static void flush_raw(Archive *a) {
    if(a->good && a->outUsed) {
        a->good=a->position<=UINT32_MAX-a->outUsed && direct_write(a->file,a->outBuf,a->outUsed);
        if(a->good) a->position+=a->outUsed;
        a->outUsed=0;
    }
}
static void raw_byte(Archive *a,U value) {
    if(!a->good) return;
    if(a->outUsed==sizeof(a->outBuf)) flush_raw(a);
    if(!a->good) return;
    a->outBuf[a->outUsed++]=(B)value;
}
static void put_bits(Archive *a,U bits,U count) {
    a->bitBuf|=(bits<<a->bitCount);
    a->bitCount+=count;
    while(a->bitCount>=8) {
        raw_byte(a,a->bitBuf&255u);
        a->bitBuf>>=8;
        a->bitCount-=8;
    }
}
static U rev_bits(U code,U len) {
    U out=0;
    for(U i=0;i<len;i++) { out=(out<<1)|(code&1u); code>>=1; }
    return out;
}
static void emit_litlen(Archive *a,U sym) {
    if(sym<=143) put_bits(a,rev_bits(0x30u+sym,8),8);
    else if(sym<=255) put_bits(a,rev_bits(0x190u+(sym-144u),9),9);
    else if(sym<=279) put_bits(a,rev_bits(sym-256u,7),7);
    else put_bits(a,rev_bits(0xc0u+(sym-280u),8),8);
}
static void emit_match(Archive *a,U len,U dist) {
    static const US lbase[29]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const B lextra[29]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const US dbase[30]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const B dextra[30]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    U li=28;
    for(U i=0;i<28;i++) if(len<lbase[i+1]) { li=i; break; }
    emit_litlen(a,257u+li);
    if(lextra[li]) put_bits(a,len-lbase[li],lextra[li]);
    U di=29;
    for(U i=0;i<29;i++) if(dist<dbase[i+1]) { di=i; break; }
    put_bits(a,rev_bits(di,5),5);
    if(dextra[di]) put_bits(a,dist-dbase[di],dextra[di]);
}
static U hash3(const B *p) {
    return ((((U)p[0]<<10)^((U)p[1]<<5)^(U)p[2])^(U)p[0])&(DEF_HASH-1u);
}
static void deflate_chunk(Archive *a,I finalBlock) {
    /* Emit RFC 1951 fixed Huffman block header: BFINAL (bit 0) + BTYPE=01 (bits 1..2) */
    put_bits(a,finalBlock ? 3u : 2u,3);
    U start=a->winPos, end=start+a->chunkLen;
    U pos=start;
    while(pos<end) {
        U bestLen=0, bestDist=0;
        if(pos+3<=end) {
            U h=hash3(a->win+pos);
            I cand=a->head[h];
            a->head[h]=(I)pos;
            if(cand>=0 && pos>(U)cand && pos-(U)cand<=32768u) {
                U dist=pos-(U)cand;
                U maxL=end-pos;
                if(maxL>258u) maxL=258u;
                const B *p1=a->win+pos, *p2=a->win+(U)cand;
                if(p1[0]==p2[0] && p1[1]==p2[1] && p1[2]==p2[2]) {
                    U l=3;
                    while(l<maxL && p1[l]==p2[l]) l++;
                    bestLen=l; bestDist=dist;
                }
            }
        }
        if(bestLen>=3) {
            emit_match(a,bestLen,bestDist);
            U lim=pos+bestLen;
            for(U k=pos+1;k<lim && k+3<=end;k++) a->head[hash3(a->win+k)]=(I)k;
            pos=lim;
        } else {
            emit_litlen(a,a->win[pos]);
            pos++;
        }
    }
    emit_litlen(a,256u); /* EOB */
    a->winPos=end;
    a->chunkLen=0;
    if(!finalBlock && a->winPos>=DEF_WIN) {
        U shift=a->winPos-DEF_WIN;
        if(shift) {
            memcpy(a->win,a->win+shift,DEF_WIN);
            a->winPos=DEF_WIN;
            for(U i=0;i<DEF_HASH;i++) a->head[i]=a->head[i]>=(I)shift ? a->head[i]-(I)shift : -1;
        }
    }
    if(finalBlock && a->bitCount) {
        raw_byte(a,a->bitBuf&255u);
        a->bitBuf=0; a->bitCount=0;
    }
}
static void byte(Archive *a,U value) {
    if(!a->good) return;
    if(!a->insidePart) { raw_byte(a,value); return; }
    a->crc=(a->crc>>8)^a->crcTable[(a->crc^value)&255u];
    a->rawPartBytes++;
    a->win[a->winPos+a->chunkLen++]=(B)value;
    if(a->chunkLen==DEF_CHUNK) deflate_chunk(a,0);
}
static void word(Archive *a,U value) { byte(a,value&255u); byte(a,(value>>8)&255u); }
static void dword(Archive *a,U value) { word(a,value&65535u); word(a,value>>16); }
static void ascii(Archive *a,const char *s) {
    while(*s) byte(a,(B)*s++);
}
static void decimal(Archive *a,U value) {
    B digits[10];
    U at=0;
    do { digits[at++]=(B)('0'+value%10); value/=10; } while(value);
    while(at) byte(a,digits[--at]);
}
static void init_archive(Archive *a,H file,const Moment *saved) {
    a->file=file;
    a->good=1;
    for(U i=0;i<256;i++) {
        U crc=i;
        for(U bit=0;bit<8;bit++) crc=(crc>>1)^((crc&1)?0xedb88320u:0u);
        a->crcTable[i]=crc;
    }
    const STIME *t=&saved->local;
    U year=t->year<1980 ? 1980 : t->year>2107 ? 2107 : t->year;
    a->date=(US)(((year-1980)<<9)|(t->month<<5)|t->day);
    a->time=(US)((t->hour<<11)|(t->minute<<5)|(t->second/2));
}
static void begin_part(Archive *a,const char *path) {
    if(!a->good) return;
    flush_raw(a);
    U count=ascii_count(path);
    if(!a->good || a->insidePart || a->partCount>=ZIP_PARTS || count>=sizeof(a->parts[0].name)) {
        a->good=0; return;
    }
    ZipPart *part=&a->parts[a->partCount++];
    memcpy(part->name,path,count+1);
    part->offset=a->position;
    part->method=8; /* DEFLATE */
    dword(a,0x04034b50); word(a,20); word(a,0); word(a,part->method);
    word(a,a->time); word(a,a->date);
    dword(a,0); dword(a,0); dword(a,0);
    word(a,count); word(a,0); ascii(a,path);
    flush_raw(a);
    a->dataStart=a->position;
    a->crc=0xffffffffu;
    a->rawPartBytes=0;
    a->winPos=0; a->chunkLen=0; a->bitBuf=0; a->bitCount=0;
    for(U i=0;i<DEF_HASH;i++) a->head[i]=-1;
    a->insidePart=1;
}
static void end_part(Archive *a) {
    if(!a->good) return;
    if(!a->insidePart) { a->good=0; return; }
    deflate_chunk(a,1);
    flush_raw(a);
    if(!a->good) return;
    a->insidePart=0;
    ZipPart *part=&a->parts[a->partCount-1];
    part->compSize=a->position-a->dataStart;
    part->rawSize=a->rawPartBytes;
    part->crc=a->crc^0xffffffffu;
    U metadata[3]={part->crc,part->compSize,part->rawSize};
    a->good=SetFilePointerEx(a->file,(int64_t)part->offset+14,0,0) &&
        direct_write(a->file,metadata,sizeof(metadata)) && SetFilePointerEx(a->file,a->position,0,0);
}
static I finish_archive(Archive *a) {
    if(!a->good || a->insidePart) return 0;
    U start=a->position;
    for(U i=0;i<a->partCount;i++) {
        const ZipPart *part=&a->parts[i];
        dword(a,0x02014b50); word(a,20); word(a,20); word(a,0); word(a,part->method);
        word(a,a->time); word(a,a->date);
        dword(a,part->crc); dword(a,part->compSize); dword(a,part->rawSize);
        word(a,ascii_count(part->name)); word(a,0); word(a,0); word(a,0); word(a,0);
        dword(a,0); dword(a,part->offset); ascii(a,part->name);
    }
    flush_raw(a);
    U size=a->position-start;
    dword(a,0x06054b50); word(a,0); word(a,0);
    word(a,a->partCount); word(a,a->partCount);
    dword(a,size); dword(a,start); word(a,0);
    flush_raw(a);
    return a->good && FlushFileBuffers(a->file);
}
static I hex_digit(W c) { return (c>='0' && c<='9') || (c>='a' && c<='f') || (c>='A' && c<='F'); }
static I is_xstring_escape(S tail,size_t remain) {
    return remain>=7 && tail[1]=='x' && hex_digit(tail[2]) && hex_digit(tail[3]) &&
        hex_digit(tail[4]) && hex_digit(tail[5]) && tail[6]=='_';
}
static void xml_text(Archive *a,S value,size_t cap) {
    size_t full=length(value);
    S clipped=S_("…（单元格长度已截断）");
    size_t count=full;
    if(count>cap) count=cap-length(clipped);
    for(size_t at=0;at<count;at++) {
        U ch=value[at];
        if(ch=='&') { ascii(a,"&amp;"); continue; }
        if(ch=='<') { ascii(a,"&lt;"); continue; }
        if(ch=='>') { ascii(a,"&gt;"); continue; }
        if(ch=='"') { ascii(a,"&quot;"); continue; }
        if(ch=='\r') { ascii(a,"&#13;"); continue; }
        if(ch=='_' && is_xstring_escape(value+at,full-at)) { ascii(a,"_x005F_"); continue; }
        if(ch<32 && ch!=9 && ch!=10) ch=0xfffd;
        if(ch==0xfffe || ch==0xffff) ch=0xfffd;
        if(ch==0x200e || ch==0x200f || (ch>=0x202a && ch<=0x202e) || (ch>=0x2066 && ch<=0x2069)) ch=' ';
        if(ch>=0xd800 && ch<=0xdbff && at+1<count && value[at+1]>=0xdc00 && value[at+1]<=0xdfff)
            ch=0x10000+((ch-0xd800)<<10)+(value[++at]-0xdc00);
        else if(ch>=0xd800 && ch<=0xdfff) ch=0xfffd;

        if(ch<128) byte(a,ch);
        else if(ch<2048) { byte(a,0xc0|(ch>>6)); byte(a,0x80|(ch&63)); }
        else {
            if(ch>=0x10000) { byte(a,0xf0|(ch>>18)); byte(a,0x80|((ch>>12)&63)); }
            else byte(a,0xe0|(ch>>12));
            byte(a,0x80|((ch>>6)&63)); byte(a,0x80|(ch&63));
        }
    }
    if(count<full) xml_text(a,clipped,32);
}
static void xml_sheet_ref(Archive *a,S title) {
    W escaped[64];
    U out=0;
    for(U i=0;title[i] && i<31 && out+2<ENDOF(escaped);i++) {
        if(title[i]=='\'') escaped[out++]='\'';
        escaped[out++]=title[i];
    }
    escaped[out]=0;
    xml_text(a,escaped,62);
}
static void worksheet_path(char *out,U index) {
    static const char start[]="xl/worksheets/sheet";
    memcpy(out,start,sizeof(start)-1);
    U at=sizeof(start)-1;
    if(index>=10) out[at++]=(char)('0'+index/10);
    out[at++]=(char)('0'+index%10);
    memcpy(out+at,".xml",5);
}
static void content_types(Archive *a,U sheets) {
    begin_part(a,"[Content_Types].xml");
    ascii(a,XML "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"" SHEET_CONTENT "sheet.main+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" ContentType=\"" SHEET_CONTENT "styles+xml\"/>");
    for(U i=1;i<=sheets;i++) {
        char path[44]; worksheet_path(path,i);
        ascii(a,"<Override PartName=\"/"); ascii(a,path);
        ascii(a,"\" ContentType=\"" SHEET_CONTENT "worksheet+xml\"/>");
    }
    ascii(a,"</Types>");
    end_part(a);
}
static void root_relationship(Archive *a) {
    begin_part(a,"_rels/.rels");
    ascii(a,XML "<Relationships xmlns=\"" PKG_REL "\"><Relationship Id=\"rId1\" Type=\""
        DOC_REL "/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>");
    end_part(a);
}
static void workbook(Archive *a,const Section *const *sections,U listed) {
    begin_part(a,"xl/workbook.xml");
    ascii(a,XML "<workbook xmlns=\"" MAIN_NS "\" xmlns:r=\"" DOC_REL "\">"
        "<bookViews><workbookView activeTab=\"0\"/></bookViews><sheets>");
    for(U i=0;i<=listed;i++) {
        ascii(a,"<sheet name=\""); xml_text(a,i ? sections[i-1]->title : S_("报告概览"),31);
        ascii(a,"\" sheetId=\""); decimal(a,i+1);
        ascii(a,"\" r:id=\"rId"); decimal(a,i+1);
        ascii(a,"\"/>");
    }
    ascii(a,"</sheets><definedNames>");
    for(U i=1;i<=listed;i++) {
        ascii(a,"<definedName name=\"_xlnm.Print_Titles\" localSheetId=\"");
        decimal(a,i);
        ascii(a,"\">'");
        xml_sheet_ref(a,sections[i-1]->title);
        ascii(a,"'!$1:$1</definedName>");
    }
    ascii(a,"</definedNames><calcPr calcId=\"191029\" calcMode=\"auto\" fullCalcOnLoad=\"1\"/></workbook>");
    end_part(a);
    begin_part(a,"xl/_rels/workbook.xml.rels");
    ascii(a,XML "<Relationships xmlns=\"" PKG_REL "\">");
    for(U i=1;i<=listed+1;i++) {
        char path[44]; worksheet_path(path,i);
        ascii(a,"<Relationship Id=\"rId"); decimal(a,i);
        ascii(a,"\" Type=\"" DOC_REL "/worksheet\" Target=\""); ascii(a,path+3);
        ascii(a,"\"/>");
    }
    ascii(a,"<Relationship Id=\"rId"); decimal(a,listed+2);
    ascii(a,"\" Type=\"" DOC_REL "/styles\" Target=\"styles.xml\"/></Relationships>");
    end_part(a);
}
static void styles(Archive *a) {
    begin_part(a,"xl/styles.xml");
    /* Styles: 0=Normal, 1=Header(FF194568), 2=Title, 3=Zebra(FFF0F6FB),
       4=HighRisk/Error(FFFDE8E8), 5=Warn/Partial(FFFEF3C7), 6=KPICard(FFEBF4FA) */
    ascii(a,XML "<styleSheet xmlns=\"" MAIN_NS "\">"
        "<fonts count=\"6\">"
        "<font><sz val=\"10\"/><color rgb=\"FF172B43\"/><name val=\"Microsoft YaHei\"/></font>"
        "<font><b/><sz val=\"10\"/><color rgb=\"FFFFFFFF\"/><name val=\"Microsoft YaHei\"/></font>"
        "<font><b/><sz val=\"14\"/><color rgb=\"FF173252\"/><name val=\"Microsoft YaHei\"/></font>"
        "<font><b/><sz val=\"10\"/><color rgb=\"FF9B1C1C\"/><name val=\"Microsoft YaHei\"/></font>"
        "<font><b/><sz val=\"10\"/><color rgb=\"FF92400E\"/><name val=\"Microsoft YaHei\"/></font>"
        "<font><b/><sz val=\"11\"/><color rgb=\"FF194568\"/><name val=\"Microsoft YaHei\"/></font>"
        "</fonts>"
        "<fills count=\"7\">"
        "<fill><patternFill patternType=\"none\"/></fill>"
        "<fill><patternFill patternType=\"gray125\"/></fill>"
        "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FF194568\"/><bgColor indexed=\"64\"/></patternFill></fill>"
        "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFF0F6FB\"/><bgColor indexed=\"64\"/></patternFill></fill>"
        "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFFDE8E8\"/><bgColor indexed=\"64\"/></patternFill></fill>"
        "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFFEF3C7\"/><bgColor indexed=\"64\"/></patternFill></fill>"
        "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFEBF4FA\"/><bgColor indexed=\"64\"/></patternFill></fill>"
        "</fills>"
        "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
        "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"7\">"
        "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyAlignment=\"1\"><alignment vertical=\"center\" wrapText=\"1\"/></xf>"
        "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\" applyAlignment=\"1\"><alignment vertical=\"center\"/></xf>"
        "<xf numFmtId=\"0\" fontId=\"2\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyAlignment=\"1\"><alignment vertical=\"center\"/></xf>"
        "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"3\" borderId=\"0\" xfId=\"0\" applyFill=\"1\" applyAlignment=\"1\"><alignment vertical=\"center\" wrapText=\"1\"/></xf>"
        "<xf numFmtId=\"0\" fontId=\"3\" fillId=\"4\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\" applyAlignment=\"1\"><alignment vertical=\"center\" wrapText=\"1\"/></xf>"
        "<xf numFmtId=\"0\" fontId=\"4\" fillId=\"5\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\" applyAlignment=\"1\"><alignment vertical=\"center\" wrapText=\"1\"/></xf>"
        "<xf numFmtId=\"0\" fontId=\"5\" fillId=\"6\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\" applyAlignment=\"1\"><alignment vertical=\"center\" wrapText=\"1\"/></xf>"
        "</cellXfs>"
        "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles></styleSheet>");
    end_part(a);
}
static void reference(Archive *a,U row,U col) {
    if(col>=26u) byte(a,'A'+((col/26u-1u)%26u));
    byte(a,'A'+(col%26u)); decimal(a,row);
}
static void open_row(Archive *a,U row,U height) {
    ascii(a,"<row r=\""); decimal(a,row);
    if(height) { ascii(a,"\" ht=\""); decimal(a,height); ascii(a,"\" customHeight=\"1"); }
    ascii(a,"\">");
}
static void cell(Archive *a,U row,U col,U style,S text) {
    ascii(a,"<c r=\""); reference(a,row,col);
    ascii(a,"\" s=\""); decimal(a,style);
    ascii(a,"\" t=\"inlineStr\"><is><t xml:space=\"preserve\">");
    xml_text(a,text,CELL_LIMIT);
    ascii(a,"</t></is></c>");
}
static void number_cell(Archive *a,U row,U col,U value) {
    ascii(a,"<c r=\""); reference(a,row,col);
    ascii(a,"\" t=\"n\"><v>"); decimal(a,value); ascii(a,"</v></c>");
}
static void close_row(Archive *a) { ascii(a,"</row>"); }
static I has_sub(S text,S sub) {
    if(!text || !sub || !*sub) return 0;
    size_t n=length(text), m=length(sub);
    if(m>n) return 0;
    for(size_t i=0;i+m<=n;i++) if(!prefix(text+i,sub)) continue; else return 1;
    return 0;
}
static U status_style(S text,U fallback) {
    if(!text || !*text) return fallback;
    if(has_sub(text,S_("采集失败")) || has_sub(text,S_("高风险")) || has_sub(text,S_("疑似卸载残留")) || has_sub(text,S_("缺失")))
        return 4;
    if(has_sub(text,S_("部分采集")) || has_sub(text,S_("部分搜索")) || has_sub(text,S_("需关注")) ||
       has_sub(text,S_("待核实")) || has_sub(text,S_("已取消")))
        return 5;
    return fallback;
}
static void begin_sheet(Archive *a,U index,const U *widths,U cols,I freeze) {
    char path[44]; worksheet_path(path,index);
    begin_part(a,path);
    ascii(a,XML "<worksheet xmlns=\"" MAIN_NS "\"><sheetViews><sheetView showGridLines=\"0\" workbookViewId=\"0\">");
    if(freeze)
        ascii(a,"<pane ySplit=\"1\" topLeftCell=\"A2\" activePane=\"bottomLeft\" state=\"frozen\"/>"
                "<selection pane=\"bottomLeft\" activeCell=\"A2\" sqref=\"A2\"/>");
    ascii(a,"</sheetView></sheetViews><sheetFormatPr defaultRowHeight=\"16\"/><cols>");
    for(U i=0;i<cols;i++) {
        ascii(a,"<col min=\""); decimal(a,i+1); ascii(a,"\" max=\""); decimal(a,i+1);
        ascii(a,"\" width=\""); decimal(a,widths[i]); ascii(a,"\" customWidth=\"1\"/>");
    }
    ascii(a,"</cols><sheetData>");
}
static void end_sheet(Archive *a,U cols,U rows,I filter) {
    ascii(a,"</sheetData>");
    if(filter && rows>1) {
        ascii(a,"<autoFilter ref=\"A1:"); reference(a,rows,cols-1); ascii(a,"\"/>");
    }
    ascii(a,"<pageMargins left=\"0.5\" right=\"0.5\" top=\"0.6\" bottom=\"0.6\" header=\"0.3\" footer=\"0.3\"/>"
            "<pageSetup orientation=\"landscape\" fitToWidth=\"1\" fitToHeight=\"0\"/>"
            "<headerFooter><oddFooter>&amp;L电脑基础信息核查软件&amp;C第 &amp;P 页 / 共 &amp;N 页&amp;R版权所有 © 胡明尧</oddFooter></headerFooter>"
            "</worksheet>");
    end_part(a);
}
static void item(Archive *a,U row,S name,S value) {
    open_row(a,row,row==14 ? 34 : 0);
    cell(a,row,0,0,name);
    cell(a,row,1,0,value);
    close_row(a);
}
static void overview(Archive *a,const Dataset *data,S name,const Moment *saved,const Section *const *sections,U listed) {
    static const U widths[]={42,47,14,72,22,22};
    U totalRec=0, issueGroups=0;
    for(U i=0;i<listed;i++) {
        totalRec+=sections[i]->used;
        if(sections[i]->note[0]) issueGroups++;
    }
    W cardTotal[32]={0}, cardGroups[32]={0}, cardIssues[32]={0};
    number(cardTotal,ENDOF(cardTotal),totalRec,0);
    number(cardGroups,ENDOF(cardGroups),listed,0);
    number(cardIssues,ENDOF(cardIssues),issueGroups,0);
    begin_sheet(a,1,widths,ENDOF(widths),0);
    open_row(a,2,25);
    cell(a,2,0,2,data->audit==REPORT_AUDIT ? S_("电脑基础信息核查软件 · 专项排查") :
        data->audit==REPORT_FILES ? S_("电脑基础信息核查软件 · 文件搜索") : APP_NAME);
    cell(a,2,4,6,S_("首页数据统计卡片"));
    cell(a,2,5,6,S_("统计值"));
    close_row(a);
    open_row(a,4,20);
    cell(a,4,0,1,S_("项目")); cell(a,4,1,1,S_("内容"));
    cell(a,4,4,1,S_("指标")); cell(a,4,5,1,S_("汇总"));
    close_row(a);
    open_row(a,5,0); cell(a,5,0,0,S_("计算机名称")); cell(a,5,1,0,name);
    cell(a,5,4,6,S_("数据工作表数")); cell(a,5,5,6,cardGroups); close_row(a);
    open_row(a,6,0); cell(a,6,0,0,S_("系统计算机名")); cell(a,6,1,0,data->computer);
    cell(a,6,4,6,S_("总记录数")); cell(a,6,5,6,cardTotal); close_row(a);
    W formatted[60];
    format_moment(formatted,ENDOF(formatted),&data->started);
    open_row(a,7,0); cell(a,7,0,0,S_("开始时间")); cell(a,7,1,0,formatted);
    cell(a,7,4,6,S_("含提示/异常分组")); cell(a,7,5,issueGroups?5u:6u,cardIssues); close_row(a);
    format_moment(formatted,ENDOF(formatted),&data->finished);
    item(a,8,S_("完成时间"),formatted);
    format_moment(formatted,ENDOF(formatted),saved);
    item(a,9,S_("保存时间"),formatted);
    format_duration(formatted,ENDOF(formatted),data->durationMs);
    item(a,10,S_("耗时"),formatted);
    item(a,11,S_("时间来源"),S_("本机系统时钟，显示 UTC 偏移"));
    item(a,12,S_("工具版本"),COLLECTOR_VERSION);
    item(a,13,S_("版权信息"),S_("胡明尧"));
    item(a,14,S_("核查提示"),VERIFY_NOTICE);
    open_row(a,15,20);
    cell(a,15,0,1,S_("数据分组")); cell(a,15,1,1,S_("状态"));
    cell(a,15,2,1,S_("记录数")); cell(a,15,3,1,S_("说明"));
    cell(a,15,4,1,S_("工作表导航"));
    close_row(a);
    for(U i=0;i<listed;i++) {
        const Section *s=sections[i];
        U r=16+i;
        S st=status25(s);
        W nav[64]={0};
        copy(nav,ENDOF(nav),S_("Sheet "));
        number(nav,ENDOF(nav),i+2,0);
        append(nav,ENDOF(nav),S_(" · "));
        append(nav,ENDOF(nav),s->title);
        open_row(a,r,length(s->note)>55 ? 35 : 0);
        cell(a,r,0,0,s->title);
        cell(a,r,1,status_style(st,0),st);
        number_cell(a,r,2,s->used);
        cell(a,r,3,0,s->note);
        cell(a,r,4,6,nav);
        close_row(a);
    }
    U metadata=17+listed;
    item(a,metadata,S_("系统架构"),architecture_name(host_arch()));
    item(a,metadata+1,S_("采集程序架构"),COLLECTOR_ARCH);
    item(a,metadata+2,S_("整体采集状态"),data->cancelled ? S_("已取消，保留本次已取得结果") :
        data->partial ? S_("部分采集，详见分组或排查摘要") : data->snapshot ? S_("历史快照，非实时查询") : S_("已完成"));
    U last=metadata+2;
    item(a,++last,S_("保管提示"),S_("含本机资产信息，仅供授权核查。报告未加密，请妥善保管，未经授权不得外传。"));
    for(U k=0;k<SECTIONS;k++) if(data->refreshed[k][0]) {
        W label[100];copy(label,100,S_("单组刷新时间 · "));append(label,100,data->sections[k].title);
        item(a,++last,label,data->refreshed[k]);
    }
    if(data->searchTerms) item(a,++last,data->audit==REPORT_AUDIT?S_("历史文件快照范围（含命中明细）"):S_("文件搜索条件"),data->searchTerms);
    end_sheet(a,ENDOF(widths),last,0);
}
static U text_display_width(S text) {
    U w=0;
    for(S p=text;p && *p && *p!='\n' && *p!='\r';p++) {
        w+=*p>=0x2e80 ? 2u : 1u;
        if(w>=88) break;
    }
    return w;
}
static void compute_widths(const Section *s,U firstRow,U count,I audit,U *widths) {
    U defaults[]={32,28,36,25,24,30,42,50,68};
    for(U c=0;c<s->cols && c<MAX_COLS;c++) widths[c]=defaults[c];
    if(audit) { widths[0]=30; widths[1]=31; widths[2]=84; }
    else if(s->cols==NET_COLUMNS) { widths[2]=24; widths[3]=26; widths[4]=18; widths[5]=25; widths[6]=30; widths[7]=15; }
    else if(s->cols==3) { widths[0]=28; widths[1]=45; widths[2]=68; }
    /* Auto-calculate column widths from actual header + sampled content (up to 500 rows). */
    U sample=count>500u ? 500u : count;
    for(U c=0;c<s->cols && c<MAX_COLS;c++) {
        U best=text_display_width(s->headers[c])+4;
        for(U i=0;i<sample;i++) {
            U w=text_display_width(s->rows[firstRow+i].values[c])+3;
            if(w>best) best=w;
        }
        if(best<12) best=12;
        if(best>78) best=78;
        widths[c]=best;
    }
}
static U fit_wrapped(const Record *r,const U *width,U cols) {
    U maxLines=1;
    for(U c=0;c<cols;c++) {
        U lines=1,current=0;
        for(S p=r->values[c];*p;p++) {
            if(*p=='\n') { lines++; current=0; }
            else if(*p!='\r') {
                current+=*p>=0x2e80 ? 2u : 1u;
                if(current>=width[c]-2) { lines++; current=0; }
            }
            if(lines>=8) break;
        }
        if(lines>maxLines) maxLines=lines;
    }
    return maxLines>1 ? 16*maxLines+2 : 0;
}
static void section_slice_sheet(Archive *a,U index,const Section *s,U firstRow,U count,I audit) {
    U widths[MAX_COLS];
    compute_widths(s,firstRow,count,audit,widths);
    begin_sheet(a,index,widths,s->cols,1);
    open_row(a,1,22);
    for(U c=0;c<s->cols;c++) cell(a,1,c,1,s->headers[c]);
    close_row(a);
    for(U i=0;i<count && a->good;i++) {
        U row=i+2;
        const Record *r=&s->rows[firstRow+i];
        U baseStyle=row%2?3u:0u;
        open_row(a,row,fit_wrapped(r,widths,s->cols));
        for(U c=0;c<s->cols;c++) {
            U st=(c==1 || c==2 || c==5) ? status_style(r->values[c],baseStyle) : baseStyle;
            cell(a,row,c,st,r->values[c]);
        }
        close_row(a);
    }
    end_sheet(a,s->cols,count+1,1);
}
static void hit_sheet(Archive *a,U index,const Section *s,const Dataset *data,AuditCursor *cursor) {
    static const U widths[]={28,24,40,24,90};
    begin_sheet(a,index,widths,s->cols,1);
    open_row(a,1,22);
    for(U i=0;i<s->cols;i++) cell(a,1,i,1,s->headers[i]);
    close_row(a);
    for(U i=0;i<s->used && a->good;i++) {
        AuditHit hit={0};
        if(!next_audit_hit(data,cursor,&hit)) { a->good=0; return; }
        U row=i+2;
        U baseStyle=row%2?3u:0u;
        open_row(a,row,0);
        cell(a,row,0,baseStyle,hit.query);
        cell(a,row,1,baseStyle,hit.area);
        cell(a,row,2,baseStyle,hit.name);
        cell(a,row,3,status_style(hit.state,baseStyle),hit.state);
        cell(a,row,4,baseStyle,hit.value);
        close_row(a);
    }
    end_sheet(a,s->cols,s->used+1,1);
}
I write_xlsx(H file,const Dataset *data,S name,const Moment *saved) {
    Archive *a=alloc(sizeof(*a));
    if(!a) return 0;
    init_archive(a,file,saved);
    Section *g=0;
    static S const hitTitles[]={S_("命中明细"),S_("命中明细 2"),S_("命中明细 3"),S_("命中明细 4")};
    static S const fileTitles[]={S_("文件搜索"),S_("文件搜索 2"),S_("文件搜索 3"),S_("文件搜索 4"),
        S_("文件搜索 5"),S_("文件搜索 6"),S_("文件搜索 7"),S_("文件搜索 8")};
    const Section *sections[48];
    U sliceStart[48]={0}, sliceLen[48]={0};
    U pages=data->audit==REPORT_AUDIT ?
        (data->hitCount ? 1+(data->hitCount-1)/HIT_PAGE_ROWS : 1) : 0;
    Section *details=pages && pages<=HIT_PAGES ? alloc(sizeof(*details)*pages) : 0;
    if(pages && !details) { release(a); return 0; }
    Section *fileParts=0;
    U count=0;
    if(data->audit==REPORT_AUDIT) {
        sections[count]=&data->sections[0]; sliceLen[count]=data->sections[0].used; count++;
        U remaining=data->hitCount;
        for(U i=0;i<pages;i++) {
            Section *s=&details[i];
            *s=(Section){.title=hitTitles[i],.cols=5,
                .headers={S_("关键字"),S_("匹配范围"),S_("名称或标识"),S_("命中状态"),S_("采集依据")}};
            s->used=remaining<HIT_PAGE_ROWS ? remaining : HIT_PAGE_ROWS;
            remaining-=s->used;
            if(data->partial) note(s,S_("该表列出本次成功读取的数据中的全部命中。请核对专项排查摘要的来源说明"));
            sections[count]=s; sliceLen[count]=s->used; count++;
        }
    } else if(data->audit==REPORT_FILES) {
        sections[count]=&data->sections[SEARCH_SCOPE]; sliceLen[count]=data->sections[SEARCH_SCOPE].used; count++;
        const Section *fl=&data->sections[FILES];
        U fPages=fl->used ? 1+(fl->used-1)/FILE_SHEET_ROWS : 1;
        if(fPages>MAX_FILE_SHEETS) fPages=MAX_FILE_SHEETS;
        if(fPages==1) {
            sections[count]=fl; sliceStart[count]=0; sliceLen[count]=fl->used; count++;
        } else {
            fileParts=alloc(sizeof(*fileParts)*fPages);
            if(!fileParts) { release(details); release(a); return 0; }
            for(U i=0;i<fPages;i++) {
                fileParts[i]=*fl;
                fileParts[i].title=fileTitles[i];
                U offset=i*FILE_SHEET_ROWS;
                U take=fl->used-offset>FILE_SHEET_ROWS ? FILE_SHEET_ROWS : fl->used-offset;
                fileParts[i].used=take;
                sections[count]=&fileParts[i];
                sliceStart[count]=offset;
                sliceLen[count]=take;
                count++;
            }
        }
    } else {
        g=map_groups(data);if(!g){release(a);return 0;}
        for(U i=0;i<GROUPS;i++) { sections[count]=&g[i]; sliceLen[count]=g[i].used; count++; }
    }
    Section full={.title=S_("采集完整性"),.cols=4,.headers={S_("分组"),S_("状态"),S_("记录数"),S_("说明")}};
    for(U j=0;j<count;j++){
        const Section *s=sections[j];W n[24]={0};number(n,24,s->used,0);
        add(&full,(const S[]){s->title,data->cancelled?S_("已取消"):status25(s),n,s->note});
    }
    if(full.used!=count){drop_groups(g);free_section(&full);release(fileParts);release(details);release(a);return 0;}
    sections[count]=&full; sliceLen[count]=full.used; count++;
    content_types(a,count+1);
    root_relationship(a);
    workbook(a,sections,count);
    styles(a);
    overview(a,data,name,saved,sections,count);
    AuditCursor cursor={0};
    for(U i=0;i<count && a->good;i++) {
        if(pages && i>0 && i<=pages) hit_sheet(a,i+2,sections[i],data,&cursor);
        else section_slice_sheet(a,i+2,sections[i],sliceStart[i],sliceLen[i],data->audit==REPORT_AUDIT);
    }
    drop_groups(g);free_section(&full);
    I completed=finish_archive(a);
    release(a);
    release(fileParts);
    release(details);
    return completed;
}
I write_utf8_text(H file,S text) {
    if(!text) return 0;
    B buf[2048];
    U used=0;
    for(size_t i=0;text[i];i++) {
        U ch=text[i];
        if(ch>=0xd800 && ch<=0xdbff && text[i+1]>=0xdc00 && text[i+1]<=0xdfff)
            ch=0x10000+((ch-0xd800)<<10)+(text[++i]-0xdc00);
        else if(ch>=0xd800 && ch<=0xdfff) ch=0xfffd;
        if(used+4>sizeof(buf)) {
            if(!direct_write(file,buf,used)) return 0;
            used=0;
        }
        if(ch<128) buf[used++]=(B)ch;
        else if(ch<2048) { buf[used++]=(B)(0xc0|(ch>>6)); buf[used++]=(B)(0x80|(ch&63)); }
        else if(ch<0x10000) {
            buf[used++]=(B)(0xe0|(ch>>12)); buf[used++]=(B)(0x80|((ch>>6)&63)); buf[used++]=(B)(0x80|(ch&63));
        } else {
            buf[used++]=(B)(0xf0|(ch>>18)); buf[used++]=(B)(0x80|((ch>>12)&63));
            buf[used++]=(B)(0x80|((ch>>6)&63)); buf[used++]=(B)(0x80|(ch&63));
        }
    }
    if(used && !direct_write(file,buf,used)) return 0;
    return FlushFileBuffers(file);
}
