'use strict';
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict'),path=require('node:path');
const app=fs.readFileSync(path.join(__dirname,'../web/app.js'),'utf8');
const html=fs.readFileSync(path.join(__dirname,'../web/index.html'),'utf8');
const nodes=new Map(),events=new Map(),timers=[],calls=[],revoked=[];
const $=id=>{if(!nodes.has(id))nodes.set(id,{value:'',checked:false,hidden:true,disabled:false,textContent:'',removeAttribute(name){delete this[name];},addEventListener(name,fn){events.set(id+':'+name,fn);}});return nodes.get(id);};
let savedRequests=[],failSaved=false;
let fail=false,policy='public, max-age=60',age='30';
const context=vm.createContext({$,current:{request_key:'test-nonce',stadia_key_active:false,carto_key_active:false},post:async(path,body)=>{savedRequests.push({path,body});return {id:17};},URL:{createObjectURL:()=> 'blob:test',revokeObjectURL:url=>revoked.push(url)},AbortController,Date,Math,Number,t:s=>s,
  window:{addEventListener(){}},setTimeout:(fn,ms)=>{timers.push({fn,ms});return timers.length;},clearTimeout(){},
  fetch:async(url,options)=>{calls.push({url,options});if(url==='/api/map-preview')return {status:failSaved?503:200,ok:!failSaved,headers:{get:n=>n==='X-PlaneSlate-Preview-TTL'?'30':''},blob:async()=>({size:100,type:'image/png'})};return {status:fail?403:200,ok:!(fail&&(url.includes('cartocdn')||url.includes('stadiamaps'))),headers:{get:n=>({'Cache-Control':policy,Age:age}[n]||'')},blob:async()=>({size:100,type:'image/png'})};}});
vm.runInContext(app.slice(app.indexOf('// Demand-only single-tile preview:'),app.indexOf('// The four selection blocks')),context);
(async()=>{
  assert.equal(calls.length,0,'loading the page never requests a tile');
  for(const style of ['osm','dark-matter','positron','voyager'])assert.match(html,new RegExp('value="'+style+'"'));
  assert.match(html,/value="osm" selected/);assert.doesNotMatch(html,/value="stamen-|id="stadia-/);assert.doesNotMatch(app,/tiles\.stadiamaps\.com/);
  $('map-style').value='dark-matter';await vm.runInContext('previewMap()',context);
  assert.equal(calls.length,0);assert.match($('map-preview-status').textContent,/Enter your CARTO key/);
  $('carto-key').value='test-only-key';$('latitude').value='47.46';$('longitude').value='8.55';
  for(const [style,variant] of [['dark-matter','dark_all'],['positron','light_all'],['voyager','voyager']]){
    $('map-style').value=style;await vm.runInContext('previewMap()',context);
    assert.match(calls.at(-1).url,new RegExp('/rastertiles/'+variant+'/10/'));
    assert.equal(calls.at(-1).options.cache,'no-store');assert.equal(calls.at(-1).options.credentials,'omit');
    assert.equal(calls.at(-1).options.referrerPolicy,'no-referrer');
    assert.equal($('map-preview').hidden,false);assert.equal($('map-preview-carto').hidden,false);
    assert.equal(timers.at(-1).ms,30000,'provider freshness bounds object URL retention');
  }
  await timers.at(-1).fn();assert.equal($('map-preview').hidden,true);assert.ok(revoked.length>=3);
  fail=true;await vm.runInContext('previewMap()',context);assert.match(calls.at(-1).url,/tile.openstreetmap.org/);
  assert.equal(calls.at(-1).options.referrerPolicy,'origin');assert.equal(calls.at(-1).options.cache,'default');
  assert.equal(calls.at(-1).options.credentials,'omit');assert.ok(!calls.at(-1).url.includes('test-only-key'));
  assert.equal($('map-preview-carto').hidden,true);assert.match($('map-preview-status').textContent,/showing OSM/);
  assert.match($('map-preview-status').textContent,/HTTP 403/);assert.ok(!$('map-preview-status').textContent.includes('test-only-key'));
  fail=false;policy='no-store';await vm.runInContext('previewMap()',context);assert.match(calls.at(-1).url,/tile.openstreetmap.org/);
  policy='public, max-age=60';
  const beforeRemoved=calls.length;$('map-style').value='stamen-toner-dark';await vm.runInContext('previewMap()',context);assert.equal(calls.length,beforeRemoved);
  $('map-style').value='positron';$('carto-key').value='';context.current.carto_key_active=true;
  await vm.runInContext('previewMap()',context);assert.equal(savedRequests.at(-1).body.style,'positron');assert.equal($('map-preview-carto').hidden,false);
  failSaved=true;await vm.runInContext('previewMap()',context);assert.match(calls.at(-1).url,/tile.openstreetmap.org/);
  assert.equal($('map-preview-carto').hidden,true);assert.match($('map-preview-status').textContent,/HTTP 503/);
  $('map-style').value='osm';await vm.runInContext('previewMap()',context);
  assert.equal(calls.at(-1).options.referrerPolicy,'origin');assert.equal(calls.at(-1).options.cache,'default');
  events.get('map-style:input')();assert.equal($('map-preview').hidden,true);
  assert.doesNotMatch(app,/localStorage.*carto|sessionStorage.*carto/);
  console.log('CARTO WebUI passed: default, three styles, demand-only preview, expiry, cancellation and OSM fallback.');
})().catch(error=>{console.error(error);process.exitCode=1;});
