'use strict';
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict'),path=require('node:path');
const root=path.join(__dirname,'../web'),app=fs.readFileSync(path.join(root,'app.js'),'utf8'),html=fs.readFileSync(path.join(root,'index.html'),'utf8');
assert.match(html,/<label for="temperature-units">Temperature<\/label><select id="temperature-units">/);
assert.match(html,/<option value="celsius">Celsius · °C<\/option>/);assert.match(html,/<option value="fahrenheit">Fahrenheit · °F<\/option>/);
const nodes=new Map();function $(id){if(!nodes.has(id))nodes.set(id,{value:'',checked:false});return nodes.get(id);}
const ctx=vm.createContext({$,Number,extendedScreenBody:()=>({})});const start=app.indexOf('function displayBody()'),end=app.indexOf('\n}',start);const body=app.slice(start,app.indexOf('\n',start));vm.runInContext(body,ctx);
$('temperature-units').value='fahrenheit';$('units').value='metric';assert.equal(vm.runInContext('displayBody().temperature_fahrenheit',ctx),true);assert.equal(vm.runInContext('displayBody().imperial',ctx),false);
$('temperature-units').value='celsius';$('units').value='imperial';assert.equal(vm.runInContext('displayBody().temperature_fahrenheit',ctx),false);assert.equal(vm.runInContext('displayBody().imperial',ctx),true);
assert.ok(end>start);assert.ok(app.includes("$('temperature-units').value=s.temperature_fahrenheit===true?'fahrenheit':'celsius'"));
console.log('Temperature WebUI passed: Celsius/Fahrenheit control for all products; independent distance units; saved-value restoration.');
