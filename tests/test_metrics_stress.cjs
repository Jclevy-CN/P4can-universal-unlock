// Offline module test. No browser, network, or device connection.
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),assert=require('node:assert/strict');
const root=path.join(__dirname,'../zh-CN');
const html=fs.readFileSync(path.join(root,'dashboard_source.zh-CN.html'),'utf8');
const slots=new Map();
const ctx=vm.createContext({$:key=>{
  if(!slots.has(key))slots.set(key,{});
  return slots.get(key);
}});
for(const name of ['transport','diagnostics','polling']){
  const src=fs.readFileSync(path.join(root,'modules',name+'.js'),'utf8');
  assert(html.includes('// BEGIN MODULE '+name+'\n'+src+'// END MODULE '+name+'\n'));
  vm.runInContext(src,ctx);
}
function batch(n){
  for(let i=0;i<n;i++){
    ctx.renderTaskMetrics({perfWebSamples:i+1,perfWebLastUs:i,perfWebPeakUs:n,
      perfWebMaxGapUs:3000,perfWebStackMin:620,perfConfigPeakMs:42,perfConfigOver14:i});
  }
  assert.equal(slots.size,5);
  assert.equal(slots.get('perfConfig').textContent,'42 ms / '+(n-1)+' 次');
}
batch(5000);
if(global.gc)global.gc();
const before=process.memoryUsage().heapUsed;
batch(100000);
if(global.gc)global.gc();
const delta=process.memoryUsage().heapUsed-before;
console.log('100000 metric renders, 5 output slots; JS heap delta',delta,'bytes, GC',!!global.gc);
if(global.gc)assert(delta<4*1024*1024,'unexpected retained heap growth');
