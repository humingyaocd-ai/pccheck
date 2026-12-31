import struct
import subprocess
import sys
import re
from io import BytesIO
from pathlib import Path
from PIL import Image

root = Path(__file__).resolve().parent
output = Path(sys.argv[1]).resolve()
target = sys.argv[2] if len(sys.argv)>2 else "desktop-x64"
if target not in ("desktop-x64", "desktop-x86", "core-x64"):
    raise SystemExit("Target must be desktop-x64, desktop-x86, or core-x64")
x86 = target=="desktop-x86"
console = target=="core-x64"
build = root / "build" / target
build.mkdir(parents=True, exist_ok=True)
asm_mode = "--32" if x86 else "--64"
coff_format = "pe-i386" if x86 else "pe-x86-64"
linker = ["ld","-mi386pe","--no-leading-underscore"] if x86 else ["ld","-mi386pep"]


def run(*argv):
    subprocess.run([str(arg) for arg in argv], cwd=build, check=True)


def version_block(key, value=b"", children=(), text=False):
    data = bytearray(6)
    data.extend((key + "\0").encode("utf-16le"))
    data.extend(b"\0" * (-len(data) % 4))
    data.extend(value)
    for child in children:
        data.extend(b"\0" * (-len(data) % 4))
        data.extend(child)
    length = len(value) // 2 if text else len(value)
    struct.pack_into("<HHH", data, 0, len(data), length, int(text))
    return data


_ver_raw = (root.parent / "VERSION").read_text(encoding="utf-8").strip()
VERSION = tuple(int(p) for p in _ver_raw.split("."))
assert len(VERSION) == 4, f"Expected 4-part VERSION in {_ver_raw!r}"
VERSION_TEXT = ".".join(map(str, VERSION))

def version_resource():
    version = VERSION
    major, minor, patch, revision = version
    version_text = VERSION_TEXT
    version_msb, version_lsb = major << 16 | minor, patch << 16 | revision
    fixed = struct.pack("<13I", 0xFEEF04BD, 0x00010000, version_msb, version_lsb,
                        version_msb, version_lsb, 0x3F, 0, 0x00040004, 1, 0, 0, 0)
    values = {
        "CompanyName": "胡明尧",
        "FileDescription": "电脑基础信息核查软件",
        "FileVersion": version_text,
        "InternalName": "PCCheck-Core" if console else "PCCheck",
        "LegalCopyright": "版权所有 © 胡明尧",
        "OriginalFilename": output.name,
        "ProductName": "电脑基础信息核查软件",
        "ProductVersion": version_text,
    }
    entries = [version_block(key, (value + "\0").encode("utf-16le"), text=True)
               for key, value in values.items()]
    table = version_block("080404B0", children=entries, text=True)
    strings = version_block("StringFileInfo", children=[table], text=True)
    translation = version_block("Translation", struct.pack("<HH", 0x0804, 1200))
    languages = version_block("VarFileInfo", children=[translation], text=True)
    return version_block("VS_VERSION_INFO", fixed, [strings, languages])

