'use strict';
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),assert=require('node:assert/strict');
const app=fs.readFileSync(path.join(__dirname,'../web/app.js'),'utf8'),html=fs.readFileSync(path.join(__dirname,'../web/index.html'),'utf8');
const nodes=new Map();function $(id){if(!nodes.has(id)){let value='';nodes.set(id,{get value(){return value;},set value(v){value=String(v);},checked:false,hidden:false,options:[]});}return nodes.get(id);}
const context=vm.createContext({$,displayProduct:'micro_360',t:s=>s,loadExtendedScreens:()=>{},displayVisibility:()=>{},extendedScreenBody:()=>({})});
vm.runInContext(app.slice(app.indexOf('function fillDisplay('),app.indexOf('function displayBody(')),context);
vm.runInContext(app.split('\n').find(line=>line.startsWith('function displayBody(')),context);
for(const [product,angle] of [['micro_360',.5],['mini_800',359.9],['plus_1280',180],['mini_800',90]]){
 context.settings={product_id:product,screen_rotation:angle};vm.runInContext('fillDisplay(settings)',context);
 assert.equal($('screen-orientation').hidden,product==='plus_1280');assert.equal($('screen-orientation-plus').hidden,product!=='plus_1280');
 assert.equal($('screen-orientation-label').htmlFor,product==='plus_1280'?'screen-orientation-plus':'screen-orientation');
 assert.equal(vm.runInContext('displayBody().screen_rotation',context),angle);
 if(product!=='plus_1280')assert.equal($('screen-orientation').value,angle.toFixed(1));
}
$('screen-orientation').value='';assert.ok(Number.isNaN(vm.runInContext('displayBody().screen_rotation',context)));
assert.equal(vm.runInContext('JSON.parse(JSON.stringify(displayBody())).screen_rotation',context),null);
assert.match(html,/<input id="screen-orientation"[^>]+min="0"[^>]+max="359\.9"[^>]+step="0\.1"/);
console.log('Free rotation WebUI passed: decimal round-trip, limits, empty input rejection, product switching and unchanged Plus selection.');
