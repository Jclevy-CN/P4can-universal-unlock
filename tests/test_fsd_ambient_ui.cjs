const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const html=fs.readFileSync(path.join(__dirname,'../zh-CN/dashboard_source.zh-CN.html'),'utf8');
const start=html.indexOf('const ambientSettingFields='),end=html.indexOf('function renderLighting(s)',start);
assert(start>=0&&end>start);
const ids=['lightingBlind','lightingBlindScope','lightingBlindColor','lightingBlindDay','lightingBlindNight','lightingBlindClearTicks','lightingBlindHoldTicks','lightingBlindStatus','lightingBlindDiagnostic','lightingFogAuto','lightingFogDecel','lightingFogWindow','lightingFogAutoCount','lightingFogCooldown','lightingFogAutoStatus','lightingFogAutoDiagnostic'];
const elements=new Map(ids.map(id=>[id,{type:['lightingBlind','lightingFogAuto'].includes(id)?'checkbox':'select-one',options:[],appendChild(o){this.options.push(o)}}]));
for(const id of ids)assert(html.includes('id="'+id+'"'));
const context=vm.createContext({$:id=>elements.get(id),document:{createElement:()=>({})}});
vm.runInContext(html.slice(start,end),context);
const render=context.renderAmbientSettings,el=id=>elements.get(id);
const base={configOk:true,blindDecoderSupported:true,blindAmbientSupported:false,blind:true,fogAutoSupported:true,fogAutoOutputSupported:false,fogAuto:true,fogAutoRateValid:true,fogAutoDecelX10:56,fogAutoEvents:1,ambientTemplate:true};
render(base,false);
assert.equal(String(el('lightingFogAutoCount').value),'5');
assert.equal(String(el('lightingBlindNight').value),'60');
assert.equal(String(el('lightingBlindClearTicks').value),'20');
assert.equal(String(el('lightingBlindHoldTicks').value),'20');
render({...base,blindNight:40},false);
assert.equal(String(el('lightingBlindNight').value),'40');
render(base,false);
for(const [id,def,first] of [['lightingFogDecel',20,5],['lightingFogWindow',2,1]]){
  assert.equal(String(el(id).value),String(def));
  const options=html.split('id="'+id+'"')[1].split('</select>')[0];
  assert.equal(options.match(/<option value="(\d+)"/)[1],String(first));
  assert(options.includes('<option value="'+def+'" selected>'));
}
render({...base,fogDecelX10:50,fogWindow:5},false);
assert.deepEqual(['lightingFogDecel','lightingFogWindow'].map(id=>Number(el(id).value)),[50,5]);
assert(!html.includes('id="lightingFogMinKph"')&&!html.includes('id="lightingFogComparison"'));
assert(html.includes('剩余上限 30 次'));
assert(!el('lightingBlind').disabled&&el('lightingBlindStatus').textContent.includes('只读监测'));
render({...base,blind:false},false);assert(el('lightingBlind').disabled);
render({...base,blind:false,blindAmbientSupported:true},false);assert(!el('lightingBlind').disabled);
render(base,false);
assert(!el('lightingFogAuto').disabled&&el('lightingFogAutoStatus').textContent.includes('不支持后雾灯输出'));
assert(el('lightingFogAutoDiagnostic').textContent.includes('5.6 m/s²'));
render({...base,fogAuto:false},false);assert(el('lightingFogAuto').disabled);
render({...base,fogAuto:false,fogAutoOutputSupported:true},false);assert(!el('lightingFogAuto').disabled);
render(base,false);
assert(!/lightingApEnter|lightingApExit|lightingApAmbientStatus/.test(html));
render({...base,blindAmbientSupported:true,blindSignalFresh:true,blindEnqueuedZones:17,fogAutoOutputSupported:true,fogAutoRunning:true},false);
assert.equal(el("lightingBlindStatus").textContent,"盲区提示已发送");
assert.equal(el("lightingFogAutoStatus").textContent,"爆闪请求中 · 剩余 0 次（非物理反馈）");
render(base,true);assert(el('lightingBlind').disabled);
render(null,false);assert(el('lightingBlind').disabled);
render({...base,blind:true,blindAmbientSupported:true,blindSignalFresh:true,ambientShortSlot:true,
  blindFollowMissed:4,blindCounterJumps:3,blindGapTolerated:2,blindOemTakeovers:9,
  ambientScopedRestores:7,ambientFastRuns:5},false);
