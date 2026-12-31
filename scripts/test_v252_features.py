"""End-to-end verification for V2.5.2 features:
- DEFLATE XLSX compression, KPI cards, navigation, print setup, styles
- Field-level history comparison (upgrade/downgrade/service/driver/IP/patch/identity/ignore-time) + diff XLSX export
- Linux file search index reuse, incremental refresh, folder search, excluded dirs, offline baseline & security assessment
- C-level verification of pe_inspect (real PE version + synthetic PKCS#7 signer), long paths (>300 chars), >20k retention, folder/exclude search, and snapshot_collect_matches
"""
import json
import os
import shutil
import struct
import subprocess
import tempfile
import zipfile
from pathlib import Path
from xml.etree import ElementTree as ET
import openpyxl

ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / "fixtures"
VER_FULL = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
VER_SHORT = ".".join(VER_FULL.split(".")[:3])

def test_xlsx_compression_and_formatting():
    xlsx = FIXTURES / "mock0.xlsx"
    assert xlsx.exists(), "Run rebuild-and-test.sh with PCCHECK_FIXTURES first"
    with zipfile.ZipFile(xlsx) as z:
        assert z.testzip() is None
        infos = z.infolist()
        assert all(i.compress_type == zipfile.ZIP_DEFLATED for i in infos), [i.compress_type for i in infos]
        raw_total = sum(i.file_size for i in infos)
        comp_total = sum(i.compress_size for i in infos)
        ratio = raw_total / max(1, comp_total)
        assert ratio > 3.0, f"Expected >3x DEFLATE compression, got {ratio:.2f}x"
        wb_xml = z.read("xl/workbook.xml").decode("utf-8")
        assert "_xlnm.Print_Titles" in wb_xml
        sheet1 = z.read("xl/worksheets/sheet1.xml").decode("utf-8")
        assert 'orientation="landscape"' in sheet1
        assert "胡明尧" in sheet1 and "&amp;P" in sheet1
    wb = openpyxl.load_workbook(xlsx)
    ov = wb["报告概览"]
    assert ov["E2"].value == "首页数据统计卡片"
    assert ov["E5"].value == "数据工作表数"
    assert ov["E15"].value == "工作表导航"
    sec = wb["安全配置"]
    sec_rows = list(sec.values)
    assert any(r[0] == "安全状态综合评估" and r[1] == "综合评级" for r in sec_rows), sec_rows[-5:]
    print(f"[PASS] XLSX DEFLATE ({raw_total} -> {comp_total} bytes, {ratio:.2f}x), KPI cards, print setup, security assessment")

def build_mock_report(path, host, cpu, mac, sw_rows, svc_rows, drv_rows, net_rows, kb_rows, port_rows):
    """Build a valid PCCheck-format DEFLATE XLSX report for field-level history diff tests."""
    wb = openpyxl.Workbook()
    ov = wb.active
    ov.title = "报告概览"
    ov.append(["项目", "内容"])
    ov.append(["系统计算机名", host])
    ov.append(["开始时间", "2026-12-01 10:00:00 +08:00"])
    ov.append(["版权信息", "胡明尧"])
    for title, headers, rows in [
        ("硬件信息", ["类别", "项目", "信息"], [["处理器", "CPU", cpu], ["主机", "整机型号", "Model-X"]]),
        ("已安装软件", ["软件名称", "登记版本", "发布者", "安装范围", "安装时间（登记）", "核查状态", "核查路径", "核查依据"], sw_rows),
        ("系统服务", ["服务名", "显示名称", "运行状态"], svc_rows),
        ("设备驱动", ["设备", "驱动厂商", "版本", "驱动日期", "INF"], drv_rows),
        ("网络配置", ["网卡", "状态", "MAC", "IPv4", "子网前缀", "默认网关", "DNS", "IPv4 DHCP", "IPv6 / 前缀"], net_rows),
        ("系统补丁", ["类别", "对象", "本机信息"], kb_rows),
        ("端口状态", ["端口", "协议", "状态", "地址", "PID", "快照时间"], port_rows),
    ]:
        ws = wb.create_sheet(title)
        ws.append(headers)
        for r in rows:
            ws.append(r)
    # Re-serialize as inlineStr DEFLATE XLSX matching PCCheck format
    ns = "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
    rel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
    pkg = "http://schemas.openxmlformats.org/package/2006/relationships"
    def esc(s):
        return str(s).replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace('"', "&quot;")
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as z:
        types = [
            '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">',
            '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>',
            '<Default Extension="xml" ContentType="application/xml"/>',
            '<Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>',
        ]
        wb_xml = [f'<workbook xmlns="{ns}" xmlns:r="{rel}"><sheets>']
        rels = [f'<Relationships xmlns="{pkg}">']
        for idx, name in enumerate(wb.sheetnames, 1):
            types.append(f'<Override PartName="/xl/worksheets/sheet{idx}.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>')
            wb_xml.append(f'<sheet name="{esc(name)}" sheetId="{idx}" r:id="rId{idx}"/>')
            rels.append(f'<Relationship Id="rId{idx}" Type="{rel}/worksheet" Target="worksheets/sheet{idx}.xml"/>')
            s_xml = [f'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><worksheet xmlns="{ns}"><sheetData>']
            for ri, row in enumerate(wb[name].iter_rows(values_only=True), 1):
                s_xml.append(f'<row r="{ri}">')
                for ci, val in enumerate(row):
                    ref = chr(65 + ci) + str(ri)
                    s_xml.append(f'<c r="{ref}" t="inlineStr"><is><t xml:space="preserve">{esc(val or "")}</t></is></c>')
                s_xml.append("</row>")
            s_xml.append("</sheetData></worksheet>")
            z.writestr(f"xl/worksheets/sheet{idx}.xml", "".join(s_xml))
        z.writestr("[Content_Types].xml", '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>' + "".join(types) + "</Types>")
        z.writestr("_rels/.rels", f'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Relationships xmlns="{pkg}"><Relationship Id="rId1" Type="{rel}/officeDocument" Target="xl/workbook.xml"/></Relationships>')
        z.writestr("xl/workbook.xml", '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>' + "".join(wb_xml) + "</sheets></workbook>")
        z.writestr("xl/_rels/workbook.xml.rels", '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>' + "".join(rels) + "</Relationships>")

