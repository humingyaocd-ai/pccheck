"""Offline inventory. Generates review leads, not a human sign-off."""
import re,csv,hashlib,subprocess,sys
from pathlib import Path
def targets(base):
 return [p for top in ('src','USB','scripts') for p in sorted((base/top).rglob('*')) if p.is_file() and p.suffix in ('.c','.h','.inc','.manifest','.py','.pl','.cmd','.sh','.s','.ps1') and 'build' not in p.parts and '__pycache__' not in p.parts]
rules={
 '进程或命令':'CreateProcess|ShellExecute|TerminateProcess|OpenProcess|CreateThread|GetProcessTimes|exec |kill |systemctl|powershell|Get-WindowsFeature',
 '文件访问':'CreateFile|ReadFile|WriteFile|SetFileInformation|FlushFile|openat|renameat|unlink|sysopen|FindFirstFile|opendir|lstat|mkdir|readlocal|fopen|link\\(',
 '对话框与剪贴板':'Clipboard|WM_KEY|WM_CHAR|SHOpenFolder|IFileDialog',
 '本机配置查询':'Reg[A-Z]|HKLM|HKCU|Win32_|WMI|Service|/proc|/etc/|/sys/|GetAdapters|GetExtended',
 '内存与边界':'memcpy|memset|alloc\\(|release\\(|free\\(|length\\(|copy\\(|append\\(|size_t|sizeof|ENDOF',
 '外部接口及权限':'GetProcAddress|LoadLibrary|QueryDosDevice|REPARSE|O_NOFOLLOW|chmod|umask|TOKEN|OpenSCManager|GetDriveType',
 '需逐项查验':'ControlService|QueueUserAPC|WriteProcessMemory|VirtualProtect|VirtualAllocEx|SetWindowsHookEx|CreateRemoteThread|GetAsyncKeyState|RegSetValue|RegDelete|WinHttp|InternetOpen|WSAStartup|connect\\('}
out=Path('docs')
def make(base,name):
 files=targets(base)
 with (out/(name+'源码行索引.csv')).open('w',encoding='utf-8-sig',newline='') as f:
  w=csv.writer(f);w.writerow(['文件','行','用途','函数或入口（近似）','检查标签','源行散列前16位'])
  n=0
  for p in files:
   rel=p.relative_to(base).as_posix();fun='文件级'
   scope='测试' if '/test/' in rel else '开发与构建' if rel.startswith('scripts/') or p.suffix=='.py' else '运行或资源'
   for i,line in enumerate(p.read_text().splitlines(),1):
    a=re.match(r'^(?:sub |def |(?:[A-Za-z_][\w*]*\s+)+\**)(\w+)\s*(?:\([^;]*\)\s*\{|\{|\(.*\):)',line)
    if a:fun=a[1]
    tags=[k for k,v in rules.items() if re.search(v,line)]
    w.writerow([rel,i,scope,fun,'、'.join(tags) or '常规或待人工判读',hashlib.sha256(line.encode()).hexdigest()[:16]]);n+=1
 print(name,len(files),n)
if __name__=='__main__':
 if len(sys.argv)>1:make(Path(sys.argv[1]),'251')
 make(Path('.'),'252')
 with (out/'Windows导入表.csv').open('w',encoding='utf-8-sig',newline='') as file:
  w=csv.writer(file);w.writerow(['未签名构建','动态库','导入函数','源码引用（不含模拟层）'])
  for p in sorted(Path('rebuilt').glob('*.exe')):
   for line in subprocess.check_output(['objdump','-p',p],text=True).splitlines():
    if 'DLL Name:' in line:dll=line.split()[-1]
    m=re.search(r'<none>\s+\w+\s+(\w+)',line)
    if m:
     s=m[1];refs=[q.name+'#'+str(i) for q in targets(Path('.')) if q.parent==Path('src') and q.suffix in ('.inc','.c') for i,l in enumerate(q.read_text().splitlines(),1) if re.search(r'\b'+s+r'\b',l)]
     w.writerow([p.name,dll,s,' '.join(refs) or '查声明或链接记录'])
