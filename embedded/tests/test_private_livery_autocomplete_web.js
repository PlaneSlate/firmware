const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm'),crypto=require('node:crypto');
const app=fs.readFileSync(__dirname+'/../web/app.js','utf8');
const helpers=app.split('// PRIVATE LIVERY HELPERS START')[1].split('// PRIVATE LIVERY HELPERS END')[0];
const controller=app.slice(app.indexOf('let privatePrepared='));
const elements=new Map();let document;
class Element{
 constructor(id=''){this.id=id;this.value='';this.textContent='';this.children=[];this.attributes={};this.hidden=true;this.disabled=false;this.checked=false;}
 setAttribute(key,value){this.attributes[key]=value;}removeAttribute(key){delete this.attributes[key];}
 replaceChildren(...nodes){this.children=nodes;}append(node){this.children.push(node);}contains(node){return this.children.includes(node);}
 focus(){if(document.activeElement!==this){document.activeElement=this;this.onfocus?.();}}scrollIntoView(){}
}
const $=id=>{if(!elements.has(id))elements.set(id,new Element(id));return elements.get(id);};
document={activeElement:null,createElement:()=>new Element()};
let uploadMetadata;
const scope=vm.createContext({$,document,t:x=>x,Uint8Array,DataView,Blob,AbortController,clearTimeout,liveryTimer:null,localContentDigest:async blob=>crypto.createHash('sha256').update(Buffer.from(await blob.arrayBuffer())).digest('hex'),privateLiveryUploading:false,localContentUploading:false,contentBusy:false,firmwareBusy:false,post:async(path,body)=>{
 if(path==='/api/private-livery-types'){assert.equal(Object.keys(body).length,0);return {schema:1,types:[['A20N','Airbus A320neo'],['A320','Airbus A320'],['C172','C172'],['EC35','Airbus Helicopters EC135']]};}
 assert.equal(path,'/api/private-livery');if(body.op==='upload-start'){uploadMetadata=body;return {session:'test',filename:body.type+'_'+body.registration+'.png'};}if(body.op==='upload-chunk')return {offset:body.offset+body.hex.length/2};return {replaced:false};
}});
vm.runInContext(helpers+controller,scope);
const input=$('private-type'),list=$('private-type-suggestions');input.type='search';$('private-livery-form').open=true;
const key=value=>{let prevented=false;input.onkeydown({key:value,preventDefault(){prevented=true;}});assert(prevented);};
(async()=>{
 await $('private-livery-form').ontoggle();assert.equal(input.disabled,false);
 $('private-registration').value='N123AB';vm.runInContext('privatePrepared={blob:new Blob(["png"]),width:2,height:2};',scope);
 input.focus();assert.equal(input.attributes['aria-expanded'],'true');
 input.value='A320';input.oninput();assert.equal(list.children[0].textContent,'Airbus A320 · A320');key('Enter');
 assert.equal(input.value,'Airbus A320 · A320');assert.equal(list.hidden,true);assert.equal($('private-filename').textContent,'custom/liveries/A320_N123AB.png');assert.equal($('private-upload').disabled,false);
 $('private-replace').checked=true;input.value='C17';input.oninput();assert.equal($('private-replace').checked,false);assert.equal($('private-filename').textContent,'—');assert.equal($('private-upload').disabled,true);
 key('ArrowDown');assert.equal(input.attributes['aria-activedescendant'],'private-type-option-C172');key('Enter');assert.equal(input.value,'C172');assert.equal($('private-filename').textContent,'custom/liveries/C172_N123AB.png');
 input.value='airbus';input.oninput();key('ArrowUp');assert.equal(input.attributes['aria-activedescendant'],'private-type-option-EC35');key('Escape');assert.equal(list.hidden,true);
 input.value='heli';input.oninput();const option=list.children[0];input.onblur({relatedTarget:option});assert.equal(list.hidden,false);option.onclick();assert.equal(input.value,'Airbus Helicopters EC135 · EC35');assert.equal($('private-filename').textContent,'custom/liveries/EC35_N123AB.png');
 input.value=' c172 ';input.oninput();input.onblur({relatedTarget:null});assert.equal(input.value,'C172');assert.equal(list.hidden,true);assert.equal($('private-upload').disabled,false);
 input.value='not an aircraft';input.oninput();input.onblur({relatedTarget:null});assert($('private-type-error').textContent.includes('ICAO list'));assert.equal($('private-upload').disabled,true);
 input.value='heli';input.oninput();list.children[0].onclick();await $('private-upload').onclick();assert.equal(uploadMetadata.type,'EC35');assert.equal(uploadMetadata.registration,'N123AB');assert(!('filename' in uploadMetadata));assert($('private-status').textContent.includes('saved'));assert.equal($('private-cancel').hidden,true);assert(!app.includes("'private-type-search'"));
 console.log('Private livery autocomplete: one input, code/name search, keyboard/mouse selection, exact-code priority and stale-selection rejection passed.');
})().catch(error=>{console.error(error);process.exitCode=1;});
