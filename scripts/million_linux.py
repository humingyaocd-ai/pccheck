"""Offline synthetic benchmark, run on a dedicated workspace with spare disk space."""
from pathlib import Path
import tempfile,time,shutil,subprocess,os,openpyxl
with tempfile.TemporaryDirectory(dir='.') as tmp:
 d=Path(tmp).resolve()
 usb=d/'usb'
 shutil.copytree(Path(__file__).resolve().parents[1]/'USB',usb)
 (usb/'files.txt').write_text('*.hit\n*.absent\n')
 root=d/'data';root.mkdir()
 for j in range(1000):
  p=root/str(j);p.mkdir()
  src=p/'0.hit';src.touch()
  for i in range(1,1000):os.link(src,p/(str(i)+'.dat'))
 start=time.monotonic()
 result=subprocess.run(['sh',str(usb/'Linux/start.sh')],input=f'3\n2\n{root}\n0\n',text=True,capture_output=True,timeout=240,check=True)
 print('Linux elapsed',round(time.monotonic()-start,3),flush=True)
 wb=openpyxl.load_workbook(next((usb/'Reports').glob('*.xlsx')))
 scope=list(wb['搜索范围'].values)[1]
 print('files,hits,skip,error',scope[1:5],flush=True)
 assert int(scope[1])==1000000 and int(scope[2])==1000
 assert {r[1] for r in list(wb['文件搜索'].values)[1:]}=={str(root/str(j)/'0.hit') for j in range(1000)}
 print('PASS 1 million names, 1000 distinct files, 1000 directories')
