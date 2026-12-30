import tempfile,subprocess,shutil,zipfile,openpyxl,os
from pathlib import Path
with tempfile.TemporaryDirectory() as tmp:
 d=Path(tmp)/'中文 空格'
 shutil.copytree(Path(__file__).resolve().parents[1]/'USB',d,ignore=shutil.ignore_patterns('*.xlsx'))
 r=d/'Reports';r.mkdir(exist_ok=True)
 (d/'check.txt').write_text('linux\n=1+1\n')
 def run(mode,code=0):
  proc=subprocess.run(['sh',str(d/'Linux/native.sh'),mode],timeout=60,capture_output=True,env=dict(os.environ,PCCHECK_SAVED_PATH='=1+1'))
  assert proc.returncode==code,(proc.stdout,proc.stderr)
 run('run');run('run');run('check')
 files=list(r.glob('*.xlsx'));assert len(files)==3
 for f in files:
  assert not zipfile.ZipFile(f).testzip()
  w=openpyxl.load_workbook(f)
  assert len(w.sheetnames)==20 and w['操作系统'].max_row>1
  assert w['环境变量']['B2'].value=='=1+1' and w['环境变量']['B2'].data_type=='s'
  print('20 sheets, literal cells, ZIP integrity OK',w['已安装软件'].max_row)
 old=d/'old';r.rename(old);r.symlink_to(old);run('run',2);assert len(list(old.iterdir()))==3
 print('Reports symlink refused, previous reports intact')
