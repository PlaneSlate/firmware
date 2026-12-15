"use strict";
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict'),path=require('node:path');
const app=fs.readFileSync(path.join(__dirname,'../web/app.js'),'utf8');
const html=fs.readFileSync(path.join(__dirname,'../web/index.html'),'utf8');
const nodes=new Map(),$=id=>{if(!nodes.has(id))nodes.set(id,{value:'',checked:false,hidden:false,disabled:false,listeners:{},addEventListener(event,fn){this.listeners[event]=fn;}});return nodes.get(id);};
const context=vm.createContext({$,displayProduct:'micro_360',supportsRadarRunways:()=>false,screenCustomizationVisibility(){},loadExtendedScreens(){},extendedScreenBody:()=>({})});
vm.runInContext(app.slice(app.indexOf('function displayVisibility()'),app.indexOf('// One in-memory draft;')),context);
for(let i=0;i<7;i++)assert.match(html,new RegExp('id="airport-category-'+i+'"'));
vm.runInContext('fillDisplay({})',context);
assert.equal($('airport-categories').hidden,false);
for(let i=0;i<7;i++)assert.equal($('airport-category-'+i).checked,i<2);
const flags=[true,false,true,false,true,false,false];
context.status={airport_categories:flags,show_airports:true};vm.runInContext('fillDisplay(status)',context);
assert.deepEqual(Array.from(vm.runInContext('displayBody().airport_categories',context)),flags);
$('show-airports').checked=false;$('show-airports').listeners.change();
assert.equal($('airport-categories').hidden,true);
assert.deepEqual(Array.from(vm.runInContext('displayBody().airport_categories',context)),flags);
$('show-airports').checked=true;$('show-airports').listeners.change();assert.equal($('airport-categories').hidden,false);
for(let i=0;i<7;i++)$('airport-category-'+i).checked=false;
assert.deepEqual(Array.from(vm.runInContext('displayBody().airport_categories',context)),Array(7).fill(false));
console.log('Airport category WebUI: defaults, restored selection, conditional visibility, retained selection and all-off passed.');

// The toggle belongs immediately above the conditional group on every product.
assert.match(html,/id="show-airports"[^>]*>Show Airport Symbols<\/label>\s*<fieldset id="airport-categories"[^>]*hidden>/);
for(const product_id of ['micro_360','mini_800','plus_1280']){
 context.device={product_id,show_airports:false,airport_categories:flags};
 vm.runInContext('fillDisplay(device)',context);
 assert.equal($('airport-categories').hidden,true,product_id);
 $('show-airports').checked=true;$('show-airports').listeners.change();
 assert.equal($('airport-categories').hidden,false,product_id);
 assert.deepEqual(Array.from(vm.runInContext('displayBody().airport_categories',context)),flags,product_id);
}
