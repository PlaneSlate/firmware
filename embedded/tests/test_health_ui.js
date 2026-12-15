'use strict';
const test=require('node:test'),assert=require('node:assert/strict');
const ui=require('../web/health-ui.js');
const sample=()=>({schema:1,kind:'planeslate-health',device:{product:'micro_360',firmware:'0.9.43',uptime_ms:90000,boot_count:1,crash_count:0,restart_reason:'power_on'},memory:{status:'PASS',free_bytes:64000,minimum_bytes:48000,largest_block_bytes:32000,total_bytes:327680},storage:{mounted:true,measured:true,asset_version:'1.0.21',asset_update:'current'},network:{connected:true,reconnect_count:0,disconnect_count:0,rssi_dbm:-40},adsb:{provider:'adsb_lol',requests:1,valid_response:true,http_status:200,tls_error:0,aircraft_count:0,data_age_seconds:0,consecutive_errors:0,response_ms:1000,refresh_seconds:30},display:{initialized:true,page:0,mode:'local',brightness_percent:80,sleeping:false,render_errors:0},audit:{completed:true,status:'WARNING',trigger:'first_run',at_ms:90000,checks:[{id:'provider_data',status:'PASS'},{id:'dns',status:'NOT TESTED'}]},events:[]});
function target(){const doc={createElement(tag){return {tag,ownerDocument:doc,children:[],attributes:{},textContent:'',set innerHTML(value){throw Error('HTML injection');},append(...nodes){this.children.push(...nodes);},replaceChildren(){this.children=[];},setAttribute(k,v){this.attributes[k]=v;},addEventListener(){}};}};return doc.createElement('div');}
const text=root=>[root.textContent,...root.children.map(text)].join(' ');
test('zero values are measurements, missing measurements are never fabricated',()=>{
 assert.equal(ui.bytes(0),'0.0 KiB');assert.equal(ui.bytes(null),'Not measured');assert.equal(ui.duration(0),'0 s');assert.equal(ui.duration(undefined),'Not measured');assert.equal(ui.statusClass('NOT TESTED'),'unknown');
});
test('dashboard distinguishes an empty valid response from a failed request',()=>{
 const el=target();ui.render(el,sample());const result=text(el);
 assert.ok(result.includes('Valid data'));assert.ok(result.includes('Aircraft 0'));assert.ok(result.includes('NOT TESTED'));assert.ok(result.includes('No independent resolver probe'));
 const failed=sample();failed.adsb.valid_response=false;ui.render(el,failed);assert.ok(text(el).includes('Request failed or no valid data'));
});
test('dashboard identifies the fallback provider without exporting local network values',()=>{
 const report=sample(),el=target();report.adsb.provider='adsb_fi';
 ui.render(el,report);assert.ok(text(el).includes('adsb.fi (fallback)'));
 report.adsb.provider='adsb_lol';ui.render(el,report);assert.ok(text(el).includes('ADSB.lol'));assert.ok(!text(el).includes('adsb.fi (fallback)'));
});
test('rendering uses text and does not contaminate the redacted export with local network data',()=>{
 const report=sample(),el=target();report.device.firmware='<img src=x onerror=alert(1)>';
 const before=JSON.stringify(report);ui.render(el,report,{localNetwork:{ssid:'PRIVATE_WIFI',address:'192.168.99.42'}});
 assert.ok(text(el).includes('<img src=x onerror=alert(1)>'));assert.ok(text(el).includes('PRIVATE_WIFI'));assert.equal(JSON.stringify(report),before);assert.ok(!JSON.stringify(report).includes('PRIVATE_WIFI'));
});
test('unsupported and oversized health responses are rejected',()=>{
 for(const mutate of [x=>x.schema=99,x=>x.device.product='other',x=>x.events=Array(17).fill({}),x=>x.audit.checks=[{id:'private-url',status:'PASS'}],x=>x.audit.checks[0].status='GREAT']){const report=sample();mutate(report);assert.throws(()=>ui.validate(report));}
});
test('supported hardware variants validate and display their exact model',()=>{
 for(const [product,name] of [['micro_360','Micro'],['micro_480','Micro · 2.8″'],['micro_240','Micro \u00b7 1.28\u2033 Touch'],['micro_466','Micro · 1.75″ AMOLED'],['mini_800','Mini'],['plus_1280','Plus']]){
  const report=sample(),el=target();report.device.product=product;assert.equal(ui.validate(report),report);ui.render(el,report);assert.ok(text(el).includes('PlaneSlate '+name));
 }
});
test('night health distinguishes schedule, effective mode, wake override and missing measurements',()=>{
 const cases=[
  [{},'Not measured'],[{night_enabled:false},'Disabled'],[{night_enabled:true,night_mode:'off'},'Not measured'],
  [{night_enabled:true,night_time_valid:false,night_mode:'off'},'Waiting for valid device time'],
  ...[['off','Enabled · inactive'],['dim','Dimmed'],['sleep','Sleeping'],['clock','Clock only']].map(([night_mode,label])=>[{night_enabled:true,night_time_valid:true,night_mode},label]),
  ...['sleep','clock'].map(night_scheduled=>[{night_enabled:true,night_time_valid:true,night_mode:'dim',night_scheduled},'Temporarily awake (dimmed)'])
 ];
 for(const [display,label]of cases){const report=sample(),el=target();Object.assign(report.display,display);ui.render(el,report);assert.ok(text(el).includes('Night mode '+label));assert.ok(!text(el).includes('not implemented'));}
});
test('regional low-water sums cannot masquerade as observed simultaneous minima',()=>{
 const report=sample(),el=target();report.memory.minimum_bytes=528;
 report.memory.sampled_minimum_bytes=44000;report.memory.sampled_minimum_at_ms=90600;report.memory.sampled_minimum_phase='web_status';report.memory.sample_count=4;
 ui.render(el,report);const result=text(el);
 assert.ok(result.includes('SDK low-water sum (conservative) 0.5 KiB'));
 assert.ok(result.includes('Lowest observed free internal 43.0 KiB'));
 assert.ok(result.includes('While building WebUI status'));assert.ok(result.includes('can miss brief peaks'));
 assert.ok(!result.includes('Minimum since boot'));
});