def test_field_level_history_diff_and_export():
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)
        old_x = d / "old.xlsx"
        new_x = d / "new.xlsx"
        diff_x = d / "diff_out.xlsx"
        build_mock_report(
            old_x, "PC-01", "Intel i7", "02-00-00-00-00-01",
            sw_rows=[
                ["示例软件", "1.0", "VendorA", "本机 64 位", "2026-01-01", "有文件依据", "C:\\A.exe", "ok"],
                ["旧版工具", "3.2", "VendorB", "本机 64 位", "2026-01-01", "有文件依据", "C:\\B.exe", "ok"],
            ],
            svc_rows=[["W3SVC", "Web 服务", "已停止"]],
            drv_rows=[["网卡驱动", "NetCorp", "1.2.3.4", "2026-01-01", "oem1.inf"]],
            net_rows=[["以太网", "已连接", "02-00-00-00-00-01", "192.0.2.10", "24", "192.0.2.1", "192.0.2.53", "已启用", ""]],
            kb_rows=[["补丁 KB", "KB5000001", "Security"]],
            port_rows=[["80", "TCP", "监听中", "0.0.0.0", "100", "2026-12-01 10:00:00"]],
        )
        build_mock_report(
            new_x, "PC-01", "AMD Ryzen", "02-00-00-00-00-99",
            sw_rows=[
                ["示例软件", "2.0", "VendorA", "本机 64 位", "2026-01-01", "有文件依据", "C:\\A.exe", "ok"],
                ["旧版工具", "3.0", "VendorB", "本机 64 位", "2026-01-01", "有文件依据", "C:\\B.exe", "ok"],
            ],
            svc_rows=[["W3SVC", "Web 服务", "正在运行"]],
            drv_rows=[["网卡驱动", "NetCorp", "1.5.0.0", "2026-11-01", "oem1.inf"]],
            net_rows=[["以太网", "已连接", "02-00-00-00-00-99", "192.0.2.99", "24", "192.0.2.1", "1.1.1.1", "已启用", ""]],
            kb_rows=[["补丁 KB", "KB5000001", "Security"], ["补丁 KB", "KB5099999", "Security"]],
            port_rows=[["80", "TCP", "监听中", "0.0.0.0", "100", "2026-12-28 11:00:00"]],
        )
        src = (ROOT / "USB/历史对比.html").read_text().split("<script>")[1].split("</script>")[0]
        shim = r"""
const fs=require("fs"),assert=require('assert');
class DOMParser{
 parseFromString(s){
 let doc=JSON.parse(require('child_process').execFileSync('python3',['-c',`
import sys,json,xml.etree.ElementTree as T
x=T.fromstring(sys.stdin.read())
print(json.dumps(dict(sheets=[i.attrib for i in x.findall('.//{*}sheet')],rows=[[[c.tag.split('}')[-1],c.get('t'),''.join(c.itertext())] for c in r] for r in x.findall('.//{*}sheetData/{*}row')])))
`],{input:s,maxBuffer:80000000}));
 return {querySelector:()=>null,querySelectorAll:t=>t==='sheet'?doc.sheets.map(x=>({getAttribute:y=>x[y]})):doc.rows.map(r=>({children:r.map(([localName,v,textContent])=>({localName,textContent,getAttribute:y=>v}))}))}
 }}
let map={};function Option(){}
let document={getElementById:id=>map[id]??=( {value:'',checked:id==='ignoreTime',add(){},replaceChildren(){},insertRow(){return {insertCell(){return {}}}}} )};
"""
        runner = f"""
(async()=>{{
 function f(name){{let b=fs.readFileSync(name);return {{size:b.length,arrayBuffer:()=>b.buffer.slice(b.byteOffset,b.byteOffset+b.length)}}}}
 $('older').files=[f({json.dumps(str(old_x))})];
 $('newer').files=[f({json.dumps(str(new_x))})];
 await $('start').onclick();
 assert(!$('view').hidden, $('message').textContent);
 assert($('identity').textContent.includes('告警'), $('identity').textContent);
 const kinds = new Map(changes.map(r=>[r[0]+':'+r[2], r[1]]));
 assert.equal(kinds.get('已安装软件:示例软件 (本机 64 位)'), '版本升级', JSON.stringify(changes));
 assert.equal(kinds.get('已安装软件:旧版工具 (本机 64 位)'), '版本降级', JSON.stringify(changes));
 assert.equal(kinds.get('系统服务:W3SVC'), '状态变化', JSON.stringify(changes));
 assert.equal(kinds.get('设备驱动:网卡驱动 (oem1.inf)'), '驱动版本变化', JSON.stringify(changes));
 assert.equal(kinds.get('网络配置:以太网'), 'IP/DNS变化', JSON.stringify(changes));
 assert.equal(kinds.get('系统补丁:KB5099999'), '新增补丁', JSON.stringify(changes));
 assert(!changes.some(r=>r[0]==='端口状态'), 'Volatile timestamp should be ignored: '+JSON.stringify(changes));
 const outBytes = buildDiffXlsx(lastMeta, changes);
 fs.writeFileSync({json.dumps(str(diff_x))}, Buffer.from(outBytes));
}})().catch(e=>{{console.error(e);process.exitCode=1}})
"""
        js = d / "run.js"
        js.write_text(shim + src + "\n" + runner)
        subprocess.run(["node", str(js)], check=True, timeout=60)
        wb = openpyxl.load_workbook(diff_x)
        assert wb.sheetnames == ["差异概览", "差异明细"]
        rows = list(wb["差异明细"].values)
        assert any(r[1] == "版本升级" and "1.0" in r[3] and "2.0" in r[4] for r in rows), rows
        print(f"[PASS] Field-level history diff (upgrade/downgrade/service/driver/IP-DNS/patch/identity/ignore-time) + exported diff XLSX ({len(rows)-1} rows)")

