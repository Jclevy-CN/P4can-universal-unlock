// Node 20+, jsdom 26. All requests stay in memory.
const {JSDOM, VirtualConsole}=require('jsdom');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const sleep=ms=>new Promise(resolve=>setTimeout(resolve,ms));
async function check(file,edition){
  const errors=[],calls=[];
  const vc=new VirtualConsole();
  vc.on('jsdomError',e=>{if(!['css parsing','not implemented'].includes(e.type))errors.push(e.detail||e)});
  const extras=edition==='AP'||edition==='EAP';
  const dom=new JSDOM(fs.readFileSync(path.join(__dirname,'..',file),'utf8'),{
    url:'http://localhost/',runScripts:'dangerously',pretendToBeVisual:true,virtualConsole:vc,
    beforeParse(w){
      Object.assign(w,{Response,TextEncoder,TextDecoder,scrollTo(){},
        matchMedia:()=>({matches:false,addEventListener(){}}),
        fetch:async url=>{
          calls.push(String(url));
          if(String(url).includes('/api/profile/select'))return Response.json({error:'park-required'},{status:409});
          return Response.json({ok:true,profile:2,topology:2,turn:1,edition,editionExtras:extras,editionApOnly:edition==='AP',
            setupMode:!edition,configured:!!edition,advancedEapSupported:extras,
            nagSupported:true,preheatSupported:true,pedalMapSupported:true,stalkSupported:true,
            canEnter:true,fwVersion:'test',torque:[],devices:[],fast:{},slow:{}});
        }});
      w.HTMLElement.prototype.scrollTo=()=>{};
    }
  });
  const w=dom.window,by=id=>w.document.getElementById(id);
  try{
    await sleep(220);
    assert.deepEqual(errors,[]);
    const sim=by('dmsResearchToggle'),key='p4can.research.dms.v1.2';
    assert.equal(w.getComputedStyle(by('dmsResearchRow')).display==='none',edition!=='FSD');
    assert.equal(sim.disabled,edition!=='FSD');
    if(edition==='FSD'){
      w.showPage('settings');
      const count=calls.length,initial=by('dmsResearchState').textContent,live=by('driverMonitoringToggle').checked;
      assert(!sim.checked);
      sim.click();
      assert(sim.checked);
      assert.equal(w.sessionStorage.getItem(key),'1');
      assert.notEqual(by('dmsResearchState').textContent,initial);
      sim.click();
      assert(!sim.checked);
      assert.equal(w.sessionStorage.getItem(key),'0');
      assert.equal(by('dmsResearchState').textContent,initial);
      assert.equal(by('driverMonitoringToggle').checked,live);
      assert.equal(calls.length,count);
    }
    if(edition){
      assert(by('editionLabel').textContent.includes(edition));
      w.showPage('settings');
      for(const id of ['Blink','SummonRange','R79','Ulc','ServiceMode','Tlssc','AutoLaneChange','ApDriveProfile']){
        const row=w.document.querySelector('[data-panel="panel'+id+'"]');
        const hidden=['AutoLaneChange','ServiceMode'].includes(id)?edition!=='AP':!extras;
        assert.equal(w.getComputedStyle(row).display==='none',hidden,id);
        if(hidden){w.openPanel('panel'+id);assert(!by('panel'+id).classList.contains('show'));}
      }
      for(const id of ['editionTlsscQuick','blinkQuickTile','serviceModeSettingsCard','driverMonitoringRow'])
        assert.equal(w.getComputedStyle(by(id)).display==='none',id==='serviceModeSettingsCard'?edition!=='AP':!extras,id);
      for(const id of ['Lighting','BatteryPreheat','SmartShift','Diag'])
        assert.notEqual(w.getComputedStyle(w.document.querySelector('[data-panel="panel'+id+'"]')).display,'none');
      assert.equal(w.availableActionOptions().some(([a])=>a==='tlssc_toggle'),extras);
      w.openPanel('panelUlc');
      await sleep(50);
      if(edition!=='AP'){
        assert.equal(w.getComputedStyle(by('labUlcNoConfirmRow')).display,'none');
        assert(by('labUlcNoConfirmRow').inert);
        for(const item of [by('setAlcDesc'),by('panelUlc').querySelector('.panelSub')])
          assert(!/confirm|确认|確認/i.test(item.textContent),item.textContent);
      }else assert(!by('labUlcNoConfirmRow').inert);
      if(edition==='EAP'){
        assert(by('panelUlc').classList.contains('show'));
        assert(!by('panelUlc').inert);
        assert.notEqual(w.getComputedStyle(by('labUlcBlind').closest('section')).display,'none');
      }
      w.showPage('settings');
      for(const key of ['ap_left_lane_change','ap_right_lane_change']){
        w.__p4ApLaneChangeSupported=true;
        assert.equal(w.availableActionOptions().some(([a])=>a===key),edition==='AP');
      }
      by('changeProfileBtn').click();
      assert.equal(w.document.querySelector('[data-edition][aria-pressed=true]').dataset.edition,edition);
    }else assert(by('saveProfileBtn').disabled);
    const next=edition==='FSD'?'AP':edition==='AP'?'EAP':'FSD';
    w.document.querySelector('[data-edition="'+next+'"]').click();
    assert(!by('saveProfileBtn').disabled);
    by('saveProfileBtn').click();
    assert(by('profileConfirmSummary').textContent.includes(next));
    by('confirmProfileSave').click();
    await sleep(50);
    assert(calls.some(x=>x.includes('/api/profile/select?')&&x.includes('edition='+next)));
    assert(by('setupError').textContent.includes('P'));
    assert.deepEqual(errors,[]);
    console.log('PASS',file,edition||'unconfigured');
  }finally{w.close()}
}
(async()=>{
  for(const file of ['zh-CN/dashboard_source.zh-CN.html','dashboard_source.html','zh-TW/dashboard_source.zh-TW.html'])
    for(const edition of ['FSD','EAP','AP',''])await check(file,edition);
})().catch(e=>{console.error(e);process.exitCode=1});
