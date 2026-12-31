import ctypes as c
import json
import mmap
from pathlib import Path
from struct import pack, pack_into, unpack_from
import sys


exe = Path(sys.argv[1]).read_bytes()
core = len(sys.argv)>2 and sys.argv[2]=="core"
root = Path(__file__).resolve().parent
lib = c.CDLL(str(root / "mock.so"))
lib.run_mock.argtypes = [c.c_void_p, c.c_char_p, c.c_uint]
pe, = unpack_from("<I", exe, 60)
assert exe[pe:pe+4] == b"PE\0\0"
machine, section_count, _, _, _, opt_len, flags = unpack_from("<HHIIIHH", exe, pe+4)
assert machine == 0x8664 and flags & 2
opt = pe + 24
assert unpack_from("<H", exe, opt)[0] == 0x20b
assert unpack_from("<H", exe, opt+68)[0] == (3 if core else 2)
entry = unpack_from("<I", exe, opt+16)[0]
preferred = unpack_from("<Q", exe, opt+24)[0]
size, headers = unpack_from("<II", exe, opt+56)
model = mmap.mmap(-1, size, prot=mmap.PROT_READ|mmap.PROT_WRITE|mmap.PROT_EXEC)
base = c.addressof(c.c_char.from_buffer(model))
model[:headers] = exe[:headers]
for i in range(section_count):
    at = opt+opt_len+i*40
    virtual_size, rva, disk_size, disk = unpack_from("<IIII", exe, at+8)
    if disk_size:
        model[rva:rva+disk_size] = exe[disk:disk+disk_size]
    assert rva+virtual_size <= size
reloc, reloc_size = unpack_from("<II", exe, opt+112+5*8)
assert reloc and reloc_size
index=reloc
while index < reloc+reloc_size:
    rva, length = unpack_from("<II", model, index)
    for byte in range(index+8,index+length,2):
        atom, = unpack_from("<H", model,byte)
        kind, offset = atom>>12, atom&4095
        if kind==0: continue
        assert kind==10
        old, = unpack_from("<Q", model,rva+offset)
        pack_into("<Q",model,rva+offset,old+base-preferred)
    index+=length
imports, _ = unpack_from("<II", exe, opt+112+8)
dlls=set()
while any(unpack_from("<IIIII",model,imports)):
    original, _, _, library, thunk = unpack_from("<IIIII",model,imports)
    dlls.add(model[library:model.find(b"\0",library)].decode().upper())
    models = 0
    while target := unpack_from("<Q",model,original+8*models)[0]:
        assert not target & (1<<63)
        name = model[target+2:model.find(b"\0",target+2)].decode("ascii")
        func = getattr(lib,name,lib.unused_api)
        pack_into("<Q",model,thunk+8*models,c.cast(func,c.c_void_p).value)
        models+=1
    imports+=20
resource, resource_size = unpack_from("<II", exe, opt+112+2*8)
assert resource and resource_size and b'asInvoker' in model[resource:resource+resource_size]
def resource_leaf(which, resource_id=1):
    def children(node_offset):
        node=resource+node_offset
        named,ids=unpack_from("<HH",model,node+12)
        assert not named
        return dict(unpack_from("<II",model,node+16+8*i) for i in range(ids))
    child=children(0)[which]&0x7fffffff
    leaf=next(iter(children(children(child)[resource_id]&0x7fffffff).values()))
    rva,size,codepage,_=unpack_from("<IIII",model,resource+leaf)
    return model[rva:rva+size],codepage

version, encoding = resource_leaf(16)
assert encoding==1200 and "LegalCopyright".encode("utf-16le") in version
assert "版权所有 © 胡明尧".encode("utf-16le") in version
manifest, _ = resource_leaf(24)
assert b'asInvoker' in manifest
if core:
    assert not ({"COMCTL32.DLL","USER32.DLL","GDI32.DLL","SHELL32.DLL"} & dlls)
    assert b"Microsoft.Windows.Common-Controls" not in manifest
group, _ = resource_leaf(14)
resv, kind, icon_count = unpack_from("<HHH",group)
assert (resv, kind) == (0, 1) and icon_count >= 5
from PIL import Image
from io import BytesIO
icon_sizes=set()
for i in range(icon_count):
    width,height,_,_,planes,bits,bytes_,index=unpack_from("<BBBBHHIH",group,6+14*i)
    icon, _ = resource_leaf(3,index)
    size=width or 256
    assert size==(height or 256) and len(icon)==bytes_ and bits==32
    ico_wrap = pack("<HHHBBBBHHII",0,1,1,width,height,0,0,planes,bits,bytes_,22) + icon
    with Image.open(BytesIO(ico_wrap)) as embedded:
        embedded = embedded.convert("RGBA")
        assert embedded.size==(size,size)
        assert embedded.getpixel((0,0))[3]==0
    icon_sizes.add(size)
