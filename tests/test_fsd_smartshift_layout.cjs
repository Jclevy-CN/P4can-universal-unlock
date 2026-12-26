// Real Chromium geometry test of production HTML/CSS and dynamically added
// SmartShift markup. No device requests, vehicle data or control actions.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const {chromium}=require('playwright');
const source=fs.readFileSync(path.join(__dirname,'..','zh-CN/dashboard_source.zh-CN.html'),'utf8');
const markup=source.replace(/<script\b[^>]*>[\s\S]*?<\/script>/gi,'');
const start=source.indexOf('function ensureSmartShiftExtras()');
const end=source.indexOf('\n',start);
const extras=source.slice(start,end).trim();
assert(extras.startsWith('function ensureSmartShiftExtras()')&&extras.endsWith('}'));
(async()=>{
 const browser=await chromium.launch({executablePath:process.env.PLAYWRIGHT_CHROMIUM_EXECUTABLE||undefined,headless:true,args:['--no-sandbox']});
 try{
  for(const width of [320,360,375,390,430,520,768]){
   const page=await browser.newPage({viewport:{width,height:780},deviceScaleFactor:1,reducedMotion:'reduce'});
   await page.route('**/*',route=>route.abort());
   await page.setContent(markup,{waitUntil:'domcontentloaded'});
   await page.addScriptTag({content:'const $=id=>document.getElementById(id);'+extras+';ensureSmartShiftExtras();'});
   const homeLayout=await page.evaluate(()=>{
    const grid=document.getElementById('homeMetrics'),cells=[...grid.querySelectorAll('.metric')];
    const rect=e=>e.getBoundingClientRect();
    for(let n=1;n<=3;n++){document.getElementById('can'+n+'Badge').textContent='12345 帧/s';document.getElementById('can'+n+'Traffic').textContent='通信正常';}
    document.getElementById('homeUptime').textContent='50天 00:00:01';
    return {count:cells.length,columns:getComputedStyle(grid).gridTemplateColumns.split(' ').length,within:cells.every(e=>rect(e).left>=rect(grid).left-0.5&&rect(e).right<=rect(grid).right+0.5&&e.scrollWidth<=e.clientWidth+1),can:[...document.querySelectorAll('#homeCanCard .homeBus')].every(e=>e.scrollWidth<=e.clientWidth+1)};
   });
   assert.deepEqual(homeLayout,{count:6,columns:2,within:true,can:true},width+'px HOME metrics/CAN columns');

   await page.evaluate(()=>{
    document.querySelectorAll('.page').forEach(p=>p.classList.toggle('active',p.dataset.page==='settings'));
    document.getElementById('panelSmartShift').classList.add('show');
    for(const id of ['autoShift_scrollLP','autoShift_scrollLN','autoShift_scrollRP','autoShift_scrollRN']){
     const el=document.getElementById(id);el.disabled=false;el.value='4';
    }
   });
   await page.waitForTimeout(60);
   const measure=()=>page.evaluate(()=>{
    const rect=el=>{const {left,right,top,bottom,width,height}=el.getBoundingClientRect();return{left,right,top,bottom,width,height}};
    const panel=document.getElementById('panelSmartShift'),section=document.getElementById('autoShift_scrollLP').closest('section.card');
    return {panel:rect(panel),nav:rect(document.getElementById('bottomNav')),header:rect(document.querySelector('.globaltop')),
     fields:[...section.querySelectorAll('.field')].map(e=>({field:rect(e),input:rect(e.querySelector('input,select')),id:e.querySelector('input,select').id})),
     scrollWidth:panel.scrollWidth,clientWidth:panel.clientWidth,scrollHeight:panel.scrollHeight,clientHeight:panel.clientHeight};
   });
   const m=await measure();
   for(const item of m.fields){
    assert(item.input.left>=item.field.left-0.5&&item.input.right<=item.field.right+0.5,
      width+'px '+item.id+' overflows card: '+JSON.stringify(item));
   }
   assert(m.scrollWidth<=m.clientWidth+1,width+'px horizontal overflow');
   assert(m.panel.top>=m.header.bottom-1,width+'px panel overlaps header');
   assert(m.panel.bottom<=m.nav.top-1,width+'px panel overlaps nav');
   assert(m.scrollHeight>m.clientHeight,width+'px expected scrollable panel');
   const first=m.fields[0].field,second=m.fields[1].field;
   assert(width<=360?second.top>first.top:Math.abs(second.top-first.top)<1,width+'px responsive columns');
   await page.locator('#autoShiftRadarState').scrollIntoViewIfNeeded();
   const radar=await page.locator('#autoShiftRadarState').boundingBox();
   assert(radar.y>=m.panel.top-1&&radar.y+radar.height<=m.panel.bottom+1,width+'px radar state unreachable');
   if(process.env.P4_LAYOUT_SCREENSHOT&&width===390){
    await page.locator('#autoShift_scrollLP').scrollIntoViewIfNeeded();
    await page.screenshot({path:process.env.P4_LAYOUT_SCREENSHOT});
   }
   await page.close();
   console.log('PASS '+width+'px SmartShift card bounds, responsive columns, header/nav clearance, scrolling');
  }
 }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
