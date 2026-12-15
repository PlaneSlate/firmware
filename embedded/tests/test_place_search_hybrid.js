'use strict';
const test=require('node:test'),assert=require('node:assert/strict');
require('../web/timezone-lookup.js');
const {Search,Catalogs,photonRows}=require('../web/place-search.js');
const feature=(name,lon,lat)=>({type:'Feature',geometry:{type:'Point',coordinates:[lon,lat]},properties:{name,countrycode:'CH'}});
const town=feature('Zurich',8.5417,47.3769);
test('online coordinates produce a correct editable timezone without calling offline search',async()=>{
 let calls=0;const search=new Search({fetcher:async(url,options)=>{calls++;assert.ok(url.includes('q=Z%C3%BCrich'));assert.equal(options.credentials,'omit');return {ok:true,json:async()=>({features:[town]})};}});
 const result=await search.search('Zürich',{offline:()=>{throw Error('unexpected fallback');}});
 assert.equal(result.source,'online');assert.deepEqual(result.rows[0].slice(2),[47.3769,8.5417,'Europe/Zurich']);
 await search.search('Zürich',{offline:()=>[]});assert.equal(calls,1);
});
test('airport codes stay local and retain their existing timezone',async()=>{
 const row=['Zurich Airport','CH',47.45,8.56,'Europe/Zurich','ZRH','LSZH'];
 const search=new Search({fetcher:()=>{throw Error('unexpected online request');}});
 assert.deepEqual(await search.search('ZRH',{airports:async()=>[row],offline:()=>[]}),{rows:[row],source:'offline'});
});
test('network error, timeout, empty and malformed answers use offline results',async()=>{
 for(const fetcher of [async()=>{throw Error('network');},async()=>({ok:false}),async()=>({ok:true,json:async()=>({features:[]})}),async()=>({ok:true,json:async()=>({})}),
  (_,options)=>new Promise((resolve,reject)=>options.signal.addEventListener('abort',()=>reject(Error('timeout'))))]){
   const search=new Search({fetcher,timeout:10});let offline=0;
   const result=await search.search('Zurich',{offline:async()=>{offline++;return [['Local Zurich']];}});
   assert.equal(offline,1);assert.equal(result.source,'offline');assert.equal(result.rows[0][0],'Local Zurich');
 }
});
test('cancelled requests never start fallback or replace newer results',async()=>{
 const controller=new AbortController();let offline=0;
 const search=new Search({fetcher:async()=>{controller.abort();throw Error('cancelled');}});
 await assert.rejects(search.search('Zurich',{signal:controller.signal,offline:()=>{offline++;return [];}}),{name:'AbortError'});
 assert.equal(offline,0);
});
test('response validation rejects invalid coordinates and duplicate results',()=>{
 assert.equal(photonRows({features:[town,town,feature('Invalid',181,0),feature('NaN',0,null)]}).length,1);
 for(const [lat,lon,zone]of [[37.7749,-122.4194,'America/Los_Angeles'],[40.7128,-74.006,'America/New_York'],[35.6762,139.6503,'Asia/Tokyo']])
  assert.equal(globalThis.PlaneSlateTimezone(lat,lon),zone);
});
test('ordinary network failures do not suppress online searches for the next query',async()=>{
 let calls=0;const search=new Search({fetcher:async()=>{if(++calls===1)throw Error('temporary failure');return {ok:true,json:async()=>({features:[town]})};}});
 await search.search('Roggwil',{offline:async()=>[]});
 assert.equal((await search.search('New York',{offline:async()=>[]})).source,'online');assert.equal(calls,2);
 assert.equal(new Search().timeout,12000);
});
test('a stalled airport lookup cannot block a subsequent town search',async()=>{
 const controller=new AbortController();const search=new Search({fetcher:async()=>({ok:true,json:async()=>({features:[town]})})});
 const pending=search.search('rog',{signal:controller.signal,airports:()=>new Promise(()=>{}),offline:()=>[]});
 controller.abort();await assert.rejects(pending,{name:'AbortError'});
 assert.equal((await search.search('Roggwil',{offline:()=>[]})).source,'online');
});
test('browser offline catalogs are fetched once and retain airport and accent matching',async()=>{
 const calls=[];const row=['Zurich Airport','CH',47.45,8.56,'Europe/Zurich','ZRH','LSZH'];
 const city=['Roggwil','CH',47.23,7.82,'Europe/Zurich'];
 const catalogs=new Catalogs({fetcher:async url=>{calls.push(url);return {ok:true,json:async()=>url==='/airports.json'?[row]:[city,['São Paulo','BR',-23.55,-46.63,'America/Sao_Paulo']]};}});
 assert.deepEqual(await catalogs.search('zrh',{airportsOnly:true}),[row]);
 assert.deepEqual(await catalogs.search('roggwil'),[city]);
 assert.deepEqual(await catalogs.search('Roggwil CH'),[city]);
 assert.equal((await catalogs.search('sao paulo'))[0][0],'São Paulo');
 assert.deepEqual(calls,['/airports.json','/cities.json']);
});
test('failed catalog downloads are retried, invalid coordinates are rejected',async()=>{
 let calls=0;const catalogs=new Catalogs({fetcher:async()=>({ok:++calls>1,json:async()=>[['bad','CH',999,0,'Etc/UTC']]})});
 await assert.rejects(catalogs.search('abc'));await assert.rejects(catalogs.search('abc'),/Invalid local places/);assert.equal(calls,2);
});


