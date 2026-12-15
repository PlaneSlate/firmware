'use strict';
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const app=fs.readFileSync(require('node:path').join(__dirname,'../web/app.js'),'utf8');
const nodes=new Map();
function node(id='') {return {id,hidden:false,value:'',children:[],attributes:{},events:{},valid:true,
 setAttribute(k,v){this.attributes[k]=v;},getAttribute(k){return this.attributes[k];},
 addEventListener(type,fn){this.events[type]=fn;},focus(){document.activeElement=this;},checkValidity(){return this.valid;},
 append(child){child.parent=this;this.children.push(child);},
 insertBefore(child){if(child.id)nodes.set(child.id,child);this.append(child);},closest(){return this.card||(this.card=node('card-'+this.id));}};}
function $(id){if(!nodes.has(id))nodes.set(id,node(id));return nodes.get(id);}
const names=['location','aircraft','display','connection','system'];
const tabs=names.map(n=>$('tab-'+n));
const document={querySelectorAll:()=>tabs,querySelector:s=>$(s),createElement:()=>node()};
// Preserve the real initial panel assignment and real tab-switching function.
let healthReads=0;
const context=vm.createContext({$,document,location:{hash:''},current:null,scheduleDisplayPreview(){},queueMicrotask:fn=>fn(),refreshHealth(){healthReads++;}});
vm.runInContext(app.slice(app.indexOf('const tabs='),app.indexOf('for(const [key,title,names]')),context);
$('watch-search').value='Unsaved registration';
for(const name of [...names,'aircraft','system','aircraft']){
 vm.runInContext('showTab('+JSON.stringify(name)+')',context);
 for(const id of ['watchlist-settings','special-settings','interests-settings','look-settings']){
  const card=$(id);assert.equal(card.parent.id,'panel-aircraft');
  assert.equal(card.parent.hidden,name!=='aircraft');
 }
 for(const tab of tabs)assert.equal(tab.attributes['aria-selected'],String(tab.id==='tab-'+name));
 assert.equal($('watch-search').value,'Unsaved registration');
}
assert.deepEqual($('panel-display').children.map(c=>c.id),['display-preview-settings','display-theme-settings','display-settings','brightness-settings','night-settings','screen-settings','today-poster-settings','radar-settings','statistics-settings','sky-settings','timeline-settings','clock-settings','weather-settings']);
assert.deepEqual($('panel-system').children.map(c=>c.id),['device-information','firmware-settings','content-settings','maintenance-settings']);
assert.equal(healthReads,0,'collapsed System Health does not trigger a read when switching tabs');
$('system-health').open=true;vm.runInContext("showTab('system')",context);assert.equal(healthReads,1);
const active=()=>tabs.find(tab=>tab.attributes['aria-selected']==='true')?.id;
const press=(tab,key)=>$(tab).events.keydown({key,preventDefault(){}});
for(const [id,value] of Object.entries({'location-name':'Home',latitude:'0',longitude:'8.55',timezone:'Europe/Zurich'}))$(id).value=value;
for(const mode of ['local','tracking']){
 $('device-mode').value=mode;
 vm.runInContext("showTab('display',true)",context);
 press('tab-display','Home');assert.equal(active(),'tab-location');
 assert.equal($('tab-location').hidden,false);
 press('tab-location','ArrowLeft');assert.equal(active(),'tab-system');
 press('tab-system','ArrowRight');assert.equal(active(),'tab-location');
 press('tab-location','ArrowRight');assert.equal(active(),'tab-aircraft');
 press('tab-aircraft','ArrowLeft');assert.equal(active(),'tab-location');
 assert.equal($('latitude').value,'0');
 assert.equal($('location-name').value,'Home');
}
console.log('Settings tabs passed: Aircraft cards stay inside Aircraft on all five tabs; unsaved values survive switching.');
