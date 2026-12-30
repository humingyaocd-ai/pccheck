from playwright.sync_api import sync_playwright
from pathlib import Path
import os,sys,subprocess,shutil,tempfile
root=Path(__file__).resolve().parents[1]
fixtures=Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory(dir=root) as tmp,sync_playwright() as api:
 browser=api.chromium.launch(executable_path=shutil.which('chromium'),args=['--disable-background-networking'])
 page=browser.new_page(offline=True)
 page.on('pageerror',lambda e:print(e))
 page.goto((root/'USB/历史对比.html').as_uri())
 def test(x,y,n):
  page.set_input_files('#older',x)
  page.set_input_files('#newer',y)
  page.click('#start')
  page.wait_for_function("!document.getElementById('start').disabled")
  print(n,page.inner_text('#message')[:70] if n=='bad' else page.inner_text('#counts'))
  if n=='bad':assert not page.is_visible('#view')
  else:
   assert page.is_visible('#view'),page.inner_text('#message')
   assert (page.locator('#rows tr').count()>0)==(n=='change')
 a=fixtures/'mock0.xlsx'
 test(a,a,'same')
 test(a,fixtures/'mock9.xlsx','change')
 broken=Path(tmp)/'bad.xlsx';data=bytearray(a.read_bytes());data[125]^=1;broken.write_bytes(data)
 test(a,broken,'bad')
 for script in ('native','run'):
  d=Path(tmp)/script
  shutil.copytree(root/'USB',d)
  subprocess.run(['sh',str(d/('Linux/'+script+'.sh')),'run'],capture_output=True,timeout=60,check=True)
  report=next((d/'Reports').glob('*.xlsx'))
  test(report,report,script)
 browser.close()
