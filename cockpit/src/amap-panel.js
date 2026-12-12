/* Trusted UI. The third-party SDK runs only in the separate sandbox. */
window.CockpitAmapPanel = (function () {
  'use strict';
  const channel='cockpit-amap-v1';
  let state='not_loaded', credentials=null;
  const validCredential=v=>/^[A-Za-z0-9]{8,64}$/.test(v);
  const loadStageNames={'sdk-download':'正在下载高德 SDK','sdk-loaded':'SDK 脚本已加载',
    'map-create':'正在创建地图','driving-load':'地图已创建，正在加载 Driving 插件',
    'driving-callback':'Driving 插件已响应，正在初始化','ready':'Driving 插件已就绪'};
  const resourceKinds={script:'脚本',img:'图片',link:'样式'};
  const policyKinds={image:'图片',connect:'网络请求',script:'脚本',style:'样式',font:'字体',worker:'Worker',other:'其他'};
  const messages={
    sdk_timeout:'SDK 或 Driving 插件加载超时。请检查热点、DNS 和 HTTPS。',
    sdk_network:'SDK 下载失败。浏览器无法区分 DNS、白名单、HTTPS 或网络断开。',
    sdk_unavailable:'未获得高德 SDK。请核对 Web Key、域名限制和安全密钥。',
    map_unavailable:'地图无法初始化。请检查 WebGL 与 SDK 兼容性。',
    map_error:'高德地图报告错误；地图瓦片可能不可用。',
    driving_unavailable:'高德驾车路线插件不可用。',
    route_timeout:'驾车路线查询超时。结束本次地图会话后可手动重试。',
    no_data:'找不到路线。请核对城市及起终点。',
    route_error:'高德路线请求失败。请核对地点、授权和配额。'
  };
  function addInput(group,name,type,limit){
    const label=document.createElement('label'),input=document.createElement('input');
    label.textContent=name;input.type=type;input.maxLength=limit;input.autocomplete='off';input.spellcheck=false;
    label.appendChild(input);group.appendChild(label);return input;
  }
  function addButton(group,name,fn){
    const b=document.createElement('button');b.type='button';b.textContent=name;b.addEventListener('click',fn);group.appendChild(b);return b;
  }
  function mountSettings(root,canUse){
    const block=document.createElement('section');block.className='amap-panel';root.appendChild(block);
    const heading=document.createElement('h2');heading.textContent='高德地图凭据';block.appendChild(heading);
    const output=document.createElement('p');output.setAttribute('role','status');block.appendChild(output);
    const fields=document.createElement('div');fields.className='amap-fields';block.appendChild(fields);
    const key=addInput(fields,'高德 Web JS Key','password',64);
    const secret=addInput(fields,'securityJsCode（个人测试）','password',64);
    let note='', lastMoving=false;
    function clearFields(){key.value='';secret.value='';}
    const save=addButton(fields,'本次会话保存',()=>{
      if(!canUse())return;
      const k=key.value.trim(), s=secret.value.trim();
      if(!validCredential(k)||!validCredential(s))note='请输入有效的高德 Web JS Key 和 securityJsCode。';
      else {credentials={key:k,security:s};clearFields();note='已保存到本次会话。请从此处进入导航，不要刷新页面。';}
      refresh(lastMoving);
    });
    const clear=addButton(fields,'清除本次凭据',()=>{
      if(!canUse())return;
      credentials=null;clearFields();note='已清除本次凭据。';refresh(lastMoving);
    });
    const link=document.createElement('a');link.href='#/navigation';link.textContent='前往导航';fields.appendChild(link);
    function refresh(moving){
      const allowed=canUse();
      if(moving&&!lastMoving)clearFields();lastMoving=moving;
      key.readOnly=secret.readOnly=!allowed;save.disabled=!allowed;clear.disabled=!allowed;
      const text=!allowed?'仅在有效 P 挡且车速为零时可修改；停车信号不可信时保持锁定。':
        note||(credentials?'本次会话已配置；凭据不会显示。':'仅限本次页面会话。刷新、关闭页面或重新输入网址后需再配置。保存时不连接高德。');
      if(output.textContent!==text)output.textContent=text;
    }
    refresh(false);
    return {refresh,dispose:()=>{clearFields();block.remove();}};
  }
  function mount(root,status,isActive){
    let disposed=false;
    const block=document.createElement('div');block.className='amap-panel';root.appendChild(block);
    const configs=document.createElement('div');configs.className='amap-fields';block.appendChild(configs);
    const mapSlot=document.createElement('div');mapSlot.className='amap-map-slot';mapSlot.hidden=true;block.appendChild(mapSlot);
    const mapBar=document.createElement('div');mapBar.className='amap-map-bar';mapSlot.appendChild(mapBar);
    const speedHud=document.createElement('output');speedHud.className='amap-speed-hud';mapBar.appendChild(speedHud);
    const gpsHud=document.createElement('span');gpsHud.className='amap-gps-hud';mapBar.appendChild(gpsHud);
    const routeHud=document.createElement('p');routeHud.className='amap-route-hud';routeHud.hidden=true;mapSlot.appendChild(routeHud);
    const renderNote=document.createElement('p');renderNote.className='amap-render-note';renderNote.setAttribute('role','status');mapSlot.appendChild(renderNote);
    const locations=document.createElement('div');locations.className='amap-fields';block.appendChild(locations);
    const settings=document.createElement('a');settings.href='#/settings';settings.textContent='到座舱设置配置高德';configs.appendChild(settings);
    let configRequest=null;
    async function readSaved(){
      status('正在读取设备保存的高德凭据…');
      const ctl=typeof AbortController==='function'?new AbortController():null;
      const timer=ctl?setTimeout(()=>ctl.abort(),3000):null;
      configRequest=ctl;
      try{
        const body=new URLSearchParams({action:'read'});
        const response=await fetch('/api/v1/cockpit/amap-config',{method:'POST',cache:'no-store',credentials:'same-origin',
          headers:{'X-Cockpit-Config':'1'},body,signal:ctl?ctl.signal:undefined});
        if(disposed||!isActive())return;
        if(response.status===404){status('设备尚未保存高德凭据，请到管理后台「设置 → 导航设置」保存。');return;}
        if(response.status===403){status('请通过设备自身的 Wi-Fi AP 和管理地址访问，以读取已保存凭据。');return;}
        if(!response.ok){status('设备存储读取失败，请在管理后台重新保存高德凭据。');return;}
        const data=await response.json();
        if(disposed||!isActive())return;
        if(!data.ok||typeof data.key!=='string'||typeof data.security!=='string'||!validCredential(data.key)||!validCredential(data.security))throw Error('config');
        credentials={key:data.key,security:data.security};
        status('已读取设备保存的凭据。点「加载高德地图」开始。');
      }catch(_){if(!disposed&&isActive())status('读取设备凭据失败，请检查连接后重新打开导航页。');}
      finally{clearTimeout(timer);configRequest=null;if(!disposed)syncButtons();}
    }
    const city=addInput(locations,'城市','text',80);
    let autoCity=true;
    const cityHint='留空则定位后自动填写';
    city.placeholder=cityHint;
    city.oninput=()=>{
      autoCity=!city.value.trim();city.title='';city.placeholder=cityHint;
      tell({type:'city-auto',enabled:autoCity});
    };
    const start=addInput(locations,'手动起点','text',80);
    start.placeholder='留空则使用有效车辆定位';
    const end=addInput(locations,'目的地','text',80);
    const gpsRow=document.createElement('div');gpsRow.className='amap-fields';block.insertBefore(gpsRow,mapSlot);
    const gpsLabel=document.createElement('label');gpsLabel.textContent='CAN 坐标系（测试假设）';gpsRow.appendChild(gpsLabel);
    const crs=document.createElement('select');gpsLabel.appendChild(crs);
    for(const pair of [['WGS84','WGS‑84（默认）'],['GCJ02','GCJ‑02']]){
      const option=document.createElement('option');option.value=pair[0];option.textContent=pair[1];crs.appendChild(option);
    }
    try{if(localStorage.getItem('p4CockpitGpsCrs')==='GCJ02')crs.value='GCJ02';}catch(_){}
    const gpsNote=document.createElement('p');gpsNote.className='amap-gps-note';block.insertBefore(gpsNote,mapSlot);
    const gpsText=text=>{if(gpsNote.textContent!==text)gpsNote.textContent=text;};
    let gpsKey='',gpsUsable=false;
    gpsHud.textContent='等待定位';
    gpsText('车辆定位：地图加载后开始读取。');
    crs.onchange=()=>{
      try{localStorage.setItem('p4CockpitGpsCrs',crs.value);}catch(_){}
      gpsKey='';gpsUsable=false;
      if(autoCity){city.value='';city.title='';city.placeholder=cityHint;}
      tell({type:'gps-reset'});gpsText('车辆定位：坐标系已切换，等待新数据。');
    };
    const directions=document.createElement('details');directions.className='amap-directions';directions.hidden=true;block.appendChild(directions);
    const stepsTitle=document.createElement('summary');directions.appendChild(stepsTitle);
    const voiceNote=document.createElement('p');voiceNote.setAttribute('role','status');directions.appendChild(voiceNote);
    const stepList=document.createElement('ol');directions.appendChild(stepList);
    let speaking=null;
    function stopVoice(){
      if(!speaking)return;
      speaking=null;window.speechSynthesis.cancel();
    }
    function say(text){
      if(!isActive())return;
      const tts=window.speechSynthesis;
      if(!tts||typeof window.SpeechSynthesisUtterance!=='function'){
        voiceNote.textContent='此浏览器不支持语音，仍可阅读转向文字。';return;
      }
      const voice=tts.getVoices().find(v=>v.localService===true&&/^zh(?:[-_]|$)/i.test(v.lang));
      if(!voice){voiceNote.textContent='未检测到本机中文语音，请使用文字步骤。';return;}
      stopVoice();
      const utterance=new SpeechSynthesisUtterance(text);
      speaking=utterance;utterance.voice=voice;utterance.lang=voice.lang;
      utterance.onstart=()=>{if(speaking===utterance)voiceNote.textContent='正在试听本条步骤。';};
      utterance.onend=()=>{if(speaking===utterance){speaking=null;voiceNote.textContent='试听已结束。';}};
      utterance.onerror=()=>{if(speaking===utterance){speaking=null;voiceNote.textContent='语音未能播放，请使用文字步骤。';}};
      try{tts.speak(utterance);}catch(_){utterance.onerror();}
    }
    function showSteps(raw){
      stopVoice();stepList.textContent='';directions.open=false;
      const rows=Array.isArray(raw)?raw.slice(0,80).filter(x=>x&&typeof x.text==='string'&&x.text.trim()&&x.text.length<=160):[];
      directions.hidden=!rows.length;
      stepsTitle.textContent='路线步骤（'+rows.length+' 条，可逐条试听）';
      voiceNote.textContent='按需试听；本版本不会根据车辆位置自动播报。';
      for(const item of rows){
        const li=document.createElement('li'),text=document.createElement('span');
        text.textContent=item.text;li.appendChild(text);stepList.appendChild(li);
        addButton(li,'试听',()=>say(item.text));
      }
    }
    let frame=null, pending=null, bootTimer=null, ready=false, requested=false, policyNote='', mapLayer='default',canSwitch=false;
    let fullView=false,follow=false;
    const blockedHosts=new Map(),failedResources=new Set();
    let loadStage='';
    const resourceNote=()=>failedResources.size?' · 资源加载失败：'+Array.from(failedResources).join('、'):'';
    const plan=addButton(locations,'规划驾车路线',()=>{
      if(!isActive()||!ready||requested) return;
      const address=[city,start,end].map(input=>input.value.trim());
      if(!address[0]){status('城市尚未识别，请等待定位或手动填写城市。');return;}
      if(!address[2]||address.some(v=>v.length>80)){status('请填写有效的目的地。');return;}
      if(!address[1]&&!gpsUsable){status('当前没有有效车辆定位，请等待定位或填写手动起点。');return;}
      requested=true;syncButtons();status('高德路线规划中…');
      tell({type:'search',city:address[0],start:address[1],end:address[2]});
    });
    plan.disabled=true;
    const load=addButton(configs,'加载高德地图',()=>{
      if(!isActive()||frame||!credentials)return;
      pending=credentials;
      frame=document.createElement('iframe');frame.title='隔离的高德地图';frame.className='amap-frame';
      frame.setAttribute('sandbox','allow-scripts');frame.src='/cockpit/amap-frame';mapSlot.appendChild(frame);
      renderNote.textContent='底图渲染：等待高德地图初始化…';mapSlot.hidden=false;
      syncButtons();state='loading';status('正在加载高德 SDK…');
      bootTimer=setTimeout(()=>{stop(false);state='failed';status('隔离地图页面未就绪，请确认固件版本和连接。');},7000);
    });
    const closeBtn=addButton(configs,'关闭地图',()=>{stop(false);status('已关闭地图。当前页面会话的凭据仍可复用。');});closeBtn.disabled=true;
    const showMap=addButton(configs,'查看地图',()=>{if(frame)mapSlot.scrollIntoView({block:'start'});});
    const layerButton=addButton(configs,'切换栅格底图',()=>{
      if(!ready||!isActive())return;
      tell({type:'map-layer',layer:mapLayer==='raster'?'default':'raster'});
      mapSlot.scrollIntoView({block:'start'});
    });
    const fullButton=addButton(configs,'全屏导航',()=>setFull(true));
    const followButton=addButton(mapBar,'跟随车辆',()=>{
      if(!ready||!isActive())return;
      follow=!follow;tell({type:'map-follow',enabled:follow});syncButtons();
    });
    const exitButton=addButton(mapBar,'退出全屏',()=>setFull(false,true));
    function setFull(enabled,restoreFocus){
      if(enabled&&!frame)return;
      fullView=enabled;mapSlot.classList.toggle('amap-fullscreen',enabled);
      document.documentElement.classList.toggle('amap-modal-open',enabled);
      syncButtons();
      if(enabled)exitButton.focus();else if(restoreFocus)fullButton.focus();
    }
    function onKey(e){if(fullView&&e.key==='Escape'){e.preventDefault();setFull(false,true);}}
    document.addEventListener('keydown',onKey);
    function syncButtons(){
      plan.disabled=!ready||requested;
      load.disabled=!!frame||!credentials;
      closeBtn.disabled=!frame;showMap.hidden=!frame;layerButton.hidden=!ready||!canSwitch;
      fullButton.hidden=!frame;exitButton.hidden=!fullView;
      followButton.disabled=!ready;followButton.textContent=follow?'取消跟随':'跟随车辆';
      followButton.setAttribute('aria-pressed',String(follow));
      layerButton.textContent=mapLayer==='raster'?'切换矢量底图':'切换栅格底图';
    }
    function tell(data){if(frame)frame.contentWindow.postMessage(Object.assign({channel},data),'*');}
    function stop(destroy){
      clearTimeout(bootTimer);pending=null;ready=false;requested=false;policyNote='';blockedHosts.clear();failedResources.clear();loadStage='';state='not_loaded';mapLayer='default';canSwitch=false;
      showSteps(null);gpsKey='';gpsUsable=false;gpsText('车辆定位：地图加载后开始读取。');
      gpsHud.textContent='等待定位';routeHud.hidden=true;routeHud.textContent='';follow=false;setFull(false);
      if(autoCity){city.value='';city.title='';city.placeholder=cityHint;}
      if(frame){frame.remove();frame=null;}
      mapSlot.hidden=true;syncButtons();
      if(destroy){disposed=true;if(configRequest)configRequest.abort();window.removeEventListener('message',onMessage);document.removeEventListener('keydown',onKey);block.remove();}
    }
    function onMessage(e){
      const d=e.data;
      if(!frame||e.source!==frame.contentWindow||e.origin!=='null'||!d||d.channel!==channel)return;
      if(document.hidden)return;
      if(d.type==='boot'&&pending){clearTimeout(bootTimer);tell(Object.assign({type:'init'},pending));pending=null;return;}
      if(d.type==='load-stage'&&Object.prototype.hasOwnProperty.call(loadStageNames,d.stage)){
        loadStage=d.stage;if(d.stage!=='ready')status(loadStageNames[d.stage]+'…'+policyNote+resourceNote());return;
      }
      if(d.type==='load-resource-error'&&typeof d.host==='string'&&d.host.length<120&&
          /^[a-z0-9.-]+\.(amap|autonavi)\.com$/.test(d.host)&&Object.prototype.hasOwnProperty.call(resourceKinds,d.kind)){
        if(failedResources.size<4)failedResources.add(d.host+'（'+resourceKinds[d.kind]+'）');
        if(!ready&&state==='loading')status((loadStageNames[loadStage]||'正在加载高德')+'…'+policyNote+resourceNote());
        return;
      }
      if(d.type==='policy'&&typeof d.host==='string'&&d.host.length<120&&/^[a-z0-9.-]+\.(amap|autonavi)\.com$/.test(d.host)){
        const kind=Object.prototype.hasOwnProperty.call(policyKinds,d.kind)?policyKinds[d.kind]:'未知类型';
        let kinds=blockedHosts.get(d.host);
        if(!kinds){if(blockedHosts.size>=4)return;kinds=new Set();blockedHosts.set(d.host,kinds);}
        kinds.add(kind);
        policyNote=' · 资源未授权：'+Array.from(blockedHosts,([host,types])=>host+'（'+Array.from(types).join('/')+'）').join('、');
        status('地图资源受到网页隔离策略限制'+policyNote);return;
      }
      if(d.type==='ready'){
        state='ready';ready=true;canSwitch=d.canSwitch===true;mapLayer=d.layer==='raster'?'raster':'default';
        tell({type:'city-auto',enabled:autoCity});
        syncButtons();status('高德已加载。有效定位会填入当前城市；输入目的地，起点留空时使用车辆位置。'+policyNote);return;
      }
      if(d.type==='gps-city'){
        if(autoCity&&gpsUsable&&typeof d.name==='string'&&d.name.length<=48){
          if(d.name.trim()){city.value=d.name.trim();city.title='根据有效车辆定位与高德查询填写';}
          else if(!city.value)city.placeholder='未识别城市，请手填';
        }
        return;
      }
      if(d.type==='gps-state'){
        gpsUsable=d.state==='fix';gpsHud.textContent=gpsUsable?'车辆位置 · 测试':'定位不可用';
        if(!gpsUsable&&autoCity){city.value='';city.title='';city.placeholder=cityHint;}
        const labels={fix:'已定位，留空起点即使用车辆位置',stale:'无有效或新鲜定位，使用手动起点',
          converting:'正在转换坐标',failed:'坐标转换或标记失败，使用手动起点'};
        if(Object.prototype.hasOwnProperty.call(labels,d.state))gpsText('车辆定位：'+labels[d.state]+'（'+crs.value+' 假设）');
        return;
      }
      if(d.type==='gps-start-unavailable'&&requested){requested=false;syncButtons();status('车辆定位已过期，请等待新定位或填写手动起点。');return;}
      if(d.type==='map-layer-error'){renderNote.textContent='高德底图切换不可用，原路线查询结果保留。';return;}
      if(d.type==='map-render'){
        mapLayer=d.layer==='raster'?'raster':'default';syncButtons();
        const dim=n=>Number.isInteger(n)&&n>=0&&n<=10000?n:'—';
        const observed=Array.isArray(d.tileHosts)?d.tileHosts.filter(h=>typeof h==='string'&&/^(o4\.amap\.com|webrd0[1-4]\.is\.autonavi\.com)$/.test(h)).slice(0,5):[];
        renderNote.textContent='底图渲染：'+(mapLayer==='raster'?'栅格':'默认')+' · '+(d.complete===true?'高德已发送完成事件':'尚未收到高德完成事件')+
          ' · '+dim(d.width)+'×'+dim(d.height)+' · Canvas '+dim(d.canvases)+
          ' · 瓦片主机 '+(observed.join('、')||'未观察到')+(d.runtimeBlock==='blob-worker'?' · 地图 Worker 被策略拦截':'');
        return;
      }
      if(d.type==='error'||d.type==='route-error'){
        requested=false;const fatal=d.type==='error'&&d.code!=='map_error';
        if(fatal){ready=false;state='failed';}
        syncButtons();
        const info=typeof d.info==='string'&&/^[A-Z0-9_]{1,48}$/.test(d.info)?'（'+d.info+'）':'';
        const timedOut=d.code==='sdk_timeout';
        const knownStage=typeof d.stage==='string'&&Object.prototype.hasOwnProperty.call(loadStageNames,d.stage)?d.stage:loadStage;
        const text=timedOut?'加载超时 · 停在：'+(loadStageNames[knownStage]||'未知阶段')+'。':
          Object.prototype.hasOwnProperty.call(messages,d.code)?messages[d.code]:'高德服务暂不可用。';
        status(text+info+policyNote+resourceNote());return;
      }
      if(d.type==='route'&&requested){
        requested=false;syncButtons();showSteps(d.steps);
        const readable=(n,div,suffix,digits)=>Number.isFinite(n)&&n>=0?(n/div).toFixed(digits)+suffix:'—';
        const routeSummary='高德路线预览 · '+readable(d.distance,1000,' km',1)+' · 预计 '+readable(d.seconds,60,' 分钟',0);
        routeHud.textContent=routeSummary;routeHud.hidden=false;
        status(routeSummary+' · 费用 '+readable(d.tolls,1,' 元',0)+(d.fromVehicle===true?' · 起点来自车辆':' · 手动起点')+
          (typeof d.resolvedDestination==='string'&&d.resolvedDestination.length<=80&&d.resolvedDestination?' · 目的地 '+d.resolvedDestination:'')+policyNote);
      }
    }
    window.addEventListener('message',onMessage);
    syncButtons();
    if(credentials)status('本次会话已配置。点「加载高德地图」开始；新规划会向高德发送城市与起终点。');
    else readSaved();
    function updateGps(p,latency,canSpeed){
      if(!isActive()||!frame||!ready)return;
      const hint=crs.value;
      const age=Number.isFinite(p.age_ms)?Math.ceil(p.age_ms+latency):Infinity;
      if(!window.CockpitCore.gpsValid({valid:p.valid,lat:p.lat,lon:p.lon,crs:hint,age_ms:age})||
          typeof p.boot_id!=='string'||!/^[0-9a-f]{8}$/.test(p.boot_id)||!Number.isInteger(p.seq)||p.seq<0||p.seq>0xffffffff){
        gpsKey='';gpsUsable=false;tell({type:'gps-stale'});return;
      }
      const key=p.boot_id+':'+p.seq+':'+hint;
      if(key===gpsKey)return;
      gpsKey=key;
      tell({type:'gps',crs:hint,lat:p.lat,lon:p.lon,age,boot:p.boot_id,
        heading:p.heading_deg,speed:Number.isFinite(canSpeed)?canSpeed:p.speed_kmh});
    }
    function updateHud(value,unit){
      if(!frame)return;
      const text=value+' '+unit;
      if(speedHud.textContent!==text)speedHud.textContent=text;
    }
    return {needsGps:()=>!!frame&&ready,updateGps,updateHud,dispose:()=>stop(true)};
  }
  return {mount,mountSettings,status:()=>state};
})();
