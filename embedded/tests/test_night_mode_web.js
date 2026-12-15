'use strict';
const test=require('node:test'),assert=require('node:assert/strict'),vm=require('node:vm'),fs=require('node:fs'),path=require('node:path');
const app=fs.readFileSync(path.join(__dirname,'../web/app.js'),'utf8');
test('Night mode defaults, independent brightness and persisted schedule survive form refresh',()=>{
 const nodes=new Map();const $=id=>{if(!nodes.has(id))nodes.set(id,{checked:false,disabled:false,value:'',addEventListener(){}});return nodes.get(id);};
 const context=vm.createContext({$,displayProduct:'micro_360',screenCustomizationVisibility(){},loadExtendedScreens(){},extendedScreenBody:()=>({})});vm.runInContext(app.slice(app.indexOf('const supportsRadarRunways='),app.indexOf('function draftSignature()')),context);
 const run=code=>vm.runInContext(code,context);
 run('fillDisplay({})');let body=run('displayBody()');
 assert.equal(body.night_enabled,false);assert.equal(body.night_start,'22:00');assert.equal(body.night_end,'07:00');assert.equal(body.night_behavior,'dim');assert.equal(body.night_brightness,10);assert.equal(body.brightness,80);
 for(const behavior of ['dim','sleep','clock']){
  run(`fillDisplay({brightness:65,night_enabled:true,night_start:'23:15',night_end:'06:45',night_behavior:'${behavior}',night_brightness:4})`);
  body=run('displayBody()');assert.equal(body.night_enabled,true);assert.equal(body.night_start,'23:15');assert.equal(body.night_end,'06:45');assert.equal(body.night_behavior,behavior);assert.equal(body.night_brightness,4);assert.equal(body.brightness,65);
 }
 $('night-enabled').checked=false;body=run('displayBody()');assert.equal(body.night_enabled,false);assert.equal(body.night_start,'23:15');assert.equal(body.night_behavior,'clock');
});
