const fs=require('fs'),path=require('path'),vm=require('vm'),assert=require('assert');
(async()=>{for(const file of ['../dashboard_source.html','../zh-CN/dashboard_source.zh-CN.html']){
 const html=fs.readFileSync(path.join(__dirname,file),'utf8');
 for(const id of ['panelNetworkDiag','netDiagApIp','netDiagApGw','netDiagApDns','netDiagStaIp','netDiagStaGw','netDiagStaDns','netDiagDhcp','netDiag443','netDiagPhase','netDiagSetPhase','netDiagRefresh','netDiagClear','netDiagCopy','netDiagCsv','netDiagLog'])assert(html.includes('id="'+id+'"'),file+' missing '+id);
 assert(html.includes('/api/network/diag.csv')&&html.includes('DNS')&&html.includes('DoH'),file+' must disclose diagnostic scope and expose CSV');
 const blocks=[...html.matchAll(/<script[^>]*>([\s\S]*?)<\/script>/g)].map(m=>m[1]);
 const script=blocks.find(s=>s.includes('function netDiagShowStatus'));assert(script,'missing diagnostic UI script');
 const start=script.indexOf('function netDiagShowStatus'),end=script.indexOf('async function sendDnsAllow',start);assert(start>=0&&end>start);
 const els=new Map();for(const m of html.matchAll(/id="([^"]+)"/g))els.set(m[1],{id:m[1],textContent:'',value:'idle',onclick:null,style:{},select(){},remove(){}});
 const calls=[],copied=[];const status={apIp:'192.168.4.1',apDnsService:'192.168.4.1:53',apDhcpGateway:'192.168.4.1',apDhcpDns:'manual/unknown',staIp:'10.0.0.2',staGateway:'10.0.0.1',staDnsPrimary:'10.0.0.1',staDnsSecondary:'1.1.1.1',dhcpServer:'started',phase:'browse',logRecords:2,logOverwritten:0,flow443Observable:false,flow443Status:'unsupported'};
 const ctx={$:id=>els.get(id)||null,document:{querySelector:()=>({addEventListener(){}})},jget:async url=>{calls.push(['GET',url]);return url.endsWith('/status')?status:{events:[{event:'dns',atMs:123,phase:'browse',clientIp:'192.168.4.2',clientPort:53000,qname:'music.example',qtype:'A',outcome:'upstream-ok',rcode:0,elapsedMs:22,retries:0,cnameChain:'music.example -> edge.example'}]}},dashboardFetch:async(url,opt)=>{calls.push([opt?.method||'GET',url,opt?.body]);return url.endsWith('.csv')?{ok:true,text:async()=>'seq,qname\\n1,example.test'}:{ok:true,json:async()=>status}},confirm:()=>true,URLSearchParams,window:{isSecureContext:true},navigator:{clipboard:{writeText:async text=>copied.push(text)}},console,encodeURIComponent,Promise};
 vm.createContext(ctx);vm.runInContext(script.slice(start,end),ctx);
 ctx.netDiagShowStatus(status);assert(els.get('netDiagApIp').textContent.includes('192.168.4.1'));assert(els.get('netDiag443').textContent==='unsupported');
 ctx.netDiagRenderEvents({events:[{event:'dns',atMs:123,phase:'play',clientIp:'192.168.4.2',clientPort:53,qname:'<img onerror=x>',qtype:'A',outcome:'blocked',rcode:3,elapsedMs:0,retries:0,cnameChain:''}]});assert(els.get('netDiagLog').textContent.includes('<img onerror=x>'),'event text must be inserted as text, not HTML');
 els.get('netDiagPhase').value='play';await els.get('netDiagSetPhase').onclick();assert(calls.some(c=>c[0]==='POST'&&c[1]==='/api/network/diag/phase'&&c[2]==='phase=play'));
 await els.get('netDiagClear').onclick();assert(calls.some(c=>c[0]==='POST'&&c[1]==='/api/network/diag/clear'));
 await els.get('netDiagCopy').onclick();assert(calls.some(c=>c[1]==='/api/network/diag.csv')&&copied[0].includes('example.test'),'copy should export the complete retained CSV');
 console.log('PASS: '+file+' network diagnostics status, bounded DNS rendering, manual phase and clear controls');
}
})().catch(e=>{console.error(e);process.exitCode=1});
