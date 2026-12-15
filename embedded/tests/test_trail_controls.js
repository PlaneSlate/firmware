'use strict';
const test=require('node:test'),assert=require('node:assert/strict'),vm=require('node:vm'),fs=require('node:fs'),path=require('node:path');
const app=fs.readFileSync(path.join(__dirname,'../web/app.js'),'utf8');
test('Clock designs follow the product, default to Split-Flap and preserve valid choices',()=>{
 const nodes=new Map();const $=id=>{if(!nodes.has(id))nodes.set(id,{checked:false,disabled:false,value:'',addEventListener(){}});return nodes.get(id);};
 $('clock-style').options=['split-flap','digital','analog'].map(value=>({value}));
 const context=vm.createContext({$,displayProduct:'micro_360',screenCustomizationVisibility(){},loadExtendedScreens(){},extendedScreenBody:()=>({})});
 vm.runInContext(app.slice(app.indexOf('const supportsRadarRunways='),app.indexOf('function draftSignature()')),context);
 for(const product_id of ['micro_360','mini_800','plus_1280']){
  context.device={product_id};vm.runInContext('fillDisplay(device)',context);assert.equal($('clock-style').value,'split-flap');
  assert.equal($('clock-style').options.find(o=>o.value==='analog').hidden,product_id==='plus_1280');
  for(const clock_style of ['split-flap','digital','analog','invalid']){
   context.device={product_id,clock_style};vm.runInContext('fillDisplay(device)',context);
   assert.equal($('clock-style').value,clock_style==='invalid'||product_id==='plus_1280'&&clock_style==='analog'?'split-flap':clock_style);
  }
 }
});
test('WebUI preserves the color choice while trails are disabled and saves both booleans',()=>{
 const nodes=new Map(),events={};const $=id=>{if(!nodes.has(id))nodes.set(id,{checked:false,disabled:false,value:'',addEventListener:(event,fn)=>events[id+event]=fn});return nodes.get(id);};
 const context=vm.createContext({$,displayProduct:'micro_360',screenCustomizationVisibility(){},loadExtendedScreens(){},extendedScreenBody:()=>({})});vm.runInContext(app.slice(app.indexOf('const supportsRadarRunways='),app.indexOf('function draftSignature()')),context);
 vm.runInContext('fillDisplay({})',context);assert.equal($('show-trails').checked,true);assert.equal($('trail-colors').checked,true);assert.equal($('trail-colors').disabled,false);
 assert.equal($('show-airports').checked,true);$('show-airports').checked=false;assert.equal(vm.runInContext('displayBody()',context).show_airports,false);
 vm.runInContext('fillDisplay({show_airports:false})',context);assert.equal($('show-airports').checked,false);
 $('show-trails').checked=false;events['show-trailschange']();assert.equal($('trail-colors').disabled,true);assert.equal($('trail-colors').checked,true);
 let body=vm.runInContext('displayBody()',context);assert.equal(body.show_aircraft_trails,false);assert.equal(body.altitude_trail_colors,true);
 $('show-trails').checked=true;events['show-trailschange']();assert.equal($('trail-colors').disabled,false);assert.equal($('trail-colors').checked,true);
 vm.runInContext('fillDisplay({show_aircraft_trails:false,altitude_trail_colors:false})',context);assert.equal($('trail-colors').checked,false);assert.equal($('trail-colors').disabled,true);
});
test('Tracking map settings default to 50 km with surroundings off and retain independent choices',()=>{
 const nodes=new Map();const $=id=>{if(!nodes.has(id))nodes.set(id,{checked:false,disabled:false,value:'',addEventListener(){}});return nodes.get(id);};
 const context=vm.createContext({$,displayProduct:'micro_360',screenCustomizationVisibility(){},loadExtendedScreens(){},extendedScreenBody:()=>({})});vm.runInContext(app.slice(app.indexOf('const supportsRadarRunways='),app.indexOf('function draftSignature()')),context);
 vm.runInContext('fillDisplay({})',context);let body=vm.runInContext('displayBody()',context);
 assert.equal(body.tracking_radius_km,50);assert.equal(body.tracking_show_other_aircraft,false);
 vm.runInContext('fillDisplay({mode:"tracking",tracking_radius_km:75,tracking_show_other_aircraft:true,radius_km:10})',context);
 body=vm.runInContext('displayBody()',context);assert.equal(body.tracking_radius_km,75);assert.equal(body.tracking_show_other_aircraft,true);
 $('device-mode').value='local';vm.runInContext('displayVisibility()',context);
 body=vm.runInContext('displayBody()',context);assert.equal(body.tracking_radius_km,75);assert.equal(body.tracking_show_other_aircraft,true);
});
test('Clock defaults preserve rotation and expose persistent clock choices independently',()=>{
 const nodes=new Map();const $=id=>{if(!nodes.has(id))nodes.set(id,{checked:false,disabled:false,value:'',addEventListener(){}});return nodes.get(id);};
 const context=vm.createContext({$,displayProduct:'micro_360',screenCustomizationVisibility(){},loadExtendedScreens(){},extendedScreenBody:()=>({})});vm.runInContext(app.slice(app.indexOf('const supportsRadarRunways='),app.indexOf('function draftSignature()')),context);
 vm.runInContext('fillDisplay({})',context);let body=vm.runInContext('displayBody()',context);
 assert.equal(body.clock_enabled,false);assert.equal(body.clock_permanent,false);assert.equal(body.clock_duration,10);
 assert.equal(body.clock_style,'split-flap');assert.equal(body.clock_24h,true);assert.equal(body.clock_seconds,false);
 vm.runInContext('fillDisplay({auto_rotate:false,clock_enabled:false,clock_permanent:true,clock_style:"analog",clock_duration:17,clock_24h:false,clock_seconds:true,clock_date:false,clock_weekday:false})',context);
 body=vm.runInContext('displayBody()',context);assert.equal(body.clock_permanent,true);assert.equal(body.clock_enabled,false);
 assert.equal(body.clock_style,'analog');assert.equal(body.clock_duration,17);assert.equal(body.clock_seconds,true);
 assert.equal(body.clock_24h,false);assert.equal(body.clock_date,false);assert.equal(body.clock_weekday,false);
});
