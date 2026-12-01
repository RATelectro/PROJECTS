/* Firmware 3.0 panels: device settings, extended LED, per-layer LED,
 * palettes, multikey. Talks to the keyboard through the shared serial
 * client exposed by app.js as window.MKUI. */
(function () {
  const $ = (sel) => document.querySelector(sel);
  const ui = () => window.MKUI;

  function toast(msg, kind) { if (ui()) ui().toast(msg, kind || 'info'); }
  function client() { return ui() ? ui().client : null; }

  async function send(cmd, opts) {
    const c = client();
    if (!c || !c.port) { toast('Not connected', 'error'); throw new Error('not connected'); }
    return c.send(cmd, opts || {});
  }

  function num(el, fallback) {
    const v = parseInt(el.value, 10);
    return Number.isFinite(v) ? v : fallback;
  }

  // Nonlinear (gamma) fader: slider position -> perceptual value.
  const gamma = (s) => Math.round((s * s) / 255);
  const invGamma = (v) => Math.round(Math.sqrt(Math.max(0, v) * 255));

  function wireFader(input, label, initial) {
    const update = () => { label.textContent = gamma(num(input, 0)); };
    input.value = invGamma(initial);
    input.addEventListener('input', update);
    update();
  }

  function hexToRgb(hex) {
    const m = /^#?([0-9a-f]{2})([0-9a-f]{2})([0-9a-f]{2})$/i.exec(hex || '');
    return m ? [parseInt(m[1], 16), parseInt(m[2], 16), parseInt(m[3], 16)] : [0, 0, 0];
  }
  const rgbToHex = (r, g, b) =>
    '#' + [r, g, b].map((v) => Math.max(0, Math.min(255, v)).toString(16).padStart(2, '0')).join('');

  // ------------------------------------------------------------------
  // Device settings
  const NAV_NAMES = ['UP', 'LEFT', 'RIGHT', 'DOWN', 'ENTER'];

  function parseGlobals(line) {
    const out = {};
    const m = /^OK GLOBAL /.exec(line);
    if (!m) return null;
    for (const pair of line.slice(m[0].length).trim().split(/\s+/)) {
      const eq = pair.indexOf('=');
      if (eq > 0) out[pair.slice(0, eq)] = pair.slice(eq + 1);
    }
    return out;
  }

  function fillGlobals(g) {
    if (!g) return;
    $('#g-rollover').value = g.rollover || '0';
    $('#g-usb').value = g.usb || '1';
    $('#g-bt').value = g.bt || '0';
    $('#g-btpower').value = g.bt_power || '3';
    $('#g-lang').value = g.lang || '0';
    $('#g-oledsleep').value = Math.round((parseInt(g.oled_sleep, 10) || 0) / 1000);
    $('#g-bootmenu').value = g.boot || '1';
    $('#g-boottime').value = g.boot_ms || '2000';
    $('#g-navbright').value = g.nav_bright || '30';
    const mk = g.mk === '1';
    const id = parseInt(g.mk_id, 10) || 0;
    $('#g-mk').value = mk ? (id === 0 ? 'master' : String(id)) : 'off';
    $('#g-mklayout').value = g.mk_layout || '0';
    $('#g-savechanges').checked = g.save_slave === '1';
    $('#g-showall').checked = g.show_all === '1';
    const nav = (g.nav || '').split(',').map((s) => parseInt(s, 10) || 0);
    NAV_NAMES.forEach((name, i) => {
      const input = document.querySelector(`#g-nav-${i}`);
      if (input) input.value = nav[i] || 0;
    });
  }

  async function readGlobals() {
    try {
      const res = await send('GET GLOBAL', { timeoutMs: 5000 });
      fillGlobals(parseGlobals(res.lines[0]));
      toast('Settings read', 'success');
    } catch (e) { toast('GET GLOBAL failed: ' + e.message, 'error'); }
  }

  async function writeGlobals() {
    try {
      const cmds = [
        `SET GLOBAL ROLLOVER ${$('#g-rollover').value}`,
        `SET GLOBAL USB ${$('#g-usb').value === '0' ? 'HID' : 'CFG'}`,
        `SET GLOBAL BT ${$('#g-bt').value === '0' ? 'HID' : 'COM'}`,
        `SET GLOBAL BTPOWER ${num($('#g-btpower'), 3)}`,
        `SET GLOBAL LANG ${$('#g-lang').value}`,
        `SET GLOBAL OLEDSLEEP ${num($('#g-oledsleep'), 0)}`,
        `SET GLOBAL BOOTMENU ${$('#g-bootmenu').value}`,
        `SET GLOBAL BOOTTIME ${num($('#g-boottime'), 2000)}`,
        `SET GLOBAL NAVBRIGHT ${num($('#g-navbright'), 30)}`,
      ];
      const mkSel = $('#g-mk').value;
      cmds.push(`SET GLOBAL MK ${mkSel === 'off' ? 'OFF' : 'ON'}`);
      cmds.push(`SET GLOBAL MKID ${mkSel === 'off' || mkSel === 'master' ? 0 : mkSel}`);
      cmds.push(`SET GLOBAL MKLAYOUT ${num($('#g-mklayout'), 0)}`);
      cmds.push(`SET GLOBAL SAVECHANGES ${$('#g-savechanges').checked ? 'ON' : 'OFF'}`);
      cmds.push(`SET GLOBAL SHOWALL ${$('#g-showall').checked ? 'ON' : 'OFF'}`);
      const nav = NAV_NAMES.map((_, i) => num(document.querySelector(`#g-nav-${i}`), 0)).join(' ');
      cmds.push(`SET GLOBAL NAVKEYS ${nav}`);
      for (const cmd of cmds) await send(cmd);
      toast('Settings written', 'success');
    } catch (e) { toast('Write failed: ' + e.message, 'error'); }
  }

  // ------------------------------------------------------------------
  // Extended LED
  function parseLed(line) {
    const out = {};
    const m = /^OK LED /.exec(line);
    if (!m) return null;
    for (const pair of line.slice(m[0].length).trim().split(/\s+/)) {
      const eq = pair.indexOf('=');
      if (eq > 0) out[pair.slice(0, eq)] = pair.slice(eq + 1);
    }
    return out;
  }

  function fillLed3(s) {
    if (!s) return;
    wireFader($('#l3-brightness'), $('#l3-brightness-val'), parseInt(s.brightness, 10) || 0);
    wireFader($('#l3-backlight'), $('#l3-backlight-val'), parseInt(s.backlight, 10) || 0);
    $('#l3-mix').value = s.mix || '0';
    $('#l3-rate').value = s.rate === '50' ? '50' : '100';
    $('#l3-dither').value = s.dither === '0' ? '0' : '1';
    $('#l3-dither-bits').value = s.dither_bits || '0';
    $('#l3-dither-min').value = s.dither_min || '0';
    $('#l3-clock').value = s.clock === 'GRID' ? 'GRID' : 'MAX';
    $('#l3-jitter').value = s.jitter === '0' ? '0' : '1';
    $('#l3-fxspeed').value = s.fx_speed || '128';
    $('#l3-kpspeed').value = s.kp_speed || '128';
    $('#l3-kpcolor').value = s.kp_color || 'CYCLE';
    $('#l3-kpcolor-rgb').value = '#' + (s.kp_rgb || '00A0FF').toLowerCase();
    $('#l3-kpstep').value = s.kp_step || '47';
    $('#l3-slspeed').value = s.sleep_speed || '128';
    const bl = (s.backlight || '0#000000').split('#')[1] || '000000';
    $('#l3-backlight-color').value = '#' + bl;
    $('#l3-flash').value = s.flash || '1';
    $('#l3-flash-next').value = '#' + (s.next || '00A000');
    $('#l3-flash-prev').value = '#' + (s.prev || 'A03C00');
    $('#l3-flash-fade').value = s.fade || '700';
  }

  async function readLed3() {
    try {
      const res = await send('LED STATUS', { timeoutMs: 5000 });
      fillLed3(parseLed(res.lines[0]));
    } catch (e) { toast('LED STATUS failed: ' + e.message, 'error'); }
  }

  async function writeLed3() {
    try {
      const bl = hexToRgb($('#l3-backlight-color').value);
      const next = hexToRgb($('#l3-flash-next').value).join(' ');
      const prev = hexToRgb($('#l3-flash-prev').value).join(' ');
      const cmds = [
        `LED BRIGHTNESS ${gamma(num($('#l3-brightness'), 0))}`,
        `LED MIX ${$('#l3-mix').value}`,
        `LED RATE ${$('#l3-rate').value}`,
        `LED DITHER ${$('#l3-dither').value}`,
        `LED DITHERBITS ${$('#l3-dither-bits').value}`,
        `LED DITHERMIN ${num($('#l3-dither-min'), 0)}`,
        `LED CLOCK ${$('#l3-clock').value}`,
        `LED JITTER ${$('#l3-jitter').value}`,
        `LED SPEED EFFECT ${num($('#l3-fxspeed'), 128)}`,
        `LED SPEED KEYPRESS ${num($('#l3-kpspeed'), 128)}`,
        `LED KPCOLOR FIXED ${hexToRgb($('#l3-kpcolor-rgb').value).join(' ')}`,
        `LED KPCOLOR CYCLE ${num($('#l3-kpstep'), 47)}`,
        `LED KPCOLOR ${$('#l3-kpcolor').value}`,
        `LED SPEED SLEEP ${num($('#l3-slspeed'), 128)}`,
        `LED BACKLIGHT ${gamma(num($('#l3-backlight'), 0))} ${bl.join(' ')}`,
        `LED LAYERFLASH ${$('#l3-flash').value === '1' ? 'ON' : 'OFF'} ${next} ${prev} ${num($('#l3-flash-fade'), 700)}`,
      ];
      for (const cmd of cmds) await send(cmd);
      toast('LED settings written', 'success');
    } catch (e) { toast('LED write failed: ' + e.message, 'error'); }
  }

  // Per-layer LED
  function parseLedLayer(line) {
    const m = /^OK LEDLAYER layer=(\d+) brightness=(\d+) effect=(\d+) color=([0-9A-Fa-f]{6})/.exec(line);
    return m ? { layer: +m[1], brightness: +m[2], effect: +m[3], color: m[4] } : null;
  }

  async function readLedLayer() {
    try {
      const layer = num($('#l3-layer'), 0);
      const res = await send(`GET LEDLAYER ${layer}`);
      const s = parseLedLayer(res.lines[0]);
      if (!s) return;
      wireFader($('#l3-layer-bright'), $('#l3-layer-bright-val'), s.brightness);
      $('#l3-layer-effect').value = String(s.effect);
      $('#l3-layer-color').value = '#' + s.color;
    } catch (e) { toast('GET LEDLAYER failed: ' + e.message, 'error'); }
  }

  async function writeLedLayer() {
    try {
      const layer = num($('#l3-layer'), 0);
      const c = hexToRgb($('#l3-layer-color').value);
      await send(`LED LAYER ${layer} BRIGHT ${gamma(num($('#l3-layer-bright'), 255))}`);
      await send(`LED LAYER ${layer} EFFECT ${$('#l3-layer-effect').value}`);
      await send(`LED LAYER ${layer} COLOR ${c.join(' ')}`);
      toast('Layer LED written', 'success');
    } catch (e) { toast('Layer LED write failed: ' + e.message, 'error'); }
  }

  // ------------------------------------------------------------------
  // Palettes
  const PAL_NAMES = ['RAINBOW', 'HEAT', 'OCEAN', 'FOREST', 'SUNSET', 'CANDY', 'GRAPE',
    'MINT', 'GOLD', 'ICE', 'CORAL', 'LAGOON', 'MAGMA', 'VIOLET', 'NEON', 'RUST'];

  function buildPaletteUi() {
    const sel = $('#pal-index');
    sel.innerHTML = '';
    for (let i = 0; i < 16; ++i) {
      const opt = document.createElement('option');
      opt.value = String(i);
      opt.textContent = `${i + 1} ${PAL_NAMES[i]}`;
      sel.appendChild(opt);
    }
    const stops = $('#pal-stops');
    stops.innerHTML = '';
    for (let i = 0; i < 8; ++i) {
      const row = document.createElement('label');
      row.className = 'pal-stop field';
      row.innerHTML = `Stop ${i + 1} <input type="color" data-stop="${i}" disabled> <span class="mono stop-pos">${Math.round(i * 255 / 7)}</span>`;
      stops.appendChild(row);
    }
  }

  function fillPalette(lines) {
    const stops = {};
    for (const line of lines) {
      const m = /^STOP (\d+) (\d+) (\d+) (\d+)$/.exec(line);
      if (m) stops[+m[1]] = [+m[2], +m[3], +m[4]];
    }
    document.querySelectorAll('#pal-stops input[data-stop]').forEach((input) => {
      const i = +input.dataset.stop;
      if (stops[i]) {
        input.value = rgbToHex(stops[i][0], stops[i][1], stops[i][2]);
        input.disabled = false;
      } else {
        input.disabled = true;
      }
    });
  }

  async function readPalette() {
    try {
      const res = await send(`GET PALETTE ${$('#pal-index').value}`, { ends: 1, timeoutMs: 5000 });
      fillPalette(res.lines);
    } catch (e) { toast('GET PALETTE failed: ' + e.message, 'error'); }
  }

  async function writePalette() {
    try {
      const index = $('#pal-index').value;
      for (const input of document.querySelectorAll('#pal-stops input[data-stop]')) {
        if (input.disabled) continue;
        const c = hexToRgb(input.value);
        await send(`SET PALETTE ${index} ${input.dataset.stop} ${c.join(' ')}`);
      }
      toast('Palette written', 'success');
    } catch (e) { toast('Palette write failed: ' + e.message, 'error'); }
  }

  // ------------------------------------------------------------------
  // Fixed colour palettes for the on-device picker (SWATCH) + picker FX (UI)
  const SWATCH_COUNT = 8;
  const SWATCH_COLORS = 35;
  const swatchCache = {};

  function buildSwatchUi() {
    const sel = $('#sw-index');
    if (!sel) return;
    sel.innerHTML = '';
    for (let i = 0; i < SWATCH_COUNT; ++i) {
      const opt = document.createElement('option');
      opt.value = String(i);
      opt.textContent = String(i + 1);
      sel.appendChild(opt);
    }
    const grid = $('#sw-grid');
    grid.innerHTML = '';
    for (let i = 0; i < SWATCH_COLORS; ++i) {
      const cell = document.createElement('label');
      cell.className = 'swatch-cell';
      cell.title = `Key ${i + 1}`;
      cell.innerHTML = `<input type="color" data-sw="${i}" value="#000000"><span>${i + 1}</span>`;
      grid.appendChild(cell);
    }
    $('#sw-count').addEventListener('input', markSwatchUsage);
  }

  function markSwatchUsage() {
    const count = Math.max(0, Math.min(SWATCH_COLORS, num($('#sw-count'), SWATCH_COLORS)));
    document.querySelectorAll('#sw-grid .swatch-cell').forEach((cell, i) => {
      cell.classList.toggle('unused', i >= count);
    });
  }

  function parseSwatch(line) {
    const m = /^OK SWATCH index=(\d+) count=(\d+) name=(\S*) colors=([0-9A-Fa-f]*)\s*$/.exec(line || '');
    if (!m) return null;
    const colors = [];
    for (let i = 0; i + 6 <= m[4].length; i += 6) colors.push('#' + m[4].slice(i, i + 6).toLowerCase());
    return { index: +m[1], count: +m[2], name: m[3] === '-' ? '' : m[3], colors };
  }

  function showSwatch(s) {
    $('#sw-name').value = s.name;
    $('#sw-count').value = s.count;
    document.querySelectorAll('#sw-grid input[data-sw]').forEach((input) => {
      const i = +input.dataset.sw;
      if (s.colors[i]) input.value = s.colors[i];
    });
    const opt = $('#sw-index').options[s.index];
    if (opt) opt.textContent = `${s.index + 1} ${s.name}`;
    markSwatchUsage();
  }

  async function readSwatch() {
    try {
      const index = +$('#sw-index').value;
      const res = await send(`GET SWATCH ${index}`, { timeoutMs: 5000 });
      const s = parseSwatch(res.lines[0]);
      if (!s) throw new Error('unexpected reply');
      swatchCache[index] = s;
      showSwatch(s);
    } catch (e) { toast('GET SWATCH failed: ' + e.message, 'error'); }
  }

  async function readAllSwatchNames() {
    for (let i = 0; i < SWATCH_COUNT; ++i) {
      try {
        const res = await send(`GET SWATCH ${i}`, { timeoutMs: 5000 });
        const s = parseSwatch(res.lines[0]);
        if (s) {
          swatchCache[i] = s;
          $('#sw-index').options[i].textContent = `${i + 1} ${s.name}`;
        }
      } catch (_) { return; }
    }
    const current = swatchCache[+$('#sw-index').value];
    if (current) showSwatch(current);
  }

  async function writeSwatch() {
    try {
      const index = +$('#sw-index').value;
      const count = Math.max(0, Math.min(SWATCH_COLORS, num($('#sw-count'), SWATCH_COLORS)));
      const name = ($('#sw-name').value || '').trim().toUpperCase().replace(/[^A-Z0-9_-]/g, '_').slice(0, 9);
      let hex = '';
      document.querySelectorAll('#sw-grid input[data-sw]').forEach((input) => {
        if (+input.dataset.sw < count) hex += input.value.replace('#', '').toUpperCase();
      });
      if (name) await send(`SET SWATCH ${index} NAME ${name}`);
      await send(`SET SWATCH ${index} COLORS ${hex}`);
      toast(`Palette ${index + 1} written`, 'success');
      await readSwatch();
    } catch (e) { toast('Palette write failed: ' + e.message, 'error'); }
  }

  async function resetSwatches() {
    try {
      await send('SWATCH RESET');
      toast('Fixed palettes reset to factory', 'success');
      await readAllSwatchNames();
    } catch (e) { toast('SWATCH RESET failed: ' + e.message, 'error'); }
  }

  function fillHues() {
    const count = Math.max(1, Math.min(SWATCH_COLORS, num($('#sw-count'), SWATCH_COLORS)));
    document.querySelectorAll('#sw-grid input[data-sw]').forEach((input) => {
      const i = +input.dataset.sw;
      if (i >= count) return;
      const h = (i / count) * 360;
      const f = (n) => {
        const k = (n + h / 60) % 6;
        return Math.round(255 * (1 - Math.max(0, Math.min(k, 4 - k, 1))));
      };
      input.value = rgbToHex(f(5), f(3), f(1));
    });
  }

  function fillFade() {
    const count = Math.max(2, Math.min(SWATCH_COLORS, num($('#sw-count'), SWATCH_COLORS)));
    const inputs = Array.from(document.querySelectorAll('#sw-grid input[data-sw]'));
    const a = hexToRgb(inputs[0].value);
    const b = hexToRgb(inputs[count - 1].value);
    for (let i = 0; i < count; ++i) {
      const t = i / (count - 1);
      inputs[i].value = rgbToHex(...a.map((v, c) => Math.round(v + (b[c] - v) * t)));
    }
  }

  const UI_FIELDS = [
    ['ui-sel-min', 'sel_min', 'SEL_MIN'], ['ui-sel-max', 'sel_max', 'SEL_MAX'], ['ui-sel-ms', 'sel_ms', 'SEL_MS'],
    ['ui-nav-bright', 'nav_bright', 'NAV_BRIGHT'], ['ui-nav-hue', 'nav_hue', 'NAV_HUE'],
    ['ui-nav-ms', 'nav_ms', 'NAV_MS'], ['ui-nav-every', 'nav_every', 'NAV_EVERY'],
  ];

  async function readUiFx() {
    try {
      const res = await send('GET UI', { timeoutMs: 5000 });
      const line = res.lines[0] || '';
      for (const [id, key] of UI_FIELDS) {
        const m = new RegExp(`\\b${key}=(\\d+)`).exec(line);
        if (m) $('#' + id).value = m[1];
      }
    } catch (e) { toast('GET UI failed: ' + e.message, 'error'); }
  }

  async function writeUiFx() {
    try {
      for (const [id, , field] of UI_FIELDS) {
        const el = $('#' + id);
        if (el.value === '') continue;
        await send(`SET UI ${field} ${num(el, 0)}`);
      }
      toast('Picker LED effects written', 'success');
    } catch (e) { toast('SET UI failed: ' + e.message, 'error'); }
  }

  // ------------------------------------------------------------------
  // Multikey slots
  function buildSlots() {
    const root = $('#mk-slots');
    if (!root) return;
    root.innerHTML = '';
    for (let i = 0; i < 6; ++i) {
      const save = document.createElement('button');
      save.className = 'btn small needs-conn';
      save.textContent = `SAVE ${i + 1}`;
      save.onclick = async () => {
        try { await send(`MULTIKEY SLOT SAVE ${i + 1}`); toast(`Multikey slot ${i + 1} saved`, 'success'); }
        catch (e) { toast(e.message, 'error'); }
      };
      const load = document.createElement('button');
      load.className = 'btn small needs-conn';
      load.textContent = `LOAD ${i + 1}`;
      load.onclick = async () => {
        try { await send(`MULTIKEY SLOT LOAD ${i + 1}`); toast(`Multikey slot ${i + 1} loaded`, 'success'); }
        catch (e) { toast(e.message, 'error'); }
      };
      root.appendChild(save);
      root.appendChild(load);
    }
  }

  // ------------------------------------------------------------------
  function wire() {
    if (!ui()) return; // app.js failed to load; nothing to attach to.

    buildPaletteUi();
    buildSwatchUi();
    buildSlots();

    // Nav key inputs
    const navRoot = $('#g-navkeys');
    NAV_NAMES.forEach((name, i) => {
      const label = document.createElement('label');
      label.className = 'field';
      label.innerHTML = `${name} key <input id="g-nav-${i}" type="number" min="0" max="34" step="1" style="width:5em">`;
      navRoot.appendChild(label);
    });

    // Layer select for per-layer LED
    const layerSel = $('#l3-layer');
    layerSel.innerHTML = '';
    const layers = Math.max(1, ui().layerCount ? ui().layerCount() : 8);
    for (let i = 0; i < layers; ++i) {
      const opt = document.createElement('option');
      opt.value = String(i);
      opt.textContent = `${i + 1} ${ui().layerName ? ui().layerName(i) || '' : ''}`;
      layerSel.appendChild(opt);
    }

    $('#btn-globals-read').onclick = readGlobals;
    $('#btn-globals-write').onclick = writeGlobals;
    $('#btn-led3-read').onclick = readLed3;
    $('#btn-led3-write').onclick = writeLed3;
    $('#btn-led3-layer-write').onclick = writeLedLayer;
    layerSel.onchange = readLedLayer;
    $('#btn-pal-read').onclick = readPalette;
    $('#btn-pal-write').onclick = writePalette;
    $('#pal-index').onchange = () => { };
    $('#sw-index').onchange = () => {
      const cached = swatchCache[+$('#sw-index').value];
      if (cached) showSwatch(cached); else readSwatch();
    };
    $('#btn-sw-read').onclick = readAllSwatchNames;
    $('#btn-sw-write').onclick = writeSwatch;
    $('#btn-sw-reset').onclick = resetSwatches;
    $('#btn-sw-hues').onclick = fillHues;
    $('#btn-sw-fade').onclick = fillFade;
    $('#btn-ui-read').onclick = readUiFx;
    $('#btn-ui-write').onclick = writeUiFx;
    $('#btn-mk-push').onclick = async () => {
      try { await send('MULTIKEY PUSH'); toast('Config pushed to slaves', 'success'); }
      catch (e) { toast(e.message, 'error'); }
    };

    wireFader($('#l3-brightness'), $('#l3-brightness-val'), 50);
    wireFader($('#l3-backlight'), $('#l3-backlight-val'), 0);
    wireFader($('#l3-layer-bright'), $('#l3-layer-bright-val'), 255);
  }

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', wire);
  } else {
    wire();
  }
})();
