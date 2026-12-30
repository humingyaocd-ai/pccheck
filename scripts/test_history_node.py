"""Run actual history page JS offline using Node, with ElementTree and a small DOM shim."""
import tempfile,shutil,subprocess,sys,json
from pathlib import Path
root=Path(__file__).resolve().parents[1]
src=(root/'USB/历史对比.html').read_text().split('<script>')[1].split('</script>')[0]
shim=r"""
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
let document={getElementById:id=>map[id]??=( {value:'',add(){},replaceChildren(){},insertRow(){return {insertCell(){return {}}}}} )};
"""
test=r"""
(async()=>{
 function f(name){let b=fs.readFileSync(name);return {size:b.length,arrayBuffer:()=>b.buffer.slice(b.byteOffset,b.byteOffset+b.length)}}
 for(let [x,y,expected] of tests){
 $('older').files=[f(x)];$('newer').files=[f(y)];
 await $('start').onclick();
 if(expected==='invalid')assert($('view').hidden);
 else {assert(!$('view').hidden,$('message').textContent);assert.equal(changes.length>0,expected==='changed')}
 console.log('PASS',expected,changes.length)
 }
})().catch(e=>{console.error(e);process.exitCode=1})
"""
with tempfile.TemporaryDirectory(dir=root) as tmp:
 d=Path(tmp);a=Path(sys.argv[1]).resolve();w=a/'mock0.xlsx';bad=d/'bad.xlsx';b=bytearray(w.read_bytes());b[125]^=1;bad.write_bytes(b)
 cases=[[w,w,'same'],[w,a/'mock9.xlsx','changed'],[w,bad,'invalid']]
 for script in ('native','run'):
  usb=d/script;shutil.copytree(root/'USB',usb)
  subprocess.run(['sh',str(usb/('Linux/'+script+'.sh')),'run'],stdout=subprocess.DEVNULL,timeout=60,check=True)
  r=next((usb/'Reports').glob('*.xlsx'));cases.append([r,r,script])
 js=d/'test.js';js.write_text(shim+src+'\nconst tests='+json.dumps(cases,default=str)+';\n'+test)
 subprocess.run(['node',str(js)],check=True,timeout=90)
