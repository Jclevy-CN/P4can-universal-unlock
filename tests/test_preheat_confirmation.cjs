// Exercise the shipped save/poll logic with controlled responses and no device.
const assert=require('node:assert/strict');
const fs=require('node:fs'),vm=require('node:vm'),path=require('node:path');
const html=fs.readFileSync(path.join(__dirname,'../zh-CN/dashboard_source.zh-CN.html'),'utf8');
const part=(a,b)=>html.slice(html.indexOf(a),html.indexOf(b,html.indexOf(a)));
const elements={}, $=id=>elements[id]??={};
const replies=[],urls=[];
const context={$,AbortController,setTimeout,clearTimeout,ok(){},
  dashboardFetch:async(url,opts)=>{
    urls.push([url,opts.method]);
    const value=await replies.shift()();
    return {ok:true,json:async()=>value};
  }};
for(const name of ['renderPreheatBms','renderPreheatExtra','renderPreheatTelemetry','renderThermal','renderPreheatTarget']){
  context[name]=()=>{};
}
vm.createContext(context);
vm.runInContext(part('let preheatSaved=','\n')+'\n'+
  part('function renderPreheat(s)', 'function renderPreheatBms')+
  part('let preheatGeneration=',"$('preheatToggle').onchange"),context);
const on={ok:true,enabled:true,supported:true,targetC:40},off={...on,enabled:false};
const fail=()=>{throw Error('offline')};
const toggle=$('preheatToggle');
const disable=()=>{toggle.checked=false;return context.updatePreheat()};
(async()=>{
  context.renderPreheat(on);
  replies.push(fail,fail);
  await disable();
  assert.equal(vm.runInContext('preheatSaved.enabled',context),true);
  assert(toggle.checked&&toggle.disabled&&toggle.indeterminate);
  assert.match($('preheatDesc').textContent,/关闭结果未确认/);
  assert.deepEqual(urls[0],['/api/preheat/set?enabled=0','POST']);
  replies.push(()=>on);
  await context.fetchPreheat();
  assert(toggle.checked&&!toggle.disabled&&!toggle.indeterminate);
  replies.push(()=>({}),()=>on);
  await disable();
  assert(toggle.checked);
  assert.match($('preheatDesc').textContent,/未生效/);
  let release;
  replies.push(()=>new Promise(resolve=>{release=resolve}),fail,()=>off);
  const stale=context.fetchPreheat();
  await disable();
  release(on);
  await stale;
  assert(!toggle.checked&&!toggle.indeterminate);
  replies.push(()=>on);
  toggle.checked=true;
  await context.updatePreheat();
  assert(toggle.checked&&!toggle.disabled);
  replies.push(fail,()=>({...off,offPersistPending:true}));
  await disable();
  assert(!toggle.checked&&$('preheatDesc').textContent.includes('正在重试'));
  replies.push(()=>off);await context.fetchPreheat();
  assert(!$('preheatDesc').textContent.includes('正在重试'));
  assert.equal(replies.length,0);
  console.log('PASS preheat: double failure, malformed reply, readback, stale poll and recovery');
})().catch(e=>{console.error(e);process.exitCode=1});
