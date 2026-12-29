function diagValue(value){return value===undefined||value===null||value===''?'—':String(value)}
function diagBytes(value){return typeof value==='number'&&Number.isFinite(value)?(value/1024).toFixed(1)+' KiB':'—'}
function renderCanDiagnostics(s){
 for(let n=1;n<=3;n++){
  if(!Object.prototype.hasOwnProperty.call(s,'can'+n+'State'))continue;
  const read=field=>s['can'+n+field],put=(field,text)=>{$('diagCan'+n+field).textContent=text},num=field=>diagValue(read(field));
  const state=read('State'),name=['STOPPED','RUNNING','BUS OFF','RECOVERING'][state]||'UNKNOWN',stale=!read('StatusSeen')||typeof read('StatusAgeMs')!=='number'||read('StatusAgeMs')>1000;
  put('State',name+' · '+(read('StatusSeen')&&typeof read('StatusAgeMs')==='number'?fmtMs(read('StatusAgeMs'))+' ago':'NO STATUS')+(stale?' · STALE':''));
  $('diagCan'+n+'State').className=state===2?'bad':stale||!read('Ready')?'warn':'good';for(const view of ['Traffic','Errors','Recovery']){const el=$('diagCan'+n+view+'State');if(el){el.textContent=$('diagCan'+n+'State').textContent;el.className=$('diagCan'+n+'State').className}}
  put('Pins','TWAI '+num('Controller')+' · GPIO'+num('TxPin')+' / GPIO'+num('RxPin'));
  put('Mode',diagValue(read('Mode'))+' · '+(typeof read('Bitrate')==='number'?read('Bitrate')/1000+' kbit/s':'—'));
  put('Init',diagValue(read('InitResult')));
  put('Rx',num('RxCount')+' / '+(read('TrafficSeen')&&typeof read('TrafficAgeMs')==='number'?fmtMs(read('TrafficAgeMs'))+' ago':'NO FRAMES'));
  put('Polls',num('RxPolls')+' / '+diagValue(read('RxResult')));
  put('Queues',num('RxQueued')+' / '+num('TxQueued'));put('Errors',num('Tec')+' / '+num('Rec'));
  const frozen=read('ErrorCountersFrozen')===true||read('Mode')==='LISTEN_ONLY';
  put('ErrorNote',frozen?'LISTEN_ONLY 模式下 TEC 和 REC 不会变化；数值为零并不代表没有错误。Bus Error 和 ECC 是单独的观测值。':'TEC 和 REC 为当前快照。驱动错误和丢失计数自安装控制器后累计。');
  put('DriverErrors',num('BusErrors')+' / '+num('ArbLost')+' / '+num('DriverTxFailed'));put('Loss',num('RxMissed')+' / '+num('RxOverrun'));
  put('Tx',num('TxAccepted')+' / '+num('TxRejected'));put('BusOff',num('BusOffCount'));put('Recovery',num('Recoveries')+' / '+num('RecoveryFailures'));
 }
}
function renderTaskMetrics(s){
 const names=['perfLighting','perfShift','perfWeb'];
 const duration=n=>Number.isFinite(n)&&n>=0?(n/1000).toFixed(2):'—';
 for(const key of names){
   $(key).textContent=s[key+'Samples']?['LastUs','PeakUs','MaxGapUs'].map(field=>duration(s[key+field])).join(' / '):'—';
 }
 $('perfStack').textContent=names.map(k=>s[k+'StackMin']??'—').join(' / ');
 $('perfConfig').textContent=Number.isFinite(s.perfConfigPeakMs)?s.perfConfigPeakMs+' ms / '+s.perfConfigOver14+' 次':'—';
}
function renderSystemDiagnostics(s,includeDiag=true){
 const put=(id,value)=>{$(id).textContent=diagValue(value)};
 if('fwVersion'in s){put('aboutFirmwareVersion',s.fwVersion);put('sysFw','P4-CAN FSD Lite '+s.fwVersion);put('profileVersion','P4-CAN · '+s.fwVersion)}
 if(!includeDiag)return;
 if('fwVersion'in s)put('sysFw2',s.fwVersion);
 if('uptimeS'in s)put('sysUptime',fmtUptime(s.uptimeS));if('chipModel'in s)put('diagChipCpu',diagValue(s.chipModel)+' · '+diagValue(s.cpuCores)+'核心 · '+diagValue(s.cpuFreqMHz)+' MHz');
 if('stackCanA'in s)put('sysStackCan',diagValue(s.stackCanA)+' / '+diagValue(s.stackCanB)+' B');
 if('stackCanSup'in s)put('sysStackSvc',[s.stackCanSup,s.stackWeb,s.stackS3xy].map(diagValue).join(' / ')+' B');
 if('internalRamFreeBytes'in s)renderTaskMetrics(s);
 if('internalRamFreeBytes'in s){put('sysInternalRam',diagBytes(s.internalRamFreeBytes)+' / '+diagBytes(s.internalRamMinFreeBytes));put('sysInternalLargest',diagBytes(s.internalRamLargestBlockBytes));put('sysPsram',diagBytes(s.psramFreeBytes)+' / '+diagBytes(s.psramTotalBytes));put('sysPsramBlocks',diagBytes(s.psramMinFreeBytes)+' / '+diagBytes(s.psramLargestBlockBytes))}
 if('networkState'in s){put('diagNetworkState',s.networkState);put('diagHostedVersion',diagValue(s.hostedHostVersion)+' / '+diagValue(s.hostedC6Version));put('diagWifiState',typeof s.apStarted==='boolean'?(s.apStarted?'AP ON':s.wifiStarted?'STARTING':'OFF'):'—');put('diagWifiSsid',typeof s.apClients==='number'?s.apClients+'个客户端':'—');put('diagWifiAddress',s.apIp)}
 if('canHardReinit'in s){put('sysReinit',diagValue(s.canHardReinit)+' / '+diagValue(s.canHardReinitFail));put('sysReason',s.canLastHardDiagReasonName)}
 if('bluetoothEnabled'in s){put('diagBleMaster',s.bluetoothEnabled?'ON':'OFF');put('diagBleInit',typeof s.bleInitialized==='boolean'?(s.bleInitialized?'READY':'OFF'):'—');put('diagBleConnections',diagValue(s.connectedCount)+' / '+diagValue(s.pairedCount));put('diagBlePairing',typeof s.scanning==='boolean'?(s.scanning?'SCANNING':(s.devices||[]).some(d=>['CONNECTING','SECURING','DISCOVERING','SUBSCRIBING','HANDSHAKE'].includes(d.state))?'PAIRING':'IDLE'):'—');put('diagBleCrypto',s.cryptoSelfTestChecked?(s.cryptoSelfTestOk?'PASS':'FAIL'):'—');put('diagBleError',[s.scanError,s.probeError,...(s.devices||[]).map(d=>d.error)].filter(Boolean).join(' · ')||'—');put('sysBleLogCap',s.logCapacity)}
 renderCanDiagnostics(s);
}
let diagFetchBusy=null;
async function fetchSys(prefetched=null){
 if(prefetched){lastSys={...lastSys,...prefetched};renderSystemDiagnostics(prefetched,!activeDiagSection);return}
 const body=activeDiagBody(),section=activeDiagSection,generation=diagSelectionGeneration;
 if(!body||diagFetchBusy?.generation===generation)return;
 const request={section,generation},freshness=body.querySelector('.diagFreshness');diagFetchBusy=request;
 const selected=()=>generation===diagSelectionGeneration&&section===activeDiagSection&&body===activeDiagBody();
 if(freshness)freshness.textContent='Refreshing…';
 try{const data=await jget('/api/system/stats?section='+encodeURIComponent(section));if(!selected())return;lastSys={...lastSys,...data};renderSystemDiagnostics(data);if(freshness)freshness.textContent='更新时间 '+new Date().toLocaleTimeString()}
 catch(e){if(selected()&&freshness)freshness.textContent='不可用 · 数值可能已过期'}
 finally{if(diagFetchBusy===request)diagFetchBusy=null}
}
