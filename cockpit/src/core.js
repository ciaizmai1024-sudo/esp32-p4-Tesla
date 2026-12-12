/* Independent math and telemetry validation; DOM-free for Host tests. */
(function (root) {
  'use strict';
  const finite = Number.isFinite;
  const clamp = (x, lo, hi) => Math.max(lo, Math.min(hi, x));
  const value = (n, lo, hi) => finite(n) && n >= lo && n <= hi ? n : null;
  const uint = n => Number.isInteger(n) && n >= 0 && n <= 0xffffffff;
  function parseLive(raw) {
    if (!raw || raw.schema !== 1 || !raw.vehicle || !raw.quality || !uint(raw.seq) ||
        !uint(raw.uptime_ms) || typeof raw.boot_id !== 'string' || !/^[\w-]{1,32}$/.test(raw.boot_id)) throw Error('schema');
    const age = uint(raw.quality.speed_age_ms) ? raw.quality.speed_age_ms : Infinity;
    const speed = age <= 2000 ? value(raw.vehicle.speed_kmh, 0, 285) : null;
    const gear = /^[PRND]$/.test(raw.vehicle.gear) ? raw.vehicle.gear : null;
    const source = [1,2,3].includes(raw.quality.speed_source) ? raw.quality.speed_source : null;
    const state = ['fresh','stale','unavailable','invalid','expired','missing'].includes(raw.quality.speed_state) ? raw.quality.speed_state : null;
    const counters = raw.quality.speed_frames;
    const frames = Array.isArray(counters) && counters.length === 3 &&
      counters.every(pair => Array.isArray(pair) && pair.length === 2 && pair.every(uint)) ? counters : null;
    return {boot: raw.boot_id, seq: raw.seq, uptime: raw.uptime_ms, age, speed, gear, source, state, frames,
      parked: raw.vehicle.parked === true && gear === 'P' && speed === 0 && age <= 500};
  }
  function quality(sample, elapsed) {
    if (!sample || elapsed > 2000) return 'OFFLINE';
    if (sample.speed === null || sample.age + elapsed > 2000) return 'UNSUPPORTED';
    return sample.age + elapsed > 500 ? 'STALE' : 'LIVE';
  }
  const angleDiff = (a, b) => ((b - a + 540) % 360) - 180;
  const angleMix = (a, b, t) => (360 + a + angleDiff(a,b) * clamp(t,0,1)) % 360;
  function gpsValid(p) {
    return !!(p && p.valid === true && (p.crs === 'WGS84' || p.crs === 'GCJ02') &&
      value(p.lat, -90, 90) !== null && value(p.lon, -180, 180) !== null &&
      (p.lat !== 0 || p.lon !== 0) && value(p.age_ms, 0, 3000) !== null);
  }
  const distance = (p, q) => Math.hypot(p[0]-q[0], p[1]-q[1]);
  function makeRoute(points) {
    if (points.length < 2 || points.length > 20000) throw Error('geometry size');
    const segments = [];
    let length = 0;
    for (let i = 1; i < points.length; i++) {
      const a = points[i-1], b = points[i];
      if (![a[0], a[1], b[0], b[1]].every(finite)) throw Error('geometry point');
      const dx = b[0]-a[0], dy = b[1]-a[1], len = Math.hypot(dx,dy);
      if (len < 0.01) continue;
      segments.push({a, dx, dy, len, start: length, heading: (Math.atan2(dx,dy)*180/Math.PI+360)%360, step: i-1});
      length += len;
    }
    if (!segments.length || !finite(length)) throw Error('empty route');
    return {points, segments, length};
  }
  function match(route, point, heading, speed, prior, dt) {
    const segments = route.segments;
    const from = prior ? Math.max(0, prior.index-8) : 0;
    const to = prior ? Math.min(segments.length, prior.index+32) : segments.length;
    let best = null, competing = [];
    for (let i = from; i < to; i++) {
      const s = segments[i];
      const t = clamp(((point[0]-s.a[0])*s.dx+(point[1]-s.a[1])*s.dy)/(s.len*s.len), 0, 1);
      const offset = distance(point,[s.a[0]+s.dx*t,s.a[1]+s.dy*t]);
      const progress = s.start+s.len*t;
      const delta = prior ? progress-prior.progress : 0;
      const budget = Math.max(24,(speed/3.6)*dt+20);
      const direction = speed > 4 && finite(heading) ? Math.abs(angleDiff(s.heading,heading)) : 0;
      const score = offset+direction*0.25+Math.max(0,-delta-8)*2+Math.max(0,delta-budget)*2;
      const m = {index:i, progress, offset, score, direction, step:s.step, turnIn:s.len*(1-t)};
      competing.push(m);
      if (!best || score < best.score) best = m;
    }
    const ambiguous = competing.some(m => Math.abs(m.progress-best.progress)>65 && m.score-best.score<10);
    best.confident = !ambiguous && best.direction < 80;
    return best;
  }
  class Navigator {
    constructor(route) {this.route=route; this.reset();}
    reset() {this.state='ROUTE_READY'; this.prior=null; this.last=null; this.outSince=null; this.outCount=0; this.lastAttempt=-Infinity;}
    update(p) {
      if (!p || !p.point || !p.point.every(finite) || !finite(p.t) || !finite(p.speed) || p.speed < 0) {
        this.state='GPS_LOST'; this.last=null; this.outSince=null; this.outCount=0; return null;
      }
      if (this.state==='ARRIVED') return this.prior;
      if (this.last!==null && p.t<=this.last) return this.prior;
      const dt=this.last===null?1:(p.t-this.last)/1000;
      this.last=p.t;
      const m=match(this.route,p.point,p.heading,p.speed,this.prior,dt);
      if (!m.confident || dt>3 || p.speed<=4 || m.offset<=50) {this.outSince=null; this.outCount=0;}
      else {if (this.outSince===null) this.outSince=p.t; this.outCount++;}
      if (!m.confident) this.state='LOW_CONFIDENCE';
      else if (this.outCount>=3 && p.t-this.outSince>=5000) this.state='OFF_ROUTE';
      else this.state='NAVIGATING';
      if (m.confident && m.offset<=25 && dt<=3) {
        this.prior=m;
        if (this.route.length-m.progress<18 && distance(p.point,this.route.points[this.route.points.length-1])<18 && p.speed<=8)
          this.state='ARRIVED';
      }
      return this.prior;
    }
    requestReroute(now) {
      if (this.state!=='OFF_ROUTE' || now-this.lastAttempt<30000) return false;
      this.lastAttempt=now; this.state='REROUTING'; return true;
    }
  }
  function integrate(a,b) {
    const dt=(b.t-a.t)/1000;
    if (!(dt>0 && dt<=2 && a.boot && a.boot===b.boot && a.valid===true && b.valid===true &&
      [a.kw,b.kw,a.speed,b.speed].every(finite) && a.speed>=0 && b.speed>=0)) return null;
    const w = dt/3600;
    let used=0, regen=0;
    if (a.kw*b.kw<0) {
      const cross=Math.abs(a.kw)/(Math.abs(a.kw)+Math.abs(b.kw));
      const first=a.kw*cross*w/2, second=b.kw*(1-cross)*w/2;
      used=Math.max(first,second); regen=-Math.min(first,second);
    } else {const net=(a.kw+b.kw)*w/2; used=Math.max(0,net); regen=Math.max(0,-net);}
    return {used,regen,km:(a.speed+b.speed)*w/2};
  }
  const api={value,parseLive,quality,angleMix,gpsValid,makeRoute,match,Navigator,integrate};
  if (typeof module==='object') module.exports=api; else root.CockpitCore=api;
})(typeof window==='object'?window:null);
