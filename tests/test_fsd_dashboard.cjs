// Offline DOM smoke test. Pass a fake response for every request.
const { JSDOM, VirtualConsole } = require('jsdom');
const fs = require('node:fs');
const assert = require('node:assert/strict');
const path = require('node:path');
const read = name => fs.readFileSync(path.join(__dirname, '..', name), 'utf8');
const routes = new Set([...read('web_api.h').matchAll(/server\.on\("([^"]+)"/g)].map(m => m[1]));
const errors = [];
let doorSupported = true;
let apDriveProfile=false,apDriveProfileRegenRaw=10;
const updates = [];
const requests = new Set();
const vc = new VirtualConsole();
vc.on('jsdomError', e => {
  if (e.type !== 'css parsing' && e.type !== 'not implemented') errors.push(e.detail || e);
});
process.on('unhandledRejection', e => errors.push(e));
const dom = new JSDOM(read('zh-CN/dashboard_source.zh-CN.html'), {
  url: 'http://localhost/', runScripts: 'dangerously', pretendToBeVisual: true,
  virtualConsole: vc,
  beforeParse(w) {
    Object.assign(w, {
      TextEncoder, TextDecoder, Response, scrollTo() {},
      matchMedia: () => ({ matches: false, addEventListener() {} }),
      fetch: async url => {
        updates.push(String(url));
        if(w.failSave&&String(url).startsWith(w.failSave))
          return Response.json({error:'busy'},{status:503});
        if(String(url)==='/api/smartshift/stats'){
          requests.add(String(url));
          return Response.json({ok:true,profileSupported:true,speedBusSupported:true,protocolSupported:true,configWriteOk:!w.shiftWriteFailed,config:{maxSpeedKph:4}});
        }
        if(w.failLighting&&String(url).startsWith('/api/lighting/update?'))
          return Response.json({error:'save-failed-or-busy'},{status:503});
        if(w.failLightingRead&&String(url)==='/api/lighting/stats')
          return Response.json({error:'offline'},{status:503});
        if(String(url)==='/api/features/status'&&w.holdFeatures){
          w.holdFeatures=false;
          const saved=apDriveProfile;
          await new Promise(resolve=>w.releaseFeatures=resolve);
          return Response.json({ok:true,apDriveProfileSupported:true,apDriveProfile:saved,apDriveProfileRegenRaw});
        }
        if(String(url)==='/api/pedalmap/stats'){
          const before=w.currentMode||'stock';
          if(w.delayStats){
            w.delayStats=false;
            await new Promise(resolve=>w.releaseStats=resolve);
          }
          return Response.json({valid:true,overrideActive:before!=='stock',targetName:before,targetRaw:1});
        }
        if(String(url).startsWith('/api/pedalmap/set?')){
          const mode=new URL(url,'http://localhost').searchParams.get('mode');
          if(mode==='performance')return Response.json({error:'blocked'},{status:409});
          w.currentMode=mode;
          return Response.json({valid:true,overrideActive:true,targetName:mode,targetRaw:1});
        }
        if(String(url).startsWith('/api/features/ap-drive-profile?')){
          const params=new URL(url,'http://localhost').searchParams;
          if(params.has('enabled'))apDriveProfile=params.get('enabled')==='1';
          if(params.has('regen'))apDriveProfileRegenRaw=Number(params.get('regen'));
        }
        requests.add(String(url).split('?')[0]);
        return Response.json({
          ok: true, supported: doorSupported, doorFresh: true, lightFresh: true, setupMode: false, profile: 2, topology: 2, turn: 1, configured: true,
          nagSupported: true, preheatSupported: true, pedalMapSupported: true, apDriveProfileSupported:true, apDriveProfile, apDriveProfileRegenRaw,
          apDriveStatus:w.mockDriveStatus||'waiting',apDriveProfileTxOk:7,apDriveProfileTxFail:2,
          apBeamSupported:true, highStrobeSupported:true, highSource:"stalk", blindDecoderSupported:true, blindAmbientSupported:true, fogAutoSupported:true, fogAutoOutputSupported:true, ambientTemplate:false, canEnter: true, s3xy: true, fwVersion: 'test',
          torque: [], devices: [], fast: {
            blink: {enabled:true,noaSessionStateName:'READY',dasStateValid:true,dasState:0},
            vehicle: {speedKph:0,gear:'P',brakePressed:false,torqueNm:-0.19,steeringDeg:2.5},
            cantraffic: Object.fromEntries([1,2,3].flatMap(n=>[
              ['can'+n+'State',1],['can'+n+'Ready',true],['can'+n+'TrafficSeen',true],
              ['can'+n+'TrafficOnline',true],['can'+n+'TrafficAgeMs',20]
            ]))
          }, slow: {}
        });
      }
    });
    w.HTMLElement.prototype.scrollTo = () => {};
  }
});
const wait = ms => new Promise(resolve => setTimeout(resolve, ms));
(async () => {
  const w = dom.window;
  await wait(250);
  await w.fetchHomeSnapshot(true);
  for (let n=1;n<=3;n++) {
    assert.equal(w.document.getElementById('can'+n+'Badge').textContent,'—');
    assert.equal(w.document.getElementById('can'+n+'Traffic').textContent,'通信正常');
  }
  assert.equal(w.document.getElementById('homeSpeed').textContent,'0.0');
  assert.equal(w.document.getElementById('homeGear').textContent,'P');
  assert.equal(w.document.getElementById('homeBrake').textContent,'松开');
  assert.equal(w.document.getElementById('torque').textContent,'-0.19');
  assert.equal(w.document.getElementById('homeSteering').textContent,'+2.5°');
  w.showPage('settings');
  const ids = [...w.document.querySelectorAll('[data-page=settings] [data-panel]')].map(n => n.dataset.panel);
  assert.equal(ids.length, 14);
  for (const id of ids) {
    w.openPanel(id);
    w.pollTick(true);
    await wait(45);
  }
  assert.equal(w.document.querySelector('#panelSmartShift .panelHero').textContent,'自动换挡');
  const regen=w.document.getElementById('apDriveRegenSelect');
  assert(!regen.disabled);
  const toggle=w.document.getElementById('apDriveProfileToggle');
  assert.equal(w.document.getElementById('apDriveProfileOwnership').textContent,'关闭');
  assert(!toggle.checked&&regen.value==='10');
  w.holdFeatures=true;
  const earlier=w.__refreshFeatures();
  toggle.click();await wait(60);
  w.releaseFeatures();await earlier;
  assert(toggle.checked&&w.document.getElementById('apDriveProfileOwnership').textContent.includes('等待 AP'));
  assert.equal(w.document.getElementById('apDriveTxCounts').textContent,'7 / 2');
  assert(updates.includes('/api/features/ap-drive-profile?enabled=1'));
  for(const [state,label] of [['stale','等待新驾驶状态'],['fsd','跟随原车'],['noTemplate','等待车辆动力数据'],['eligible','AP 条件满足']]){
    w.mockDriveStatus=state;await w.__refreshFeatures();
    assert(w.document.getElementById('apDriveProfileOwnership').textContent.includes(label));
  }
  for(const value of ['20','10','1']){
    regen.value=value;
    regen.dispatchEvent(new w.Event('change'));
    await wait(60);
    const query='regen='+value;
    assert(updates.includes('/api/features/ap-drive-profile?'+query));
    assert(!regen.disabled&&toggle.checked&&regen.value===value);
  }
  toggle.click();await wait(60);
  assert(!toggle.checked&&regen.value==='1');
  assert(updates.includes('/api/features/ap-drive-profile?enabled=0'));
  w.openPanel('panelPedalMap');
  await wait(90);
  const sel=w.document.getElementById('pedalMapSelect');
  sel.focus();
  sel.value='performance';
  await sel.onchange({target:sel});
  assert.equal(sel.value,'stock');
  assert(w.document.querySelector('#panelPedalMap .settingsSaveState').textContent.includes('不允许切换'));
  sel.blur();
  w.delayStats=true;
  const oldRead=w.fetchPedalMap();
  sel.value='sport';
  const save=sel.onchange({target:sel});
  assert(sel.disabled);
  await save;
  w.releaseStats();await oldRead;
  assert.equal(sel.value,'sport');
  assert(!sel.disabled);
  const field=id=>w.document.getElementById(id);
  const speed=field('autoShift_maxKph');
  const inputSpeed=async value=>{
    speed.value=value;
    speed.dispatchEvent(new w.Event('input'));
    await w.updateSmartShift('maxKph');
  };
  await w.fetchSmartShift();
  for(const bad of ['9','', '-1','2.5']){
    const count=updates.length;
    await inputSpeed(bad);
    assert.equal(updates.length,count);
    await w.fetchSmartShift();
    assert.equal(speed.value,'4');
    assert(!field('shiftSaveError').hidden);
  }
  w.failSave='/api/smartshift/update';w.shiftWriteFailed=true;
  await inputSpeed('3');await w.fetchSmartShift();
  assert.equal(speed.value,'4');
  assert(field('shiftSaveError').textContent.includes('保存失败'));
  assert(field('autoShiftHint').textContent.includes('暂停'));
  w.failSave=null;w.shiftWriteFailed=false;
  await inputSpeed('4');assert(field('shiftSaveError').hidden);
  w.failSave='/api/door-hazard/update';
  await w.setDoorHazard('hold=5');await w.fetchDoorHazard();
  assert(field('doorSaveError').textContent.includes('保存失败'));
  w.failSave=null;await w.setDoorHazard('hold=5');
  assert(field('doorSaveError').hidden);
  w.renderDoorHazard({ok:true,supported:true,holdSec:600});
  assert.equal(field('doorHzHold').value,'600');
  await w.fetchDoorHazard();
  w.failSave='/api/s3xy/auto-enable';
  const auto=field('s3AutoToggle');auto.checked=true;await auto.onchange({target:auto});
  assert(!auto.checked&&!field('autoSaveError').hidden);
  w.failSave=null;
  // A network failure during an edit clears the stale edit marker.
  speed.value='9';speed.dispatchEvent(new w.Event('input'));
  w.failSave='/api/smartshift/stats';await w.fetchSmartShift();
  await w.updateSmartShift('maxKph');w.failSave=null;await w.fetchSmartShift();
  assert.equal(speed.value,'4');assert(!speed.disabled);
  const saveError=w.document.getElementById('lightingSaveError');
  assert(saveError.hidden);
  w.failLighting=true;
  for(const readFails of [false,true]){
    w.failLightingRead=readFails;
    await w.updateLighting('apForcedHighBeam');
    assert(!saveError.hidden&&saveError.textContent.includes('保存失败'));
    w.failLightingRead=false;
    await w.fetchLighting();
    assert(!saveError.hidden&&saveError.textContent.includes('保存失败'));
  }
  w.failLighting=false;
  await w.updateLighting('apForcedHighBeam');
  assert(saveError.hidden&&!saveError.textContent);
  assert(w.document.body.textContent.includes('辅助驾驶远光'));
  for (const [id, route, key] of [
    ['lightingAp','lighting','apForcedHighBeam'],
    ['lightingAmbient','lighting','ambientBlink'],
    ['lightingFogAuto','lighting','fogAuto'],
    ['lightingBlind','lighting','blind'],
    ['lightingHighStrobe','lighting','highBeamStrobe'],
    ['lightingRearFog','lighting','rearFogStrobe'],
    ['doorHzEnabled','door-hazard','enabled']
  ]) {
    const el = w.document.getElementById(id);
    assert(el && !el.disabled, id);
    el.click();
    await wait(60);
    assert(updates.some(u => u.includes('/api/'+route+'/update?'+key+'=1')), id);
  }
  assert(w.document.getElementById('lightingBlindStatus').textContent.includes('只读') || w.document.getElementById('lightingBlindStatus').textContent.includes('等待有效'));
  doorSupported = false;
  await w.fetchDoorHazard();
  const door = w.document.getElementById('doorHzEnabled');
  assert(door.disabled);
  const before = updates.filter(u => u.includes('/api/door-hazard/update')).length;
  door.click();
  await wait(60);
  assert.equal(updates.filter(u => u.includes('/api/door-hazard/update')).length, before);
  for (const url of requests) assert(routes.has(url), 'Missing route ' + url);
  assert(requests.has('/api/preheat/stats') && requests.has('/api/smartshift/stats'));
  // Each GET may finish after a later refresh. Never repaint from the old one.
  const original=w.fetch;
  for(const [name,slot] of [['fetchLighting','lightingSaved'],['fetchSmartShift','smartShiftSaved']]){
    const delayed=[];
    w.fetch=url=>String(url).includes(name==='fetchLighting'?'/lighting/stats':'/smartshift/stats')
      ?new Promise(resolve=>delayed.push(resolve)):original(url);
    const first=w[name](),second=w[name]();
    delayed[1](Response.json({seq:2,config:{}}));await second;
    delayed[0](Response.json({seq:1,config:{}}));await first;
    assert.equal(w.eval(slot+'?.seq'),2);
  }
  w.fetch=original;
  const originalTimer=w.setTimeout;
  w.setTimeout=(fn,ms,...args)=>originalTimer(fn,ms===4500?5:ms,...args);
  w.fetch=(url,opts)=>String(url).includes('groups=home-fast')?
    new Promise((_,reject)=>opts.signal.addEventListener('abort',()=>reject(Error('timeout')))):original(url);
  await w.fetchHomeSnapshot(true);
  assert.equal(w.eval('pageSnapshotBusy'),false);
  w.fetch=original;w.setTimeout=originalTimer;
  w.showMaintenance({maintenance:true,canStopped:true,error:'reset-incomplete'});
  assert.match(w.document.getElementById('maintenanceNotice').textContent,/CAN 已停止.*重置未完成/);
  w.renderTaskMetrics({perfWebSamples:2,perfWebLastUs:2000,perfWebPeakUs:3100,
    perfWebMaxGapUs:5000,perfWebStackMin:0,perfConfigPeakMs:15,perfConfigOver14:1});
  assert.equal(w.document.getElementById('perfWeb').textContent,'2.00 / 3.10 / 5.00');
  assert.equal(w.document.getElementById('perfStack').textContent,'— / — / 0');
  assert.equal(w.document.getElementById('perfShift').textContent,'—');
  assert.deepEqual(errors, []);
  console.log('PASS: 14 settings panels and ' + requests.size + ' API routes');
})().catch(e => { console.error(e); process.exitCode = 1; }).finally(() => dom.window.close());
