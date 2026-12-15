'use strict';
const test=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm'),path=require('node:path');
const app=fs.readFileSync(path.join(__dirname,'../web/app.js'),'utf8');
test('Custom Interests shows only its panel and preserves saved weights while disabled',()=>{
 const handlers={},nodes={'custom-interests':{checked:false,setAttribute(k,v){this[k]=v;},addEventListener(e,fn){handlers[e]=fn;}},'interests-settings':{hidden:true},'interest-enabled':{checked:false},'device-mode':{value:'local'}};
 const scope=vm.createContext({$:id=>nodes[id],updateSaveState(){},interestWeights:[100,0,0,0,0,0,0,0]});
 vm.runInContext(app.slice(app.indexOf('function updateCustomInterests()'),app.indexOf('function fillSelection(')),scope);
 scope.updateCustomInterests();assert.equal(nodes['interests-settings'].hidden,true);
 nodes['custom-interests'].checked=true;handlers.change();assert.equal(nodes['interests-settings'].hidden,false);assert.equal(nodes['interest-enabled'].checked,true);
 nodes['custom-interests'].checked=false;handlers.change();assert.equal(nodes['interests-settings'].hidden,true);assert.equal(nodes['custom-interests']['aria-expanded'],'false');
 nodes['custom-interests'].checked=true;nodes['device-mode'].value='airport';scope.updateCustomInterests();assert.equal(nodes['interests-settings'].hidden,true);
 assert.deepEqual(Array.from(scope.interestWeights),[100,0,0,0,0,0,0,0]);
});
test('System Health reads nothing while its disclosure is closed',async()=>{
 let calls=0;const nodes={'system-health':{open:false}};
 const scope=vm.createContext({$:id=>nodes[id],current:{},healthBusy:false,contentBusy:false,firmwareBusy:false,document:{hidden:false},post:()=>{calls++;}});
 vm.runInContext(app.slice(app.indexOf('async function refreshHealth('),app.indexOf("$('health-refresh').addEventListener")),scope);
 for(const op of ['status','audit','export'])await scope.refreshHealth(op);
 assert.equal(calls,0);
});