def test_linux_index_reuse_folder_exclude_baseline():
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp) / "usb"
        shutil.copytree(ROOT / "USB", d, ignore=shutil.ignore_patterns("*.xlsx"))
        scan_root = Path(tmp) / "scan_tree"
        (scan_root / "sub_match_dir").mkdir(parents=True)
        (scan_root / "excluded_dir").mkdir(parents=True)
        (scan_root / "sub_match_dir" / "alpha.txt").write_text("hello")
        (scan_root / "excluded_dir" / "secret.txt").write_text("secret")
        (d / "baseline.txt").write_text("# test baseline\nbash\nKB9999999_MISSING\n")
        # 1) Test baseline + security assessment on `run`
        res = subprocess.run(["sh", str(d / "Linux/run.sh")], capture_output=True, text=True, timeout=60)
        assert res.returncode == 0, res.stderr
        rep = sorted((d / "Reports").glob("*.xlsx"))[-1]
        wb = openpyxl.load_workbook(rep)
        sec_rows = list(wb["安全配置"].values)
        assert any(r[0] == "离线补丁基线" and r[1] == "KB9999999_MISSING" and "缺失" in r[2] for r in sec_rows), sec_rows
        assert any(r[0] == "安全状态综合评估" and r[1] == "综合评级" for r in sec_rows), sec_rows
        # 2) Test interactive index reuse + folder search + exclude dir
        inp = (
            "8\n1\n"                          # enable index reuse
            "8\n2\nall\n"                     # target = files + dirs
            "3\n1\nsub_match_dir\n*.txt\n\n" + str(scan_root) + "\n"  # first search builds index
            "3\n1\n*.txt\n\n" + str(scan_root) + "\n"                 # second search reuses index
            "8\n3\n" + str(scan_root / "excluded_dir") + "\n"         # add exclude dir
            "3\n1\n*.txt\n\n" + str(scan_root) + "\n"                 # third search excludes excluded_dir
            "0\n"
        )
        res2 = subprocess.run(["sh", str(d / "Linux/start.sh")], input=inp, capture_output=True, text=True, timeout=60)
        assert res2.returncode == 0, (res2.stdout, res2.stderr)
        reports = sorted((d / "Reports").glob("*_文件*.xlsx"))
        assert len(reports) == 3, reports
        wb1, wb2, wb3 = [openpyxl.load_workbook(r) for r in reports]
        rows1 = list(wb1["文件搜索"].values)
        assert any(r[0] == "sub_match_dir" and r[2] == "<文件夹>" for r in rows1), rows1
        assert any(r[0] == "secret.txt" for r in rows1), rows1
        scope2 = list(wb2["搜索范围"].values)
        assert any("[快照复用]" in str(r[5]) for r in scope2), scope2
        rows3 = list(wb3["文件搜索"].values)
        assert not any(r[0] == "secret.txt" for r in rows3), rows3
        assert any(r[0] == "alpha.txt" for r in rows3), rows3
        with zipfile.ZipFile(reports[0]) as z:
            assert z.testzip() is None
            assert any(i.compress_type == zipfile.ZIP_DEFLATED for i in z.infolist())
        print("[PASS] Linux index reuse, folder search (<文件夹>), excluded dirs, DEFLATE XLSX, baseline.txt, security assessment")