test('a cold airport lookup slower than 1.5 seconds still wins over city search',async()=>{
 const row=['Zürich Airport','CH',47.464699,8.54917,'Europe/Zurich','ZRH','LSZH'];let online=0;
 const search=new Search({fetcher:async()=>{online++;return {ok:true,json:async()=>({features:[town]})};}});
 const result=await search.search('ZRH',{airports:()=>new Promise(resolve=>setTimeout(()=>resolve([row]),1600)),offline:()=>[]});
 assert.deepEqual(result,{rows:[row],source:'offline'});assert.equal(online,0);
});

test('airport lookup failure is reported instead of returning misleading city results',async()=>{
 let online=0;const search=new Search({fetcher:async()=>{online++;return {ok:true,json:async()=>({features:[town]})};},airportTimeout:10});
 await assert.rejects(search.search('ZRH',{airports:()=>new Promise(()=>{}),offline:()=>[]}),/timed out/);
 await assert.rejects(search.search('LSZH',{airports:async()=>{throw Error('Local airport search unavailable');},offline:()=>[]}),/Local airport/);
 assert.equal(online,0);
});

test('an unknown four-letter code can still resolve as an ordinary town',async()=>{
 let online=0;const search=new Search({fetcher:async()=>{online++;return {ok:true,json:async()=>({features:[feature('Bern',7.4474,46.948)]})};}});
 const result=await search.search('Bern',{airports:async()=>[],offline:()=>[]});assert.equal(result.source,'online');assert.equal(result.rows[0][0],'Bern');assert.equal(online,1);
});

test('the shipped Zurich airport matches IATA and ICAO and needs no catalog download for a code query',async()=>{
 const fs=require('node:fs'),zlib=require('node:zlib'),path=require('node:path');
 const rows=JSON.parse(zlib.gunzipSync(fs.readFileSync(path.join(__dirname,'../web/airports.json.gz'))));
 const airport=rows.find(row=>row[5]==='ZRH');assert.ok(airport);assert.equal(airport[6],'LSZH');assert.equal(airport[4],'Europe/Zurich');
 for(const code of ['ZRH','zrh','LSZH','lszh']){
  const search=new Search({fetcher:()=>{throw Error('City lookup must not run for a known airport code');}});
  const result=await search.search(code,{airports:async(q,signal)=>{assert.equal(q,code);return [airport];},offline:()=>{throw Error('Bulk catalog download must not run');}});
  assert.deepEqual(result.rows,[airport]);assert.equal(result.source,'offline');
 }
 const app=fs.readFileSync(path.join(__dirname,'../web/app.js'),'utf8');assert.ok(app.includes("airports:(q,signal)=>post('/api/airports',{q},signal)"));
});
