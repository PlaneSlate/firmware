'use strict';
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const app=fs.readFileSync(require('node:path').join(__dirname,'../web/app.js'),'utf8');
const nodes=new Map(),listeners={};
function $(id){if(!nodes.has(id))nodes.set(id,{id,value:'',checked:false,disabled:false,hidden:false,type:'text',checkValidity:()=>true,setAttribute:()=>{},addEventListener:(event,fn)=>{listeners[id+':'+event]=fn;}});return nodes.get(id);}
for(const [id,value] of Object.entries({ssid:'Guest','location-name':'Zurich',latitude:'47.37',longitude:'8.54',timezone:'Europe/Zurich',language:'en','map-style':'osm','radar-style':'categories',brightness:'80'}))$(id).value=value;
for(const id of ['open-network','missing-reporting','carto-clear','map-touch','interest-enabled','special-highlights','look-enabled'])$(id).type='checkbox';
for(const id of ['brightness','latitude','longitude'])$(id).type='number';
$('altitude-filter-enabled').type='checkbox';
for(const id of ['altitude-filter-min','altitude-filter-max'])$(id).type='number';
$('altitude-filter-min').value='0';$('altitude-filter-max').value='20000';
const fields=[...nodes.values(),$('password'),$('carto-key'),$('city')];
$('settings').querySelectorAll=()=>fields;
let request,reply={message:'Saved. Settings updated.'},calls=0,feedback,tab;
const context=vm.createContext({$,document:{querySelectorAll:()=>[]},window:{addEventListener:()=>{}},queueMicrotask:fn=>fn(),t:s=>s,
 busy:false,firmwareBusy:false,current:{mode:'local',storage_error:false},zones:[{name:'Europe/Zurich',rule:'CET-1CEST'}],savedSignature:null,saveUncertain:false,
 watchEntries:[],selectionBody:()=>({}),lookFavorites:{airlines:new Set(['SWR']),types:new Set(),families:new Set()},
 displayBody:()=>({mode:'local',screen_enabled:[true,true,true],tracking_screen_enabled:[true,true,true]}),lookPreferencesBody:()=>({look_outside_mode:'all'}),
 post:async(path,body)=>{assert.equal(path,'/api/settings');request=body;calls++;if(reply instanceof Error)throw reply;return typeof reply==='function'?reply():reply;},
 refresh:async()=>{},clearMapPreview:()=>{},showTab:name=>{tab=name;},message:(text,error)=>{feedback={text,error};}});
vm.runInContext(app.slice(app.indexOf('let altitudeFilterUnitFactor='),app.indexOf('function setLookUnits(')),context);
vm.runInContext(app.slice(app.indexOf('function draftSignature()'),app.indexOf('async function action(')),context);
const run=code=>vm.runInContext(code,context),submit=()=>listeners['settings:submit']({preventDefault(){}});
(async()=>{
 run('savedSignature=draftSignature();updateSaveState()');assert.equal($('save-bar').hidden,true);
 $('city').value='LSZH';run('updateSaveState()');assert.equal($('save-bar').hidden,true,'search text is not a saved change');
 $('brightness').value='70';run('updateSaveState()');assert.equal($('save-bar').hidden,false);assert.equal($('save').disabled,false);
 $('brightness').value='80';run('updateSaveState()');assert.equal($('save-bar').hidden,true,'returning to original clears dirty state');
 $('brightness').value='80.0';run('updateSaveState()');assert.equal($('save-bar').hidden,true,'equivalent numeric values are not dirty');$('brightness').value='80';
 $('latitude').value='';await submit();assert.equal(tab,'location');assert.equal(calls,0,'invalid hidden-tab data is never submitted');$('latitude').value='47.37';
 $('altitude-filter-enabled').checked=true;
 $('altitude-filter-min').value='1500';$('altitude-filter-max').value='1200';
 await submit();assert.equal(tab,'aircraft');assert.equal(calls,0);assert.match(feedback.text,/Minimum altitude/);
 $('altitude-filter-max').value='5000';
 run('setAltitudeFilterUnits(true,1500,5000)');
 $('brightness').value='70';reply=Error('offline');await submit();assert.equal(calls,1);assert.equal($('brightness').value,'70');assert.match(feedback.text,/not confirmed/);assert.equal($('save-bar').hidden,false);
 let finish;reply=()=>new Promise(resolve=>{finish=resolve;});const pending=submit();await submit();assert.equal(calls,2,'duplicate submission is blocked');
 $('brightness').value='60';finish({message:'Saved'});await pending;
 assert.equal($('brightness').value,'60');assert.equal($('save-bar').hidden,false,'edits made during save remain unsaved');
 reply={message:'Saved'};await submit();assert.equal($('save-bar').hidden,true);assert.equal(request.altitude_filter_enabled,true);assert.ok(Math.abs(request.altitude_filter_min_m-1500)<1e-8);assert.ok(Math.abs(request.altitude_filter_max_m-5000)<1e-8);assert.equal(request.provider,'adsb_lol');assert.equal(request.timezone_name,'Europe/Zurich');
 $('password').value='new-password';$('carto-key').value='test-key';await submit();assert.equal(request.password,'new-password');assert.equal(request.carto_api_key,'test-key');assert.equal($('password').value,'');assert.equal($('carto-key').value,'');assert.equal($('save-bar').hidden,true);
 $('brightness').value='40';reply=Object.assign(Error('rejected'),{status:400});await submit();assert.equal(feedback.text,'rejected');assert.equal($('brightness').value,'40');
 run('firmwareBusy=true;updateSaveState()');assert.equal($('save').disabled,true);
 console.log('Settings WebUI passed: reversion, transient searches, validation, lost response, retry, duplicate prevention, edits during save, secret clearing and update lock.');
})().catch(error=>{console.error(error);process.exitCode=1;});
