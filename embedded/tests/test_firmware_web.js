'use strict';
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const app=fs.readFileSync(require('node:path').join(__dirname,'../web/app.js'),'utf8');
const nodes=new Map();const $=id=>{if(!nodes.has(id))nodes.set(id,{disabled:false,textContent:'',hidden:false,value:0});return nodes.get(id);};
['firmware-install','save','restart','reset','livery-install','city'].forEach($);
$('firmware-install').disabled=true;
let result={state:'installing',message:'Installing firmwareâ€¦',received:50,bytes:100,installed_version:'1.0.0',version:'1.1.0'};
let fail=false,posted=[],scheduled=[];
const context=vm.createContext({$,document:{querySelectorAll:()=>[...nodes.values()]},current:{version:'1.0.0'},firmwareBusy:false,contentBusy:false,
    t:s=>s,formatMB:n=>String(n),state:()=>{},refresh:async()=>{},post:async(path,body)=>{posted.push({path,body});if(fail)throw Error('offline');return result;},
    setTimeout:fn=>{scheduled.push(fn);return 1;},clearTimeout:()=>{}});
vm.runInContext(app.slice(app.indexOf('const firmwareDisabled = new Map();'),app.indexOf('const lookFavorites =')),context);
(async()=>{
    await vm.runInContext("firmwareUpdate('install')",context);
    assert.equal(posted[0].path,'/api/firmware-update');assert.equal($('firmware-progress').value,50);
    for(const id of ['save','restart','reset','livery-install','city'])assert.equal($(id).disabled,true);
    fail=true;await vm.runInContext("firmwareUpdate('status')",context);assert.equal($('save').disabled,true);assert.ok(scheduled.length);
    fail=false;result={state:'error',message:'failed',installed_version:'1.0.0'};
    await vm.runInContext("firmwareUpdate('status')",context);assert.equal($('save').disabled,false);assert.equal($('firmware-install').disabled,true);
    result={state:'idle',message:'ready',installed_version:'1.1.0'};
    await vm.runInContext("firmwareUpdate('status')",context);assert.equal($('firmware-installed').textContent,'1.1.0');
    result={state:'current',message:'Up to date',installed_version:'1.1.0',version:'1.1.0'};
    await vm.runInContext("firmwareUpdate('status')",context);assert.equal($('firmware-install').disabled,true);assert.equal($('firmware-latest').textContent,'1.1.0');
    assert.equal(posted.filter(p=>p.body.op==='install').length,1);
    fail=true;scheduled=[];await vm.runInContext("firmwareUpdate('check')",context);
    assert.equal($('save').disabled,true);assert.ok(scheduled.length,'Lost initial check response must schedule status recovery');
    fail=false;result={state:'current',message:'Up to date'};await scheduled.at(-1)();
    assert.equal(posted.at(-1).body.op,'status','Recovery must not repeat check/install');assert.equal($('save').disabled,false);
    console.log('Firmware WebUI passed: explicit install, progress, lock, interrupted polling and restart version.');
})().catch(error=>{console.error(error);process.exitCode=1;});
