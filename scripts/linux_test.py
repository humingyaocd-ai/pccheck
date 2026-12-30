from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess,shutil,openpyxl,zipfile
with TemporaryDirectory() as t:
 d=Path(t)/'中文 U盘'
 root=Path(__file__).resolve().parents[1]/'USB'
 shutil.copytree(root,d,ignore=shutil.ignore_patterns('*.xlsx'))
 p=d/'Linux'
 def run(name,inp='',code=0):
  x=subprocess.run(['sh',str(p/(name+'.sh'))],text=True,input=inp,capture_output=True,timeout=60)
  assert x.returncode==code and not x.stderr,(x.returncode,x.stderr,x.stdout[-500:])
 run('start',f'6\n7\n{p}/bin/pc.pl\n0\n');run('run');run('check',code=2)
 (d/'check.txt').write_text('\ufeffperl\r\n=1+1\r\n$(touch SENTINEL)\r\n')
 (d/'files.txt').write_text('# 模拟\n*.pl\npc.*\n')
 run('check')
 run('start',f'5\n测试电脑\n\n3\n2\n{p}/bin\n4\n443\n4\n443\n2\n1\nperl\n\n3\n0\n')
 assert not (d/'SENTINEL').exists()
 reports=list((d/'Reports').glob('*.xlsx'))
 assert len(reports)==8,reports
 assert not list((d/'Reports').glob('*.tmp'))
 for f in reports:
  assert not zipfile.ZipFile(f).testzip()
  w=openpyxl.load_workbook(f)
  assert not any(c.data_type=='f' for s in w for line in s for c in line)
  assert '采集完整性' in w
  if '文件搜索' in w:assert w['文件搜索'].max_row==2 and w['文件搜索']['A2'].value=='pc.pl'
  if '专项排查' in w and '测试电脑' not in f.name:assert w['专项排查'].max_row==4 and w['专项排查']['A3'].value=='=1+1'
  if '文件校验' in w:assert w['文件校验']['C2'].value==__import__('hashlib').sha256((p/'bin/pc.pl').read_bytes()).hexdigest()
  if '操作系统' in w:assert len(w.sheetnames)==20
  print(len(w.sheetnames),w.sheetnames[1])