assert {16,24,32,48,256} <= icon_sizes

from zipfile import ZipFile
from openpyxl import load_workbook
from xml.etree import ElementTree as ET

EXPECTED_VERSION = (Path(__file__).resolve().parents[2] / "VERSION").read_text(encoding="utf-8").strip()
assert EXPECTED_VERSION.encode("utf-16le") in version

from tempfile import TemporaryDirectory
fixture=TemporaryDirectory()
root=Path(fixture.name)
run_count=0
def run(mode):
    global run_count
    run_count+=1
    assert lib.run_mock(base+entry,str(root).encode(),mode)==0
    out=root/f"collector-test-{run_count}.xlsx"
    if mode in (1,34,35,36):
        assert not out.exists()
        assert not (root/f"collector-test-{run_count}.tmp").exists()
        return None
    with ZipFile(out) as z:
        assert z.testzip() is None
        assert len(set(z.namelist()))==len(z.namelist())
        for member in z.namelist():
            part=ET.fromstring(z.read(member))
            assert not any(node.tag.endswith("}f") for node in part.iter())
        assert not any("external" in member.lower() or ".bin" in member.lower() for member in z.namelist())
    import os,shutil
    if mode in (0,8,9) and os.environ.get("PCCHECK_FIXTURES"):
        shutil.copyfile(out,Path(os.environ["PCCHECK_FIXTURES"])/("mock"+str(mode)+".xlsx"))
    workbook=load_workbook(out,data_only=False)
    overview=workbook["报告概览"]
    assert overview["B6"].value=="LAB-01" and overview["B13"].value=="胡明尧"
    assert overview["B12"].value==EXPECTED_VERSION
    assert overview["B14"].value=="本软件采集结果基于计算机当前状态，仅供参考，请结合实际情况进行人工核查。"
    assert overview["B7"].value==("2026-12-10 15:08:19 +08:00" if mode==33 else "2026-12-10 15:08:09 +08:00")
    expected_end="2026-12-10 15:08:24 +08:00" if mode==33 else "2026-12-10 15:08:29 +08:00" if mode in (3,10,17) else "2026-12-10 15:08:14 +08:00" if mode in (4,28,29,30) else "2026-12-10 15:08:19 +08:00"
    assert overview["B8"].value==expected_end
    assert overview["B9"].value=="2026-12-10 18:20:33 +08:00"
    assert overview["B10"].value==("15.000 秒" if mode in (3,10,17) else "5.000 秒")
    assert overview["C16"].data_type=="n"
    return workbook

def has(wb,sheet,*fields):
    row=tuple(fields)
    hit=any(tuple(c for c in values[:len(fields)])==row for values in wb[sheet].values)
    assert hit,(sheet,row)

if core:
    from tempfile import TemporaryDirectory
    with TemporaryDirectory(dir=root) as tmp:
        for i,mode in enumerate((20,21,22,23,24,27,37,38,39,40),1):
            assert lib.run_mock(base+entry,tmp.encode(),mode)==0
            out=Path(tmp)/f"collector-test-{i}.xlsx"
            if mode in (22,23,27,40):
                assert not out.exists()
                continue
            wb=load_workbook(out)
            if mode==38: assert wb["专项排查"]["A2"].value=="IIS"
            if mode==39: assert wb["文件搜索"]["A2"].value=="TOOL.EXE"
            if mode==37:
                has(wb,"报告概览","服务器及容器","未采集",0,"未采集：已关闭 PowerShell 服务器角色查询")
            if mode==20:
                has(wb,"服务器及容器","Web-Server","Web 服务器","已安装")
                has(wb,"端口状态","45678","TCP","监听中","127.0.0.1","987")
                has(wb,"操作系统","Windows","安装类型","Server Core")
                assert wb["报告概览"]["B5"].value=="采集 A"
            if mode==21:
                has(wb,"专项排查","NET-Framework","有未安装角色或功能","服务器角色或功能未安装 1 项")
            if mode==24:
                has(wb,"专项排查","Web-Server","有发现","服务器角色或功能已安装 1 项；来源待核实：服务器角色和功能")
                has(wb,"报告概览","整体采集状态","部分采集，详见分组或排查摘要")
    print("Server Core PE passed: console flags, local export, Unicode arguments, offline roles, role failure, command errors, interactive loop and simulated digest.")
    raise SystemExit(0)