assert(el('lightingBlindStatus').textContent.includes('短间隔'));
for(const value of ['补发超时 4','计数器跳号 3','容错 2','原车接管 9','分区主动恢复 7','持续高频 5'])
  assert(el('lightingBlindDiagnostic').textContent.includes(value));
render({...base,blindAmbientSupported:true,blindSignalFresh:false,blindSideState:[2,0],blindSideRestores:[2,1],blindRestoreReason:[1,2],blindLastFault:3,blindLastFaultAgeMs:500},false);
assert(el('lightingBlindStatus').textContent.includes('保持已接管区域'));
for(const value of ['短暂保持','恢复 左 2（告警结束）','右 1（信号超时）','最近信号异常 计数器跳号'])assert(el('lightingBlindDiagnostic').textContent.includes(value));
render({...base,blindAmbientSupported:true,blindWarningState:[1,5],blindSideState:[0,0]},false);
assert(el('lightingBlindDiagnostic').textContent.includes('告警状态 左 告警有效 / 右 信号超时'));
assert(el('lightingBlindDiagnostic').textContent.includes('分区状态 左 未接管 / 右 未接管'));
console.log('PASS ambient settings: capability gating, removed AP controls and status rendering');

for(let scope=0;scope<4;scope++){
  render({...base,blindAmbientSupported:true,blindScope:scope},false);
  assert.equal(el('lightingBlindScope').value,String(scope));
  assert(!el('lightingBlindScope').disabled);
}
render({...base,blindAmbientSupported:true,blindSignalFresh:true,blindWarning:true,
  blindWarningZones:17,blindEnqueuedZones:16,blindScopedTemplate:false},false);
assert(el('lightingBlindStatus').textContent.includes('部分区域'));
assert(el('lightingBlindScope').disabled);
for(const [known,day,label,level] of [[true,true,'白天',30],[true,false,'夜间',90],[false,null,'昼夜未知',30]]){
  render({...base,blindDayKnown:known,blindDaytime:day,blindSolarRx:7,blindSelectedLevel:level},false);
  const text=el('lightingBlindDiagnostic').textContent;
  assert(text.includes('0x2D3 接收 7 帧')&&text.includes(label)&&text.includes('选用亮度 '+level+'%'));
}

render({...base,fogAutoRejected:3,fogAutoAbnormalSamples:2,fogAutoUnavailableSamples:1,
 fogAutoDiagnostic:{accelRx:80,nonDrive:2,accelDuplicate:3,accelLength:0,accelChecksum:1,
 accelUnavailable:1,accelCounter:0,accelGap:1,lastAbnormalReason:'accelGap',lastAbnormalAgeMs:2300,
 lastUnavailableReason:'accelUnavailable',lastUnavailableAgeMs:100}},false);
for(const value of ['异常样本：2','加速度 RX 80','校验和 1','超间隔 1','非D字段 2','最近异常：加速度 超间隔'])
 assert(el('lightingFogAutoDiagnostic').textContent.includes(value));
render({...base,blindAmbientSupported:true,blindSignalFresh:true,blindWarning:true,
 blindIntentZones:16,blindWarningZones:16,blindOemMatchingZones:16,blindEnqueuedZones:0},false);
assert(el('lightingBlindStatus').textContent.includes('原车指令与辅助目标一致')&&el('lightingBlindStatus').textContent.includes('非灯具反馈'));
render({...base,blindAmbientSupported:true,blindSignalFresh:true,blindWarning:true,
 blindIntentZones:17,blindWarningZones:17,blindOemMatchingZones:16,blindEnqueuedZones:0},false);
