'use strict';
// Run after build_cockpit.py; set PLAYWRIGHT_MODULE if Playwright is installed outside this repo.
const {chromium}=require(process.env.PLAYWRIGHT_MODULE||'playwright');
const fs=require('fs'),http=require('http'),path=require('path'),assert=require('assert');
const head=fs.readFileSync(path.join(__dirname,'../../cockpit_html.h'),'utf8');
const csp=head.match(/COCKPIT_CSP\[\] = "([^"]+)"/)[1];
const resource=(name)=>Buffer.from((head.match(new RegExp(name+'_HTML_GZ\\[\\] PROGMEM = \\{([^}]+)\\}'))[1].match(/0x[0-9a-f]{2}/g)||[]).map(x=>parseInt(x,16)));
const payload=resource('COCKPIT'),framePayload=resource('COCKPIT_AMAP');
const frameCsp=head.match(/COCKPIT_AMAP_CSP\[\] = "([^"]+)"/)[1];
const images=process.env.COCKPIT_SCREENSHOTS||'/tmp/p4-cockpit-screenshots';fs.mkdirSync(images,{recursive:true});
let start=0,seq=0,mode='parked',cellHits=0,savedAmap=null,failNextWrite=false,gpsFix=false,gpsSeq=0;
const dashboardZh=fs.readFileSync(path.join(__dirname,'../../zh-CN/dashboard_source.zh-CN.html'));
const dashboardEn=fs.readFileSync(path.join(__dirname,'../../dashboard_source.html'));
const mock=http.createServer((req,res)=>{
  if(req.url==='/?ui=zh'||req.url==='/?ui=en'){res.writeHead(200,{'Content-Type':'text/html; charset=utf-8'});return res.end(req.url.endsWith('zh')?dashboardZh:dashboardEn);}
  if(req.url==='/cockpit/amap-frame'){res.writeHead(200,{'Content-Type':'text/html; charset=utf-8','Content-Encoding':'gzip','Cross-Origin-Resource-Policy':'same-origin','Content-Security-Policy':frameCsp});return res.end(framePayload);}
  if(req.url.startsWith('/cockpit')){res.writeHead(200,{'Content-Type':'text/html; charset=utf-8','Content-Encoding':'gzip','Content-Security-Policy':csp});return res.end(payload);}
  if(req.url.startsWith('/api/profile/status')){res.writeHead(200,{'Content-Type':'application/json'});return res.end(JSON.stringify({setupMode:false,profile:3,topology:2,turn:1}));}
  if(req.url==='/api/v1/cockpit/amap-config'){
    res.setHeader('Content-Type','application/json');
    if(req.method!=='POST'||req.headers['x-cockpit-config']!=='1'||req.headers.origin!=='http://'+req.headers.host){res.statusCode=403;return res.end('{}');}
    let body='';req.on('data',chunk=>{body+=chunk;});req.on('end',()=>{
      const p=new URLSearchParams(body),action=p.get('action');
      if(action==='save'){
        if(failNextWrite){failNextWrite=false;res.statusCode=503;return res.end('{"error":"nvs_write_failed"}');}
        savedAmap={key:p.get('key'),security:p.get('security')};return res.end('{"ok":true}');
      }
      if(action==='clear'){savedAmap=null;return res.end('{"ok":true}');}
      if(!savedAmap){res.statusCode=404;return res.end('{"error":"not_saved"}');}
      res.end(JSON.stringify({ok:true,...savedAmap}));
    });return;
  }
  if(!req.url.startsWith('/api/v1/cockpit/')){res.writeHead(404);return res.end();}
  res.setHeader('Content-Type','application/json');
  const gear=mode==='moving'?'D':'P',speed=gear==='D'?68:0;
  const battery={schema:1,soc_pct:72.3,voltage_v:353,bms_current_a:20,bms_signed_power_kw:7,temp_min_c:24,temp_max_c:28};
  if(req.url.endsWith('/gps')){
    return res.end(JSON.stringify(gpsFix?{schema:1,valid:true,crs:null,boot_id:'abc12345',seq:++gpsSeq,age_ms:25,lat:30,lon:114+gpsSeq*0.00004,speed_kmh:21,heading_deg:92}:{schema:1,valid:false,crs:null}));
  }
  if(req.url.endsWith('/live')&&mode==='offline'){res.statusCode=503;return res.end('{}');}
  if(req.url.endsWith('/cells'))cellHits++;
  res.end(JSON.stringify(req.url.endsWith('/cells')?{schema:1,mv:[3330,null,3334,3340],fresh:3}:req.url.endsWith('/battery')?battery:{schema:1,boot_id:'test',seq:++seq,uptime_ms:Date.now()-start,vehicle:{gear,speed_kmh:speed,parked:gear==='P'},quality:{speed_age_ms:20,speed_state:'fresh',speed_source:2,speed_frames:[[0,0],[4,0],[0,0]]}}));
});
(async()=>{
  await new Promise(resolve=>mock.listen(0,'127.0.0.1',resolve)); start=Date.now();
  const base='http://127.0.0.1:'+mock.address().port;
  const browser=await chromium.launch({args:['--no-sandbox']});
  try{
    for(const [width,height] of [[1920,1080],[1600,900],[1280,800],[1024,768],[773,601],[390,844]]){
      const page=await browser.newPage({viewport:{width,height},deviceScaleFactor:width===773?1.53:1,colorScheme:width===1920?'light':'dark'});
      const errors=[];
      page.on('pageerror',e=>errors.push(e.message));
      page.on('console',m=>{if(m.type()==='error'&&/content security/i.test(m.text()))errors.push(m.text());});
      let requests=0;page.on('request',r=>{if(!r.url().startsWith(base))errors.push(r.url());if(r.url().includes('/api/'))requests++;});
      await page.goto(base+'/cockpit/demo');await page.waitForFunction(()=>document.querySelector('#status').textContent==='DEMO');
      assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
      await page.screenshot({path:path.join(images,`demo-${width}x${height}.png`)});
      await page.getByRole('button',{name:'播放 / 暂停'}).click();await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('NAVIGATING'));
      await page.getByRole('button',{name:'GPS 丢失',exact:true}).click();await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('GPS_LOST'));
      if(width===1280)await page.screenshot({path:path.join(images,'demo-gps-lost.png')});
      await page.getByRole('button',{name:'CAN 断开',exact:true}).click();await page.waitForFunction(()=>document.querySelector('#speed').textContent==='—');
      if(width===1280)await page.screenshot({path:path.join(images,'demo-can-offline.png')});
      assert.equal(requests,0); assert.deepEqual(errors,[]);
      await page.close();
    }
    const page=await browser.newPage({viewport:{width:1280,height:800}});
    await page.goto(base+'/cockpit/drive');await page.waitForFunction(()=>document.querySelector('#speed').textContent==='0');
    assert((await page.locator('#signal').textContent()).includes('CAN 2'));
    await page.screenshot({path:path.join(images,'mock-drive.png')});
    await page.goto(base+'/cockpit/battery');await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('3/4'));
    await page.screenshot({path:path.join(images,'mock-battery.png')});
    mode='moving';await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('保持鎖定')||document.querySelector('#message').textContent.includes('保持锁定'));
    let count=cellHits;await page.waitForTimeout(1400);assert.equal(cellHits,count);
    await page.goto(base+'/cockpit/map');await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('设备尚未保存高德凭据'));
    assert.equal(await page.locator('iframe').count(),0);
    await page.screenshot({path:path.join(images,'mock-map-unavailable.png')});
    mode='offline';let sdkRequests=0, pluginRequests=0, serviceRequests=0, policyLeaks=0, localForbidden=0, failSdk=false,stallPlugin=false;
    await page.route('https://jsapi.amap.com/driving-mock.js',route=>{
      pluginRequests++;return route.fulfill({contentType:'application/javascript',body:'window.drivingMockLoaded=true;'});
    });
    await page.route('https://jsapi-service.amap.com/service-mock.js',route=>{
      serviceRequests++;return route.fulfill({contentType:'application/javascript',body:'window.serviceMockLoaded=true;'});
    });
    let vdataScripts=0;
    await page.route('https://vdata.amap.com/test.js',route=>{
      if(route.request().resourceType()!=='script'){policyLeaks++;return route.abort();}
      vdataScripts++;return route.fulfill({contentType:'application/javascript',body:'window.vdataMockLoaded=true;'});
    });
    await page.route('https://unexpected-*.amap.com/**',route=>{policyLeaks++;return route.abort();});
    const tileHosts=new Set();
    const png=Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+aNRsAAAAASUVORK5CYII=','base64');
    await page.route(/^https:\/\/webrd0[1-5]\.is\.autonavi\.com\//,route=>{
      const url=new URL(route.request().url());
      if(route.request().resourceType()!=='image'||url.hostname.startsWith('webrd05')){policyLeaks++;return route.abort();}
      tileHosts.add(url.hostname);
      return route.fulfill({contentType:'image/png',body:png});
    });
    page.on('request',req=>{if(req.url().includes('must-not-request'))localForbidden++;});
    await page.route('https://webapi.amap.com/maps?*',async route=>{
      sdkRequests++;
      assert.equal(new URL(route.request().url()).searchParams.get('key'),'TestingKey9');
      if(failSdk)return route.abort('namenotresolved');
      await route.fulfill({contentType:'application/javascript',body:`
        try { parent.document.body; window.parentBlocked=false; } catch (_) { window.parentBlocked=true; }
        fetch(${JSON.stringify(base+'/must-not-request')}).catch(()=>{window.localBlocked=true});
        const loadMock=(url,done)=>{const s=document.createElement('script');s.src=url;s.onload=done;document.head.appendChild(s);};
        window.conversions=0;window.markerUpdates=0;window.followPans=0;window.cityLookups=0;
        window.AMap={Map:function(id,opts){const root=document.getElementById(id);root.appendChild(document.createElement('canvas'));let layers=opts.layers||[{mockDefault:true}];this.getLayers=()=>layers;this.setLayers=(next)=>{layers=next;if(next[0].done)setTimeout(next[0].done,10);};this.on=(kind,cb)=>{if(kind==='complete')setTimeout(cb,40);};this.add=()=>{};this.panTo=()=>{window.followPans++;};},
          TileLayer:function(){this.on=(kind,cb)=>{if(kind==='complete')this.done=cb;};},createDefaultLayer:()=>({mockDefault:true}),
          Marker:function(){this.setPosition=p=>{window.lastMarker=p;window.markerUpdates++;};this.setAngle=()=>{};this.show=()=>{};this.hide=()=>{};},
          convertFrom:([lon,lat],type,cb)=>{if(type==='gps'){window.conversions++;cb('complete',{locations:[[lon+0.002,lat-0.003]]});}},
          Geocoder:function(){this.getAddress=(_point,cb)=>{window.cityLookups++;setTimeout(()=>cb('complete',{regeocode:{addressComponent:{city:[],province:'上海市'}}}),80);};},
          plugin:(n,cb)=>n==='AMap.PlaceSearch'||n==='AMap.Geocoder'?cb():${stallPlugin?'undefined':"loadMock('https://jsapi.amap.com/driving-mock.js',()=>loadMock('https://jsapi-service.amap.com/service-mock.js',cb))"},
          PlaceSearch:function(){this.search=(_q,cb)=>cb('complete',{poiList:{pois:[{location:[114.2,30.1],name:'测试地点一'}]}});},Driving:function(){this.search=(a,b,c)=>{
          let cb=b;
          if(c){window.vehicleOrigin=a;cb=c;}
          if(c||(a[0].keyword==='测试起点'&&a[1].keyword==='测试终点')) setTimeout(()=>cb('complete',{routes:[{distance:12300,time:1600,tolls:2,steps:[{instruction:'<b>向左转</b>',distance:200},{instruction:'到达目的地',distance:0}]}]}),850);
          else cb('no_data',{});
        }}};`});
    });
    const load=page.getByRole('button',{name:'加载高德地图'});
    await load.waitFor();assert.equal(sdkRequests,0);assert(await load.isDisabled());
    assert.equal(await page.getByLabel('高德 Web JS Key').count(),0);
    await page.getByRole('link',{name:'到座舱设置配置高德'}).click();
    const save=page.getByRole('button',{name:'本次会话保存'});
    const keyField=page.getByLabel('高德 Web JS Key');
    await keyField.fill('Testing');await keyField.focus();
    const original=await keyField.elementHandle();
    await page.waitForFunction(()=>document.querySelector('#status').textContent==='OFFLINE');
    assert(await original.evaluate(el=>!el.readOnly&&el.isConnected&&el.value==='Testing'&&document.activeElement===el));
    assert.equal(sdkRequests,0);
    await keyField.press('End');await keyField.press('K');
    assert.equal(await keyField.inputValue(),'TestingK');
    await keyField.fill('TestingKey9');
    await page.getByLabel('securityJsCode（个人测试）').fill('TestingSecret9');
    await save.click();assert.equal(await keyField.inputValue(),'');assert.equal(sdkRequests,0);
    assert(await page.evaluate(()=>![JSON.stringify(localStorage),JSON.stringify(sessionStorage)].some(s=>s.includes('Testing'))));
    await page.getByRole('link',{name:'前往导航'}).click();
    await keyField.waitFor({state:'detached'});
    await load.click();
    await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('高德已加载'));
    assert.equal(await page.locator('iframe').getAttribute('sandbox'),'allow-scripts');
    await page.waitForFunction(()=>document.querySelector('.amap-render-note').textContent.includes('高德已发送完成事件'));
    assert((await page.locator('.amap-render-note').textContent()).includes('栅格 ·'));
    assert((await page.locator('.amap-render-note').textContent()).includes('Canvas 1'));
    assert(!csp.includes("'unsafe-eval'")&&frameCsp.includes("'unsafe-eval'"));
    await page.getByRole('button',{name:'查看地图',exact:true}).click();
    assert(await page.locator('.amap-map-slot').evaluate(el=>el.getBoundingClientRect().top<innerHeight));
    const mapFrame=page.frames().find(f=>f.url().endsWith('/cockpit/amap-frame'));
    assert(await mapFrame.evaluate(()=>window.origin==='null'&&window.parentBlocked&&window.localBlocked&&window.drivingMockLoaded&&window.serviceMockLoaded&&window._AMapSecurityConfig.securityJsCode==='TestingSecret9'));
    assert.equal(localForbidden,0);
    assert(await mapFrame.evaluate(()=>new Promise(resolve=>{
      const s=document.createElement('script');s.src='https://vdata.amap.com/test.js';
      s.onload=()=>resolve(window.vdataMockLoaded===true);s.onerror=()=>resolve(false);document.head.appendChild(s);
    })));
    assert.equal(vdataScripts,1);
    assert.deepEqual(await mapFrame.evaluate(()=>Promise.all([1,2,3,4,5].map(n=>new Promise(resolve=>{
      const img=new Image();img.onload=()=>resolve(true);img.onerror=()=>resolve(false);
      img.src='https://webrd0'+n+'.is.autonavi.com/appmaptile?mock';
    })))),[true,true,true,true,false]);
    assert.equal(tileHosts.size,4);
    const tileAccess=await mapFrame.evaluate(async()=>{
      const root='https://webrd01.is.autonavi.com';
      const fetchAllowed=await fetch(root+'/no-connect').then(()=>true,()=>false);
      const scriptAllowed=await new Promise(resolve=>{
        const s=document.createElement('script');s.onload=()=>resolve(true);s.onerror=()=>resolve(false);
        s.src=root+'/no-script.js';document.head.appendChild(s);
      });
      return {fetchAllowed,scriptAllowed};
    });
    assert.deepEqual(tileAccess,{fetchAllowed:false,scriptAllowed:false});
    await mapFrame.evaluate(()=>['tile','static'].forEach(name=>{fetch('https://unexpected-'+name+'.amap.com/example?mock').catch(()=>{});}));
    await page.waitForFunction(()=>{
      const text=document.querySelector('#message').textContent;
      return ['unexpected-tile.amap.com（网络请求）','unexpected-static.amap.com（网络请求）','webrd05.is.autonavi.com（图片）'].every(label=>text.includes(label)) &&
        /webrd01\.is\.autonavi\.com（(?:网络请求\/脚本|脚本\/网络请求)）/.test(text);
    });
    assert.equal(policyLeaks,0);
    assert.equal(await mapFrame.evaluate(()=>fetch('https://vdata.amap.com/test.js').then(()=>true,()=>false)),false);
    await page.getByLabel('城市',{exact:true}).fill('测试城市');
    await page.getByLabel('手动起点').fill('测试起点');await page.getByLabel('目的地',{exact:true}).fill('测试终点');
    await page.getByRole('button',{name:'规划驾车路线'}).click();
    const frameNode=await page.locator('iframe').elementHandle();
    assert.equal(await page.locator('#status').textContent(),'OFFLINE');
    await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('12.3 km'));
    await page.screenshot({path:path.join(images,'mock-amap-route.png')});
    await page.getByRole('button',{name:'切换矢量底图'}).click();
    await page.waitForFunction(()=>document.querySelector('.amap-render-note').textContent.includes('默认 ·'));
    await page.getByRole('button',{name:'切换栅格底图'}).click();
    await page.waitForFunction(()=>document.querySelector('.amap-render-note').textContent.includes('栅格 · 高德已发送完成事件'));
    assert((await page.locator('#message').textContent()).includes('12.3 km'));
    await page.getByText('路线步骤（2 条，可逐条试听）',{exact:true}).click();
    assert((await page.locator('.amap-directions ol').textContent()).includes('向左转'));
    assert.equal(await page.locator('.amap-directions li b').count(),0);
    await page.evaluate(()=>{
      window.voiceMock=[];window.voiceAvailable=false;
      Object.defineProperty(window,'SpeechSynthesisUtterance',{value:function(text){this.text=text;},configurable:true});
      Object.defineProperty(window,'speechSynthesis',{value:{getVoices:()=>window.voiceAvailable?[{lang:'zh-CN',localService:true}]:[],
        cancel(){},speak(x){window.voiceMock.push(x.text);x.onstart();x.onend();}},configurable:true});
    });
    const listen=page.getByRole('button',{name:'试听',exact:true}).first();
    await listen.click();assert((await page.locator('.amap-directions p').textContent()).includes('未检测到本机中文语音'));
    await page.evaluate(()=>{window.voiceAvailable=true;});await listen.click();
    assert.deepEqual(await page.evaluate(()=>window.voiceMock),['向左转']);
    gpsFix=true;
    await page.waitForFunction(()=>document.querySelector('.amap-gps-note').textContent.includes('已定位，留空起点'));
    const cityInput=page.getByLabel('城市',{exact:true});
    assert.equal(await cityInput.inputValue(),'测试城市');
    assert.equal(await mapFrame.evaluate(()=>window.cityLookups),0);
    await cityInput.fill('');
    await cityInput.evaluate(el=>new Promise((resolve,reject)=>{
      const timeout=setTimeout(()=>{clearInterval(poll);reject(Error('automatic city not set'));},5000);
      const poll=setInterval(()=>{if(el.value==='上海市'){clearInterval(poll);clearTimeout(timeout);resolve();}},30);
    }));
    await cityInput.fill('手动覆盖城市');
    await page.getByLabel('手动起点').fill('');
    await page.getByRole('button',{name:'规划驾车路线'}).click();
    await page.waitForFunction(()=>document.querySelector('#message').textContent!=='高德路线规划中…');
    assert((await page.locator('#message').textContent()).includes('起点来自车辆'),await page.locator('#message').textContent());
    assert(await mapFrame.evaluate(()=>window.conversions>0&&window.vehicleOrigin[1]===29.997));
    const selector=page.getByLabel('CAN 坐标系（测试假设）');await selector.selectOption('GCJ02');
    assert.equal(await cityInput.inputValue(),'手动覆盖城市');
    assert.equal(await mapFrame.evaluate(()=>window.cityLookups),1);
    await page.waitForFunction(()=>/已定位，留空起点.*GCJ02/.test(document.querySelector('.amap-gps-note').textContent));
    const before=await mapFrame.evaluate(()=>window.conversions);
    await page.getByRole('button',{name:'规划驾车路线'}).click();
    await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('起点来自车辆'));
    await mapFrame.waitForFunction(()=>window.markerUpdates>10);
    const gcj=await mapFrame.evaluate(()=>({conversions:window.conversions,lat:window.vehicleOrigin[1],updates:window.markerUpdates}));
    assert(gcj.conversions===before&&gcj.lat===30&&gcj.updates>10,JSON.stringify({before,...gcj}));
    await page.setViewportSize({width:773,height:601});
    await page.getByRole('button',{name:'全屏导航',exact:true}).click();
    assert(await page.locator('.amap-fullscreen').evaluate(el=>{
      const r=el.getBoundingClientRect();return r.x===0&&r.y===0&&r.width===innerWidth&&r.height===innerHeight;
    }));
    assert((await page.locator('.amap-fullscreen .amap-route-hud').textContent()).includes('12.3 km'));
    await page.getByRole('button',{name:'跟随车辆',exact:true}).click();
    await mapFrame.waitForFunction(()=>window.followPans>0);
    await page.screenshot({path:path.join(images,'mock-fullscreen-navigation-773x601.png')});
    await page.keyboard.press('Escape');
    assert.equal(await page.locator('.amap-fullscreen').count(),0);
    assert(await frameNode.evaluate(el=>el.isConnected));
    gpsFix=false;await page.waitForFunction(()=>document.querySelector('.amap-gps-note').textContent.includes('无有效或新鲜定位'));
    await page.getByRole('button',{name:'规划驾车路线'}).click();
    assert((await page.locator('#message').textContent()).includes('当前没有有效车辆定位'));
    assert(await frameNode.evaluate(el=>el.isConnected));
    assert((await page.locator('.amap-route-hud').textContent()).includes('12.3 km'));
    assert(await page.getByRole('button',{name:'规划驾车路线'}).evaluate(el=>!el.disabled));
    mode='moving';await page.waitForFunction(()=>document.querySelector('#gear').textContent==='D');
    assert(await frameNode.evaluate(el=>el.isConnected));
    assert(await page.getByLabel('手动起点').evaluate(el=>!el.readOnly));
    assert.equal(sdkRequests,1);assert.equal(pluginRequests,1);assert.equal(serviceRequests,1);
    await page.getByRole('button',{name:'关闭地图'}).click();
    await page.locator('iframe').waitFor({state:'detached'});
    failSdk=true;
    await load.click(); // loading the configured map does not depend on parking telemetry
    await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('SDK 下载失败'));
    assert.equal(sdkRequests,2);assert.equal(await page.locator('#speed').textContent(),'68');
    await page.screenshot({path:path.join(images,'mock-amap-sdk-failure.png')});
    failSdk=false;stallPlugin=true;
    await page.getByRole('button',{name:'关闭地图'}).click();
    await load.click();
    await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('正在加载 Driving 插件'));
    await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('加载超时 · 停在：地图已创建，正在加载 Driving 插件'),null,{timeout:22000});
    assert.equal(sdkRequests,3);
    await page.goto(base+'/cockpit/navigation?reloaded=1'); // new document, no memory credentials
    await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('设备尚未保存高德凭据'));
    const freshLoadButton=await load.evaluate(el=>({disabled:el.disabled,html:el.outerHTML}));
    assert(freshLoadButton.disabled,JSON.stringify(freshLoadButton));
    assert.equal(sdkRequests,3);
    mode='offline';await page.waitForFunction(()=>document.querySelector('#status').textContent==='OFFLINE');
    await page.screenshot({path:path.join(images,'mock-offline.png')});
    await page.goto(base+'/cockpit/browser-test');await page.waitForFunction(()=>{const text=document.querySelector('#report').textContent;return text && JSON.parse(text).viewport[0]===773;});
    await page.screenshot({path:path.join(images,'browser-test.png')});
    for(const lang of ['zh','en']){
      const dash=await browser.newPage({viewport:{width:773,height:601},deviceScaleFactor:1.53});
      const writes=[],liveGets=[];dash.on('request',r=>{if(r.method()!=='GET')writes.push(r.url());if(new URL(r.url()).pathname==='/api/v1/cockpit/live')liveGets.push(r.url());});
      mode='moving';await dash.goto(base+'/?ui='+lang);
      await dash.locator('.navbtn[data-page="settings"]').click();
      const navRow=dash.locator('[data-panel="panelNavigationSettings"]');
      assert(await navRow.evaluate(el=>el.parentElement===document.querySelector('#canGpioSettingsRow').parentElement));
      await navRow.click();assert(await dash.locator('#panelNavigationSettings').evaluate(el=>el.classList.contains('show')));
      assert.equal(await dash.locator('#panelCanGpio input[type="password"]').count(),0);
      await dash.locator('#canAmapKey').fill('TestingKey9');await dash.locator('#canAmapSecret').fill('TestingSecret9');
      assert.equal(await dash.locator('#canAmapPass').count(),0);
      failNextWrite=true;await dash.locator('#canAmapApply').click();
      await dash.waitForFunction(()=>/设备存储写入失败|Device storage write failed/.test(document.querySelector('#canAmapStatus').textContent));
      assert.equal(await dash.locator('#canAmapKey').inputValue(),'TestingKey9');
      await dash.locator('#canAmapApply').click();
      await dash.waitForFunction(()=>/已保存到设备|Saved to this device/.test(document.querySelector('#canAmapStatus').textContent));
      assert.equal(liveGets.length,0);assert.equal(await dash.locator('#canAmapKey').inputValue(),'');
      await dash.locator('#panelNavigationSettings a[href="/cockpit/navigation"]').click();await dash.waitForURL(base+'/cockpit/navigation');
      mode='offline';
      await dash.waitForFunction(()=>document.querySelector('#message').textContent.includes('已读取设备保存的凭据'));
      assert.equal(await dash.getByRole('button',{name:'解锁设备凭据'}).count(),0);
      assert(await dash.getByRole('button',{name:'加载高德地图'}).evaluate(el=>!el.disabled));
      assert(await dash.evaluate(()=>![JSON.stringify(localStorage),JSON.stringify(sessionStorage)].some(s=>s.includes('Testing'))));
      assert.deepEqual(writes,Array(3).fill(base+'/api/v1/cockpit/amap-config')); assert(liveGets.every(u=>new URL(u).search===''));
      await dash.close();
    }
    console.log('PASS: browser/Cockpit, AMap isolated plugins and four image-only tile hosts, route without CAN, bilingual settings, NVS-failure feedback automatic AMap config retrieval, GPS conversion/expiry, current-city default, and 773x601 fullscreen follow');
    console.log('Screenshots:',images);
  } finally {await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;}).finally(()=>mock.close());
