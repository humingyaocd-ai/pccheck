"""Read each shipped PE directly. No Windows program is launched by this check."""
import math,re,sys,subprocess,hashlib,struct
from pathlib import Path
def read(tool,*args):
    return subprocess.check_output([tool,*args],text=True)
repo_root=Path(__file__).resolve().parents[2]
ver_full=(repo_root/'VERSION').read_text(encoding='utf-8').strip()
ver_short='.'.join(ver_full.split('.')[:3])
targets=list(Path(sys.argv[1]).glob(f'*v{ver_short}-*.exe'))
assert len(targets)==3
allowed=set('KERNEL32 ADVAPI32 IPHLPAPI USER32 OLE32 OLEAUT32 NTDLL GDI32 SHELL32 COMCTL32'.split())
allowed_sections={'.text','.rdata','.data','.bss','.idata','.rsrc','.reloc'}
for f in sorted(targets):
    data=f.read_bytes()
    pe=struct.unpack_from('<I',data,60)[0]
    nsec=struct.unpack_from('<H',data,pe+6)[0]
    ts=struct.unpack_from('<I',data,pe+8)[0]
    opt_size=struct.unpack_from('<H',data,pe+20)[0]
    assert nsec<=7,f"{f.name} abnormal PE section count: {nsec}"
    assert ts>=1700000000,f"{f.name} abnormal zero/epoch timestamp: {ts}"
    sec_off=pe+24+opt_size
    sec_names=[data[sec_off+i*40:sec_off+i*40+8].split(b'\0',1)[0].decode('ascii','replace') for i in range(nsec)]
    assert set(sec_names)<=allowed_sections,f"{f.name} non-standard PE sections: {sec_names}"
    freq=[0]*256
    for b in data: freq[b]+=1
    ent=-sum((c/len(data))*math.log2(c/len(data)) for c in freq if c)
    assert ent<6.30,f"{f.name} high PE entropy: {ent:.4f}"
    opt=pe+24
    magic=struct.unpack_from('<H',data,opt)[0]
    flags=struct.unpack_from('<H',data,opt+70)[0]
    assert flags&0x8540==0x8540,f"{f.name} missing ASLR/NX/NO_SEH/TS_AWARE: {hex(flags)}"
    if magic==0x20b:
        assert flags&0x8560==0x8560,f"{f.name} missing HIGH_ENTROPY_VA: {hex(flags)}"
    for i in range(nsec):
        sc=struct.unpack_from('<I',data,sec_off+i*40+36)[0]
        assert (sc&0xA0000000)!=0xA0000000,f"{f.name} has writable+executable section: {sec_names[i]}"
    stored_ck=struct.unpack_from('<I',data,opt+64)[0]
    ck_buf=bytearray(data); struct.pack_into('<I',ck_buf,opt+64,0)
    ck=sum(x[0] for x in struct.iter_unpack('<H',ck_buf+bytes(len(ck_buf)%2)))
    while ck>>16: ck=(ck&0xffff)+(ck>>16)
    assert ck+len(ck_buf)==stored_ck,f"{f.name} PE checksum invalid"
    assert b'asInvoker' in data and b'requireAdministrator' not in data
    assert f'version="{ver_full}"'.encode('ascii') in data,f"{f.name} manifest version mismatch"
    imports=read('objdump','-p',f)
    dlls={x.upper() for x in re.findall(r'DLL Name: (\w+)\.dll',imports,re.I)}
    assert dlls and dlls<=allowed,dlls
    symbols=set(re.findall(r'(?:<none>|[0-9a-f]+)\s+\d+\s+(\w+)',imports))
    assert {'SetFileInformationByHandle','GetFinalPathNameByHandleW','SystemFunction036','GetAdaptersAddresses'}<=symbols
    assert not any(re.match(r'QueueUserAPC|SetWindowsHookEx|GetAsyncKeyState|VirtualProtectEx|VirtualAllocEx|Reg(Set|Delete|Create)|DeleteFile|MoveFile|CopyFile|RemoveDirectory|WriteProcessMemory|CreateRemoteThread|StartService|ControlService|ChangeService|CreateService|ShellExecuteEx|WinHttp|Internet|WSA|connect|send|recv|SetEnvironmentVariable|LoadLibrary|WinVerifyTrust|URLDownload|WNet|CreateSymbolicLink|DeviceIoControl|DnsQuery',s) for s in symbols)
    if 'Core' in f.name: assert 'SHELL32' not in dlls and 'USER32' not in dlls
    asm=read('objdump','-d',f)
    syms=read('nm',f)
    m=re.search(r'([0-9a-f]+)\s+T\s+__stack_chk_fail\b',syms)
    target=m.group(1).lstrip('0') if m else None
    count=len(re.findall(r'call\w*\s+(?:[\da-f]+ <__stack_chk_fail>|'+((re.escape(target)+r' <[^>]+>') if target else r'__never__')+r')',asm))
    assert count>10,count
    print(f.name,hashlib.sha256(data).hexdigest(),f'sections={nsec}({",".join(sec_names)}) ts={ts} ent={ent:.3f} flags={hex(flags)} OK',count)
root=Path(__file__).resolve().parents[1]
for src in [*root.glob('*.c'),*root.glob('*.inc')]:
    s=src.read_text()
    if src.name!='server.c': assert 'TerminateProcess(' not in s and 'CreateProcessW(' not in s
    if src.name not in ('store.c','server.c','lists.c'): assert 'CreateFileW(' not in s
    if src.name not in ('xlsx.c','cli.c'): assert 'WriteFile(' not in s
    if src.name!='store.c': assert 'SetFileInformationByHandle(' not in s
    if src.name!='evidence.c': assert 'ShellExecuteW(' not in s
    if src.name=='server.c': assert s.count('TerminateProcess(')==s.count('TerminateProcess(child.process,1)')==1
    assert not re.search(r'\b(?:strcpy|strcat|sprintf|gets|atoi)\s*\(',s),f"CERT C risky function in {src.name}"
print('Sensitive call site & CERT C checks passed.')
repo=root.parent
html=(repo/'USB'/'历史对比.html').read_text(encoding='utf-8')
assert "default-src 'none'" in html and "base-uri 'none'" in html and "form-action 'none'" in html
urls=re.findall(r'https?://[^\s"\'<>]+',html)
assert all(u.startswith('http://schemas.openxmlformats.org/') for u in urls),urls
for bad in ('innerHTML','outerHTML','eval(','new Function','fetch(','XMLHttpRequest','WebSocket','document.write'):
    assert bad not in html,f"Forbidden HTML/JS construct: {bad}"
pl=(repo/'USB'/'Linux'/'bin'/'pc.pl').read_text(encoding='utf-8')
assert "'baseline.txt'" in pl and 'O_NOFOLLOW' in pl
for bad in ('system(','qx(','qx/','eval "',"eval '"):
    assert bad not in pl,f"Forbidden Perl construct: {bad}"
elf=repo/'USB'/'Linux'/'bin'/'pc-native-x64'
if elf.exists():
    eh=read('readelf','-hW',elf)
    el=read('readelf','-lW',elf)
    ed=read('readelf','-dW',elf)
    assert 'DYN (Position-Independent Executable' in eh,eh
    assert 'GNU_RELRO' in el and 'BIND_NOW' in ed,el+ed
    assert re.search(r'GNU_STACK\s+.*\sRW\s',el) and 'RWE' not in el,el
print('Offline HTML CSP/DOM, Linux script & ELF BinSkim checks passed.')
