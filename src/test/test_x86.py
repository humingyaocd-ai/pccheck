from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

from openpyxl import load_workbook

test = Path(__file__).resolve().parent
exe = Path(sys.argv[1]).resolve()
data = exe.read_bytes()
assert 'processorArchitecture="x86"'.encode() in data
ver_full = (test.parents[1] / "VERSION").read_text(encoding="utf-8").strip()
assert ver_full.encode("utf-16le") in data
with TemporaryDirectory(dir=test) as folder:
    folder = Path(folder)
    decls = (test.parent / "win.h").read_text()
    apis = []
    for name, args in re.findall(r"^WIN\s+.*?\b(\w+)\(([^()]*)\)", decls, re.M):
        slots = 0 if args in ("", "void") else sum(8 if arg.strip()=="int64_t" else 4 for arg in args.split(","))
        apis.append(f'    {{"{name}", {slots}}},')
    (folder / "x86_exports.inc").write_text("\n".join(apis)+"\n")
    runner = folder / "loader"
    host = folder / "guest-runner"
    subprocess.run(["gcc","-m32","-ffreestanding","-malign-double","-fshort-wchar","-O2",
                    "-fno-builtin","-fno-pie","-no-pie","-nostdlib","-static","-Wl,-e,_start",
                    "-Wl,-Ttext-segment,0x20000000","-I",folder,test/"load_x86.c",
                    test/"x86_gate.s","-o",runner],check=True)
    subprocess.run(["gcc","-O2",test/"run_guest.c","-o",host],check=True)
    workbook_file = folder/"inventory.xlsx"
    subprocess.run([host,runner,exe,workbook_file],check=True)
    wb=load_workbook(workbook_file)
    assert ("Windows","系统架构","x86") in tuple(wb["操作系统"].values)
    assert ("Windows","采集程序架构","x86") in tuple(wb["操作系统"].values)
    assert any(v[0]=="32 位示例软件" and v[1]=="2.2" and v[3]=="本机 32 位" for v in wb["已安装软件"].values)
    assert any(row[0]=="测试网卡" and row[3]=="192.0.2.22" for row in wb["网络配置"].values)
    assert any(row[:5]==("80","TCP","监听中","127.0.0.1","281") for row in wb["端口状态"].values)
print("Windows x86 PE passed relocated 32-bit execution, GUI message flow, single-view registry, IPv4 data, TCP state, and XLSX export.")
