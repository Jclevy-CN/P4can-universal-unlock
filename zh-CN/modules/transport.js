async function jget(url){
 const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),4500);
 try{
   const r=await dashboardFetch(url,{cache:'no-store',signal:controller.signal});
   if(!r.ok)throw Error(r.status);
   const body=await r.json();ok();return body;
 }finally{clearTimeout(timer)}
}
async function post(url,options={}){
 const r=await dashboardFetch(url,{...options,method:'POST'});
 if(!r.ok){
   const info=await r.json().catch(()=>null);
   if(info?.maintenance)showMaintenance(info);
   throw Error(info?.error||r.status);
 }
 ok();return r;
}
async function featurePostJson(url){
 const r=await post(url),body=await r.json();
 if(!body||body.ok===false)throw Error(body?.error||'未确认');
 return body;
}
function showMaintenance(s){
 let box=$('maintenanceNotice');
 if(!box){
   box=document.createElement('div');box.id='maintenanceNotice';box.setAttribute('role','alert');
   box.style.cssText='position:fixed;top:env(safe-area-inset-top,0px);left:3%;right:3%;z-index:99999;background:#fff3cb;color:#502b00;padding:12px;border-radius:10px;font-size:14px';
   document.body.appendChild(box);
 }
 const stages={'stop-unconfirmed':'停机尚未确认','reset-intent':'未能记录重置请求','reset-incomplete':'设置重置未完成，启动时将重试','maintenance-active':'维护中','tx-barrier-timeout':'等待发送屏障超时','supervisor-stop-timeout':'CAN 监控任务停机超时','rx-stop-timeout':'CAN 接收任务停机超时','controller-stop-failed':'CAN 控制器停止失败','settings-quiesce-failed':'预热配置尚未完成持久化'};
 box.hidden=false;
 box.textContent=(s.bleEraseFailed?'蓝牙记录删除未确认，请重试。':'')+
   (s.maintenance?(s.canStopped?'CAN 已停止。':'CAN 停机未确认。')+(stages[s.stage]||stages[s.error]||'请检查维护结果')+'。恢复前请勿使用控制功能。':'');
 if(s.maintenance){
   const b=document.createElement('button');b.textContent='安全重启';b.onclick=()=>reboot();box.appendChild(b);
 }
}
let statusReading=false;
async function refreshMaintenance(){
 if(statusReading||document.hidden||otaUiPhase!=='idle'||downloadInProgress)return;
 statusReading=true;
 try{
   const s=await jget('/api/system/maintenance');
   if(s.maintenance||s.bleEraseFailed)showMaintenance(s);
   else if(s.maintenance===false&&$('maintenanceNotice'))$('maintenanceNotice').hidden=true;
 }catch(e){}finally{statusReading=false}
}
function resetFailed(e){
 $('profileRebootScreen').classList.remove('show');otaUiPhase='idle';
 showMaintenance({maintenance:true,error:e.message});
 refreshMaintenance();
}
