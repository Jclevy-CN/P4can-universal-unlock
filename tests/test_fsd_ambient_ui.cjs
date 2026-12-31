const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const html=fs.readFileSync(path.join(__dirname,'../zh-CN/dashboard_source.zh-CN.html'),'utf8');
const start=html.indexOf('const ambientSettingFields='),end=html.indexOf('function renderLighting(s)',start);
assert(start>=0&&end>start);
const ids=['lightingBlind','lightingBlindScope','lightingBlindColor','lightingBlindDay','lightingBlindNight','lightingBlindClearTicks','lightingBlindHoldTicks','lightingBlindStatus','lightingBlindDiagnostic','lightingFogAuto','lightingFogMinKph','lightingFogDecel','lightingFogWindow','lightingFogAutoCount','lightingFogCooldown','lightingFogAutoStatus','lightingFogAutoDiagnostic','lightingFogComparison'];
const elements=new Map(ids.map(id=>[id,{type:['lightingBlind','lightingFogAuto'].includes(id)?'checkbox':'select-one',options:[],appendChild(o){this.options.push(o)}}]));
for(const id of ids)assert(html.includes('id="'+id+'"'));
const context=vm.createContext({$:id=>elements.get(id),document:{createElement:()=>({})}});
vm.runInContext(html.slice(start,end),context);
const render=context.renderAmbientSettings,el=id=>elements.get(id);
const base={configOk:true,blindDecoderSupported:true,blindAmbientSupported:false,blind:true,fogAutoSupported:true,fogAutoOutputSupported:false,fogAuto:true,fogAutoRateValid:true,fogAutoDecelX10:56,fogAutoEvents:1,ambientTemplate:true};
render(base,false);
assert.equal(String(el('lightingFogAutoCount').value),'5');
assert.equal(String(el('lightingBlindNight').value),'60');
render({...base,blindNight:40},false);
assert.equal(String(el('lightingBlindNight').value),'40');
render(base,false);
for(const [id,def,first] of [['lightingFogMinKph',10,10],['lightingFogDecel',20,5],['lightingFogWindow',2,1]]){
  assert.equal(String(el(id).value),String(def));
  const options=html.split('id="'+id+'"')[1].split('</select>')[0];
  assert.equal(options.match(/<option value="(\d+)"/)[1],String(first));
  assert(options.includes('<option value="'+def+'" selected>'));
}
const pair={windowMs:200,ageMs:3500,speedX100:400,accelX100:350,deltaX100:-50};
render({...base,fogDecelX10:5,fogAutoComparison:{status:'ready',pairs:7,current:pair,peak:pair}},false);
assert.equal(Number(el('lightingFogDecel').value),5);
const comparison=el('lightingFogComparison');
for(const v of ['0x118 均值 3.50','0x257 差分 4.00','差值 -0.50','7 组','3.5 秒前'])assert(comparison.textContent.includes(v));
render({...base,fogAutoComparison:{status:'accel',pairs:7,current:{...pair,accelX100:null,deltaX100:null}}},false);
assert(comparison.textContent.includes('等待有效加速度')&&comparison.textContent.includes('差值 —'));
render(base,false);assert(comparison.hidden&&!comparison.textContent);
render({...base,fogMinKph:40,fogDecelX10:50,fogWindow:5},false);
assert.deepEqual(['lightingFogMinKph','lightingFogDecel','lightingFogWindow'].map(id=>Number(el(id).value)),[40,50,5]);
assert(html.includes('<option value="30">30 km/h</option>')&&html.includes('剩余上限 30 次'));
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

render({...base,fogAutoRejected:3,fogAutoDiagnostic:{speedRx:40,accelRx:80,nonDrive:2,speedDuplicate:1,
  accelDuplicate:3,speedGapTolerated:1,speedCoalesced:1,speedLength:0,speedUnavailable:0,speedChecksum:1,
  speedRange:0,speedCounter:0,speedTimestamp:0,speedGap:1,speedPlausibility:0,
  accelLength:0,accelChecksum:0,accelUnavailable:0,accelCounter:1,accelGap:0,lastReason:'accelCounter',lastAgeMs:2300}},false);
