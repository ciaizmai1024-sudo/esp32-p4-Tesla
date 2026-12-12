(function () {
  'use strict';
  const C=window.CockpitCore, $=id=>document.getElementById(id);
  const api='/api/v1/cockpit/';
  const demo=/\/demo\/?$/.test(location.pathname)||new URLSearchParams(location.search).get('demo')==='1'||location.protocol==='file:';
  $('demo-link').href=demo?'#/navigation':'/cockpit/demo';
  const titles={drive:'仪表盘',map:'地图巡航',navigation:'导航',battery:'电池监控',energy:'能耗',trips:'行程',settings:'座舱设置',diagnostics:'诊断','browser-test':'浏览器能力'};
  const parkedOnly=['battery','energy','trips'];
  let path='', shown='', live=null,battery=null,cells=null,liveAt=-Infinity,battAt=-Infinity,cellsAt=-Infinity,rtt=null;
  let units='km/h', theme='auto', mapPanel=null, settingsPanel=null, settingsControls=[];
  try {const s=JSON.parse(localStorage.getItem('p4cockpit')||'{}'); if(s.units==='mph') units=s.units;if(['auto','light','dark'].includes(s.theme)) theme=s.theme;} catch (_) {}
  const media=matchMedia('(prefers-color-scheme: light)');
  function applyTheme(){document.documentElement.dataset.theme=(theme==='auto'?(media.matches?'light':'dark'):theme);}
  applyTheme(); if(media.addListener) media.addListener(applyTheme);
  function set(id,text){const el=$(id); if(el.textContent!==text) el.textContent=text;}
  function fmt(n,places,suffix){return Number.isFinite(n)?n.toFixed(places)+(suffix||''):'—';}
  function route(){const key=location.hash.slice(2)||location.pathname.split('/').filter(Boolean).pop();path=titles[key]?key:(demo?'navigation':'drive');shown='';}
  window.addEventListener('hashchange',route); route();
  document.addEventListener('visibilitychange',()=>{
    if(document.hidden&&mapPanel){mapPanel.dispose();mapPanel=null;shown='';}
  });
  function button(label,run){const b=document.createElement('button');b.type='button';b.textContent=label;b.onclick=run;$('actions').appendChild(b);return b;}
  function download(name,text,type){const url=URL.createObjectURL(new Blob([text],{type}));const a=document.createElement('a');a.href=url;a.download=name;a.click();setTimeout(()=>URL.revokeObjectURL(url),2000);}
  function serialLoop(kind,eligible,normal,receive){
    let backoff=500;
    async function tick(){
      if (!eligible() || document.hidden) {setTimeout(tick,250);return;}
      const start=performance.now(), abort=typeof AbortController==='function'?new AbortController():null;
      const timeout=abort?setTimeout(()=>abort.abort(),1800):null;
      let delay=normal;
      try {
        const r=await fetch(api+kind,{cache:'no-store',credentials:'same-origin',signal:abort?abort.signal:undefined});
        if (!r.ok) throw Error(String(r.status));
        const data=await r.json();if (!data || data.schema!==1) throw Error('schema');
        const latency=performance.now()-start;
        if (eligible() && !document.hidden) receive(data,latency);
        delay=Math.max(normal,latency>400?500:0);backoff=500;
      } catch (_) {delay=backoff;backoff=Math.min(8000,backoff*2);} finally {clearTimeout(timeout);}
      setTimeout(tick,Math.max(50,delay-(performance.now()-start)));
    }
    tick();
  }
  function parked(now){return (demo&&!demoMoving&&demoMode!=='can')||(!demo&&live&&live.parked&&live.age+now-liveAt<=500);}
  function receiveLive(raw,latency){const sample=C.parseLive(raw);if(live&&(sample.boot!==live.boot||sample.seq<live.seq||sample.uptime<live.uptime)){battery=null;cells=null;}live=sample;liveAt=performance.now();rtt=latency;}
  if(!demo && typeof fetch==='function') {
    serialLoop('live',()=>true,200,receiveLive);
    serialLoop('battery',()=>true,1000,data=>{battery=data;battAt=performance.now();});
    serialLoop('gps',()=>!!mapPanel&&(path==='map'||path==='navigation')&&mapPanel.needsGps(),1000,(data,latency)=>{
      if(mapPanel)mapPanel.updateGps(data,latency,live&&C.quality(live,performance.now()-liveAt)==='LIVE'?live.speed:null);
    });
    serialLoop('cells',()=>path==='battery'&&parked(performance.now()),1200,data=>{
      if (!Array.isArray(data.mv)||data.mv.length>192) throw Error('cells');cells=data;cellsAt=performance.now();
    });
  }
  const syntheticPoints=[[0,0],[160,0],[280,85],[445,85],[520,160]];
  const demoRoute=C.makeRoute(syntheticPoints), nav=new C.Navigator(demoRoute);
  let demoMoving=false, demoTime=0,demoMode='normal',demoMatch=null,demoPoint=syntheticPoints[0],demoPrev=null,demoTickAt=0,pace=1;
  let energy={used:0,regen:0,km:0},record=[];
  function demoReset(){demoTime=0;demoPrev=null;demoMatch=null;demoPoint=syntheticPoints[0];demoMode='normal';energy={used:0,regen:0,km:0};record=[];nav.reset();}
  function sampleDemo(now){
    if(now-demoTickAt<220) return;
    const elapsed=demoTickAt?Math.min(300,now-demoTickAt):0;demoTickAt=now;
    if(demoMoving) demoTime+=elapsed*pace;
    const m=Math.min(demoRoute.length,demoTime/1000*13);
    const s=demoRoute.segments.find(x=>x.start+x.len>=m)||demoRoute.segments[demoRoute.segments.length-1];
    const t=(m-s.start)/s.len, lost=demoMode==='gps', disconnected=demoMode==='can';
    const speed=demoMoving?(m>=demoRoute.length-3?5:46.8):0, kw=demoMoving?(m%220>180?-11:19):0;
    if(!lost&&!disconnected) demoPoint=[s.a[0]+s.dx*t,s.a[1]+s.dy*t+(demoMode==='off'?80:0)];
    if(demoMoving){
      demoMatch=nav.update(lost||disconnected?null:{point:demoPoint,heading:s.heading,speed,t:demoTime});
      const sample={t:demoTime,boot:'demo',valid:!disconnected,kw,speed};
      const sum=demoPrev&&C.integrate(demoPrev,sample); if(sum) Object.keys(sum).forEach(k=>{energy[k]+=sum[k];});
      demoPrev=sample;
      if(record.length<3600 && (!record.length||demoTime-record[record.length-1].t>=1000)) record.push({t:Math.round(demoTime),speed:disconnected?null:speed,power:disconnected?null:kw,x:lost||disconnected?null:demoPoint[0],y:lost||disconnected?null:demoPoint[1]});
    }
    if(nav.state==='ARRIVED') demoMoving=false;
    live={speed:disconnected?null:speed,gear:disconnected?null:demoMoving?'D':'P',age:0};liveAt=now;
    battery=disconnected?null:{soc_pct:76-Math.min(3,m/500),bms_signed_power_kw:kw,voltage_v:352.7,bms_current_a:kw*1000/352.7,temp_min_c:26,temp_max_c:29};battAt=now;
    cells={mv:Array.from({length:48},(_,i)=>i===4?null:3307+(i*13)%12),fresh:47};cellsAt=now;
  }
  function draw(points,plotCells){
    const el=$('chart'),ctx=el.getContext('2d');if(!ctx) return;
    const w=el.width,h=el.height,style=getComputedStyle(document.documentElement), accent=style.getPropertyValue('--accent'), muted=style.getPropertyValue('--muted'), warn=style.getPropertyValue('--warn');
    ctx.clearRect(0,0,w,h);
    if(plotCells){const valid=points.filter(Number.isFinite);if(!valid.length) return;const min=Math.min.apply(null,valid),max=Math.max.apply(null,valid),step=(w-32)/points.length;
      points.forEach((p,i)=>{if(!Number.isFinite(p))return;const v=(h-36)*(0.12+0.86*(p-min)/Math.max(1,max-min));ctx.fillStyle=p===max?warn:p===min?muted:accent;ctx.fillRect(16+i*step,h-14-v,Math.max(1,step-2),v);});return;}
    const xy=p=>[30+p[0]*(w-60)/520,h-35-p[1]*(h-70)/240];
    const line=(ps,color,width)=>{ctx.beginPath();ps.forEach((p,i)=>{const q=xy(p);if(i)ctx.lineTo(q[0],q[1]);else ctx.moveTo(q[0],q[1]);});ctx.lineWidth=width;ctx.strokeStyle=color;ctx.stroke();};
    line(points,muted,6);
    if(demoMatch){const seg=demoRoute.segments[demoMatch.index], t=1-demoMatch.turnIn/seg.len;line(points.slice(0,seg.step+1).concat([[seg.a[0]+seg.dx*t,seg.a[1]+seg.dy*t]]),accent,7);}
    const p=xy(demoPoint);ctx.beginPath();ctx.arc(p[0],p[1],10,0,Math.PI*2);ctx.fillStyle=demoMode==='normal'?accent:warn;ctx.fill();
  }
  function canStatus(q){
    if(q==='OFFLINE') return '未收到实时接口响应';
    if(q==='LIVE'||q==='STALE') return (q==='STALE'?'车速数据延迟':'只读 CAN 数据')+(live.source?' · CAN '+live.source:'');
    return ({missing:'尚未收到 0x257 车速帧',invalid:'收到 0x257，但帧格式或数值无效',expired:'0x257 车速样本已过期',unavailable:'CAN 暂不可用'})[live.state]||'当前无可用车速';
  }
  function abilities(){
    const context=name=>{try{return !!document.createElement('canvas').getContext(name);}catch(_){return false;}};
    const storage=name=>{try{const s=window[name];s.setItem('p4-cap-check','1');s.removeItem('p4-cap-check');return true;}catch(_){return false;}};
    const apis={};['fetch','XMLHttpRequest','AbortController','WebSocket','EventSource','Audio','AudioContext','PointerEvent','TouchEvent','requestAnimationFrame'].forEach(x=>{apis[x]=typeof window[x]==='function';});
    return {ua:navigator.userAgent,viewport:[innerWidth,innerHeight],dpr:devicePixelRatio,secure:window.isSecureContext,apis,
      es2017:typeof Object.entries==='function',canvas2d:context('2d'),webgl:context('webgl'),webgl2:context('webgl2'),
      svg:typeof SVGElement==='function',indexedDB:'indexedDB' in window,localStorage:storage('localStorage'),sessionStorage:storage('sessionStorage'),
      speech:'speechSynthesis' in window,zhVoices:window.speechSynthesis?window.speechSynthesis.getVoices().filter(v=>/^zh/i.test(v.lang)).map(v=>v.name):[],
      grid:CSS.supports('display','grid'),flex:CSS.supports('display','flex'),pageVisibility:'hidden' in document,amap:window.CockpitAmapPanel.status(),liveRttMs:rtt===null?null:Math.round(rtt),
      canSpeed:!demo&&live?{state:live.state,source:live.source,countsByBus_valid_invalid:live.frames,snapshotAgeMs:Math.round(performance.now()-liveAt)}:null};
  }
  function select(label,values,current,cb){const l=document.createElement('label'),s=document.createElement('select');l.textContent=label+' ';values.forEach(v=>{const o=document.createElement('option');o.value=v;o.textContent=v;s.appendChild(o);});s.value=current;s.onchange=()=>{if(parked(performance.now()))cb(s.value);};l.appendChild(s);$('actions').appendChild(l);return s;}
  function save(){try{localStorage.setItem('p4cockpit',JSON.stringify({theme,units}));}catch(_){}applyTheme();}
  function renderView(lock){
    const key=path+(lock?'!':'');if(key===shown) return;shown=key;
    if(mapPanel){mapPanel.dispose();mapPanel=null;}
    if(settingsPanel){settingsPanel.dispose();settingsPanel=null;}
    settingsControls=[];
    $('detail').hidden=path==='drive';document.querySelector('main').classList.toggle('solo',path==='drive');
    document.querySelectorAll('nav a').forEach(a=>{if(a.getAttribute('href')==='#/'+path)a.setAttribute('aria-current','page');else a.removeAttribute('aria-current');});
    set('title',titles[path]);set('message','');$('actions').textContent='';$('report').hidden=true;$('chart').hidden=true;
    if(lock){set('message','仅在有效 P 挡且车速为零时开放。信号缺失时保持锁定。');return;}
    if(path==='settings'){
      settingsControls=[select('主题',['auto','dark','light'],theme,v=>{theme=v;save();}),
        select('单位',['km/h','mph'],units,v=>{units=v;save();})];
      if(!demo)settingsPanel=window.CockpitAmapPanel.mountSettings($('actions'),
        ()=>!document.hidden && path==='settings');
    }
    if(path==='browser-test'||path==='diagnostics'){
      $('report').hidden=false;const check=()=>set('report',JSON.stringify(abilities(),null,2));check();button('重新检测',check);button('导出 JSON',()=>download('cockpit-browser.json',JSON.stringify(abilities(),null,2),'application/json'));
    }
    if(path==='navigation'||path==='map'){
      if(!demo){
        mapPanel=window.CockpitAmapPanel.mount($('actions'),text=>set('message',text),
          ()=>!document.hidden && (path==='map'||path==='navigation'));
        return;
      }
      $('chart').hidden=false;
      button('播放 / 暂停',()=>{demoMoving=!demoMoving;demoPrev=null;});button('复位',()=>{demoMoving=false;demoReset();});
      button('1× / 2×',()=>{pace=pace===1?2:1;});button('快进 5 秒',()=>{demoTime+=5000;demoPrev=null;nav.reset();});
      button('GPS 丢失',()=>{demoMode=demoMode==='gps'?'normal':'gps';});button('CAN 断开',()=>{demoMode=demoMode==='can'?'normal':'can';});
      button('模拟偏航',()=>{demoMode=demoMode==='off'?'normal':'off';});
      button('模拟重规划',()=>{if(nav.requestReroute(demoTime))demoMode='normal';});
    }
    if(path==='battery') $('chart').hidden=false;
    if(path==='trips'&&demo){
      button('导出合成 JSON',()=>download('cockpit-demo.json',JSON.stringify(record),'application/json'));
      button('导出合成 CSV',()=>download('cockpit-demo.csv','t_ms,speed_kmh,power_kw,x_m,y_m\n'+record.map(r=>[r.t,r.speed,r.power,r.x,r.y].join(',')).join('\n'),'text/csv'));
    }
  }
  let renderedAt=-Infinity;
  function frame(now){
    requestAnimationFrame(frame);if(document.hidden||now-renderedAt<100)return;renderedAt=now;
    if(demo) sampleDemo(now);
    const q=C.quality(live,now-liveAt);document.documentElement.dataset.quality=demo?'DEMO':q;
    set('status',demo?'DEMO':q);set('signal',demo?(demoMode==='can'?'模拟 CAN 断开':'合成信号，不代表车辆'):canStatus(q));
    const speed=q==='LIVE'||q==='STALE'?live.speed:null;
    const speedText=fmt(speed===null?null:speed*(units==='mph'?0.621371:1),0);
    set('speed',speedText);set('units',units);
    set('gear',live&&now-liveAt<=500&&live.gear?live.gear:'—');
    const b=battery&&now-battAt<3500?battery:{};
    set('soc',fmt(b.soc_pct,1,' %'));set('power',fmt(b.bms_signed_power_kw,1,' kW'));
    // A map form belongs to the route, not to one transient parking snapshot.
    // The panel keeps its DOM but gates editing and tears down the external frame.
    const lock=parkedOnly.includes(path)&&!parked(performance.now());
    renderView(lock);if(lock)return;
    if(mapPanel)mapPanel.updateHud(speedText,units);
    if(settingsControls.length){
      const clock=performance.now();
      settingsControls.forEach(control=>{control.disabled=!parked(clock);});
      if(settingsPanel)settingsPanel.refresh(false);
      else set('message',parked(clock)?'演示模式使用本地设置，不配置高德密钥。':'仅在有效 P 挡且车速为零时可编辑。');
    }
    if(demo&&(path==='navigation'||path==='map')){
      const rem=demoMatch?demoRoute.length-demoMatch.progress:null;
      set('message',nav.state+' · 合成路线 · 剩余 '+fmt(rem,0,' m')+(nav.state==='NAVIGATING'&&demoMatch?' · '+(['前方左转','前方右转','前方左转','接近终点'][demoMatch.step])+' '+fmt(demoMatch.turnIn,0,' m'):'')+((demoMode==='gps'||demoMode==='can')?' · 最后位置，已过期':''));
      draw(syntheticPoints,false);
    }
    if(path==='battery'){
      const mv=cells&&now-cellsAt<3200?cells.mv:[], valid=mv.filter(Number.isFinite);
      set('message','电压 '+fmt(b.voltage_v,2,' V')+' · BMS 电流 '+fmt(b.bms_current_a,1,' A')+' · 温度 '+fmt(b.temp_min_c,1)+' / '+fmt(b.temp_max_c,1,' °C')+' · SOH — · 有效砖组 '+valid.length+'/'+mv.length+(valid.length?' · 压差 '+(Math.max.apply(null,valid)-Math.min.apply(null,valid))+' mV':''));draw(mv,true);
    }
    if(path==='energy')set('message',demo?'估算（速度积分） '+fmt(energy.km,2,' km')+' · 消耗 '+fmt(energy.used,3,' kWh')+' · 回收 '+fmt(energy.regen,3,' kWh')+' · 净值 '+fmt(energy.used-energy.regen,3,' kWh'):'UNSUPPORTED：未验证实车电池功率方向，禁用能量积分。');
    if(path==='trips')set('message',demo?'当前会话 · '+record.length+'/3600 条合成样本；缺口为 null，未写入持久存储。':'UNSUPPORTED：本构建未开启实车行程记录和轨迹存储。');
  }
  requestAnimationFrame(frame);
})();