regular=run(0)
for failure in (34,35,36): run(failure)
assert any(row[0]=="保管提示" and "未加密" in row[1] for row in regular["报告概览"].values)
assert regular["报告概览"]["B5"].value=="测试区/PC:01"
assert regular["报告概览"]["A2"].value=="电脑基础信息核查软件"
assert regular.sheetnames==['报告概览', '硬件信息', '操作系统', '系统补丁', '已安装软件', '设备驱动', '网络配置', '路由配置', '端口状态', '运行进程', '系统服务', '系统组件', '环境变量', '启动项目', '计划任务', '用户权限', '安全配置', '共享配置', '服务器及容器', '采集完整性']
has(regular,"计划任务","计划任务登记","sample-task")
has(regular,"运行进程","python.exe","PID 777")
assert regular["已安装软件"].freeze_panes=="A2"
assert regular["环境变量"].auto_filter.ref.startswith("A1:C")
has(regular,"操作系统","Windows","完整内部版本","10.0.26100.132")
has(regular,"操作系统","补丁 KB","KB5051234","Security Update / 2026-12-09")
has(regular,"硬件信息","固定磁盘","C:\\","总量 128.0 GiB / 剩余 64.0 GiB")
has(regular,"已安装软件",'记事测试 "A"',"1.2.3","Example","本机 64 位","2024-02-29","有文件依据",r"C:\Apps\Notebook\notebook.exe")
assert any(row[0]=="Cherry Studio" for row in regular["已安装软件"].values)
has(regular,"已安装软件","Cherry Studio","1.2.3","Example","本机 64 位","登记格式异常","仅有安装登记",r"C:\Apps\Cherry Studio","安装目录仍在，登记图标程序缺失，无法确认是否卸载")
has(regular,"已安装软件","External Tool","1.2.3","Example","本机 64 位","未登记","仅有安装登记",r"\\server\Software\External.exe")
has(regular,"设备驱动","虚构网卡","Example Networks","1.2.3.4","2026-11-30","oem10.inf")
has(regular,"网络配置","以太网","已连接","02-00-00-00-00-05","192.0.2.10","24","192.0.2.1","192.0.2.53","已启用","2001:DB8::1/64")
has(regular,"系统组件","IIS-ASPNET45","ASP.NET 4.x","已禁用")
has(regular,"系统服务","W3SVC","Web 发布服务","已停止")
has(regular,"环境变量","系统 PATH","2",r"%ANACONDA_HOME%\Scripts")
has(regular,"环境变量","当前用户 PATH","1",r'"C:\Local; Tools\Bin"')
has(regular,"端口状态","80","TCP","监听中","0.0.0.0","101","2026-12-10 15:08:14 +08:00","常用端口")
assert any(row[0]=="80" and row[1]=="TCP" and row[7]=="web-server.exe" for row in regular["端口状态"].values)
has(regular,"端口状态","53","UDP","已绑定","127.0.0.1","303","2026-12-10 15:08:14 +08:00","常用端口")
has(regular,"端口状态","443","TCP","监听中","::","202")
has(regular,"端口状态","22","TCP","未发现监听","")
has(regular,"已安装软件","Old Tool","1.2.3","Example","本机 64 位","读取失败","疑似卸载残留")
run(1)
partial=run(2)
assert partial["报告概览"]["B5"].value=="LAB-01"
has(partial,"报告概览","系统组件","采集失败",0,"无法通过本机 WMI 读取 Windows 功能")
has(partial,"系统服务","W3SVC","Web 发布服务","已停止")
has(partial,"报告概览","设备驱动","采集失败",0)

