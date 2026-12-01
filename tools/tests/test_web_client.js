const vm=require('node:vm'),fs=require('node:fs'),assert=require('node:assert/strict');
const elements=new Map(),events={},docEvents={},calls=[];
function element(id){if(!elements.has(id))elements.set(id,{value:id==='speedSlider'?'25':id==='robotKey'?'test-key':'',textContent:'',listeners:{},addEventListener(e,f){this.listeners[e]=f;},setAttribute(){},style:{}});return elements.get(id);}
let pendingResolve=null;
const context={console,AbortController,setTimeout,clearTimeout,location:{protocol:'http:',origin:'http://robot'},sessionStorage:{getItem:()=>'',setItem(){}},CustomEvent:function(name,opts){this.type=name;this.detail=opts.detail;},document:{getElementById:element,querySelectorAll:()=>[],addEventListener:(e,f)=>docEvents[e]=f},fetch:async(path,opts)=>{calls.push({path,body:opts.body&&JSON.parse(opts.body)});if(pendingResolve&&path==='/api/control')await new Promise(r=>{pendingResolve=r;});return {ok:true,json:async()=>({project:'robotguard_web_ota',version:'3.0.0',motion:{targets:[90,90,90,95],active:[false,false,false,false]}})};}};
context.window=context;context.addEventListener=(e,f)=>events[e]=f;context.dispatchEvent=e=>events[e.type]?.(e);
vm.createContext(context);vm.runInContext(fs.readFileSync('web/robot-client.js','utf8'),context);vm.runInContext(fs.readFileSync('web/arm.js','utf8'),context);
(async()=>{
 docEvents.DOMContentLoaded();assert.equal(calls.length,0,'loading must not issue movement');
 await context.RG.connect();assert.deepEqual(calls.map(c=>c.path),['/api/status']);
 assert.equal(element('shoulderSlider').disabled,false);
 element('shoulderSlider').value='105';await element('shoulderSlider').listeners.change();
 assert.deepEqual(calls.at(-1).body,{kind:'servo',joint:1,angle:105});
 await context.RG.stop();assert.deepEqual(calls.at(-1).body,{kind:'stop'});
 const count=calls.length;context.RG.updating=true;await assert.rejects(context.RG.command({kind:'car',direction:1,speed:25}));assert.equal(calls.length,count);context.RG.updating=false;
 pendingResolve=true;const move=context.RG.command({kind:'car',direction:1,speed:25});await new Promise(r=>setImmediate(r));const stop=context.RG.stop();assert.equal(calls.at(-1).body.kind,'car');const release=pendingResolve;pendingResolve=null;release();await move;await stop;assert.equal(calls.at(-1).body.kind,'stop');
 console.log('PASS: frontend no movement on load/connect, selected servo only, OTA command lock, ordered stop after movement');
})().catch(e=>{console.error(e);process.exitCode=1;});
