(function () {
  'use strict';
  // This document runs in a sandboxed opaque origin. Never access local APIs.
  const send = data => parent.postMessage(Object.assign({channel:'cockpit-amap-v1'},data),'*');
  const allowed = s => typeof s==='string' && /^[A-Za-z0-9]{8,64}$/.test(s);
  let sdk='idle', map=null, driving=null, busy=false, loadTimer=null, routeTimer=null;
  let loadStage='idle';
  const failedResources=new Set();
  function stage(value){loadStage=value;send({type:'load-stage',stage:value});}
  function safeHost(value){
    try{
      const u=new URL(value,document.baseURI),host=u.hostname.toLowerCase();
      return u.protocol==='https:'&&host.length<120&&/(^|\.)(amap\.com|autonavi\.com)$/.test(host)?host:'';
    }catch(_){return '';}
  }
  addEventListener('error',e=>{
    const target=e.target;
    if(!target||target===window)return;
    const tag=String(target.tagName||'').toLowerCase();
    if(!['script','img','link'].includes(tag))return;
    const host=safeHost(target.src||target.href||'');
    if(!host||failedResources.size>=4)return;
    const item=host+'|'+tag;
    if(!failedResources.has(item)){failedResources.add(item);send({type:'load-resource-error',host,kind:tag});}
  },true);
  const reportedPolicy=new Map();
  let mapComplete=false, renderProbeTimer=null, runtimeBlock='', layer='default', layerStarted=0;
  let defaultLayers=null,rasterLayer=null;
  let marker=null,vehicle=null,drawn=null,animation=0,gpsTimer=null,gpsState='',gpsBoot='',gpsGeneration=0;
  let converting=false,nextPoint=null,lastTarget=null,followVehicle=false,lastPan=-Infinity;
  let autoCity=true,cityService=null,cityBusy=false,cityCache=null,cityLastRequest=-Infinity,cityAnnounced=false;
  function lookupCity(refresh){
    const now=performance.now();
    if(!autoCity||!vehicle||vehicle.until<=now)return;
    if(cityCache&&cityCache.boot===gpsBoot&&cityCache.crs===vehicle.crs&&now-cityCache.at<=600000&&
        Math.hypot((vehicle.geo[0]-cityCache.geo[0])*Math.cos(vehicle.geo[1]*Math.PI/180),vehicle.geo[1]-cityCache.geo[1])<0.045){
      if(refresh||!cityAnnounced){cityAnnounced=true;send({type:'gps-city',name:cityCache.name});}
      return;
    }
    if(cityBusy||now-cityLastRequest<60000)return;
    const geo=vehicle.geo.slice(),generation=gpsGeneration,crs=vehicle.crs,boot=gpsBoot;
    cityBusy=true;cityLastRequest=now;
    let done=false;
    const timeout=setTimeout(()=>finish(null),6000);
    function finish(address){
      if(done)return;done=true;clearTimeout(timeout);cityBusy=false;
      if(generation!==gpsGeneration||!autoCity||!vehicle||vehicle.until<=performance.now())return;
      const city=address&&address.city,province=address&&address.province;
      const name=typeof city==='string'&&city.trim()?city.trim():
        typeof province==='string'&&/^(北京|天津|上海|重庆)(市)?$/.test(province)?province:'';
      if(name&&name.length<=48){cityCache={name,geo,boot,crs,at:performance.now()};cityAnnounced=true;send({type:'gps-city',name});}
      else send({type:'gps-city',name:''});
    }
    function query(){
      if(done)return;
      if(!autoCity||generation!==gpsGeneration){finish(null);return;}
      try{
        if(!cityService)cityService=new AMap.Geocoder({extensions:'base'});
        cityService.getAddress(geo,(status,result)=>finish(status==='complete'&&result&&result.regeocode&&result.regeocode.addressComponent));
      }catch(_){finish(null);}
    }
    try{if(cityService)query();else AMap.plugin('AMap.Geocoder',query);}catch(_){finish(null);}
  }
  function panVehicle(point,force){
    const now=performance.now();
    if(!map||(!force&&now-lastPan<900))return;
    lastPan=now;
    try{
      if(typeof map.panTo==='function')map.panTo(point);
      else if(typeof map.setCenter==='function')map.setCenter(point);
    }catch(_){} // camera failure must not invalidate the GPS fix
  }
  function showGps(state){if(state!==gpsState){gpsState=state;send({type:'gps-state',state});}}
  function invalidateGps(){
    ++gpsGeneration;nextPoint=null;vehicle=null;lastTarget=null;drawn=null;cityAnnounced=false;
    clearTimeout(gpsTimer);cancelAnimationFrame(animation);
    if(marker&&typeof marker.hide==='function')marker.hide();
    showGps('stale');
  }
  function readLngLat(p){
    if(!p)return null;
    const lng=Array.isArray(p)?p[0]:typeof p.getLng==='function'?p.getLng():p.lng;
    const lat=Array.isArray(p)?p[1]:typeof p.getLat==='function'?p.getLat():p.lat;
    return Number.isFinite(lng)&&Math.abs(lng)<=180&&Number.isFinite(lat)&&Math.abs(lat)<=90&&(lng||lat)?[lng,lat]:null;
  }
  function acceptPosition(sample,geo){
    const now=performance.now();
    if(sample.generation!==gpsGeneration||sample.until<=now||!geo)return;
    const elapsed=lastTarget?sample.received-lastTarget.received:0;
    if(lastTarget&&elapsed>0&&elapsed<3000){
      const meters=Math.hypot((geo[0]-lastTarget.geo[0])*Math.cos(geo[1]*Math.PI/180),geo[1]-lastTarget.geo[1])*111195;
      if(meters>Math.max(140,65+sample.speed/3.6*elapsed/1000*2.5))return;
    }
    try{
      if(typeof AMap.Marker!=='function')throw Error('marker');
      const first=!marker;
      if(first){
        marker=new AMap.Marker({position:geo,anchor:'center',title:'车辆定位（测试）',
          content:'<div style="width:26px;height:26px;line-height:26px;text-align:center;border:2px solid white;border-radius:50%;background:#075d89;color:white">▲</div>'});
        map.add(marker);
        if(typeof map.setZoomAndCenter==='function')map.setZoomAndCenter(15,geo);
      }else if(typeof marker.show==='function')marker.show();
      const previous=drawn, heading=sample.heading!==null&&sample.speed>=3?sample.heading:(previous?previous.heading:0);
      const duration=previous&&elapsed>0&&elapsed<=2100?Math.min(950,Math.max(250,elapsed*.8)):0;
      const angle=previous?((heading-previous.heading+540)%360)-180:0;
      cancelAnimationFrame(animation);
      const paint=t=>{
        const f=duration?Math.max(0,Math.min(1,(t-now)/duration)):1;
        const point=previous?[previous.geo[0]+(geo[0]-previous.geo[0])*f,previous.geo[1]+(geo[1]-previous.geo[1])*f]:geo;
        const deg=duration?(previous.heading+angle*f+360)%360:heading;
        marker.setPosition(point);if(typeof marker.setAngle==='function')marker.setAngle(deg);
        drawn={geo:point,heading:deg};
        if(f<1)animation=requestAnimationFrame(paint);
      };
      paint(now);
      vehicle={geo,crs:sample.crs,until:sample.until};lastTarget={geo,received:sample.received};
      if(followVehicle)panVehicle(geo,false);
      clearTimeout(gpsTimer);gpsTimer=setTimeout(invalidateGps,Math.max(0,sample.until-now));
      showGps('fix');lookupCity(false);
    }catch(_){invalidateGps();showGps('failed');}
  }
  function convertNext(){
    if(converting||!nextPoint)return;
    const p=nextPoint;nextPoint=null;
    if(p.generation!==gpsGeneration||p.until<=performance.now())return;
    if(p.crs==='GCJ02'){acceptPosition(p,p.raw);return;}
    if(typeof AMap.convertFrom!=='function'){if(!vehicle)showGps('failed');return;}
    converting=true;if(!vehicle)showGps('converting');
    let done=false;
    const timer=setTimeout(()=>finish('timeout',null),2300);
    function finish(status,result){
      if(done)return;done=true;clearTimeout(timer);converting=false;
      if(p.generation===gpsGeneration){
        const converted=status==='complete'&&result&&readLngLat(result.locations&&result.locations[0]);
        if(converted)acceptPosition(p,converted);
        else if(!vehicle)showGps('failed');
      }
      convertNext();
    }
    try{AMap.convertFrom(p.raw,'gps',finish);}catch(_){finish('error',null);}
  }
  function updatePosition(d){
    if(sdk!=='ready'||!map)return;
    const raw=readLngLat([d.lon,d.lat]);
    if(!raw||!['WGS84','GCJ02'].includes(d.crs)||!Number.isFinite(d.age)||d.age<0||d.age>=3000||
        typeof d.boot!=='string'||!/^[0-9a-f]{8}$/.test(d.boot))return;
    if(gpsBoot!==d.boot){invalidateGps();gpsBoot=d.boot;}
    const now=performance.now();
    nextPoint={raw,crs:d.crs,received:now,until:now+3000-d.age,generation:gpsGeneration,
      heading:Number.isFinite(d.heading)&&d.heading>=0&&d.heading<360?d.heading:null,
      speed:Number.isFinite(d.speed)&&d.speed>=0&&d.speed<=285?d.speed:0};
    convertNext();
  }
  function reportMap(){
    const root=document.getElementById('map');if(!root)return;
    const tiles=new Set();
    if(typeof performance.getEntriesByType==='function')for(const item of performance.getEntriesByType('resource')){
      if(item.startTime<layerStarted)continue;
      try{
        const u=new URL(item.name);
        if(/^webrd0[1-4]\.is\.autonavi\.com$/.test(u.hostname)||u.hostname==='o4.amap.com')tiles.add(u.hostname);
      }catch(_){}
    }
    send({type:'map-render',complete:mapComplete,width:root.clientWidth,height:root.clientHeight,
      canvases:root.querySelectorAll('canvas').length,tileHosts:Array.from(tiles),runtimeBlock,layer});
  }
  addEventListener('securitypolicyviolation', e=>{
    const directive=e.effectiveDirective||'';
    if(directive==='worker-src'&&/^blob:/i.test(e.blockedURI||'')&&!runtimeBlock){
      runtimeBlock='blob-worker';reportMap();
    }
    let host='';
    try{host=new URL(e.blockedURI).hostname;}catch(_){}
    // Do not echo a complete URL or query string (may include credentials).
    if(!host || host.length>=120 || !/(^|\.)(amap\.com|autonavi\.com)$/.test(host)) return;
    const kind=directive==='img-src'?'image':directive==='connect-src'?'connect':
      directive.indexOf('script-src')===0?'script':directive.indexOf('style-src')===0?'style':
      directive==='font-src'?'font':directive==='worker-src'?'worker':'other';
    let kinds=reportedPolicy.get(host);
    if(!kinds){if(reportedPolicy.size>=4)return;kinds=new Set();reportedPolicy.set(host,kinds);}
    if(kinds.has(kind))return;
    kinds.add(kind);
    send({type:'policy',host,kind});
  });
  function fail(code){clearTimeout(loadTimer);sdk='failed';send({type:'error',code,stage:loadStage});}
  function init(data){
    if(sdk!=='idle'||!allowed(data.key)||!allowed(data.security))return;
    sdk='loading';stage('sdk-download');
    window._AMapSecurityConfig={securityJsCode:data.security};
    const script=document.createElement('script');
    script.async=true;
    script.src='https://webapi.amap.com/maps?v=2.0&key='+encodeURIComponent(data.key);
    loadTimer=setTimeout(()=>fail('sdk_timeout'),18000);
    script.onerror=()=>{if(sdk==='loading')fail('sdk_network');};
    script.onload=()=>{
      if(sdk!=='loading')return;
      try {
        stage('sdk-loaded');
        if(!window.AMap || typeof AMap.Map!=='function' || typeof AMap.plugin!=='function') return fail('sdk_unavailable');
        const options={zoom:5,viewMode:'2D'};
        if(typeof AMap.TileLayer==='function'){
          layer='raster';options.layers=[getRaster()];
        }
        stage('map-create');
        map=new AMap.Map('map',options);
        if(layer==='default'&&typeof map.getLayers==='function'){
          const current=map.getLayers();if(Array.isArray(current)&&current.length)defaultLayers=current.slice();
        }
        if(typeof map.on==='function'){
          map.on('complete',()=>{mapComplete=true;clearTimeout(renderProbeTimer);reportMap();});
          map.on('error',()=>{reportMap();send({type:'error',code:'map_error'});});
        }
        renderProbeTimer=setTimeout(reportMap,6000);
        stage('driving-load');
        AMap.plugin('AMap.Driving',()=>{
          if(sdk!=='loading')return;
          stage('driving-callback');
          try{
            driving=new AMap.Driving({map,policy:0});
            clearTimeout(loadTimer);sdk='ready';stage('ready');send({type:'ready',layer,
              canSwitch:typeof map.setLayers==='function'&&typeof AMap.TileLayer==='function'&&typeof AMap.createDefaultLayer==='function'});
          }catch(_){fail('driving_unavailable');}
        });
      }catch(_){fail('map_unavailable');}
    };
    document.head.appendChild(script);
  }
  function search(data){
    if(sdk!=='ready'||busy||!driving)return;
    if(![data.city,data.start,data.end].every(v=>typeof v==='string'&&v.length<=80)||!data.city.trim()||!data.end.trim())return;
    const origin=data.start.trim()?null:(vehicle&&vehicle.until>performance.now()?vehicle.geo.slice():null);
    if(!data.start.trim()&&!origin){send({type:'gps-start-unavailable'});return;}
    busy=true;
    routeTimer=setTimeout(()=>{sdk='failed';send({type:'error',code:'route_timeout'});},15000);
    let resolvedDestination='';
    const finish=(status,result)=>{
      if(sdk!=='ready'||!busy)return;
      clearTimeout(routeTimer);busy=false;
      const route=status==='complete'&&result&&Array.isArray(result.routes)&&result.routes[0];
      if(!route){
        const info=result&&typeof result.info==='string'&&/^[A-Z0-9_]{1,48}$/.test(result.info)?result.info:'';
        send({type:'route-error',code:status==='no_data'?'no_data':'route_error',info});return;
      }
      const valid=(n,max)=>Number.isFinite(n)&&n>=0&&n<=max?n:null;
      const steps=Array.isArray(route.steps)?route.steps.slice(0,80).map(step=>({
        text:step&&typeof step.instruction==='string'?step.instruction.slice(0,512).replace(/<[^>]*>/g,'').trim().slice(0,160):'',
        distance:valid(step&&step.distance,50000000)
      })).filter(step=>step.text):[];
      send({type:'route',distance:valid(route.distance,50000000),seconds:valid(route.time,10000000),tolls:valid(route.tolls,100000),steps,fromVehicle:!!origin,resolvedDestination});
      reportMap();
    };
    try{
      if(!origin){driving.search([{keyword:data.start,city:data.city},{keyword:data.end,city:data.city}],finish);return;}
      AMap.plugin('AMap.PlaceSearch',()=>{
        if(sdk!=='ready'||!busy)return;
        try{
          const poi=new AMap.PlaceSearch({city:data.city,citylimit:true,pageSize:1});
          poi.search(data.end,(st,res)=>{
            if(sdk!=='ready'||!busy)return;
            const item=st==='complete'&&res&&res.poiList&&res.poiList.pois&&res.poiList.pois[0];
            const destination=item&&readLngLat(item.location);
            if(!destination){finish(st==='error'?'error':'no_data',res);return;}
            if(typeof item.name==='string')resolvedDestination=item.name.slice(0,80);
            try{driving.search(origin,destination,finish);}catch(_){finish('error',null);}
          });
        }catch(_){finish('error',null);}
      });
    }catch(_){finish('error',null);}
  }
  function getRaster(){
    if(!rasterLayer){
      rasterLayer=new AMap.TileLayer();
      if(typeof rasterLayer.on==='function')rasterLayer.on('complete',()=>{
        if(layer==='raster'){mapComplete=true;clearTimeout(renderProbeTimer);reportMap();}
      });
    }
    return rasterLayer;
  }
  function switchLayer(target){
    if(sdk!=='ready'||!map||typeof map.setLayers!=='function'||(target!=='raster'&&target!=='default')||target===layer)return;
    try{
      if(target==='default'&&!defaultLayers){
        if(typeof AMap.createDefaultLayer!=='function'){send({type:'map-layer-error'});return;}
        defaultLayers=[AMap.createDefaultLayer()];
      }
      const next=target==='raster'?[getRaster()]:defaultLayers;
      const before=layer;
      layer=target;layerStarted=performance.now();mapComplete=false;
      try{map.setLayers(next);}catch(e){layer=before;throw e;}
      reportMap();clearTimeout(renderProbeTimer);renderProbeTimer=setTimeout(reportMap,6000);
    }catch(_){send({type:'map-layer-error'});}
  }
  addEventListener('message',e=>{
    const d=e.data;
    if(e.source!==parent || !d || d.channel!=='cockpit-amap-v1')return;
    if(d.type==='init')init(d);
    if(d.type==='search')search(d);
    if(d.type==='map-layer')switchLayer(d.layer);
    if(d.type==='gps')updatePosition(d);
    if(d.type==='city-auto'){autoCity=d.enabled===true;if(autoCity)lookupCity(true);}
    if(d.type==='map-follow'){
      followVehicle=d.enabled===true;
      if(followVehicle&&vehicle&&vehicle.until>performance.now())panVehicle(vehicle.geo,true);
    }
    if(d.type==='gps-reset'||d.type==='gps-stale')invalidateGps();
  });
  send({type:'boot'});
})();
