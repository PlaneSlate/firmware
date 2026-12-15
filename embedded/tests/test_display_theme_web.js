"use strict";
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const app=fs.readFileSync('embedded/web/app.js','utf8'),html=fs.readFileSync('embedded/web/index.html','utf8');
assert.match(html,/<select id="display-theme"><option value="dark" selected>Dark \(default\)<\/option><option value="light">Light<\/option>/);
assert.ok(html.indexOf('id="display-preview-settings"')<html.indexOf('id="display-theme-settings"'));
assert.ok(html.indexOf('id="display-theme-settings"')<html.indexOf('id="display-settings"'));
assert.match(app,/display:\[\$\('display-preview-settings'\),\$\('display-theme-settings'\),/);
const fields=new Map();const $=id=>{if(!fields.has(id))fields.set(id,{value:'0',checked:false});return fields.get(id);};
const context=vm.createContext({$,extendedScreenBody:()=>({})});
const start=app.indexOf('function displayBody()');const end=app.indexOf('\nfunction ',start+1);vm.runInContext(app.slice(start,end),context);
for(const theme of ['dark','light']){$('display-theme').value=theme;assert.equal(vm.runInContext('displayBody().display_theme',context),theme);}
const hydration=app.match(/\$\('display-theme'\)\.value=s\.display_theme==='light'\?'light':'dark';/)[0];
for(const [state,expected] of [[{},'dark'],[{display_theme:'dark'},'dark'],[{display_theme:'light'},'light'],[{display_theme:'bad'},'dark']]){context.s=state;vm.runInContext(hydration,context);assert.equal($('display-theme').value,expected);}
assert.match(app,/"Dark \(default\)":"Dunkel \(Standard\)"/);
assert.match(app,/"Light":"Hell"/);
console.log('Display theme placement, save payload, defaults and translations passed.');
