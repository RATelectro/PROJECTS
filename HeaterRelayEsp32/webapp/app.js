/* HeaterCtl web configurator.
 * Talks to the ESP32-C3 (heater_controller.ino) over Web Bluetooth using the
 * Nordic UART service. Protocol:
 *   write "TLOW:20.5" / "SAVE" / "LOG" / ... to RX, telemetry + EVENT:... +
 *   log stream arrive on TX.
 */
'use strict';

const BLE_SVC = '6e400001-b5a3-f393-e0a9-e50e24dcca9e';
const BLE_RX  = '6e400002-b5a3-f393-e0a9-e50e24dcca9e'; // phone -> ESP32 (write)
const BLE_TX  = '6e400003-b5a3-f393-e0a9-e50e24dcca9e'; // ESP32 -> phone (notify)

const $ = (id) => document.getElementById(id);

let device = null;
let rxChar = null;
let rxBuf  = '';
let pidOn  = false;

// --------------------------- graph state ------------------------------
const RANGES = { '1h': 36e5, '3h': 3*36e5, '12h': 12*36e5, '1d': 24*36e5,
                 '3d': 3*24*36e5, '7d': 7*24*36e5 };
let climateRange = RANGES['1d'];
let pidRange     = RANGES['3h'];

let climateLog = [];   // [{t, temp, hum, out}] chronological, from device log
let liveSeries = [];   // [[ms, p, i, d, out]] this session, 2 s cadence
let liveClimate = [];  // [[ms, temp|null, hum|null]] recorded from telemetry
const LIVE_CAP = 43200;                  // 24 h at 2 s

let logCollect = null; // {n, rows} while a LOG stream is in flight
let logTimer = null;   // timeout guard for the LOG request/transfer

// -------------------------------- log ---------------------------------
function log(msg, cls = '') {
  const el = document.createElement('div');
  el.className = 'line ' + cls;
  el.textContent = `[${new Date().toLocaleTimeString()}] ${msg}`;
  const box = $('log');
  box.prepend(el);
  while (box.children.length > 200) box.lastChild.remove();
}

// ---------------------------- connection ------------------------------
function setConnected(on) {
  $('conn').textContent = on ? 'connected' : 'disconnected';
  $('conn').className = 'badge ' + (on ? 'on' : 'off');
  $('btnConnect').textContent = on ? 'Disconnect' : 'Connect';
  document.body.classList.toggle('connected', on);
}

async function connect() {
  try {
    device = await navigator.bluetooth.requestDevice({
      filters: [{ name: 'HeaterCtl' }, { services: [BLE_SVC] }],
      optionalServices: [BLE_SVC],
    });
    device.addEventListener('gattserverdisconnected', onDisconnected);
    const server = await device.gatt.connect();
    const svc = await server.getPrimaryService(BLE_SVC);
    rxChar = await svc.getCharacteristic(BLE_RX);
    const txChar = await svc.getCharacteristic(BLE_TX);
    await txChar.startNotifications();
    txChar.addEventListener('characteristicvaluechanged', onNotify);
    setConnected(true);
    log(`Connected to ${device.name || 'HeaterCtl'}`, 'ok');
    sendCmd('STATUS');                    // ask for an immediate telemetry frame
    setTimeout(requestLog, 1200);         // and pull the history log
  } catch (err) {
    if (err.name !== 'NotFoundError') log('Connect failed: ' + err.message, 'err');
    cleanup();
  }
}

function onDisconnected() {
  log('Device disconnected', 'err');
  cleanup();
}

function cleanup() {
  if (device && device.gatt.connected) device.gatt.disconnect();
  device = null;
  rxChar = null;
  logCollect = null;
  clearTimeout(logTimer);
  setConnected(false);
}

async function sendCmd(cmd) {
  if (!rxChar) return;
  try {
    await rxChar.writeValue(new TextEncoder().encode(cmd));
    log('> ' + cmd, 'cmd');
  } catch (err) {
    log('Write failed: ' + err.message, 'err');
  }
}