def dib_icon_bytes(img):
    """Encode a Pillow RGBA image as standard uncompressed 32-bit BGRA Windows ICO DIB + AND mask."""
    w, h = img.size
    rgba = img.tobytes()
    xor_rows = bytearray()
    and_stride = ((w + 31) // 32) * 4
    and_rows = bytearray()
    for y in range(h - 1, -1, -1):
        and_row = bytearray(and_stride)
        row_off = y * w * 4
        for x in range(w):
            r, g, b, a = rgba[row_off + x * 4 : row_off + x * 4 + 4]
            xor_rows.extend((b, g, r, a))
            if a < 128:
                and_row[x // 8] |= 0x80 >> (x & 7)
        and_rows.extend(and_row)
    header = struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, len(xor_rows), 0, 0, 0, 0)
    return bytes(header + xor_rows + and_rows)

def icon_resources():
    icon = Image.open(root / "icon.png").convert("RGBA")
    # Standard Windows sizes encoded as native uncompressed 32-bit BGRA DIB (zero high-entropy PNG blobs in .rsrc).
    sizes = (16, 24, 32, 48, 256)
    payloads = []
    for sz in sizes:
        resized = icon.resize((sz, sz), Image.LANCZOS)
        payloads.append((sz, dib_icon_bytes(resized)))
    count = len(payloads)
    group = bytearray(struct.pack("<HHH", 0, 1, count))
    index = [f"icon_type: .long 0,0; .short 0,0,0,{count}"]
    leaves = []
    for number, (sz, blob) in enumerate(payloads, 1):
        dim = 0 if sz >= 256 else sz
        group.extend(struct.pack("<BBBBHHIH", dim, dim, 0, 0, 1, 32, len(blob), number))
        (build / f"icon-{number}.bin").write_bytes(blob)
        index.append(f".long {number},0x80000000+(icon_lang_{number}-root)")
        leaves.extend([
            f"icon_lang_{number}: .long 0,0; .short 0,0,0,1",
            f".long 0x0804,(icon_entry_{number}-root)",
            f"icon_entry_{number}: .long icon_payload_{number},{len(blob)},0,0",
            f'icon_payload_{number}: .incbin "icon-{number}.bin"',
            ".balign 4",
        ])
    (build / "icon-group.bin").write_bytes(group)
    (build / "icon-resources.s").write_text("\n".join(index+leaves)+"\n")

def make_pe_linker_script():
    """Patch GNU ld's built-in PE script to merge ELF .rodata*/.data.rel.ro* into standard .rdata/.data and discard .note.*."""
    raw = subprocess.check_output([*linker, "--verbose"], text=True)
    parts = raw.split("==================================================")
    assert len(parts) >= 3, "Unexpected ld --verbose output"
    script = parts[1]
    assert "*(.data)" in script and "*(.rdata)" in script and "*(.note.GNU-stack)" in script
    script = script.replace("*(.data)", "*(.data)\n    *(.data.rel.ro)\n    *(.data.rel.ro.*)", 1)
    script = script.replace("*(.rdata)", "*(.rdata)\n    *(.rodata)\n    *(.rodata.*)", 1)
    script = script.replace("*(.note.GNU-stack)", "*(.note.GNU-stack)\n    *(.note.*)\n    *(.comment)", 1)
    ld_path = build / "pe-standard.ld"
    ld_path.write_text(script, encoding="utf-8")
    return ld_path


imports = {
    'KERNEL32': ('GetFileType MultiByteToWideChar GetModuleHandleW GetProcAddress GetModuleFileNameW GetComputerNameW GetWindowsDirectoryW GetSystemDirectoryW GetEnvironmentVariableW ExpandEnvironmentStringsW CompareStringOrdinal SetLastError GetNativeSystemInfo GlobalMemoryStatusEx GetLogicalDrives CreateToolhelp32Snapshot Process32FirstW Process32NextW OpenProcess WaitForSingleObject GetProcessTimes '
                 'QueryDosDeviceW GetDriveTypeW GetDiskFreeSpaceExW GetSystemTime SystemTimeToTzSpecificLocalTime SystemTimeToFileTime FileTimeToSystemTime GetTickCount64 GetCurrentProcessId GetLastError '
                 'GetFileAttributesW GetProcessHeap HeapAlloc HeapReAlloc HeapFree GlobalAlloc GlobalFree GlobalLock GlobalUnlock CreateThread CloseHandle CreateFileW WriteFile SetFilePointerEx '
                 'CreatePipe SetHandleInformation CreateProcessW PeekNamedPipe ReadFile GetExitCodeProcess TerminateProcess '
                 'FindFirstFileW FindNextFileW FindClose FlushFileBuffers SetFileInformationByHandle GetFinalPathNameByHandleW GetCurrentThread SetThreadPriority Sleep ExitProcess'),
    'ADVAPI32': 'CryptAcquireContextW CryptCreateHash CryptHashData CryptGetHashParam CryptDestroyHash CryptReleaseContext SystemFunction036 OpenSCManagerW CloseServiceHandle EnumServicesStatusExW RegOpenKeyExW RegCloseKey RegGetValueW RegEnumKeyExW',
    'NTDLL': 'RtlGetVersion',
    'IPHLPAPI': 'GetAdaptersAddresses GetExtendedTcpTable GetExtendedUdpTable',
    'OLE32': 'CoInitializeEx CoUninitialize CoInitializeSecurity CoCreateInstance CoSetProxyBlanket CoTaskMemFree',
    'OLEAUT32': 'SysAllocString SysFreeString VariantClear',
    'USER32': ('RegisterClassExW LoadCursorW LoadImageW GetSystemMetrics MonitorFromWindow GetMonitorInfoW SystemParametersInfoW CreateWindowExW DefWindowProcW ShowWindow UpdateWindow GetMessageW TranslateMessage '
               'DispatchMessageW PostQuitMessage PostMessageW MoveWindow SendMessageW SetWindowTextW GetWindowTextW '
               'GetWindowTextLengthW GetClientRect EnableWindow DestroyWindow InvalidateRect MessageBoxW IsDialogMessageW '
               'GetKeyState GetCursorPos GetFocus SetFocus '
               'CreatePopupMenu AppendMenuW TrackPopupMenu DestroyMenu GetWindowRect RegisterClipboardFormatW OpenClipboard CloseClipboard EmptyClipboard SetClipboardData'),
    'SHELL32': 'SHCreateItemFromParsingName SHParseDisplayName SHOpenFolderAndSelectItems ShellExecuteW',
    'GDI32': 'GetStockObject CreateFontIndirectW DeleteObject',
    'COMCTL32': 'InitCommonControlsEx SetWindowSubclass DefSubclassProc',
}
if console:
    for gui_dll in ("USER32","SHELL32","GDI32","COMCTL32"):
        del imports[gui_dll]
    imports["KERNEL32"] += " GetCommandLineW ReadConsoleW GetStdHandle WriteConsoleW WideCharToMultiByte"
all_names = [name for symbols in imports.values() for name in symbols.split()]
(build / "imports.s").write_text(".text\n" + ''.join(f".globl {name}\n{name}:\n  ret\n" for name in all_names))
run("as",asm_mode,"imports.s","-o","imports.elf")
run("objcopy","-O",coff_format,"-R",".note.gnu.property","-R",".note.ABI-tag","-R",".comment","imports.elf","imports.o")
libs = []
for dll,symbols in imports.items():
    name = f"{dll}.dll"
    spec = build / f"{dll}.def"
    spec.write_text(f"LIBRARY {name}\nEXPORTS\n" + '\n'.join(symbols.split()) + '\n')
    lib = f"lib{dll}.a"
    run(*linker,"-shared","--out-implib",lib,"-o",name,"imports.o",spec)
    libs.append(lib)
objects = []
sources = ["security","lists","filefind","collect","audit","store","time","xlsx","ports","server"]
sources += ["cli"] if console else ["app","folder","evidence"]
if x86:
    sources.append("win32")
arch_flags = ["-m32","-malign-double","-mpreferred-stack-boundary=2","-mincoming-stack-boundary=2",
              "-fno-pic","-fno-pie"] if x86 else ["-mabi=ms","-mno-red-zone","-fPIE"]
for file in sources:
    elf = f"{file}.elf"
    obj = f"{file}.o"
    run("gcc","-c",root/f"{file}.c","-o",elf,"-DCORE_BUILD="+str(int(console)),"-std=c11","-O2","-Wall","-Wextra","-Werror","-Wframe-larger-than=3456",
        f'-DCOLLECTOR_VERSION_WIDE=L"{VERSION_TEXT}"',*arch_flags,"-fshort-wchar","-ffreestanding","-fno-builtin","-fplt",
        "-fstack-protector-strong","-mstack-protector-guard=global","-ftrivial-auto-var-init=zero","-fno-asynchronous-unwind-tables","-fno-unwind-tables","-fno-ident",
        "-fno-jump-tables","-fno-tree-vectorize","-fno-toplevel-reorder")
    run("objcopy","-O",coff_format,"-R",".note.gnu.property","-R",".note.ABI-tag","-R",".comment",elf,obj)
    run(sys.executable,root/"relocate.py",elf,obj)
    objects.append(obj)
manifest=(root / "app.manifest").read_text()
manifest=re.sub(r'(assemblyIdentity version=")[^"]+(")',rf'\g<1>{VERSION_TEXT}\g<2>',manifest,count=1)
if x86:
    manifest=manifest.replace('processorArchitecture="amd64"','processorArchitecture="x86"')
if console:
    manifest=re.sub(r"  <dependency>.*?</dependency>\n","",manifest,flags=re.S)
(build / "app.manifest").write_text(manifest,encoding="utf-8")
(build / "version.bin").write_bytes(version_resource())
icon_resources()
run("as",asm_mode,root/"resource.s","-o","resource.elf")
run("objcopy","-O",coff_format,"-R",".note.gnu.property","-R",".note.ABI-tag","-R",".comment","resource.elf","resource.o")
run(sys.executable,root/"relocate.py","resource.elf","resource.o")
objects.append("resource.o")
pe_script = make_pe_linker_script()
run(*linker,"-T",pe_script,"--subsystem","console:6.0" if console else "windows:6.0","-e","start","--dynamicbase",
    *([] if x86 else ["--high-entropy-va"]),"--nxcompat","--no-seh","--tsaware",
    "--enable-reloc-section","--stack","8388608,65536","--no-insert-timestamp","-o",output,*objects,*libs)
run("strip","--strip-debug",output)
# Deterministic non-zero release timestamp (eliminates sandbox timestamp_exception while keeping reproducible builds).
import os
RELEASE_TIMESTAMP = int(os.environ.get("SOURCE_DATE_EPOCH", "1798588800"))
binary = bytearray(Path(output).read_bytes())
pe = struct.unpack_from('<I',binary,60)[0]
assert binary[pe:pe+4] == b'PE\0\0'
struct.pack_into('<I', binary, pe+8, RELEASE_TIMESTAMP)
struct.pack_into('<I', binary, pe+88, 0)
checksum = sum(x[0] for x in struct.iter_unpack('<H',binary + bytes(len(binary)%2)))
while checksum >> 16:
    checksum = (checksum & 65535) + (checksum >> 16)
struct.pack_into('<I', binary, pe+88, checksum + len(binary))
Path(output).write_bytes(binary)