def test_c_engine_pe_longpath_20k_folder():
    """Compile and run a focused C harness directly exercising pe_inspect, extend_local_path, >20k retention, folder/exclude search, snapshot_collect_matches, and v2.5.3 zero-hit status + work-stealing."""
    real_pe = ROOT / f"rebuilt/电脑基础信息核查软件-v{VER_SHORT}-x64.exe"
    assert real_pe.exists()
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)
        # Create a synthetic signed PE (valid DOS+PE+DataDirectory[4] WIN_CERTIFICATE with PKCS#7 CN="Test Code Signer")
        signed_pe = bytearray(real_pe.read_bytes())
        pe_off = struct.unpack_from("<I", signed_pe, 60)[0]
        opt_off = pe_off + 24
        dd_off = opt_off + 112  # PE32+
        # Pad to 8-byte alignment
        while len(signed_pe) % 8:
            signed_pe.append(0)
        sec_off = len(signed_pe)
        cn = b"Test Code Signer"
        # Minimal ASN.1 sequence containing OID 2.5.4.3 (06 03 55 04 03) + UTF8String (0c len bytes)
        pkcs7 = b"\x30\x20" + b"\x06\x03\x55\x04\x03\x0c" + bytes([len(cn)]) + cn
        cert_len = 8 + len(pkcs7)
        win_cert = struct.pack("<IHH", cert_len, 0x0200, 0x0002) + pkcs7
        signed_pe.extend(win_cert)
        struct.pack_into("<II", signed_pe, dd_off + 32, sec_off, len(win_cert))
        signed_path = d / "signed.exe"
        signed_path.write_bytes(signed_pe)

        # Create adversarial malformed PEs: tiny optSize, huge secOff, and BiDi+CRLF signer CN
        bad_opt_path = d / "bad_opt.exe"
        bad_opt = bytearray(real_pe.read_bytes())
        struct.pack_into("<H", bad_opt, pe_off + 20, 8)  # tiny optSize < minOpt
        bad_opt_path.write_bytes(bad_opt)

        bad_sec_path = d / "bad_sec.exe"
        bad_sec = bytearray(real_pe.read_bytes())
        struct.pack_into("<II", bad_sec, dd_off + 32, 0x7fffffff, 4096)  # out-of-range secOff
        bad_sec_path.write_bytes(bad_sec)

        bidi_pe = bytearray(real_pe.read_bytes())
        while len(bidi_pe) % 8:
            bidi_pe.append(0)
        bsec_off = len(bidi_pe)
        evil_cn = "Evil\u202eSigner\r\nFake".encode("utf-8")
        bpkcs7 = b"\x30\x30" + b"\x06\x03\x55\x04\x03\x0c" + bytes([len(evil_cn)]) + evil_cn
        bwin_cert = struct.pack("<IHH", 8 + len(bpkcs7), 0x0200, 0x0002) + bpkcs7
        bidi_pe.extend(bwin_cert)
        struct.pack_into("<II", bidi_pe, dd_off + 32, bsec_off, len(bwin_cert))
        bidi_path = d / "bidi_signed.exe"
        bidi_path.write_bytes(bidi_pe)

        harness = d / "test_engine.c"
        harness.write_text(f"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#define CORE_BUILD 1
#define COLLECTOR_VERSION_WIDE L"{VER_FULL}"
#include "{ROOT}/src/model.h"

/* Minimal Win32 shims backed by real POSIX files for pe_inspect and virtual tree for filefind */
H heap = (H)1;
I slow_search=0, allow_roles=0, allow_copy=0, low_impact=0, removable_only=0, no_pe_inspect=0;
static U g_err = 0, g_mem_load = 30, g_bg_enter = 0, g_bg_exit = 0;
void *alloc(size_t n) {{ return calloc(1, n); }}
void release(void *p) {{ free(p); }}
I cancelled(const U *s) {{ return s && *s; }}
size_t length(S s) {{ size_t n=0; if(!s) return 0; while(s[n]) n++; return n; }}
I prefix(S a,S b) {{ while(*b) if(*a++!=*b++) return 0; return 1; }}
void copy(W *d,size_t l,S s) {{ if(!l)return; size_t i=0; if(s) while(i+1<l && s[i]) {{ d[i]=s[i]; i++; }} d[i]=0; }}
void append(W *d,size_t l,S s) {{ size_t at=length(d); if(at<l) copy(d+at,l-at,s); }}
void append_char(W *d,size_t l,W c) {{ size_t at=length(d); if(at+1<l) {{ d[at]=c; d[at+1]=0; }} }}
void number(W *d,size_t l,Q n,U pad) {{
    W t[24],o[25]; U u=0; do {{ t[u++]=(W)('0'+n%10); n/=10; }} while(n);
    while(u<pad&&u<24) t[u++]='0'; U a=0; while(u) o[a++]=t[--u]; o[a]=0; append(d,l,o);
}}
void note(Section *s,S m) {{ append(s->note,ENDOF(s->note),m); }}
void add(Section *s,const S *row) {{
    U lim = s->maxRows ? s->maxRows : MAX_ROWS;
    if(s->used >= lim) return;
    if(s->used == s->capacity) {{
        U nc = s->capacity ? s->capacity + 4096 : 64;
        if(nc > lim) nc = lim;
        s->rows = realloc(s->rows, nc * sizeof(Record));
        memset(s->rows + s->capacity, 0, (nc - s->capacity) * sizeof(Record));
        s->capacity = nc;
    }}
    Record *r = &s->rows[s->used++];
    for(U c=0;c<s->cols;c++) {{
        size_t n = length(row[c]);
        r->values[c] = calloc(n+1, sizeof(W));
        memcpy(r->values[c], row[c], (n+1)*sizeof(W));
    }}
}}
void free_section(Section *s) {{
    for(U i=0;i<s->used;i++) for(U c=0;c<s->cols;c++) free(s->rows[i].values[c]);
    free(s->rows); memset(s,0,sizeof(*s));
}}
void free_dataset(Dataset *d) {{ if(!d) return; for(U i=0;i<SECTIONS;i++) free_section(&d->sections[i]); free(d->searchTerms); free(d); }}
void current_moment(Moment *m) {{ memset(m,0,sizeof(*m)); m->local.year=2026; m->local.month=12; m->local.day=29; }}
Q begin_snapshot(Dataset *d) {{ current_moment(&d->started); return 1000; }}
void finish_snapshot(Dataset *d,Q t) {{ current_moment(&d->finished); d->durationMs=10; (void)t; }}
void format_moment(W *o,size_t c,const Moment *m) {{ (void)m; copy(o,c,S_("2026-12-29 12:00:00 +08:00")); }}
void format_file_time(W *o,size_t c,const FILETIME *f) {{ (void)f; copy(o,c,S_("2026-12-29 12:00:00 +08:00")); }}
I CompareStringOrdinal(S a,I na,S b,I nb,I ign) {{
    (void)ign;
    if(na<0) na=(I)length(a);
    if(nb<0) nb=(I)length(b);
    if(na!=nb) return na<nb?1:3;
    for(I i=0;i<na;i++) {{
        W x=a[i], y=b[i];
        if(x>='A'&&x<='Z') x+=32;
        if(y>='A'&&y<='Z') y+=32;
        if(x!=y) return x<y?1:3;
    }}
    return 2;
}}
U GetLastError(void) {{ return g_err; }}
void SetLastError(U e) {{ g_err=e; }}
Q GetTickCount64(void) {{ return 5000; }}
void Sleep(U ms) {{ (void)ms; }}
U GetComputerNameW(W *o,U *n) {{ copy(o,*n,S_("TEST")); *n=4; return 1; }}
U GetLogicalDrives(void) {{ return 1u<<2; }}
U QueryDosDeviceW(S d,W *o,U c) {{ (void)d; copy(o,c,S_("\\\\Device\\\\HarddiskVolume1")); return 22; }}
U GetDriveTypeW(S r) {{ (void)r; return DRIVE_FIXED; }}
I GetDiskFreeSpaceExW(S r,Q *a,Q *t,Q *f) {{ (void)r;(void)a;(void)t;(void)f; return 1; }}
void GetNativeSystemInfo(SYSINFO *s) {{ s->arch=9; s->processors=4; }}
I GlobalMemoryStatusEx(MEMSTAT *m) {{ m->load=g_mem_load; return 1; }}
U host_arch(void) {{ return 9; }}
I windows_server(void) {{ return 0; }}
S architecture_name(U a) {{ (void)a; return S_("x64"); }}
void initial_dir(W *p,size_t s) {{ copy(p,s,S_("C:\\\\App")); }}
I is_cloud_path(S p) {{ (void)p; return 0; }}
I local_disk(S r) {{ return r[0]=='C' && r[1]==':' && r[2]=='\\\\' && !r[3]; }}
I extend_local_path(S input,W *out,size_t cap) {{
    size_t len=length(input);
    if(!len || len>=cap) return 0;
    if(len>=248 && input[1]==':' && input[2]=='\\\\') {{
        if(len+5>cap) return 0;
        out[0]='\\\\'; out[1]='\\\\'; out[2]='?'; out[3]='\\\\';
        memcpy(out+4,input,(len+1)*sizeof(W));
        return 1;
    }}
    memcpy(out,input,(len+1)*sizeof(W));
    return 1;
}}
static int g_verify_is_file = 0;
I verify_local_item(S in,W *out,size_t cap,I *isDir) {{
    copy(out,cap,in);
    *isDir = !g_verify_is_file;
    return 1;
}}
I normalize_local_dir(S in,W *out,size_t cap) {{ copy(out,cap,in); return 1; }}
I MultiByteToWideChar(U cp,U fl,const char *src,I sl,W *dst,I dl) {{
    (void)cp;(void)fl;
    /* Decode UTF-8 properly for adversarial BiDi RLO tests */
    I di = 0, si = 0;
    while(si < sl && di < dl) {{
        unsigned char c = (unsigned char)src[si];
        if(c < 0x80) {{ dst[di++] = c; si++; }}
        else if((c & 0xe0) == 0xc0 && si+1 < sl) {{
            dst[di++] = (W)(((c & 0x1f)<<6) | (src[si+1] & 0x3f)); si += 2;
        }} else if((c & 0xf0) == 0xe0 && si+2 < sl) {{
            dst[di++] = (W)(((c & 0x0f)<<12) | ((src[si+1] & 0x3f)<<6) | (src[si+2] & 0x3f)); si += 3;
        }} else {{ dst[di++] = '?'; si++; }}
    }}
    return di;
}}
/* Real file I/O for pe_inspect */
static const char *g_real_path = "{signed_path}";
H CreateFileW(S p,U a,U sh,void *sec,U cr,U fl,H t) {{ (void)p;(void)a;(void)sh;(void)sec;(void)cr;(void)fl;(void)t; FILE *f=fopen(g_real_path,"rb"); return f?(H)f:BAD_HANDLE; }}
U GetFileType(H f) {{ (void)f; return 1; }}
I ReadFile(H f,void *b,U n,U *got,void *ov) {{ (void)ov; *got=(U)fread(b,1,n,(FILE*)f); return 1; }}
I SetFilePointerEx(H f,int64_t off,int64_t *np,U o) {{ (void)np;(void)o; return fseek((FILE*)f,(long)off,SEEK_SET)==0; }}
I CloseHandle(H f) {{ if(f==(H)1) return 1; return fclose((FILE*)f)==0; }}
I CryptAcquireContextW(UP *p,S a,S b,U t,U f) {{ (void)p;(void)a;(void)b;(void)t;(void)f; return 0; }}
I CryptCreateHash(UP p,U a,UP k,U f,UP *h) {{ (void)p;(void)a;(void)k;(void)f;(void)h; return 0; }}
I CryptHashData(UP h,const B *d,U n,U f) {{ (void)h;(void)d;(void)n;(void)f; return 0; }}
I CryptGetHashParam(UP h,U k,B *d,U *l,U f) {{ (void)h;(void)k;(void)d;(void)l;(void)f; return 0; }}
I CryptDestroyHash(UP h) {{ (void)h; return 0; }}
I CryptReleaseContext(UP p,U f) {{ (void)p;(void)f; return 0; }}
static U g_thread_spawns = 0;
H CreateThread(void *a,size_t s,ThreadProc p,void *x,U f,U *id) {{ (void)a;(void)s;(void)f;(void)id; g_thread_spawns++; p(x); return (H)1; }}
U WaitForSingleObject(H h,U t) {{ (void)h;(void)t; return 0; }}
H GetCurrentThread(void) {{ return (H)1; }}
I SetThreadPriority(H h,I p) {{ (void)h; if(p==0x00010000) g_bg_enter++; if(p==0x00020000) g_bg_exit++; return 1; }}

/* Virtual directory tree for testing:
   - 25,000 files in C:\\big (>20,000 retention test!)
   - Deep long path >300 chars in C:\\deep\\... (verifies \\\\?\\ prefix!)
   - Folder match C:\\deep\\target_folder + excluded C:\\deep\\skip_me
   - Multi-level tree in C:\\tree3 (v2.5.3 2-level work-stealing + zero-hit partial status test!)
*/
static int g_tree_mode = 0;
static U g_big_idx = 0;
static int g_saw_extended_prefix = 0;
static int g_deep_step = 0;
static int g_t3_root_step = 0;
static U g_attr_calls = 0, g_env_calls = 0, g_findex_calls = 0;
U GetEnvironmentVariableW(S name,W *out,U cap) {{ (void)name; if(out && cap) out[0]=0; g_env_calls++; return 0; }}
H GetModuleHandleW(S name) {{ (void)name; return (H)1; }}
U GetFileAttributesW(S p) {{
    g_attr_calls++;
    if(prefix(p,S_("\\\\\\\\?\\\\"))) g_saw_extended_prefix = 1;
    return FILE_ATTRIBUTE_DIRECTORY;
}}
H FindFirstFileW(S mask,FIND_DATA *e) {{
    if(prefix(mask,S_("\\\\\\\\?\\\\"))) g_saw_extended_prefix = 1;
    memset(e,0,sizeof(*e));
    if(g_tree_mode==1) {{
        g_big_idx = 0;
        e->attrs = FILE_ATTRIBUTE_NORMAL; e->low = 42;
        copy(e->name,260,S_("f00000.dat"));
        return (H)100;
    }}
    if(g_tree_mode==2) {{
        if(prefix(mask,S_("C:\\\\deep\\\\*"))) {{
            g_deep_step = 0;
            e->attrs = FILE_ATTRIBUTE_DIRECTORY;
            copy(e->name,260,S_("skip_me"));
            return (H)200;
        }}
        if(prefix(mask,S_("C:\\\\deep\\\\skip_me"))) {{
            assert(0 && "Excluded directory should never be opened!");
        }}
        if(prefix(mask,S_("\\\\\\\\?\\\\C:\\\\deep\\\\"))) {{
            e->attrs = FILE_ATTRIBUTE_NORMAL; e->low = 99;
            copy(e->name,260,S_("long_target.txt"));
            return (H)202;
        }}
        /* Intermediate 60-char folders to push path > 300 chars */
        e->attrs = FILE_ATTRIBUTE_DIRECTORY;
        copy(e->name,260,S_("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
        return (H)201;
    }}
    if(g_tree_mode==3) {{
        if(prefix(mask,S_("C:\\\\tree3\\\\*"))) {{
            g_t3_root_step = 0;
            e->attrs = FILE_ATTRIBUTE_DIRECTORY;
            copy(e->name,260,S_("dirA"));
            return (H)300;
        }}
        if(prefix(mask,S_("C:\\\\tree3\\\\dirA\\\\*"))) {{
            e->attrs = FILE_ATTRIBUTE_DIRECTORY;
            copy(e->name,260,S_("subA"));
            return (H)301;
        }}
        if(prefix(mask,S_("C:\\\\tree3\\\\dirA\\\\subA\\\\*"))) {{
            e->attrs = FILE_ATTRIBUTE_NORMAL; e->low = 123;
            copy(e->name,260,S_("deep_hit.bin"));
            return (H)302;
        }}
        if(prefix(mask,S_("C:\\\\tree3\\\\dirB\\\\*"))) {{
            e->attrs = FILE_ATTRIBUTE_NORMAL; e->low = 45;
            copy(e->name,260,S_("other.txt"));
            return (H)303;
        }}
        if(prefix(mask,S_("C:\\\\tree3\\\\denied\\\\*"))) {{
            g_err = ACCESS_DENIED;
            return BAD_HANDLE;
        }}
    }}
    g_err = 18; return BAD_HANDLE;
}}
static H CALLBACK spy_find_first_ex(S mask,U infoLevel,void *data,U searchOp,void *filter,U flags) {{
    (void)filter;
    assert(infoLevel == 1u && searchOp == 0u && flags == 2u);
    g_findex_calls++;
    return FindFirstFileW(mask, (FIND_DATA*)data);
}}
void *GetProcAddress(H mod,const char *name) {{
    (void)mod;
    if(name && !strcmp(name,"FindFirstFileExW")) return (void*)spy_find_first_ex;
    return 0;
}}
I FindNextFileW(H h,FIND_DATA *e) {{
    memset(e,0,sizeof(*e));
    if(h==(H)100) {{
        if(++g_big_idx >= 25000) {{ g_err=18; return 0; }}
        e->attrs = FILE_ATTRIBUTE_NORMAL; e->low = g_big_idx;
        W name[32]=L"f00000.dat";
        U v=g_big_idx; for(int j=0;j<5;j++) {{ name[5-j]=(W)('0'+v%10); v/=10; }}
        copy(e->name,260,name);
        return 1;
    }}
    if(h==(H)200) {{
        g_deep_step++;
        if(g_deep_step==1) {{
            e->attrs = FILE_ATTRIBUTE_DIRECTORY;
            copy(e->name,260,S_("target_folder_xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"));
            return 1;
        }}
        g_err=18; return 0;
    }}
    if(h==(H)300) {{
        g_t3_root_step++;
        if(g_t3_root_step==1) {{ e->attrs = FILE_ATTRIBUTE_DIRECTORY; copy(e->name,260,S_("dirB")); return 1; }}
        if(g_t3_root_step==2) {{ e->attrs = FILE_ATTRIBUTE_DIRECTORY; copy(e->name,260,S_("denied")); return 1; }}
        g_err=18; return 0;
    }}
    g_err=18; return 0;
}}
I FindClose(H h) {{ (void)h; return 1; }}

I parse_terms(S text,void *terms,U width,U *used) {{
    *used=0;
    while(*text) {{
        while(*text=='\\r'||*text=='\\n'||*text==' ') text++;
        S end=text; while(*end && *end!='\\r' && *end!='\\n') end++;
        size_t len=(size_t)(end-text);
        if(len && len<width && *used<MAX_TERMS) {{
            W *dst=(W*)((B*)terms+(*used)*width*sizeof(W));
            memcpy(dst,text,len*sizeof(W)); dst[len]=0; (*used)++;
        }}
        text=end;
    }}
    return *used!=0;
}}
#include "{ROOT}/src/lists.c"
#include "{ROOT}/src/report.inc"
#include "{ROOT}/src/filefind.c"

int main(void) {{
    /* 1. Test real PE version + synthetic PKCS#7 Authenticode signer extraction */
    g_verify_is_file = 1;
    PeInfo pe;
    assert(pe_inspect(S_("C:\\\\signed.exe"), &pe));
    assert(pe.hasVersion && CompareStringOrdinal(pe.fileVersion,-1,S_("{VER_FULL}"),-1,1)==2);
    assert(pe.hasSignature && pe.sigValidFormat);
    assert(CompareStringOrdinal(pe.signer,-1,S_("Test Code Signer"),-1,1)==2);
    printf("[PASS] pe_inspect: FileVersion={VER_FULL}, Authenticode Signer='Test Code Signer'\\n");

    /* 1b. Adversarial PE tests: malformed optSize, bogus secOff, BiDi/CRLF signer CN, and diag_log CRLF injection */
    g_real_path = "{bad_opt_path}";
    assert(!pe_inspect(S_("C:\\\\bad_opt.exe"), &pe));
    g_real_path = "{bad_sec_path}";
    assert(pe_inspect(S_("C:\\\\bad_sec.exe"), &pe));
    assert(!pe.hasSignature);
    g_real_path = "{bidi_path}";
    assert(pe_inspect(S_("C:\\\\bidi_signed.exe"), &pe));
    assert(pe.hasSignature && pe.sigValidFormat);
    for(size_t i=0; pe.signer[i]; i++) {{
        assert(pe.signer[i] != 0x202e && pe.signer[i] != '\\r' && pe.signer[i] != '\\n');
    }}
    diag_clear();
    diag_enabled = 1;
    diag_log(S_("AUDIT"), S_("evil\\r\\n[FORGED] line\\x202e"));
    W logBuf[512] = {{0}};
    assert(diag_copy(logBuf, ENDOF(logBuf)) > 0);
    U nlCount = 0;
    for(size_t i=0; logBuf[i]; i++) {{
        assert(logBuf[i] != 0x202e);
        if(logBuf[i] == '\\n' || logBuf[i] == '\\r') nlCount++;
    }}
    assert(nlCount == 0);
    diag_enabled = 0;
    printf("[PASS] Adversarial PE/PKCS#7 bounds, BiDi RLO sanitization & diag_log CRLF neutralization\\n");

    /* 2. Test >20,000 file retention (25,000 hits retained cleanly!) */
    g_verify_is_file = 0;
    g_tree_mode = 1;
    FileSearchRequest req = {{0}};
    assert(prepare_file_search(&req, S_("*.dat")));
    copy(req.directory, 260, S_("C:\\\\big"));
    req.contains = 1;
    use_snapshot = 1;
    Dataset *d1 = search_files(&req);
    assert(d1 && d1->sections[FILES].used == 25000 && d1->searchHits == 25000);
    printf("[PASS] >20k retention: retained %u / %llu hits cleanly\\n", d1->sections[FILES].used, (unsigned long long)d1->searchHits);
    /* Verify snapshot_collect_matches returns real file rows for audit linkage */
    Section linked = {{.cols=FILE_COLUMNS, .maxRows=MAX_FILE_ROWS}};
    Q totalHits = 0; W stamp[48];
    assert(snapshot_collect_matches(S_("f1234"), 0, &linked, 50, &totalHits, stamp));
    assert(totalHits == 10 && linked.used == 10);
    printf("[PASS] snapshot_collect_matches: linked %u / %llu snapshot file rows for audit\\n", linked.used, (unsigned long long)totalHits);
    free_section(&linked);
    free_dataset(d1);
    clear_snapshot();
    use_snapshot = 0;

    /* 3. Test folder search + excluded directory + ultra-long path (>300 chars via \\\\?\\) + zero-overhead syscall reductions */
    g_tree_mode = 2;
    g_saw_extended_prefix = 0;
    g_attr_calls = g_env_calls = g_findex_calls = 0;
    memset(&req, 0, sizeof(req));
    assert(prepare_file_search(&req, S_("target_folder*\\r\\nlong_target.txt")));
    copy(req.directory, 260, S_("C:\\\\deep"));
    copy(req.excludeDirs[0], 260, S_("C:\\\\deep\\\\skip_me"));
    req.excludeCount = 1;
    req.targetMode = SEARCH_FILES_AND_DIRS;
    req.contains = 1;
    Dataset *d2 = search_files(&req);
    assert(d2 && g_saw_extended_prefix);
    assert(g_findex_calls >= 5 && g_attr_calls == 1 && g_env_calls == 4);
    int sawDir = 0, sawLongFile = 0;
    for(U i=0;i<d2->sections[FILES].used;i++) {{
        S nm = d2->sections[FILES].rows[i].values[FILE_NAME];
        S pt = d2->sections[FILES].rows[i].values[FILE_PATH];
        S sz = d2->sections[FILES].rows[i].values[FILE_SIZE];
        if(CompareStringOrdinal(sz,-1,S_("<文件夹>"),-1,1)==2) sawDir = 1;
        if(CompareStringOrdinal(nm,-1,S_("long_target.txt"),-1,1)==2 && length(pt) > 260) sawLongFile = 1;
    }}
    assert(sawDir && sawLongFile && d2->searchExcluded == 1);
    printf("[PASS] Folder search + Excluded dir + Long path + Zero-spike speedup (FindFirstFileExW=%u, GetFileAttributesW=%u, GetEnv=%u)\\n",
        g_findex_calls, g_attr_calls, g_env_calls);
    free_dataset(d2);

    /* 4. Test non-intrusive low_impact mode: background I/O priority pairing + 75% RAM backoff */
    g_tree_mode = 1;
    g_mem_load = 80;
    g_bg_enter = g_bg_exit = 0;
    low_impact = 1;
    memset(&req, 0, sizeof(req));
    assert(prepare_file_search(&req, S_("*.dat")));
    copy(req.directory, 260, S_("C:\\\\big"));
    req.contains = 1;
    Dataset *d3 = search_files(&req);
    assert(d3 && g_bg_enter == 1 && g_bg_exit == 1);
    assert(d3->sections[FILES].used == 4096 && d3->searchHits == 25000);
    printf("[PASS] Windows low_impact mode: THREAD_MODE_BACKGROUND_BEGIN/END paired, 75%% RAM backoff stopped at %u rows\\n", d3->sections[FILES].used);
    free_dataset(d3);
    low_impact = 0;
    g_mem_load = 30;

    /* 5. Test v2.5.3: 2-level dynamic work-stealing + zero-hit partial search status (never 采集失败!) */
    g_tree_mode = 3;
    g_thread_spawns = 0;
    memset(&req, 0, sizeof(req));
    assert(prepare_file_search(&req, S_("no_such_file_xyz.bin")));
    copy(req.directory, 260, S_("C:\\\\tree3"));
    req.contains = 1;
    Dataset *d4 = search_files(&req);
    assert(d4 && d4->partial && d4->searchScanned == 2 && d4->searchHits == 0 && d4->searchDenied == 1);
    assert(g_thread_spawns >= 1);
    assert(prefix(d4->sections[FILES].note, S_("部分搜索：已扫描 ")));
    assert(CompareStringOrdinal(status25(&d4->sections[FILES]), -1, S_("部分搜索（无命中）"), -1, 1) == 2);
    free_dataset(d4);

    memset(&req, 0, sizeof(req));
    assert(prepare_file_search(&req, S_("deep_hit.bin")));
    copy(req.directory, 260, S_("C:\\\\tree3"));
    req.contains = 1;
    Dataset *d5 = search_files(&req);
    assert(d5 && d5->partial && d5->searchScanned == 2 && d5->searchHits == 1 && d5->searchDenied == 1);
    assert(d5->sections[FILES].used == 1);
    assert(CompareStringOrdinal(status25(&d5->sections[FILES]), -1, S_("部分搜索"), -1, 1) == 2);
    free_dataset(d5);
    printf("[PASS] v2.5.3 zero-hit partial status (部分搜索（无命中）) + 2-level dynamic work-stealing (spawns=%u)\\n", g_thread_spawns);
    return 0;
}}
""")
        bin_path = d / "test_engine"
        subprocess.run(["gcc", "-O2", "-fshort-wchar", str(harness), "-o", str(bin_path)], check=True)
        subprocess.run([str(bin_path)], check=True)

def test_security_adversarial():
    """Adversarial security & non-intrusive tests: ZIP bomb, CD mismatch, BiDi RLO, Linux baseline symlink, O_NOATIME & PCCHECK_LOW_IMPACT."""
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)
        # 1) ZIP Bomb against USB/历史对比.html (10 MiB zeros -> ~10 KiB DEFLATE, ratio ~1000:1)
        bomb_x = d / "bomb.xlsx"
        with zipfile.ZipFile(bomb_x, "w", compression=zipfile.ZIP_DEFLATED) as z:
            z.writestr("xl/workbook.xml", b"0" * (10 * 1024 * 1024))
        # 2) Central Directory mismatch attack (tamper CD CRC while LFH CRC remains valid)
        valid_x = d / "valid.xlsx"
        build_mock_report(valid_x, "PC-01", "Intel", "02-00-00-00-00-01", [], [], [], [], [], [])
        cd_bad = bytearray(valid_x.read_bytes())
        cd_pos = cd_bad.find(b"PK\x01\x02")
        assert cd_pos > 0
        cd_bad[cd_pos + 16] ^= 0xff  # flip CRC byte in Central Directory only
        cd_bad_x = d / "cd_bad.xlsx"
        cd_bad_x.write_bytes(cd_bad)

        src = (ROOT / "USB/历史对比.html").read_text().split("<script>")[1].split("</script>")[0]
        shim = r"""
const fs=require("fs"),assert=require('assert');
class DOMParser{parseFromString(){return {querySelector:()=>null,querySelectorAll:()=>[]}}}
let map={};function Option(){}
let document={getElementById:id=>map[id]??=({value:'',checked:true,add(){},replaceChildren(){},insertRow(){return {insertCell(){return {}}}}})};
"""
        runner = f"""
(async()=>{{
 function f(name){{let b=fs.readFileSync(name);return {{size:b.length,arrayBuffer:()=>b.buffer.slice(b.byteOffset,b.byteOffset+b.length)}}}}
 let bombErr='';
 try {{ await load(f({json.dumps(str(bomb_x))})); }} catch(e) {{ bombErr=e.message; }}
 assert(bombErr.includes('Zip Bomb') || bombErr.includes('超出安全上限'), 'Zip bomb not blocked: '+bombErr);
 let cdErr='';
 try {{ await load(f({json.dumps(str(cd_bad_x))})); }} catch(e) {{ cdErr=e.message; }}
 assert(cdErr.includes('中央目录'), 'CD mismatch not blocked: '+cdErr);
 const escOut = xmlEsc('A\u202eB_x000A_' + 'Z'.repeat(33000));
 assert(!escOut.includes('\u202e'), 'BiDi RLO not stripped');
 assert(escOut.includes('_x005F_x000A_'), '_xHHHH_ not escaped');
 assert(escOut.length < 32800, 'Oversized cell not truncated');
}})().catch(e=>{{console.error(e);process.exitCode=1}})
"""
        js = d / "sec.js"
        js.write_text(shim + src + "\n" + runner)
        subprocess.run(["node", str(js)], check=True, timeout=30)

        # 3) Linux baseline.txt symlink TOCTOU defense + O_NOATIME & PCCHECK_LOW_IMPACT
        usb_copy = d / "usb"
        shutil.copytree(ROOT / "USB", usb_copy, ignore=shutil.ignore_patterns("*.xlsx"))
        os.symlink("/etc/passwd", usb_copy / "baseline.txt")
        res = subprocess.run(["sh", str(usb_copy / "Linux/run.sh")], capture_output=True, text=True, timeout=60)
        assert res.returncode == 0, res.stderr
        rep = sorted((usb_copy / "Reports").glob("*.xlsx"))[-1]
        wb = openpyxl.load_workbook(rep)
        sec_rows = list(wb["安全配置"].values)
        assert not any(r[0] == "离线补丁基线" for r in sec_rows), f"Symlink baseline.txt should be rejected! {sec_rows}"

        # 4) Linux O_NOATIME preserves atime + PCCHECK_LOW_IMPACT=1 in diag
        probe_file = d / "noatime_probe.txt"
        probe_file.write_text("zero-footprint-check")
        old_ts = 1700000000
        os.utime(probe_file, (old_ts, old_ts))
        env = dict(os.environ, PCCHECK_LOW_IMPACT="1")
        res_low = subprocess.run(
            ["sh", str(usb_copy / "Linux/start.sh")],
            input=f"6\n7\n{probe_file}\n0\n",
            capture_output=True, text=True, timeout=60, env=env
        )
        assert res_low.returncode == 0, (res_low.stdout, res_low.stderr)
        assert "低扰动无侵略模式 开启" in res_low.stdout, res_low.stdout
        assert "O_NOATIME保护 已启用" in res_low.stdout, res_low.stdout
        assert int(probe_file.stat().st_atime) == old_ts, f"atime changed! {probe_file.stat().st_atime} != {old_ts}"
        print("[PASS] Adversarial security & non-intrusive Linux: ZIP bomb/CD mismatch/BiDi/symlink blocked, O_NOATIME preserved atime, PCCHECK_LOW_IMPACT verified")

if __name__ == "__main__":
    test_xlsx_compression_and_formatting()
    test_field_level_history_diff_and_export()
    test_linux_index_reuse_folder_exclude_baseline()
    test_c_engine_pe_longpath_20k_folder()
    test_security_adversarial()
    print("ALL V2.5.2 FEATURE & ADVERSARIAL SECURITY TESTS PASSED!")