// --------------------------- RX parsing -------------------------------
function onNotify(ev) {
  rxBuf += new TextDecoder().decode(ev.target.value);
  let i;
  while ((i = rxBuf.indexOf('\n')) >= 0) {
    const line = rxBuf.slice(0, i).trim();
    rxBuf = rxBuf.slice(i + 1);
    if (line) handleLine(line);
  }
}

function handleLine(line) {
  if (line.startsWith('LOG:BEGIN')) return beginLogCollect(line);
  if (line.startsWith('LOG:END'))   return finishLogCollect();
  if (line.startsWith('L:') && logCollect) return collectLogLine(line);
  if (line.startsWith('EVENT:')) return log(line, 'event');
  if (line === 'OK')            return log('OK', 'ok');
  if (line.startsWith('ERR'))   return log(line, 'err');
  if (/^T:.*;H:/.test(line))    return parseTelemetry(line);
  log('< ' + line);
}

// T:23.4;H:47;REL:1;MAN:0;PID:0;OUT:128;PP:..;II:..;DD:..;TLOW:..;...
function parseTelemetry(line) {
  const m = {};
  for (const part of line.split(';')) {
    const i = part.indexOf(':');
    if (i > 0) m[part.slice(0, i)] = part.slice(i + 1);
  }

  $('vTemp').textContent = m.T ?? '--';
  $('vHum').textContent  = m.H ?? '--';
  $('swatch').style.background =
    (m.T && m.T !== '--') ? stripColor(parseFloat(m.T)) : 'transparent';

  const heat = m.REL === '1';
  $('vRelay').textContent = heat ? 'ON' : 'OFF';
  $('vRelay').className = 'value' + (heat ? ' heat' : '');

  const man = m.MAN === '1';
  pidOn = m.PID === '1';
  $('vMode').textContent = man ? 'MANUAL' : pidOn ? 'PID' : 'AUTO';
  $('vOut').textContent = m.OUT ?? '--';
  $('btnPid').textContent = 'PID: ' + (pidOn ? 'ON' : 'OFF');

  setField('fTlow', m.TLOW);
  setField('fThigh', m.THIGH);
  setField('fHlow', m.HLOW);
  setField('fHhigh', m.HHIGH);

  // PID internals -> live readouts + session history + graph
  const p  = parseFloat(m.PP)  || 0;
  const ii = parseFloat(m.II)  || 0;
  const dd = parseFloat(m.DD)  || 0;
  const ou = parseFloat(m.OUT) || 0;
  $('vP').textContent = p.toFixed(1);
  $('vI').textContent = ii.toFixed(1);
  $('vD').textContent = dd.toFixed(1);
  $('vPidOut').textContent = ou.toFixed(0);
  const now = Date.now();
  liveSeries.push([now, p, ii, dd, ou]);
  if (liveSeries.length > LIVE_CAP) liveSeries.splice(0, liveSeries.length - LIVE_CAP);
  // record our own climate log from telemetry: feeds the graph by default and
  // is the fallback when the device log download fails
  const tv = (m.T && m.T !== '--') ? parseFloat(m.T) : null;
  const hv = (m.H && m.H !== '--') ? parseFloat(m.H) : null;
  liveClimate.push([now, tv, hv]);
  if (liveClimate.length > LIVE_CAP) liveClimate.splice(0, liveClimate.length - LIVE_CAP);
  drawPid();
  drawClimate();

  $('lastSeen').textContent = 'last telemetry ' + new Date().toLocaleTimeString();
}

function setField(id, v) {
  const el = $(id);
  if (v === undefined || v === '--') return;
  if (document.activeElement === el) return;  // don't clobber while typing
  el.value = v;
}

// Same color math as the firmware: blue at <=3 C, warm orange at >=20 C.
function stripColor(t) {
  const COLD = 3, WARM = 20;
  const amt = (Math.min(Math.max(t, COLD), WARM) - COLD) / (WARM - COLD);
  const r = Math.round(255 * amt);
  const g = Math.round(80 * amt);
  const b = Math.round(255 * (1 - amt));
  return `rgb(${r},${g},${b})`;
}

