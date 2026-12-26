const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const html=fs.readFileSync(path.join(__dirname,'../zh-CN/dashboard_source.zh-CN.html'),'utf8');
const start=html.indexOf('const ambientSettingFields='),end=html.indexOf('function renderLighting(s)',start);
assert(start>=0&&end>start);
const ids=['lightingBlind','lightingApEnter','lightingApExit','lightingBlindColor','lightingBlindDay','lightingBlindNight','lightingApEnterColor','lightingApExitColor','lightingApEnterLevel','lightingApExitLevel','lightingApEnterSec','lightingApExitSec','lightingBlindStatus','lightingApAmbientStatus','lightingBlindDiagnostic','lightingFogAuto','lightingFogMinKph','lightingFogDecel','lightingFogWindow','lightingFogAutoCount','lightingFogCooldown','lightingFogAutoStatus','lightingFogAutoDiagnostic'];
const elements=new Map(ids.map(id=>[id,{type:['lightingBlind','lightingApEnter','lightingApExit','lightingFogAuto'].includes(id)?'checkbox':'select-one',options:[],appendChild(o){this.options.push(o)}}]));
for(const id of ids)assert(html.includes('id="'+id+'"'));
const context=vm.createContext({$:id=>elements.get(id),document:{createElement:()=>({})}});
vm.runInContext(html.slice(start,end),context);
const render=context.renderAmbientSettings,el=id=>elements.get(id);
const base={configOk:true,apAmbientSupported:true,blindDecoderSupported:true,blindAmbientSupported:false,blind:true,fogAutoSupported:true,fogAutoOutputSupported:false,fogAuto:true,fogAutoRateValid:true,fogAutoDecelX10:56,fogAutoEvents:1,apEnter:true,apExit:false,ambientTemplate:true,apAmbientSignalFresh:true,apEnterLevel:83};
render(base,false);
assert(!el('lightingBlind').disabled&&el('lightingBlindStatus').textContent.includes('只读监测'));
render({...base,blind:false},false);assert(el('lightingBlind').disabled);
render({...base,blind:false,blindAmbientSupported:true},false);assert(!el('lightingBlind').disabled);
render(base,false);
assert(!el('lightingFogAuto').disabled&&el('lightingFogAutoStatus').textContent.includes('不支持后雾灯输出'));
assert(el('lightingFogAutoDiagnostic').textContent.includes('5.6 m/s²'));
render({...base,fogAuto:false},false);assert(el('lightingFogAuto').disabled);
render({...base,fogAuto:false,fogAutoOutputSupported:true},false);assert(!el('lightingFogAuto').disabled);
render(base,false);
assert(!el('lightingApEnter').disabled&&el('lightingApEnter').checked&&!el('lightingApExit').checked);
assert.equal(el('lightingApEnterLevel').value,'83');
assert.equal(el('lightingApAmbientStatus').textContent,'待机');
for(const [patch,status] of [
 [{ambientTemplate:false},'等待原车氛围灯信号'],
 [{apAmbientSignalFresh:false},'等待辅助驾驶状态'],
 [{ambientOemBusy:true},'原车氛围灯控制中 · 暂停'],
 [{ambientOwner:1},'进入 AP 提示中'],
 [{ambientOwner:2},'退出 AP 提示中'],
 [{apEnter:false,apExit:false},'未启用'],
 [{apAmbientSupported:false},'当前固件不支持'],
 [{configOk:false},'控制器不可用']
]){render({...base,...patch},false);assert.equal(el('lightingApAmbientStatus').textContent,status);}
render({...base,blindAmbientSupported:true,blindSignalFresh:true,blindEnqueuedZones:17,fogAutoOutputSupported:true,fogAutoRunning:true},false);
assert.equal(el("lightingBlindStatus").textContent,"盲区提示已发送");
assert.equal(el("lightingFogAutoStatus").textContent,"爆闪请求中 · 剩余 0 次（非物理反馈）");
render(base,true);assert(el('lightingApEnter').disabled);
render(null,false);assert(el('lightingApEnter').disabled);
console.log('PASS ambient settings: capability gating, independent AP permissions, template/freshness, OEM contention and status rendering');
