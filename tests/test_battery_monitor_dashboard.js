const fs=require('fs'),path=require('path'),vm=require('vm'),assert=require('assert');
(async()=>{for(const file of ['../dashboard_source.html','../zh-CN/dashboard_source.zh-CN.html']){
 const html=fs.readFileSync(path.join(__dirname,file),'utf8');
 for(const id of ['panelBatteryMonitor','batPackVolt','batPackCurr','batPackPower','batPackSoc','batPackTemp','batLimits','batDriveState','batEnergy','batSohNote','batBrickCount','batBrickMinMax','batBrickSpread','batBrickGrid','batCapPhase','batCapSetPhase','batCapMeta','batCapStart','batCapStop','batCapClear','batCapCsv'])assert(html.includes('id="'+id+'"'),file+' missing '+id);
 assert(html.includes('/api/battery/capture.csv'),file+' missing CSV link');
 const blocks=[...html.matchAll(/<script[^>]*>([\s\S]*?)<\/script>/g)].map(m=>m[1]);
 const script=blocks.find(s=>s.includes('function renderBatteryMonitor'));assert(script,'missing battery monitor UI script');
 const start=script.indexOf('function renderBatteryMonitor'),end=script.indexOf('function netDiagShowStatus',start);assert(start>=0&&end>start);
 const els=new Map();for(const m of html.matchAll(/id="([^"]+)"/g))els.set(m[1],{id:m[1],textContent:'',value:'idle',disabled:false,onclick:null});
 const calls=[];
 const sample={packSeen:true,packVoltageCentiV:35814,smoothCurrentMilliA:-12500,rawCurrentMilliA:-12400,packPowerW:-4476,socSeen:true,socUiTenths:728,socAvgTenths:724,socMinTenths:723,socMaxTenths:724,bolEnergyDeciKwh:513,temperatureSeen:true,packTempMinHalfC:44,packTempMaxHalfC:45,packTempAvgHalfC:44,regenLimitW:65000,dischargeLimitW:240000,speedSeen:true,speedCentiKph:4520,driveContextSeen:true,accelPct:0,brakeState:0,energyCountersMilliKwh:[9795766,7139147,5746651,19422772],energyCounterValid:[true,true,true,true],sohAvailable:false,sohNote:'No validated SOH signal; voltage spread is not SOH.',observedBrickCount:108,freshBrickCount:3,observedMinBrickMilliV:3319,observedMaxBrickMilliV:3322,observedSpreadMilliV:3,brickVoltageMilliV:[3322,3321,3319],brickValid:[true,true,true],captureAvailable:true,captureActive:false,captureCount:12,captureCapacity:16384,captureOverwritten:0,capturePhase:'regen'};
 const ctx={$:id=>els.get(id)||null,document:{activeElement:null,querySelector:()=>({addEventListener(){}})},jget:async url=>{calls.push(['GET',url]);return sample;},dashboardFetch:async(url,opt)=>{calls.push([opt.method,url,opt.body]);return{ok:true,json:async()=>sample};},encodeURIComponent,console};
 vm.createContext(ctx);vm.runInContext(script.slice(start,end),ctx);
 ctx.renderBatteryMonitor(sample);
 assert(els.get('batPackVolt').textContent.includes('358.14 V'));
 assert(els.get('batPackCurr').textContent.includes('-12.5 A'));
 assert(els.get('batPackPower').textContent.includes('signed'));
 assert(els.get('batBrickSpread').textContent==='3 mV');
 assert(els.get('batBrickGrid').textContent.includes('#001 3.322V'));
 assert(els.get('batSohNote').textContent.includes('SOH'));
 els.get('batCapPhase').value='regen';await els.get('batCapSetPhase').onclick();
 assert(calls.some(c=>c[0]==='POST'&&c[1]==='/api/battery/capture/phase'&&c[2]==='phase=regen'));
 await els.get('batCapStart').onclick();assert(calls.some(c=>c[0]==='POST'&&c[1]==='/api/battery/capture/start'));
 await els.get('batCapStop').onclick();assert(calls.some(c=>c[0]==='POST'&&c[1]==='/api/battery/capture/stop'));
 await els.get('batCapClear').onclick();assert(calls.some(c=>c[0]==='POST'&&c[1]==='/api/battery/capture/clear'));
 console.log('PASS: '+file+' battery monitor rendering, brick grid, SOH note and capture controls');
}
})().catch(e=>{console.error(e);process.exitCode=1});