// --------------------------- device log -------------------------------
function requestLog() {
  if (!rxChar) return;
  $('logProgress').textContent = 'requesting…';
  clearTimeout(logTimer);
  logTimer = setTimeout(() => {           // no answer at all
    logCollect = null;
    $('logProgress').textContent = 'log request timed out — showing live-recorded data';
    log('History log request timed out; using live-recorded data', 'err');
    drawClimate();
  }, 10000);
  sendCmd('LOG');
}

function beginLogCollect(line) {
  const m = /N:(\d+)/.exec(line);
  const n = m ? parseInt(m[1], 10) : 0;
  logCollect = { n, rows: [] };
  clearTimeout(logTimer);
  logTimer = setTimeout(() => {           // stream started but never finished
    logCollect = null;
    $('logProgress').textContent = 'log transfer incomplete — showing live-recorded data';
    log('History log transfer incomplete; using live-recorded data', 'err');
    drawClimate();
  }, 20000);
  $('logProgress').textContent =
    n === 0 ? 'device log is empty' : `log: 0/${n} samples`;
}

function collectLogLine(line) {
  for (const rec of line.slice(2).split(';')) {
    if (!rec) continue;
    const f = rec.split(',');
    if (f.length < 3) continue;
    logCollect.rows.push([
      f[0] === 'x' ? null : parseFloat(f[0]),
      f[1] === 'x' ? null : parseFloat(f[1]),
      parseInt(f[2], 10) || 0,
    ]);
  }
  $('logProgress').textContent = `log: ${logCollect.rows.length}/${logCollect.n} samples`;
}

function finishLogCollect() {
  if (!logCollect) return;              // stray END without BEGIN
  clearTimeout(logTimer);
  const rows = logCollect.rows;
  const n = rows.length;
  const tNewest = Date.now();       // transfer lag ~seconds, negligible at 5-min step
  climateLog = rows.map((r, i) => ({
    t: tNewest - (n - 1 - i) * 300000,
    temp: r[0], hum: r[1], out: r[2],
  }));
  logCollect = null;
  $('logProgress').textContent =
    `log: ${n} samples, newest ${new Date(tNewest).toLocaleString()}`;
  log(`History log received: ${n} samples`, 'ok');
  drawClimate();
  drawPid();
}

// --------------------------- chart engine -----------------------------
function decimate(pts) {
  const MAX = 2000;
  if (pts.length <= MAX) return pts;
  const stride = Math.ceil(pts.length / MAX);
  const out = [];
  for (let i = 0; i < pts.length; i += stride) out.push(pts[i]);
  if (out[out.length - 1] !== pts[pts.length - 1]) out.push(pts[pts.length - 1]);
  return out;
}

function fmtX(ms, rangeMs) {
  const d = new Date(ms);
  const hm = String(d.getHours()).padStart(2, '0') + ':' +
             String(d.getMinutes()).padStart(2, '0');
  if (rangeMs <= 24 * 36e5) return hm;
  return String(d.getDate()).padStart(2, '0') + '.' +
         String(d.getMonth() + 1).padStart(2, '0') + ' ' + hm;
}

/* cfg: { rangeMs, axes: {l: 'auto'|[min,max]|null, r: ...}, unitL, unitR,
 *        series: [{color, side, width?, pts: [[x, y|null], ...]}], noDataMsg } */
