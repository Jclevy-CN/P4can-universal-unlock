const activeReads=new Set();
async function pollDue(k,ms,fn,now,force=false){
 if(activeReads.has(k)||(!force&&now-(pollLast[k]||0)<ms))return;
 activeReads.add(k);pollLast[k]=now;
 try{await fn()}finally{activeReads.delete(k)}
}
function pollTick(force=false){
 if(otaUploading||downloadInProgress||document.hidden)return;
 const now=Date.now(),p=activePanelId();
 if(p){
  if(p==='panelNag')pollDue('nag',800,fetchNag,now,force);
  else if(p==='panelDiag'){if(activeDiagBody())pollDue('sys',1600,fetchSys,now,force);else pollDue('heartbeat',3000,fetchHeartbeat,now,false)}
  else if(p==='panelCanGpio')pollDue('heartbeat',3000,fetchHeartbeat,now,false);
  else if(p==='panelWireless')pollDue('s3',1000,fetchS3,now,force);
  else if(['panelDevice','panelDeviceDiag','panelPair'].includes(p))pollDue('s3',800,fetchS3,now,force);
  else if(p==='panelAbout')pollDue('about',3000,fetchAbout,now,force);
  else if(p==='panelLighting')pollDue('lighting',800,fetchLighting,now,force);
  else if(p==='panelDoorHazard')pollDue('doorHazard',1000,fetchDoorHazard,now,force);
  else if(p==='panelSmartShift')pollDue('smartShift',1000,fetchSmartShift,now,force);
  else if(p==='panelBatteryPreheat')pollDue('preheat',1500,fetchPreheat,now,force);
  else if(p==='panelServiceMode')pollDue('serviceSettings',800,fetchServiceSettings,now,force);
  else if(p==='panelNagModeH')pollDue('humanLab',800,()=>fetchNagHumanLab(force),now,force);
  else if(p==='panelApDriveProfile')pollDue('features',1500,()=>window.__refreshFeatures?.(),now,force);
  else if(p==='panelPedalMap')pollDue('pedalMap',800,fetchPedalMap,now,force);
  else if(p==='panelResearchCapture')pollDue('research',800,fetchResearchCapture,now,force);
  return;
 }
 if(currentPage==='home')pollDue('homeSnap',dashboardPollMs,()=>fetchHomeSnapshot(force),now,force);
 else if(currentPage==='devices')pollDue('s3',900,fetchS3,now,force);
 else if(currentPage==='settings'){
  if(force||!settingsLiteValid)pollDue('settingsSnap',1000,fetchSettingsSnapshot,now,force);else pollDue('heartbeat',3000,fetchHeartbeat,now,false);
  pollDue('driverMonitoring',1200,fetchDriverMonitoringControl,now,force);
  pollDue('isaSuppression',1200,fetchIsaSuppressionControl,now,force);
  pollDue('features',1500,()=>window.__refreshFeatures?.(),now,force);
 }
 else pollDue('heartbeat',3000,fetchHeartbeat,now,false);
}
