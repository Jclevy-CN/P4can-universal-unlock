// Offline DOM smoke test. Pass a fake response for every request.
const { JSDOM, VirtualConsole } = require('jsdom');
const fs = require('node:fs');
const assert = require('node:assert/strict');
const path = require('node:path');
const read = name => fs.readFileSync(path.join(__dirname, '..', name), 'utf8');
const routes = new Set([...read('web_api.h').matchAll(/server\.on\("([^"]+)"/g)].map(m => m[1]));
const errors = [];
let doorSupported = true;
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
        requests.add(String(url).split('?')[0]);
        return Response.json({
          ok: true, supported: doorSupported, doorFresh: true, lightFresh: true, setupMode: false, profile: 2, topology: 2, turn: 1, configured: true,
          nagSupported: true, preheatSupported: true, pedalMapSupported: true,
          stalkSupported: true, apHighBeamSupported:true, apHighBeamInput:"stalk", apAmbientSupported:true, blindDecoderSupported:true, blindAmbientSupported:true, fogAutoSupported:true, fogAutoOutputSupported:true, ambientTemplate:false, apEnter:false, apExit:false, canEnter: true, s3xy: true, fwVersion: 'test',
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
  assert.equal(ids.length, 13);
  for (const id of ids) {
    w.openPanel(id);
    w.pollTick(true);
    await wait(45);
  }
  for (const [id, route, key] of [
    ['lightingAmbient','lighting','ambientBlink'],
    ['lightingApEnter','lighting','apEnter'],
    ['lightingApExit','lighting','apExit'],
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
  assert.deepEqual(errors, []);
  console.log('PASS: 13 settings panels and ' + requests.size + ' API routes');
})().catch(e => { console.error(e); process.exitCode = 1; }).finally(() => dom.window.close());