function drawChart(canvas, cfg) {
  const dpr = window.devicePixelRatio || 1;
  const W = canvas.clientWidth, H = canvas.clientHeight;
  if (!W || !H) return;
  canvas.width = W * dpr;
  canvas.height = H * dpr;
  const ctx = canvas.getContext('2d');
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, W, H);
  ctx.font = '11px system-ui';

  const padL = 46, padR = 46, padT = 14, padB = 20;
  const iw = W - padL - padR, ih = H - padT - padB;

  let xMax = -Infinity;
  for (const s of cfg.series) for (const p of s.pts) if (p[0] > xMax) xMax = p[0];
  if (xMax === -Infinity) {
    ctx.fillStyle = '#8a95a5';
    ctx.fillText(cfg.noDataMsg || 'no data', padL, padT + 14);
    return;
  }
  const xMin = xMax - cfg.rangeMs;

  const extent = (side) => {
    const ax = cfg.axes[side];
    if (Array.isArray(ax)) return ax;
    let mn = Infinity, mx = -Infinity;
    for (const s of cfg.series) {
      if (s.side !== side) continue;
      for (const p of s.pts) {
        if (p[0] < xMin || p[1] === null) continue;
        if (p[1] < mn) mn = p[1];
        if (p[1] > mx) mx = p[1];
      }
    }
    if (mn === Infinity) return null;
    if (mn === mx) { mn -= 1; mx += 1; }
    const pad = (mx - mn) * 0.08;
    return [mn - pad, mx + pad];
  };
  const extL = extent('l'), extR = extent('r');

  // grid + axis labels
  ctx.strokeStyle = '#242c38';
  ctx.fillStyle = '#8a95a5';
  ctx.lineWidth = 1;
  const dec = (e) => { const sp = e[1] - e[0]; return sp < 5 ? 2 : sp < 50 ? 1 : 0; };
  for (let k = 0; k <= 4; k++) {
    const y = padT + ih * k / 4;
    ctx.beginPath(); ctx.moveTo(padL, y); ctx.lineTo(padL + iw, y); ctx.stroke();
    if (extL) ctx.fillText((extL[1] - (extL[1] - extL[0]) * k / 4).toFixed(dec(extL)), 4, y + 3);
    if (extR) {
      const t = (extR[1] - (extR[1] - extR[0]) * k / 4).toFixed(dec(extR));
      ctx.fillText(t, W - 4 - ctx.measureText(t).width, y + 3);
    }
  }
  for (let k = 0; k <= 5; k++) {
    const x = padL + iw * k / 5;
    ctx.beginPath(); ctx.moveTo(x, padT); ctx.lineTo(x, padT + ih); ctx.stroke();
    const t = fmtX(xMin + cfg.rangeMs * k / 5, cfg.rangeMs);
    const tx = Math.min(Math.max(x - ctx.measureText(t).width / 2, 2),
                        W - ctx.measureText(t).width - 2);
    ctx.fillText(t, tx, H - 6);
  }
  if (cfg.unitL) ctx.fillText(cfg.unitL, 4, 10);
  if (cfg.unitR) ctx.fillText(cfg.unitR, W - 4 - ctx.measureText(cfg.unitR).width, 10);

  // data lines (null y = gap)
  for (const s of cfg.series) {
    const ext = s.side === 'l' ? extL : extR;
    if (!ext) continue;
    ctx.strokeStyle = s.color;
    ctx.lineWidth = s.width || 1.5;
    ctx.beginPath();
    let pen = false;
    for (const p of decimate(s.pts)) {
      if (p[0] < xMin) continue;
      if (p[1] === null) { pen = false; continue; }
      const x = padL + (p[0] - xMin) / cfg.rangeMs * iw;
      const y = padT + (1 - (p[1] - ext[0]) / (ext[1] - ext[0])) * ih;
      if (pen) ctx.lineTo(x, y); else { ctx.moveTo(x, y); pen = true; }
    }
    ctx.stroke();
  }
}

function drawClimate() {
  // device log (5-min, 7 days) merged with the live-recorded tail (2 s)
  const byTime = (a, b) => a.concat(b).sort((x, y) => x[0] - y[0]);
  drawChart($('climateChart'), {
    rangeMs: climateRange,
    axes: { l: 'auto', r: [0, 100] },
    unitL: '°C', unitR: '%',
    noDataMsg: 'no data yet — connect to record live data or load the device log',
    series: [
      { color: '#ff7043', side: 'l',
        pts: byTime(climateLog.map(s => [s.t, s.temp]), liveClimate.map(r => [r[0], r[1]])) },
      { color: '#4fc3f7', side: 'r',
        pts: byTime(climateLog.map(s => [s.t, s.hum]), liveClimate.map(r => [r[0], r[2]])) },
    ],
  });
}