inquiry=run(3)
assert inquiry.sheetnames==["报告概览","专项排查","命中明细","采集完整性"]
assert inquiry["报告概览"]["A2"].value=="电脑基础信息核查软件 · 专项排查"
has(inquiry,"专项排查","Anaconda","有发现","软件有文件依据 1 项；PATH 线索 1 项")
has(inquiry,"专项排查","python","有发现","运行进程 1 项")
has(inquiry,"专项排查","W3SVC","有未启用或未运行项","服务未运行 1 项")
has(inquiry,"专项排查","SMB1Protocol","匹配功能未启用","Windows 功能未启用 1 项")
has(inquiry,"专项排查","not-present","本次未发现","所选范围内未匹配到该关键字")
has(inquiry,"专项排查","Cherry Studio","待核实","软件登记待核实 1 项")
has(inquiry,"专项排查","IIS","有发现","Windows 功能已启用 2 项；Windows 功能未启用 46 项")
has(inquiry,"专项排查","77","本次未发现","所选范围内未匹配到该关键字")
assert inquiry["专项排查"].max_row==9
assert sum(r[0]=="IIS" for r in inquiry["命中明细"].values)==48
has(inquiry,"命中明细","SMB1Protocol","Windows 功能","SMB1Protocol","已禁用")
failure=run(4)
has(failure,"专项排查","W3SVC","待核实","来源待核实：Windows 服务")
collision=run(5)
assert collision["报告概览"]["B5"].value=="LAB-01"
grouped=run(6)
assert {"系统组件","系统服务","环境变量"} <= set(grouped.sheetnames)
restricted=run(7)
has(restricted,"报告概览","系统服务","采集失败",0,"本机服务枚举权限不足或服务管理器不可用")
has(restricted,"环境变量","系统 PATH","3",r"\\server\Tools")
filtered=run(8)
assert any(row[0]=="单组刷新时间 · 已安装软件" for row in filtered["报告概览"].values)
assert "已安装软件" in filtered.sheetnames
denied=run(9)
has(denied,"已安装软件","Cherry Studio","1.2.3","Example","本机 64 位","登记格式异常","仅有安装登记")
all_disabled=run(10)
has(all_disabled,"专项排查","IIS","匹配功能未启用","Windows 功能未启用 48 项")
assert all_disabled["专项排查"].max_row==2
repeat=run(11)
reopened=load_workbook(root/f"collector-test-{run_count}.xlsx.duplicate.xlsx")
assert reopened["报告概览"]["B8"].value==repeat["报告概览"]["B8"].value
assert reopened["报告概览"]["B9"].value=="2026-12-10 18:21:33 +08:00"
formula_like=run(12)
assert formula_like["报告概览"]["B5"].value=="=1+1" and formula_like["报告概览"]["B5"].data_type=="s"
assert run(13)["报告概览"]["B5"].value=="CON.lab"
picked=run(14)
assert "报告概览" in picked.sheetnames
queried=run(15)
has(queried,"端口状态","45678","TCP","监听中","127.0.0.1","987","2026-12-10 15:08:24 +08:00","手动查询")
has(queried,"端口状态","45678","UDP","未发现绑定","","","2026-12-10 15:08:24 +08:00","手动查询")
has(restricted,"端口状态","123","UDP","待核实","")
has(restricted,"端口状态","53","UDP","已绑定，部分待核实","127.0.0.1")
assert run(16)["网络配置"]["D2"].value=="192.0.2.10"
navigation=run(17)
has(navigation,"专项排查","NetFx","有发现","Windows 功能已启用 1 项；Windows 功能未启用 1 项")
has(navigation,"专项排查","python","有发现","运行进程 1 项")
assert run(18)["报告概览"]["B5"].value=="LAB-01"
server=run(19)
has(server,"服务器及容器","Web-Server","Web 服务器","已安装")
has(server,"服务器及容器","NET-Framework-Core",".NET Framework 3.5","未安装")
has(server,"服务器及容器","Telnet-Client","Telnet 客户端","有效负载已移除")
has(server,"报告概览","采集程序架构","x64")
time_fallback=run(25)
has(time_fallback,"报告概览","系统架构","x64")
arm=run(26)
has(arm,"操作系统","Windows","系统架构","ARM64")
has(arm,"报告概览","采集程序架构","x64")
files=run(28)
assert files.sheetnames==["报告概览","搜索范围","文件搜索","采集完整性"]
has(files,"文件搜索","tool.exe","C:",r"C:\tool.exe","tool.exe；*.exe","128","2026-12-10 17:09:00 +08:00")
has(files,"文件搜索","文档.txt","D:",r"D:\文档.txt","文档.txt","128")
has(files,"文件搜索","TOOL.EXE","D:",r"D:\work\TOOL.EXE","tool.exe；*.exe","128")
has(files,"搜索范围","C:\\","部分搜索","2","1","1","1","1","0")
assert files["文件搜索"].max_row==4
assert files["文件搜索"]["A1"].fill.fgColor.rgb=="FF194568"
assert files["文件搜索"]["A3"].fill.fgColor.rgb=="FFF0F6FB"
interrupted=run(29)
assert interrupted["文件搜索"].max_row==2
has(interrupted,"搜索范围","C:\\","已取消","1","1","1")
has(interrupted,"搜索范围","D:\\","已取消","0","0","0")
has(interrupted,"报告概览","整体采集状态","已取消，保留本次已取得结果")
targeted=run(30)
assert sum(r[0]=="IIS" for r in targeted["命中明细"].values)==48
assert run(32)["报告概览"]["B5"].value=="LAB-01"
folder_search=run(33)
assert any("快照起始" in str(c.value) for row in folder_search["报告概览"] for c in row)
has(folder_search,"搜索范围",r"D:\work","历史快照","1","1","1")
has(folder_search,"文件搜索","TOOL.EXE","D:",r"D:\work\TOOL.EXE","ool")
for permanent in ("IIS 核查","Conda 核查","Anaconda","IIS-WebServerRole"):
    assert permanent.encode("utf-16le") not in exe
print("Desktop PE: offline cross-drive file search, cancellation and partial results, file location, complete audit hits, scoped collection, port owners and Excel passed.")
