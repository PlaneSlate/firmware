const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const source=fs.readFileSync(require('node:path').join(__dirname,'../web/app.js'),'utf8');
const fn=source.slice(source.indexOf('function redistributeWeights('),source.indexOf('function drawWeights('));
const scope=vm.createContext({});vm.runInContext(fn,scope);
let weights=[13,13,13,13,12,12,12,12];
for(let index=0;index<8;index++)for(let value=0;value<=100;value++){
 const next=scope.redistributeWeights(weights,index,value);assert.equal(next.reduce((a,b)=>a+b,0),100);assert.equal(next[index],value);assert.ok(next.every(n=>Number.isInteger(n)&&n>=0&&n<=100));
 assert.deepEqual(next,scope.redistributeWeights(weights,index,value));weights=Array.from(next);
}
assert.deepEqual(Array.from(scope.redistributeWeights([100,0,0,0,0,0,0,0],0,0)),[0,15,15,14,14,14,14,14]);
assert.ok(source.includes("entry.kind,key:entry.key"));assert.ok(source.includes("body.radar_symbol_style"));
console.log('Selection WebUI checks passed: all sliders at every integer, exact 100%, deterministic rounding and equal redistribution from zero.');
{
 const nodes={'custom-interests':{checked:false},'special-options':{querySelectorAll:()=>[{value:'government'}]},'special-enabled':{checked:true},'special-priority':{value:'high'},'look-distance':{value:'8'},'look-altitude':{value:'3000'}};
 const settingsScope=vm.createContext({$:id=>nodes[id],interestWeights:[13,13,13,13,12,12,12,12],watchEntries:[],specialAll:true,selectionImperial:false});
 vm.runInContext(source.slice(source.indexOf('function selectionBody('),source.indexOf('function renderWatchlist(')),settingsScope);
 const body=Object.assign({aircraft_selection:'closest',interest_enabled:false,look_outside_mode:'custom'},settingsScope.selectionBody());
 assert.equal(body.special_aircraft_priority,'high');assert.equal(body.aircraft_selection,'closest');assert.equal(body.interest_enabled,false);assert.equal(body.look_outside_mode,'custom');
 assert.equal(body.custom_interests,false);nodes['custom-interests'].checked=true;assert.equal(settingsScope.selectionBody().custom_interests,true);
 nodes['special-enabled'].checked=false;assert.equal(settingsScope.selectionBody().special_aircraft_priority,'off');
 console.log('Selection save preserves priority, selection mode and custom Look Outside choices.');
}
// Exercise the actual watchlist search/add/remove functions without network requests.
{
 const functions=source.slice(source.indexOf('function renderWatchlist('),source.indexOf("$('watch-search').addEventListener('input',searchWatch)"));
 class Element{constructor(){this.children=[];this.value='';this.textContent='';}replaceChildren(){this.children=[];}append(child){this.children.push(child);}setAttribute(){}querySelectorAll(){return this.children;}}
 const nodes=new Map();const $=id=>{if(!nodes.has(id))nodes.set(id,new Element());return nodes.get(id);};
 const row=(code,label,detail,text,codes)=>({code,label,detail,text,codes});
 const catalog={airlines:[row('SWR','Swiss International Air Lines · SWR','LX','swiss international air lines swr lx',['swr','lx'])],types:[row('A388','Airbus A380-800 · A388','Airbus','airbus a380-800 a388',['a388']),row('C172','Cessna 172 · C172','Cessna','cessna 172 c172',['c172'])]};
 const scope=vm.createContext({$,document:{createElement:()=>new Element()},normalize:s=>s.toLowerCase(),loadLookCatalog:async()=>catalog,watchEntries:[],watchRequest:0,updateSaveState:()=>{}});vm.runInContext(functions,scope);
 (async()=>{
  $('watch-search').value='LX';await scope.searchWatch();const airline=$('watch-results').children.find(e=>e.textContent.includes('airline'));assert.ok(airline);airline.onclick();assert.equal(scope.watchEntries[0].key,'SWR');
  await scope.searchWatch();assert.ok(!$('watch-results').children.some(e=>e.textContent.includes('airline')));
  $('watch-search').value='Airbus';await scope.searchWatch();assert.ok($('watch-results').children.some(e=>e.textContent.includes('A388')&&e.textContent.includes('aircraft')));
  $('watch-search').value='swr123';await scope.searchWatch();const callsign=$('watch-results').children.find(e=>e.textContent.includes('callsign'));assert.ok(callsign);callsign.onclick();assert.equal(scope.watchEntries[1].key,'SWR123');
  $('watch-search').value='HB-JNA';await scope.searchWatch();const registration=$('watch-results').children.find(e=>e.textContent.includes('registration'));assert.ok(registration);registration.onclick();assert.equal(scope.watchEntries[2].key,'HBJNA');
  scope.renderWatchlist();$('watch-selected').children[0].onclick();assert.equal(scope.watchEntries.length,2);
  console.log('Watchlist WebUI checks passed: IATA/ICAO/name and manufacturer search, exact free entries, canonical IDs, duplicate exclusion and removal.');
 })().catch(e=>{console.error(e);process.exitCode=1;});
}
