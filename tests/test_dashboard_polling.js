// Adaptive polling and connection state for both dashboards (P9.2).
// Extracts the real functions from each HTML file and runs them in a VM.
const fs = require('fs'), path = require('path'), vm = require('vm'), assert = require('assert'), crypto = require('crypto');

function scriptBlock(file, marker) {
  const html = fs.readFileSync(path.join(__dirname, '..', file), 'utf8');
  const blocks = [...html.matchAll(/<script[^>]*>([\s\S]*?)<\/script>/g)].map(m => m[1]);
  const found = blocks.find(x => x.includes(marker));
  assert(found, file + ' must contain ' + marker);
  return found;
}
function functionSource(script, name) {
  const start = script.indexOf('async function ' + name + '(') >= 0
    ? script.indexOf('async function ' + name + '(') : script.indexOf('function ' + name + '(');
  assert(start >= 0, name + ' must exist');
  const end = script.indexOf('\n}\n', start) + 3;
  return script.slice(start, end);
}

function makeContext(extra = {}) {
  const timers = [];
  const ctx = Object.assign({
    console, AbortController, Promise, Date,
    setTimeout: (fn, ms) => { timers.push({ fn, ms }); return timers.length; },
    clearTimeout: id => { if (timers[id - 1]) timers[id - 1].cleared = true; },
    pollLast: {}, pollBusy: {}, pollBackoff: 1, connFailStreak: 0, connPendingGets: 0, connPendingSince: 0,
    CONN_SLOW_MS: 2500, CONN_LOST_MS: 4200, POLL_STALE_MS: 6000, DASHBOARD_READ_TIMEOUT_MS: 6000,
    document: { querySelector: () => null },
    window: {},
  }, extra);
  vm.createContext(ctx);
  return { ctx, timers };
}

const cases = [
  ['en', 'dashboard_source.html', { connected: 'Connected', slow: 'Slow response', unreachable: 'Unreachable', reconnecting: 'Reconnecting…', unknown: 'Unknown' }],
  ['zh', 'zh-CN/dashboard_source.zh-CN.html', { connected: '已连接', slow: '响应较慢', unreachable: '无法连接', reconnecting: '正在重连…', unknown: '未知' }],
];

(async () => {
for (const [lang, file, labels] of cases) {
  const script = scriptBlock(file, 'function connStateFor(');
  const pure = script.slice(script.indexOf('/*POLL-PURE-BEGIN*/'), script.indexOf('/*POLL-PURE-END*/'));
  const shaStart = script.indexOf('async function otaSha256Hex(');
  const shaEnd = script.indexOf('function otaFailureDetail(', shaStart);
  assert(shaStart >= 0 && shaEnd > shaStart, file + ': OTA SHA helper is present');
  const { ctx } = makeContext();
  vm.runInContext(pure, ctx);
  vm.runInContext(script.slice(shaStart, shaEnd), ctx);
  vm.runInContext(functionSource(script, 'dashboardFetch'), ctx);
  for (const bytes of [Buffer.from(''), Buffer.from('abc'), Buffer.from('P4-CAN OTA digest check'), Buffer.alloc(131071, 0xa5)]) {
    const ab = bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength);
    assert.equal(await ctx.otaSha256Hex(ab), crypto.createHash('sha256').update(bytes).digest('hex'), lang + ': SHA-256 vector');
  }

  // Connection state: a slow response is not a disconnect.
  const st = ctx.connStateFor;
  assert.equal(st(10000, 9000, 0, 0, 0), 'connected', lang + ': fresh success');
  assert.equal(st(10000, 7000, 0, 1, 9000), 'connected', lang + ': 3 s old, request only just started');
  assert.equal(st(10000, 7000, 0, 1, 6000), 'slow', lang + ': 3 s old and a request pending for 4 s');
  assert.equal(st(10000, 5000, 0, 0, 0), 'unknown', lang + ': 5 s since success, no evidence either way');
  assert.equal(st(10000, 5000, 2, 0, 0), 'unreachable', lang + ': two consecutive network failures');
  assert.equal(st(10000, 5000, 1, 1, 9000), 'slow', lang + ': one failure while a read is still pending');
  // Labels and classes are one mapping per state.
  for (const [k, v] of Object.entries(labels)) assert.equal(ctx.connLabel(k), v, lang + ': label ' + k);
  assert.equal(ctx.connClass('connected'), 'live ok');
  assert.equal(ctx.connClass('slow'), 'live busy');
  assert.equal(ctx.connClass('unreachable'), 'live');

  // Duplicate guard: a request that has not settled blocks new ones for that key.
  let calls = 0, resolveFirst;
  const hang = () => { calls++; return new Promise(r => { resolveFirst = r; }); };
  ctx.pollDue('k', 1000, hang, 10000);
  ctx.pollDue('k', 1000, hang, 11000);
  assert.equal(calls, 1, lang + ': second poll must not stack on a pending request');
  resolveFirst();
  await Promise.resolve(); await Promise.resolve();
  ctx.pollDue('k', 1000, hang, 12000);
  assert.equal(calls, 2, lang + ': key is free after the request settles');

  // A request that never settles unblocks after the stale window.
  const stuck = () => { calls++; return new Promise(() => {}); };
  ctx.pollDue('stuck', 1000, stuck, 20000);
  ctx.pollDue('stuck', 1000, stuck, 25999);
  assert.equal(calls, 3, lang + ': still blocked inside the stale window');
  ctx.pollDue('stuck', 1000, stuck, 26000);
  assert.equal(calls, 4, lang + ': stale request must not block the key forever');

  // Backoff: the interval is multiplied while the link is slow or unreachable.
  ctx.pollBackoff = 2;
  let n = 0;
  const sync = () => { n++; };
  ctx.pollDue('b', 1000, sync, 30000);
  ctx.pollDue('b', 1000, sync, 31999);
  assert.equal(n, 1, lang + ': backoff doubles the interval');
  ctx.pollDue('b', 1000, sync, 32000);
  assert.equal(n, 2);
  ctx.pollBackoff = 1;
  ctx.pollDue('c', 1000, sync, 40000);
  ctx.pollDue('c', 1000, sync, 41000);
  assert.equal(n, 4, lang + ': synchronous callbacks are not tracked as in flight');

  // dashboardFetch: reads are bounded; a stalled read becomes a counted failure.
  const { ctx: fctx, timers } = makeContext({
    window: { fetch: (url, opts) => new Promise((_, reject) => {
      opts.signal.addEventListener('abort', () => reject(new Error('aborted')));
    }) },
  });
  vm.runInContext(pure, fctx);
  vm.runInContext(functionSource(script, 'dashboardFetch'), fctx);
  const pending = vm.runInContext('dashboardFetch("/api/x", {cache:"no-store"})', fctx);
  assert.equal(fctx.connPendingGets, 1, lang + ': a read is counted while pending');
  const timeout = timers.find(t => t.ms === 6000);
  assert(timeout, lang + ': a read must arm a timeout');
  timeout.fn();
  await assert.rejects(pending);
  assert.equal(fctx.connPendingGets, 0, lang + ': pending count returns to zero');
  assert.equal(fctx.connFailStreak, 1, lang + ': a stalled read counts as one failure');

  console.log('PASS: ' + lang + ' dashboard connection states, duplicate guard, backoff and bounded reads');
}
})().catch(e => { console.error(e); process.exit(1); });
