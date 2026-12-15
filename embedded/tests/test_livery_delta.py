"""Real package and C++ transaction tests for differential installs."""
import hashlib,json,os,subprocess,sys,tempfile,unittest
import shutil
from pathlib import Path
from PIL import Image
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'embedded/tools'))
from build_livery_pack import build
from sd_manager import Package
from livery_delta import build_delta,records,encoded,verify_delta,add_deltas

class DeltaTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup);self.root=Path(self.temp.name)
        self.runner=os.environ.get('PLANESLATE_UPDATE_RUNNER')
        self.old=self.full('v1',[('A320','SWR','red'),('B738','RYR','blue'),('B752','DAL','yellow')])
        self.new=self.full('v2',[('A320','SWR','red'),('B738','RYR','green'),('A321','DAL','yellow'),('E190','KLM','purple')])
        self.delta=self.root/'delta.psu';self.info=build_delta(self.new,self.old,self.delta)

    def full(self,version,rows,product='mini_800',layout='large'):
        root=self.root/version;root.mkdir();entries=[]
        for i,(kind,airline,color) in enumerate(rows):
            # Deterministic textured PNGs ensure bandwidth savings are measurable.
            image=Image.new('RGBA',(80,20),color)
            for x in range(80):
                for y in range(20):
                    r,g,b,a=image.getpixel((x,y));image.putpixel((x,y),((r+x*y)%256,(g+x+y)%256,(b+x*3+y)%256,a))
            image.save(root/f'{i}.png');entries.append(dict(type=kind,airline=airline,layout=layout,png=f'{i}.png'))
        recipe=root/'recipe.json';recipe.write_text(json.dumps(dict(schema=1,version=version,mapping_version='m1',entries=entries)))
        build(recipe,root/'pack');package=Package(root/'pack/manual-recovery.zip');target=root/'full.psu'
        try:
            with target.open('wb') as stream:
                stream.write(encoded(dict(format='planeslate-update-v1',product=product,version=version,files=len(package.files),plan_sha256=package.plan,manifest_sha256=hashlib.sha256(package.manifest_raw).hexdigest(),manifest=package.manifest_raw.decode())))
                for name,size,checksum in package.files:
                    stream.write(encoded(dict(path=name,bytes=size,sha256=checksum)));stream.write(package.read(name,64*1024**2))
        finally:package.close()
        return target

    def run_install(self,path,card,success=True,product='mini_800'):
        if not self.runner:self.skipTest('Set PLANESLATE_UPDATE_RUNNER')
        result=subprocess.run([self.runner,str(path),str(card),product,hashlib.sha256(path.read_bytes()).hexdigest()],capture_output=True,text=True)
        self.assertEqual(result.returncode==0,success,result.stderr)
        return result

    def lookup(self,card,kind,airline):
        return subprocess.check_output([self.runner,'--lookup',str(card),kind,airline,'large'],text=True)

    def test_delta_smaller_and_reconstructed_exactly(self):
        self.assertEqual(self.info['reused_files'],2)
        self.assertEqual(self.info['transferred_files'],3) # Two images plus complete new index.
        self.assertLess(self.delta.stat().st_size,self.new.stat().st_size)
        verify_delta(self.delta,self.new,self.old)

    def test_real_install_changes_mappings_removals_and_retry(self):
        card=self.root/'card';self.run_install(self.old,card);self.run_install(self.delta,card)
        self.assertTrue(self.lookup(card,'A320','SWR').startswith('exact v2'))
        self.assertTrue(self.lookup(card,'A321','DAL').startswith('exact v2'))
        self.assertTrue(self.lookup(card,'B752','DAL').startswith('missing v2'))
        self.assertTrue(self.lookup(card,'E190','KLM').startswith('exact v2'))
        old_files={p:p.read_bytes() for p in (card/'library/generations/v1').rglob('*') if p.is_file()}
        self.run_install(self.delta,card,False) # Already activated: baseline changed.
        self.assertTrue(all(p.read_bytes()==data for p,data in old_files.items()))
        self.run_install(self.new,card) # Canonical full recovery remains usable.

    def test_corrupt_reuse_and_interruption_preserve_active_library(self):
        card=self.root/'card';self.run_install(self.old,card)
        truncated=self.root/'short.psu';truncated.write_bytes(self.delta.read_bytes()[:-20]);self.run_install(truncated,card,False)
        self.assertEqual(json.loads(subprocess.check_output([self.runner,'--info',str(card)]))['library'],'v1')
        self.run_install(self.delta,card) # Retry uses verified staged files.
        second=self.root/'corrupt-card';self.run_install(self.old,second)
        _,files=records(self.old);_,new_files=records(self.new)
        reused={f['sha256'] for f in new_files if f['path'].endswith('.png')}
        red=next(f for f in files if f['path'].endswith('.png') and f['sha256'] in reused)
        (second/red['path']).write_bytes(b'corrupt')
        self.run_install(self.delta,second,False)
        self.assertEqual(json.loads(subprocess.check_output([self.runner,'--info',str(second)]))['library'],'v1')
        self.run_install(self.new,second)
        self.assertTrue(self.lookup(second,'A320','SWR').startswith('exact v2'))

    def test_wrong_baseline_and_tampered_delta(self):
        card=self.root/'empty';self.run_install(self.delta,card,False)
        changed=self.root/'tampered.psu';changed.write_bytes(self.delta.read_bytes().replace(b'library/generations/v1/',b'library/generations/x1/',1))
        with self.assertRaises(ValueError):verify_delta(changed,self.new,self.old)
        card=self.root/'unsafe';self.run_install(self.old,card);self.run_install(changed,card,False)

    def test_feed_retains_full_recovery_and_verified_delta_metadata(self):
        upload=self.root/'upload';upload.mkdir();previous=self.root/'previous';previous.mkdir()
        full=upload/'mini_800-v2.psu';shutil.copyfile(self.new,full);shutil.copyfile(self.old,previous/'mini_800.psu')
        checksum=hashlib.sha256(full.read_bytes()).hexdigest()
        product=dict(id='mini_800',format='planeslate-update-v1',file=full.name,bytes=full.stat().st_size,sha256=checksum,url='https://github.com/PlaneSlate/liveries/releases/download/liveries-v2/'+full.name)
        (upload/'device-updates.json').write_text(json.dumps(dict(schema=1,version='v2',products=[product])))
        feed=add_deltas(upload,previous);delta=feed['products'][0]['delta']
        self.assertEqual(feed['products'][0]['sha256'],checksum)
        self.assertEqual(delta['base_version'],'v1')
        self.assertEqual(delta['base_manifest_sha256'],records(self.old)[0]['manifest_sha256'])
        self.assertEqual(delta['sha256'],hashlib.sha256((upload/delta['file']).read_bytes()).hexdigest())
        self.assertEqual(full.read_bytes(),self.new.read_bytes())

    def test_micro_delta_and_product_rejection(self):
        old=self.full('micro-v1',[('A320','SWR','red')],product='micro_360',layout='compact')
        new=self.full('micro-v2',[('A320','SWR','red'),('B738','RYR','blue')],product='micro_360',layout='compact')
        delta=self.root/'micro-delta.psu';build_delta(new,old,delta);card=self.root/'micro-card'
        self.run_install(old,card,product='micro_360')
        self.run_install(delta,card,False,product='mini_800')
        self.run_install(delta,card,product='micro_360')
        value=subprocess.check_output([self.runner,'--lookup',str(card),'A320','SWR','compact'],text=True)
        self.assertTrue(value.startswith('exact micro-v2'))

    def test_reused_images_are_not_copied_and_chained_updates_resolve_directly(self):
        card=self.root/'references';self.run_install(self.old,card);self.run_install(self.delta,card)
        _,new_files=records(self.new);_,old_files=records(self.old)
        old_hashes={f['sha256'] for f in old_files if f['path'].endswith('.png')}
        reused=[f for f in new_files if f['path'].endswith('.png') and f['sha256'] in old_hashes]
        self.assertTrue(reused)
        self.assertTrue(all(not (card/f['path']).exists() for f in reused))
        self.assertTrue((card/'library/generations/v2/reuse.bin').exists())
        third=self.full('v3',[('A320','SWR','red'),('A321','DAL','yellow'),('E190','KLM','purple')])
        delta=self.root/'third.psu';build_delta(third,self.new,delta);self.run_install(delta,card)
        self.assertTrue(self.lookup(card,'A320','SWR').startswith('exact v3'))
        self.assertTrue(self.lookup(card,'A321','DAL').startswith('exact v3'))
        self.assertTrue(self.lookup(card,'B738','RYR').startswith('missing v3'))
        table=(card/'library/generations/v3/reuse.bin').read_bytes()
        rows=[json.loads(table[i:i+1024]) for i in range(0,len(table),1024)]
        red=next(f for f in old_files if f['sha256']==reused[0]['sha256'])
        self.assertTrue(any(row['reuse']==red['path'] for row in rows))
        self.assertTrue(all(not (card/row['path']).exists() for row in rows))
        # Full recovery of the same generation must stop using its reference table.
        self.run_install(third,card)
        self.assertTrue(self.lookup(card,'A320','SWR').startswith('exact v3'))
        saved=json.loads(subprocess.check_output([self.runner,'--info',str(card)]))
        self.assertEqual(saved['library'],'v3')

    def test_corrupt_reference_table_and_interrupted_chained_update(self):
        card=self.root/'chain';self.run_install(self.old,card);self.run_install(self.delta,card)
        third=self.full('v3',[('A320','SWR','red'),('E190','KLM','purple')])
        delta=self.root/'third.psu';build_delta(third,self.new,delta)
        short=self.root/'short-chain.psu';short.write_bytes(delta.read_bytes()[:-10])
        self.run_install(short,card,False)
        self.assertTrue(self.lookup(card,'A320','SWR').startswith('exact v2'))
        self.run_install(delta,card)
        broken=self.root/'broken-table';self.run_install(self.old,broken);self.run_install(self.delta,broken)
        table=broken/'library/generations/v2/reuse.bin';data=bytearray(table.read_bytes());data[-1]=0;table.write_bytes(data)
        self.run_install(delta,broken,False)
        self.assertEqual(json.loads(subprocess.check_output([self.runner,'--info',str(broken)]))['library'],'v2')
        self.run_install(third,broken)
        self.assertTrue(self.lookup(broken,'A320','SWR').startswith('exact v3'))

if __name__=='__main__':unittest.main()
