'use strict';
const fs=require('fs'),vm=require('vm'),assert=require('assert');
const source=fs.readFileSync('embedded/web/app.js','utf8');
const codec=source.split('// DISPLAY_FRAME_CODEC_BEGIN')[1].split('// DISPLAY_FRAME_CODEC_END')[0];
const context=vm.createContext({DataView,Uint8ClampedArray});vm.runInContext(codec,context);
for(const width of [360,800]){
  const buffer=new ArrayBuffer(16+width*width*2),view=new DataView(buffer);
  view.setUint32(0,0x50534631,false);view.setUint16(4,width,true);view.setUint16(6,width,true);view.setUint32(8,123,true);
  const middle=(width/2)*width+width/2;
  for(let i=0;i<width*width;i++)view.setUint16(16+2*i,0xffff,true);
  view.setUint16(16+2*middle,0xf800,true);view.setUint16(18+2*middle,0x07e0,true);view.setUint16(20+2*middle,0x001f,true);
  const frame=context.decodeDisplayFrame(buffer);
  assert.equal(frame.width,width);assert.equal(frame.sequence,123);
  assert.deepEqual(Array.from(frame.rgba.slice(middle*4,middle*4+12)),[255,0,0,255,0,255,0,255,0,0,255,255]);
  assert.equal(frame.rgba[3],0);assert.equal(frame.rgba.at(-1),0);
  assert.throws(()=>context.decodeDisplayFrame(buffer.slice(0,-1)),/Invalid display frame/);
  view.setUint16(6,width-1,true);assert.throws(()=>context.decodeDisplayFrame(buffer),/Invalid display frame/);
}
assert.throws(()=>context.decodeDisplayFrame(new ArrayBuffer(8)),/Invalid display frame/);
{
  const width=1280,height=720,buffer=new ArrayBuffer(16+width*height*2),view=new DataView(buffer);
  view.setUint32(0,0x50534631,false);view.setUint16(4,width,true);view.setUint16(6,height,true);
  const frame=context.decodeDisplayFrame(buffer);
  assert.equal(frame.width,width);assert.equal(frame.height,height);
  assert.equal(frame.rgba[3],255);assert.equal(frame.rgba.at(-1),255);
  assert.throws(()=>context.decodeDisplayFrame(buffer.slice(0,-1)),/Invalid display frame/);
  view.setUint16(6,800,true);assert.throws(()=>context.decodeDisplayFrame(buffer),/Invalid display frame/);
}
console.log('Display frame decoder: Mini/Micro dimensions, RGB565 colours, transparent corners and malformed input passed.');

(async()=>{
  const nodes=new Map(),listeners=new Map(),timers=new Map();let timerId=0,requests=0,lastOptions,fail=false,draws=0;
  function node(id){if(!nodes.has(id))nodes.set(id,{hidden:false,checked:false,disabled:false,textContent:'',addEventListener(event,fn){listeners.set(id+':'+event,fn);}});return nodes.get(id);}
  node('display-preview-canvas').hidden=true;node('display-preview-canvas').style={};
  node('display-preview-canvas').getContext=()=>({putImageData(){draws++;}});
  const buffer=new ArrayBuffer(16+360*360*2),view=new DataView(buffer);
  view.setUint32(0,0x50534631,false);view.setUint16(4,360,true);view.setUint16(6,360,true);
  const env={DataView,Uint8ClampedArray,AbortController,Date,console,
    $:node,t:x=>x,current:{request_key:'local-test-nonce'},contentBusy:false,firmwareBusy:false,
    document:{hidden:false,addEventListener(event,fn){listeners.set('document:'+event,fn);}},
    ImageData:class {constructor(data,width,height){this.data=data;this.width=width;this.height=height;}},
    setTimeout(fn,ms){timers.set(++timerId,{fn,ms});return timerId;},clearTimeout(id){timers.delete(id);},
    fetch:async(url,options)=>{requests++;lastOptions=options;return fail?{ok:false,json:async()=>({error:'Preview paused during installation.'})}:{ok:true,arrayBuffer:async()=>buffer};}
  };
  const ui=vm.createContext(env);
  vm.runInContext(codec+source.split('const displayPreview=')[1].split('const tabs=')[0].replace(/^/,'const displayPreview='),ui);
  await ui.captureDisplayPreview();
  assert.equal(requests,1);assert.equal(draws,1);assert.equal(node('display-preview-canvas').width,360);
  assert.equal(lastOptions.headers['X-PlaneSlate-Request'],'local-test-nonce');assert.equal(lastOptions.body,'{}');
  assert.equal(node('display-preview-download').disabled,false);assert.equal(timers.size,0);
  ui.contentBusy=true;await ui.captureDisplayPreview();assert.equal(requests,1);ui.contentBusy=false;
  node('panel-display').hidden=true;await ui.captureDisplayPreview();assert.equal(requests,1);node('panel-display').hidden=false;
  node('display-preview-live').checked=true;ui.scheduleDisplayPreview();assert.equal([...timers.values()][0].ms,10000);
  ui.document.hidden=true;ui.scheduleDisplayPreview();assert.equal(timers.size,0);ui.document.hidden=false;
  fail=true;await ui.captureDisplayPreview();assert.equal(draws,1);assert.equal(node('display-preview-refresh').disabled,false);
  assert.equal(node('display-preview-status').textContent,'Preview paused during installation.');
  node('display-preview-live').id='display-preview-live';node('display-preview-live').type='checkbox';
  node('settings').querySelectorAll=()=>[node('display-preview-live')];
  ui.watchEntries=[];ui.lookFavorites={};
  vm.runInContext(source.slice(source.indexOf('function draftSignature()'),source.indexOf('function confirmedSignature(')),ui);
  const draft=ui.draftSignature();node('display-preview-live').checked=false;
  assert.equal(ui.draftSignature(),draft,'Live preview is not an unsaved device setting');
  console.log('Display preview controller: authenticated request, hidden-tab pause, maintenance pause, 10-second opt-in polling and failed-frame preservation passed.');
})().catch(error=>{console.error(error);process.exitCode=1;});
