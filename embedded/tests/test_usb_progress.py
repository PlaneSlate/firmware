import importlib.util,json
from io import BytesIO
from pathlib import Path
from types import SimpleNamespace
import pytest

def load():
    spec=importlib.util.spec_from_file_location('progress_manager',Path(__file__).parents[1]/'tools/sd_manager.py')
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module

def client(module,monkeypatch,events,supported=True):
    clock=[0.0];monkeypatch.setattr(module.time,'monotonic',lambda:clock[0])
    class Port:
        def write(self,data):return len(data)
        @property
        def in_waiting(self):return 2000
        def read(self,size):
            if not events:clock[0]+=100;return b''
            delay,reply=events.pop(0);clock[0]+=delay;return b'@PS1 '+json.dumps(reply).encode()+b'\n'
    result=module.Client.__new__(module.Client);result.sequence=0;result.buffer=bytearray();result.port=Port();result.progress_supported=supported;result.progress_callback=lambda event:None
    return result,clock

def progress(**values):return dict(id=1,ok=True,progress=True,phase='verifying',received=100,total=100,checked=1,files=5,**values)

def test_heartbeats_extend_wait_but_never_mean_success(monkeypatch):
    module=load();events=[(80,progress()),(80,progress()),(80,dict(id=1,ok=True,installed=True))]
    connection,clock=client(module,monkeypatch,events);observed=[];connection.progress_callback=observed.append
    assert connection.call('content-finish')['installed'] and len(observed)==2 and clock[0]==240

def test_other_request_heartbeats_do_not_extend_wait(monkeypatch):
    module=load();wrong=progress();wrong['id']=2;connection,_=client(module,monkeypatch,[(100,wrong)])
    with pytest.raises(TimeoutError):connection.call('content-finish')

def test_absolute_completion_deadline(monkeypatch):
    module=load();connection,_=client(module,monkeypatch,[(80,progress()) for _ in range(30)])
    with pytest.raises(TimeoutError):connection.call('content-finish')

def test_legacy_completion_wait_is_longer(monkeypatch):
    module=load();connection,_=client(module,monkeypatch,[(120,dict(id=1,ok=True))],False)
    assert connection.call('content-finish')['ok']

@pytest.mark.parametrize('field,value',[('phase','nonsense'),('received',-1),('checked','1')])
def test_invalid_progress_rejected(monkeypatch,field,value):
    module=load();event=progress();event[field]=value;connection,_=client(module,monkeypatch,[(1,event)])
    with pytest.raises(RuntimeError):connection.call('content-finish')

def test_failure_after_progress_is_not_success(monkeypatch):
    module=load();connection,_=client(module,monkeypatch,[(1,progress()),(1,dict(id=1,ok=False,error='Checksum mismatch'))])
    with pytest.raises(RuntimeError,match='Checksum'):connection.call('content-finish')

@pytest.mark.parametrize('device,package_device,accepted',[
    ('plus_1280','plus_1280',True),
    ('plus_1280','mini_800',False),
    ('mini_800','plus_1280',False),
    ('mini_800','mini_800',True),
])
def test_shared_liveries_keep_device_specific_airport_packages(device,package_device,accepted):
    module=load()
    path=SimpleNamespace(open=lambda mode:BytesIO(b'test'))
    package=SimpleNamespace(kind='content',product='mini_800',device_product=package_device,path=path,total=4,checksum='a'*64)
    operations=[]
    class Connection:
        def call(self,op,**fields):
            operations.append(op)
            if op=='info':return dict(protocol=1,sd=True,product=device,content_product='mini_800',content_protocol=1)
            if op=='content-chunk':return dict(offset=4)
            return dict(ok=True)
    if accepted:
        assert module.upload(Connection(),package,use_delta=False)['ok']
        assert operations==['info','content-start','content-chunk','content-finish']
    else:
        with pytest.raises(RuntimeError,match='Produkt'):module.upload(Connection(),package,use_delta=False)
        assert operations==['info']