function drawPid() {
  const liveP = liveSeries.map(r => [r[0], r[1]]);
  const liveI = liveSeries.map(r => [r[0], r[2]]);
  const liveD = liveSeries.map(r => [r[0], r[3]]);
  // output = full device log + higher-resolution live tail, merged by time
  const out = climateLog.map(s => [s.t, s.out])
    .concat(liveSeries.map(r => [r[0], r[4]]))
    .sort((a, b) => a[0] - b[0]);
  drawChart($('pidChart'), {
    rangeMs: pidRange,
    axes: { l: 'auto', r: [0, 255] },
    unitL: 'term', unitR: 'duty',
    noDataMsg: 'no data yet — connect and wait for telemetry',
    series: [
      { color: '#3b9eff', side: 'l', pts: liveP },
      { color: '#35c26e', side: 'l', pts: liveI },
      { color: '#e0b455', side: 'l', pts: liveD },
      { color: '#c8d0dc', side: 'r', pts: out, width: 1.2 },
    ],
  });
}

// ----------------------------- UI wiring ------------------------------
function numField(id) {
  const v = parseFloat($(id).value);
  return Number.isFinite(v) ? v : null;
}

// Xp / Ti / Td equivalents of the K-form coefficients.
function fmtSecs(v) { return v >= 180 ? (v / 60).toFixed(1) + ' min' : v.toFixed(1) + ' s'; }
function updatePidEquiv() {
  const kp = numField('fKp'), ki = numField('fKi'), kd = numField('fKd');
  $('vXp').textContent = (kp === null) ? '--' : (kp > 0 ? (255 / kp).toFixed(1) + ' °C' : '∞');
  $('vTi').textContent = (kp === null || ki === null) ? '--' : (ki > 0 ? fmtSecs(kp / ki) : '∞');
  $('vTd').textContent = (kp === null || kd === null || kp <= 0) ? '--' : fmtSecs(kd / kp);
}
['fKp', 'fKi', 'fKd'].forEach(id => $(id).addEventListener('input', updatePidEquiv));

$('btnConnect').addEventListener('click', () => {
  if (device && device.gatt.connected) device.gatt.disconnect();
  else connect();
});

document.querySelectorAll('[data-cmd]').forEach((b) =>
  b.addEventListener('click', () => sendCmd(b.dataset.cmd)));

$('btnPid').addEventListener('click', () => sendCmd(pidOn ? 'PID:0' : 'PID:1'));

$('btnApplyTh').addEventListener('click', async () => {
  const cmds = [];
  const tlow = numField('fTlow'), thigh = numField('fThigh');
  const hlow = numField('fHlow'), hhigh = numField('fHhigh');
  if (tlow  !== null) cmds.push('TLOW:'  + tlow);
  if (thigh !== null) cmds.push('THIGH:' + thigh);
  if (hlow  !== null) cmds.push('HLOW:'  + hlow);
  if (hhigh !== null) cmds.push('HHIGH:' + hhigh);
  for (const c of cmds) await sendCmd(c);
});

$('btnApplyPid').addEventListener('click', async () => {
  const cmds = [];
  const kp = numField('fKp'), ki = numField('fKi'), kd = numField('fKd');
  if (kp !== null) cmds.push('KP:' + kp);
  if (ki !== null) cmds.push('KI:' + ki);
  if (kd !== null) cmds.push('KD:' + kd);
  for (const c of cmds) await sendCmd(c);
});

$('btnSave').addEventListener('click', () => sendCmd('SAVE'));

$('btnLoadLog').addEventListener('click', requestLog);

// range buttons (two independent bars: data-target="climate" | "pid")
document.querySelectorAll('.rangebar').forEach((bar) => {
  const target = bar.dataset.target;
  bar.querySelectorAll('button').forEach((b) =>
    b.addEventListener('click', () => {
      bar.querySelectorAll('button').forEach((x) => x.classList.toggle('active', x === b));
      if (target === 'climate') { climateRange = RANGES[b.dataset.r]; drawClimate(); }
      else                      { pidRange = RANGES[b.dataset.r]; drawPid(); }
    }));
});

window.addEventListener('resize', () => { drawClimate(); drawPid(); });

// --------------------------- browser check ----------------------------
if (!navigator.bluetooth) {
  $('webbleWarn').hidden = false;
  $('btnConnect').disabled = true;
}

drawClimate();
drawPid();
