// Exercise the real HOME-only renderer and polling code with no connected vehicle.
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const root=path.join(__dirname,'..');
const html=fs.readFileSync(path.join(root,'zh-CN/dashboard_source.zh-CN.html'),'utf8');
const web=fs.readFileSync(path.join(root,'web_api.h'),'utf8');
const home=html.match(/<main class="page active" data-page="home">([\s\S]*?)<\/main>/)[1];
assert(!/<input\b|<select\b|<textarea\b/.test(home),'HOME must not expose vehicle configuration inputs');
assert(home.includes('id="homeUptime"')&&home.includes('设备运行时间'));
assert.equal((home.match(/<div class="metric">/g)||[]).length,6);
assert(!/homeS3xy|blinkerState|homeNagMetric/.test(html));
assert(fastContract());
function fastContract(){return web.includes('homeVehicleWriteStatus(jw);')&&web.includes('jw.u32("sampleMs", (uint32_t)(esp_timer_get_time() / 1000LL));')}
assert(!/\b(?:nagToggle|nagQuickTile|nagModeSub|homeQuickStrip)\b/.test(html),'no dangling quick-control IDs');
assert(html.includes('id="nagToggle2"')&&html.includes("$('nagToggle2').onchange=e=>toggleNag(e.target.checked)"));
const fast=web.slice(web.indexOf('static String homeFastSnapshotToJson()'),web.indexOf('static String homeSlowSnapshotToJson()'));
assert(web.slice(web.indexOf('if (groups == "temperature")'),web.indexOf('if (groups == "home-lite")')).includes('writer.u32("uptimeS"'));
assert(fast.includes('jw.u32("uptimeS", (uint32_t)(esp_timer_get_time() / 1000000LL));'));
const elements=new Map([...home.matchAll(/id="([^"]+)"/g)].map(m=>[m[1],{textContent:'',className:'',dataset:{}}]));
const ctx={
  $:id=>{assert(elements.has(id),'missing home element: '+id);return elements.get(id)},
  nagCfg:{method:0,enabled:false},
  renderApPresentation(){},fmtMs:ms=>ms+' ms',
  renderHomeSlow(){},showHeaderTemperature(){},ok(){},
  document:{querySelectorAll:()=>[],hidden:false},otaUiPhase:'idle',downloadInProgress:false,
  pageSnapshotBusy:false,requests:[],jget:async url=>{ctx.requests.push(url);return ctx.response},
};
const main=[...html.matchAll(/<script[^>]*>([\s\S]*?)<\/script>/g)].find(m=>m[1].includes('function formatHomeUptime'))[1];
vm.createContext(ctx);
for(const [a,b] of [
  ['let homeUptimeLastMs=null;','function renderHomeSlow'],
  ['function formatHomeUptime','let homeUptimeLastMs=null;'],
  ['let headerTempBusy=false;','setInterval(refreshHeaderTemperature'],
  ['let homeSlowLast=0;','async function fetchSettingsSnapshot'],
  ['function setConn(good)','function ok()']
]){
 const start=main.indexOf(a),end=main.indexOf(b,start);
 assert(start>=0&&end>start);
 vm.runInContext(main.slice(start,end),ctx);
}
const uptime=()=>elements.get('homeUptime').textContent;
(async()=>{
 // All CAN states deliberately absent.
 for(const [seconds,expected] of [
   [0,'00:00:00'],[59,'00:00:59'],[60,'00:01:00'],[3661,'01:01:01'],
   [86400,'1天 00:00:00'],[50*86400+1,'50天 00:00:01'],
   [undefined,'—'],[null,'—'],[-1,'—'],['3600','—'],[NaN,'—'],[1.5,'—'],
 ]){
   ctx.renderHomeUptime(null);ctx.renderHomeFast({uptimeS:seconds});
   assert.equal(uptime(),expected);
 }
 const traffic=n=>elements.get('can'+n+'Traffic').textContent;
 const badge=n=>elements.get('can'+n+'Badge').textContent;
 const bus=(n,state,ready,seen,online,age=20)=>Object.fromEntries(
   Object.entries({State:state,Ready:ready,TrafficSeen:seen,TrafficOnline:online,TrafficAgeMs:age})
     .map(([k,v])=>['can'+n+k,v]));
 const live={...bus(1,1,true,true,true),...bus(2,1,true,true,true),...bus(3,1,true,true,true)};
 assert.equal(traffic(1),'状态未知');
 ctx.renderHomeFast({cantraffic:{...bus(1,1,true,true,true),...bus(2,1,true,false,false),...bus(3,1,true,true,false,1600)}});
 assert.deepEqual([1,2,3].map(traffic),['通信正常','等待中','通信超时']);
 assert.deepEqual([1,2,3].map(badge),['—','—','—']);
 ctx.renderHomeFast({cantraffic:{...bus(1,2,false,true,true),...bus(2,3,false,true,true),...bus(3,0,false,true,true)}});
 assert.deepEqual([1,2,3].map(traffic),['总线故障','恢复中','已停止']);
 ctx.renderHomeFast({cantraffic:{...bus(1,1,false,true,true),...bus(2,1,true,false,true),...bus(3,1,true,'true','true')}});
 assert.deepEqual([1,2,3].map(traffic),['未就绪','状态未知','状态未知']);
 const value=id=>elements.get(id).textContent;
 const ids=['homeSpeed','homeGear','homeBrake','torque','homeSteering'];
 const values=()=>ids.map(value);
 ctx.renderHomeFast({});
 assert.deepEqual(values(),['—','—','—','—','—']);
 ctx.renderHomeFast({vehicle:{speedKph:0,gear:'P',brakePressed:false,torqueNm:-0.19,steeringDeg:2.5}});
 assert.deepEqual(values(),['0.0','P','松开','-0.19','+2.5°']);
 ctx.renderHomeFast({vehicle:{speedKph:25.8,gear:'D',brakePressed:true,torqueNm:1.5,steeringDeg:0}});
 assert.deepEqual(values(),['25.8','D','踩下','+1.50','0.0°']);
 ctx.renderHomeFast({vehicle:{speedKph:'0',gear:'UNKNOWN',brakePressed:0,torqueNm:null,steeringDeg:NaN}});
 assert.deepEqual(values(),['—','—','—','—','—']);
 const sample=(ms,counts)=>({...live,sampleMs:ms,...Object.fromEntries(counts.map((c,i)=>['can'+(i+1)+'RxCount',c]))});
 ctx.renderHomeFast({cantraffic:sample(1000,[100,200,300])});
 assert.deepEqual([1,2,3].map(badge),['—','—','—']);
 ctx.renderHomeFast({cantraffic:sample(1500,[256,484,662])});
 assert.deepEqual([1,2,3].map(badge),['312 帧/s','568 帧/s','724 帧/s']);
 ctx.renderHomeFast({cantraffic:sample(2000,[1,484,700])});
 assert.deepEqual([1,2,3].map(badge),['—','0 帧/s','76 帧/s']);
 ctx.renderHomeFast({cantraffic:sample(10,[2,3,4])}); // device reboot
 assert.deepEqual([1,2,3].map(badge),['—','—','—']);
 ctx.renderHomeFast({cantraffic:{...sample(1000,[20,30,40]),can1State:2}});
 assert.equal(badge(1),'—');
 assert.equal(traffic(1),'总线故障');
 ctx.renderHomeFast({cantraffic:sample(2000,[40,60,80])});
 assert.equal(badge(1),'—'); // no rate across fault
 ctx.response={fast:{uptimeS:3661,vehicle:{gear:'P'},cantraffic:live}};
 await ctx.fetchHomeSnapshot(true);
 assert.equal(uptime(),'01:01:01');
 assert.deepEqual([1,2,3].map(traffic),['通信正常','通信正常','通信正常']);
 assert.equal(value('homeGear'),'P');
 assert.deepEqual(ctx.requests,['/api/snapshot?groups=home-fast&slow=1']);
 ctx.response={fast:{uptimeS:2}}; // Actual device reboot.
 await ctx.fetchHomeSnapshot();
 assert.equal(uptime(),'00:00:02');
 ctx.dashboardFetch=async()=>({ok:true,json:async()=>({chipTemperatureC:29.9,uptimeS:123})});
 await ctx.refreshHeaderTemperature();
 assert.equal(uptime(),'00:02:03');
 ctx.response={fast:{}};
 await ctx.fetchHomeSnapshot();
 assert.equal(uptime(),'00:02:03');
 ctx.jget=async()=>{throw Error('disconnected')};
 await ctx.fetchHomeSnapshot();
 assert.equal(uptime(),'00:02:03');
 vm.runInContext('homeUptimeLastMs=Date.now()-12001;expireHomeUptime()',ctx);
 assert.equal(uptime(),'—');
 ctx.renderHomeFast({uptimeS:5,vehicle:{gear:'D'},cantraffic:live});
 ctx.setConn(false);
 assert.equal(uptime(),'—');
 assert.deepEqual([1,2,3].map(traffic),['状态未知','状态未知','状态未知']);
 assert.deepEqual(values(),['—','—','—','—','—']);
 console.log('PASS: HOME status-only, settings control preserved, device uptime, no CAN, invalid telemetry, reboot, disconnect and no additional API requests; six read-only metrics and three CAN status/rate renderers');
})().catch(e=>{console.error(e);process.exitCode=1});
