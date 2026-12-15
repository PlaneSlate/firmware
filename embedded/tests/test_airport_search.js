'use strict';
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict'),zlib=require('node:zlib');
const path=require('node:path'),root=path.join(__dirname,'../web');
const app=fs.readFileSync(path.join(root,'app.js'),'utf8');
const airports=JSON.parse(zlib.gunzipSync(fs.readFileSync(path.join(root,'airports.json.gz'))));
const towns=[['Zurich','CH',47.3769,8.5417,'Europe/Zurich']];
const elements=new Map();
function element(){return {value:'',textContent:'',hidden:false,children:[],listeners:{},append(child){this.children.push(child);},replaceChildren(){this.children=[];},addEventListener(event,fn){this.listeners[event]=fn;}};}
const $=id=>{if(!elements.has(id))elements.set(id,element());return elements.get(id);};
const normalized=s=>s.normalize('NFD').replace(/[\u0300-\u036f]/g,'').toLowerCase();
let calls=0,airportCalls=0;
const context=vm.createContext({$,t:s=>s,AbortController,DOMException,setTimeout,clearTimeout,fetch:async(url)=>{
    if(url.startsWith('https://'))throw Error('offline test');
    assert.ok(['/cities.json','/airports.json'].includes(url));calls++;
    return {ok:true,json:async()=>url==='/airports.json'?airports:towns};
},document:{createElement:element},zones:[{name:'Europe/Zurich'},{name:'Europe/London'},{name:'Etc/UTC'}]});
context.current={request_key:'test'};
context.post=async(path,body,signal)=>{
 assert.equal(path,'/api/airports');assert.ok(body&&typeof body.q==='string');assert.ok(!signal?.aborted);airportCalls++;
 const code=body.q.toUpperCase();const exact=airports.filter(row=>row[5]===code||row[6]===code);
 return exact.length?exact:[];
};
vm.runInContext(fs.readFileSync(path.join(root,'place-search.js'),'utf8'),context);
vm.runInContext("let placeRequest=0,placeAbort,timezoneManual=false; const normalize=s=>s.normalize('NFD').replace(/[\\u0300-\\u036f]/g,'').toLowerCase();\n"+
    app.slice(app.indexOf('const hybridPlaces='),app.indexOf("$('city').addEventListener('input'")),context);
(async()=>{
    for(const query of ['Zurich Airport','ZRH','LSZH','Heathrow','LHR','EGLL']){
        $('city').value=query;await vm.runInContext('search()',context);
        const code=['ZRH','LSZH','Zurich Airport'].includes(query)?'LSZH':'EGLL';
        const result=$('places').children.find(button=>button.textContent.includes(code));assert.ok(result,query);
        result.listeners.click();
        const row=airports.find(row=>row[6]===code);assert.equal($('latitude').value,row[2]);assert.equal($('longitude').value,row[3]);
        assert.equal($('timezone').value,code==='LSZH'?'Europe/Zurich':'Europe/London');
    }
    $('city').value='Zurich';await vm.runInContext('search()',context);
    assert.ok($('places').children.some(row=>row.textContent==='Zurich, CH'));
    $('places').children.find(row=>row.textContent==='Zurich, CH').listeners.click();assert.equal($('timezone').value,'Europe/Zurich');
    $('timezone').value='Etc/UTC';$('timezone').listeners.change();
    $('city').value='ZRH';await vm.runInContext('search()',context);$('places').children[0].listeners.click();assert.equal($('timezone').value,'Etc/UTC','Manual timezone survives a new place selection');
    $('timezone').value='';$('timezone').listeners.change();$('city').value='ZRH';await vm.runInContext('search()',context);$('places').children[0].listeners.click();assert.equal($('timezone').value,'Europe/Zurich');
    $('city').value='impossibleplace123';await vm.runInContext('search()',context);assert.ok($('places').children[0].textContent.includes('No matching'));
    assert.ok(app.includes('Ort oder Flughafen suchen'));assert.ok(fs.readFileSync(path.join(root,'index.html'),'utf8').includes('Set coordinates manually'));
    assert.equal(calls,2,'Each fallback catalog is downloaded only once');assert.ok(airportCalls>=6,'Code searches use the small device search response');
    $('city').value='ZRH';const old=vm.runInContext('search()',context);$('city').value='London';await old;assert.equal($('places').children.length,0,'Stale results must not change the current location');
    console.log('Local place search passed: cached catalogs, names, IATA/ICAO, cities, timezone suggestion/manual override, stale-result protection and manual fallback.');
})().catch(error=>{console.error(error);process.exitCode=1;});