assert(el('lightingBlindStatus').textContent.includes('部分区域原车指令一致'));

// Linked limits are advertised by the backend; choices outside those limits are disabled.
el('lightingBlindClearTicks').options=Array.from({length:50},(_,i)=>({value:String(i+1)}));
el('lightingBlindHoldTicks').options=Array.from({length:48},(_,i)=>({value:String(i+3)}));
render({...base,blindClearTicks:6,blindHoldTicks:8,limits:{blindClearMax:6,blindHoldMin:8,ambientHiMin:81,ambientLoMax:99}},false);
assert.equal(el('lightingBlindClearTicks').options[5].disabled,false);
assert.equal(el('lightingBlindClearTicks').options[6].disabled,true);
assert.equal(el('lightingBlindHoldTicks').options[4].disabled,true);
assert.equal(el('lightingBlindHoldTicks').options[5].disabled,false);
render({...base,blindClearTicks:20,blindHoldTicks:20},false);
assert.equal(el('lightingBlindClearTicks').options[19].disabled,false);
assert.equal(el('lightingBlindClearTicks').options[20].disabled,true);
assert.equal(el('lightingBlindHoldTicks').options[16].disabled,true);
assert.equal(el('lightingBlindHoldTicks').options[17].disabled,false);
render({...base,blindClearTicks:50,blindHoldTicks:50,limits:{blindClearMin:1,blindClearMax:50,blindHoldMin:50,blindHoldMax:50}},false);
assert.equal(el('lightingBlindClearTicks').options[49].disabled,false);
assert.equal(el('lightingBlindHoldTicks').options[47].disabled,false);
for(const id of ['lightingBlindClearTicks','lightingBlindHoldTicks']){
 const opts=html.split('id="'+id+'"')[1].split('</select>')[0];
 assert(opts.includes('<option value="20" selected>2000 毫秒</option>'));
 assert(opts.includes('<option value="50">5000 毫秒</option>'));
}

assert.equal(JSON.stringify(context.ambientLinkedBounds('ambientHi',{limits:{ambientHiMin:81}})),'[81,255]');
assert.equal(JSON.stringify(context.ambientLinkedBounds('ambientLo',{limits:{ambientLoMax:99}})),'[0,99]');
const shiftContext=vm.createContext({});
const nums=html.slice(html.indexOf('const autoShiftNumbers='),html.indexOf('const autoShiftSelects='));
const bounds=html.slice(html.indexOf('function smartShiftNumberBounds('),html.indexOf('function renderSmartShift('));
vm.runInContext(nums+bounds,shiftContext);
assert.equal(JSON.stringify(shiftContext.smartShiftNumberBounds('maxKph',{limits:{maxKphMax:4}})),'[0,4]');
assert.equal(JSON.stringify(shiftContext.smartShiftNumberBounds('hardCutKph',{limits:{hardCutKphMin:7}})),'[7,30]');
console.log('PASS linked lighting and SmartShift parameter bounds');

const apDiag=context.apBeamStatusText({apForcedHighBeam:true,apBeamSupported:true,highSource:'button',apBeamApActive:true,apBeamButtonRx:24,apBeamButtonRawSeen:9,apBeamButtonGestureResult:2,apBeamButtonHoldMs:1234,apBeamButtonGapRejects:2,apBeamButtonClockSkips:1});
for(const text of ['等待辅助驾驶中手动触发','AP 有效','按键RX 24','编码 0/3','信号间隔超限','1.23s','超间隔 2','时序跳过 1'])assert(apDiag.includes(text));
assert(!context.apBeamStatusText({apForcedHighBeam:true,apBeamSupported:true,highSource:'stalk',apBeamButtonRx:0}).includes('按键RX'));
console.log('PASS AP button diagnostics');