for(const value of ['异常样本：3','车速 RX 40','加速度 RX 80','校验和 1','超间隔 1','非D字段 2','最近异常：加速度 计数器（2.3秒前）'])
  assert(el('lightingFogAutoDiagnostic').textContent.includes(value));
render({...base,blindAmbientSupported:true,blindSignalFresh:true,blindWarning:true,ambientOemBusy:true},false);
assert(el('lightingBlindStatus').textContent.includes('盲区告警有效')&&el('lightingBlindStatus').textContent.includes('辅助输出暂停'));
render(base,false);assert(!el('lightingFogAutoDiagnostic').textContent.includes('车速 RX'));

render({...base,fogAutoAbnormalSamples:1,fogAutoUnavailableSamples:6,
  fogAutoDiagnostic:{speedUnavailable:6,accelUnavailable:0,speedNegative:1,speedRange:1,
    speedSnaDrive:1,speedSnaNonDrive:2,speedSnaUnknown:3,lastNegativeRaw:499,lastNegativeKphX100:-8,lastNegativeGear:2,
    lastAbnormalReason:'speedRange',lastAbnormalGear:4,lastAbnormalSpeedRaw:4063,lastAbnormalSpeedKphX100:28504}},false);
for(const value of ['D 挡 1 / 非 D 挡 2 / 挡位未知 3','负车速 1','R 挡 · raw 499 · -0.08 km/h','超上限 1','D 挡 · raw 4063 · 285.04 km/h'])
  assert(el('lightingFogAutoDiagnostic').textContent.includes(value));
render({...base,fogAutoRejected:3348,fogAutoAbnormalSamples:12,fogAutoUnavailableSamples:3336,
  fogAutoDiagnostic:{speedRx:8223,accelRx:16503,speedUnavailable:3336,accelUnavailable:0,
  speedCounter:9,accelCounter:3,nonDrive:15748,lastReason:'speedUnavailable',lastAgeMs:10,
  lastAbnormalReason:'speedCounter',lastAbnormalAgeMs:5700,lastUnavailableReason:'speedUnavailable',lastUnavailableAgeMs:10}},false);
for(const value of ['异常样本：12','信号不可用：3336（车速 3336 / 加速度 0）','最近异常：车速 计数器（5.7秒前）','最近不可用：车速 不可用'])
  assert(el('lightingFogAutoDiagnostic').textContent.includes(value));
assert(!el('lightingFogAutoDiagnostic').textContent.includes('异常样本：3348'));
render({...base,fogAutoRejected:1,fogAutoAbnormalSamples:0,fogAutoUnavailableSamples:1,
 fogAutoDiagnostic:{speedUnavailable:1,accelUnavailable:0,lastAbnormalReason:'none',lastAbnormalAgeMs:null,lastUnavailableReason:'speedUnavailable',lastUnavailableAgeMs:0}},false);
assert(el('lightingFogAutoDiagnostic').textContent.includes('异常样本：0')&&el('lightingFogAutoDiagnostic').textContent.includes('最近异常：无'));

render({...base,blindAmbientSupported:true,blindSignalFresh:true,blindWarning:true,
 blindIntentZones:16,blindWarningZones:16,blindOemMatchingZones:16,blindEnqueuedZones:0},false);
assert(el('lightingBlindStatus').textContent.includes('原车指令与辅助目标一致')&&el('lightingBlindStatus').textContent.includes('非灯具反馈'));
render({...base,blindAmbientSupported:true,blindSignalFresh:true,blindWarning:true,
 blindIntentZones:17,blindWarningZones:17,blindOemMatchingZones:16,blindEnqueuedZones:0},false);
assert(el('lightingBlindStatus').textContent.includes('部分区域原车指令一致'));
