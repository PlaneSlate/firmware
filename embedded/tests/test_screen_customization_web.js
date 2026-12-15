'use strict';
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const app=fs.readFileSync(require('node:path').join(__dirname,'../web/app.js'),'utf8');
const nodes=new Map();function $(id){if(!nodes.has(id))nodes.set(id,{hidden:false,checked:true,value:'local',querySelector:()=>({}),closest:()=>({})});return nodes.get(id);}
const context=vm.createContext({$,t:s=>s,updateCustomInterests(){}});
vm.runInContext(app.slice(app.indexOf("let displayProduct="),app.indexOf("for(const key of ['local','tracking'])for")),context);
const run=code=>vm.runInContext(code,context);
for(const product of ['plus_1280','mini_800','micro_360']){
 run(`displayProduct='${product}';screenCustomizationVisibility()`);
 assert.equal($('sky-settings').hidden,product==='micro_360');
 for(const key of ['weather'])assert.equal($(key+'-settings').hidden,false);
 assert.equal($('clock-settings').hidden,false);assert.equal($('radar-settings').hidden,false);assert.equal($('statistics-settings').hidden,false);
 $('local-screen-1').checked=false;$('local-screen-2').checked=false;$('clock-enabled').checked=false;run('screenCustomizationVisibility()');
 for(const key of ['radar','statistics','clock'])assert.equal($(key+'-settings').hidden,true);
 $('local-screen-1').checked=true;$('local-screen-2').checked=true;$('clock-enabled').checked=true;
}
run("displayProduct='plus_1280'");
for(const key of ['sky','weather']){
 $(key+'-rotate').checked=false;$(key+'-seconds').value='27';run('screenCustomizationVisibility()');assert.equal($(key+'-settings').hidden,true);
 $(key+'-rotate').checked=true;run('screenCustomizationVisibility()');assert.equal($(key+'-settings').hidden,false);assert.equal($(key+'-seconds').value,'27');
}
$('device-mode').value='tracking';$('tracking-screen-1').checked=false;run('screenCustomizationVisibility()');assert.equal($('radar-settings').hidden,false);assert.equal($('tracking-rotation').hidden,false);
for(const key of ['statistics-settings','sky-rotation','clock-rotation','weather-rotation'])assert.equal($(key).hidden,true);
console.log('Screen customization passed: product availability, selection visibility, retained values and tracking radar.');

assert.ok(!app.includes("['nearby','Aircraft nearby']"));

// Seconds are an analog-only choice. Retain the preference while it is hidden.
$('clock-seconds').checked=true;
for(const product of ['plus_1280','mini_800','micro_360'])for(const style of ['digital','split-flap','analog']){
 $('clock-style').value=style;run(`displayProduct='${product}';screenCustomizationVisibility()`);
 const available=product!=='plus_1280'&&style==='analog';
 assert.equal($('clock-seconds-option').hidden,!available);
 assert.equal($('clock-seconds').disabled,!available);
 assert.equal($('clock-seconds').checked,true);
}
assert.ok(app.includes("$('clock-style').addEventListener('change',screenCustomizationVisibility)"));
console.log('Clock seconds visibility passed: analog only, retained preference, all products.');

const html=fs.readFileSync(require('node:path').join(__dirname,'../web/index.html'),'utf8');
assert.ok(!html.includes('<option value="airport"'));
assert.ok(!app.includes('airport_screen_enabled')&&!app.includes('airport-rotation'));
assert.ok(app.includes("s.mode==='tracking'?'tracking':'local'"));
