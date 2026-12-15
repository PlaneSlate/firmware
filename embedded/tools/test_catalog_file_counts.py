"""Regression: install 8/9/10-file catalogs through the real firmware stream reader."""
import argparse,json,subprocess,sys,hashlib
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT.parent/'tools'))
from image_fixtures import generate
from catalog_package import write_stream,encoded,sha,validate_package

def check(executable,output):
 output.mkdir(parents=True,exist_ok=False);generate(output/'source');results=[]
 for count in (8,9,10):
  source=output/'source'/('fixture-catalog' if count==8 else 'fixture-airports')
  manifest=json.loads((source/'catalog/manifest.json').read_bytes())
  required=validate_package(manifest,lambda name,limit:(source/name).read_bytes())
  files={name:(source/name).read_bytes() for name in required}
  files['catalog/manifest.json']=(source/'catalog/manifest.json').read_bytes()
  if count==10:
   path='catalog/generations/test-catalog-2/cities.json.gz';raw=(ROOT/'web/cities.json.gz').read_bytes()
   files[path]=raw;manifest['places']=dict(path=path,bytes=len(raw),sha256=sha(raw));files['catalog/manifest.json']=encoded(manifest)
  for product in ('micro_360','mini_800'):
   target=output/(product+'-'+str(count)+'.psu');write_stream(files,target,product)
   header=json.loads(target.open('rb').readline());assert header['files']==count
   run=subprocess.run([str(executable),'--catalog-stream-verify',str(target)],capture_output=True,text=True)
   assert run.returncode==0,(product,count,run.stdout,run.stderr)
   results.append(dict(product=product,files=count,status='passed',output=run.stdout.strip()))
 receipt=dict(status='passed',executable_sha256=hashlib.sha256(executable.read_bytes()).hexdigest(),cases=results)
 (output/'results.json').write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
 print(json.dumps(receipt))
if __name__=='__main__':
 parser=argparse.ArgumentParser();parser.add_argument('--executable',required=True,type=Path);parser.add_argument('--output',required=True,type=Path);args=parser.parse_args();check(args.executable.resolve(),args.output.resolve())
