/* Protocol-2 device settings, LED, palette, and firmware preset panels. */
(function () {
  const $ = (sel) => document.querySelector(sel);
  const ui = () => window.MKUI;
  const MK = window.MK;
  const paletteDrafts = {};

  function toast(msg, kind) { if (ui()) ui().toast(msg, kind || 'info'); }
  function client() { return ui() ? ui().client : null; }

  async function send(cmd, opts) {
    if (!ui() || !ui().ensureConnected()) throw new Error('not connected');
    return client().send(cmd, opts || {});
  }

  function num(el, fallback) {
    const v = parseInt(el.value, 10);
    return Number.isFinite(v) ? v : fallback;
  }

  const gamma = (s) => Math.round((s * s) / 255);
  const invGamma = (v) => Math.round(Math.sqrt(Math.max(0, v) * 255));

  function wireFader(input, label, initial) {
    const update = () => { label.textContent = gamma(num(input, 0)); };
    if (!input.dataset.wired) {
      input.addEventListener('input', update);
      input.dataset.wired = '1';
    }
    input.value = invGamma(initial);
    update();
  }

  function hexToRgb(hex) {
    const m = /^#?([0-9a-f]{2})([0-9a-f]{2})([0-9a-f]{2})$/i.exec(hex || '');
    return m ? [parseInt(m[1], 16), parseInt(m[2], 16), parseInt(m[3], 16)] : [0, 0, 0];
  }

  const NAV_NAMES = ['UP', 'RIGHT', 'LEFT', 'DOWN', 'ENTER'];

  function fillGlobals(g) {
    if (!g) return;
    $('#g-rollover').value = g.rollover;
    $('#g-usb').value = g.usb;
    $('#g-bt').value = g.bt;
    $('#g-btpower').value = g.bt_power;
    $('#g-lang').value = g.lang;
    $('#g-oledsleep').value = Math.round(+g.oled_sleep / 1000);
    $('#g-oledbright').value = g.oled_bright;
    $('#g-bootmenu').value = g.boot;
    $('#g-menuhold').value = g.menu_hold;
    $('#g-boottime').value = g.boot_ms;
    $('#g-navbright').value = g.nav_bright;
    const mk = g.mk === '1';
    $('#g-mk').value = mk ? (+g.mk_id === 0 ? 'master' : g.mk_id) : 'off';
    $('#g-mklayout').value = g.mk_layout;
    $('#g-savechanges').checked = g.save_slave === '1';
    $('#g-showall').checked = g.show_all === '1';
    const nav = g.nav.split(',').map((s) => ui().matrixToPicture(+s) + 1);
    nav.forEach((pictureKey, i) => { $('#g-nav-' + i).value = pictureKey; });
  }

  async function readGlobals() {
    try {
      const globals = MK.parseGlobals((await send('GET GLOBAL', { timeoutMs: 5000 })).lines[0]);
      if (!globals) throw new Error('unexpected reply');
      ui().state().globals = globals;
      fillGlobals(globals);
      toast('Settings read', 'success');
    } catch (e) { toast('GET GLOBAL failed: ' + e.message, 'error'); }
  }

  async function writeGlobals() {
    try {
      const mkSel = $('#g-mk').value;
      const commands = [
        `SET GLOBAL ROLLOVER ${$('#g-rollover').value}`,
        `SET GLOBAL USB ${$('#g-usb').value}`,
        `SET GLOBAL BT ${$('#g-bt').value}`,
        `SET GLOBAL BTPOWER ${num($('#g-btpower'), 3)}`,
        `SET GLOBAL LANG ${$('#g-lang').value}`,
        `SET GLOBAL OLEDSLEEP ${num($('#g-oledsleep'), 0)}`,
        `SET GLOBAL OLEDBRIGHT ${num($('#g-oledbright'), 207)}`,
        `SET GLOBAL BOOTMENU ${$('#g-bootmenu').value}`,
        `SET GLOBAL MENUHOLD ${$('#g-menuhold').value}`,
        `SET GLOBAL BOOTTIME ${num($('#g-boottime'), 2000)}`,
        `SET GLOBAL NAVBRIGHT ${num($('#g-navbright'), 128)}`,
        `SET GLOBAL MK ${mkSel === 'off' ? 'OFF' : 'ON'}`,
        `SET GLOBAL MKID ${mkSel === 'off' || mkSel === 'master' ? 0 : mkSel}`,
        `SET GLOBAL MKLAYOUT ${num($('#g-mklayout'), 0)}`,
        `SET GLOBAL SAVECHANGES ${$('#g-savechanges').checked ? 'ON' : 'OFF'}`,
        `SET GLOBAL SHOWALL ${$('#g-showall').checked ? 'ON' : 'OFF'}`,
      ];
      const nav = NAV_NAMES.map((_, i) => {
        const picture = num($('#g-nav-' + i), 1);
        return ui().pictureToMatrix(Math.max(0, Math.min(34, picture - 1)));
      });
      commands.push(`SET GLOBAL NAVKEYS ${nav.join(' ')}`);
      for (const command of commands) await send(command);
      await readGlobals();
      toast('Settings written', 'success');
    } catch (e) { toast('Write failed: ' + e.message, 'error'); }
  }

  function fillLed3(led) {
    if (!led || !led.values) return;
    const s = led.values;
    wireFader($('#l3-brightness'), $('#l3-brightness-val'), +s.brightness);
    wireFader($('#l3-backlight'), $('#l3-backlight-val'), +s.backlight.split('#')[0]);
    $('#l3-mix').value = s.mix;
    $('#l3-rate').value = s.rate;
    $('#l3-dither').value = s.dither;
    $('#l3-dither-bits').value = s.dither_bits;
    $('#l3-dither-min').value = s.dither_min;
    $('#l3-clock').value = s.clock;
    $('#l3-jitter').value = s.jitter;
    $('#l3-fxspeed').value = s.fx_speed;
    $('#l3-kpspeed').value = s.kp_speed;
    $('#l3-kpcolor').value = s.kp_color;
    $('#l3-kpcolor-rgb').value = '#' + s.kp_rgb.toLowerCase();
    $('#l3-kpstep').value = s.kp_step;
    $('#l3-slspeed').value = s.sleep_speed;
    $('#l3-backlight-color').value = '#' + s.backlight.split('#')[1].toLowerCase();
    $('#l3-flash').value = s.flash;
    $('#l3-flash-next').value = '#' + s.next.toLowerCase();
    $('#l3-flash-prev').value = '#' + s.prev.toLowerCase();
    $('#l3-flash-fade').value = s.fade;
    $('#l3-effective-bits').textContent = `Active: ${s.bits_now} bits · ${s.subframes} subframes/frame`;
  }

  async function readLed3() {
    try {
      const led = MK.parseLedStatus((await send('LED STATUS', { timeoutMs: 5000 })).lines[0]);
      if (!led) throw new Error('unexpected reply');
      ui().state().led = led;
      fillLed3(led);
      if (ui().paintLed) ui().paintLed();
    } catch (e) { toast('LED STATUS failed: ' + e.message, 'error'); }
  }

  async function writeLed3() {
    try {
      const bl = hexToRgb($('#l3-backlight-color').value);
      const next = hexToRgb($('#l3-flash-next').value).join(' ');
      const prev = hexToRgb($('#l3-flash-prev').value).join(' ');
      const commands = [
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
      for (const command of commands) await send(command);
      await readLed3();
      toast('LED settings written', 'success');
    } catch (e) { toast('LED write failed: ' + e.message, 'error'); }
  }

  function rebuildLayerOptions(state) {
    const select = $('#l3-layer');
    const selected = +select.value || 0;
    select.innerHTML = '';
    for (let layer = 0; layer < state.layerCount; ++layer) {
      const option = document.createElement('option');
      option.value = String(layer);
      option.textContent = `${layer + 1} ${state.layerNames[layer] || ''}`;
      select.appendChild(option);
    }
    select.value = String(Math.min(selected, Math.max(0, state.layerCount - 1)));
    const settings = state.layerLed[+select.value];
    if (settings) showLayerLed(settings);
  }

  function showLayerLed(s) {
    wireFader($('#l3-layer-bright'), $('#l3-layer-bright-val'), s.brightness);
    $('#l3-layer-effect').value = String(s.effect);
    $('#l3-layer-color').value = s.color;
  }

  async function readLedLayer() {
    try {
      const layer = num($('#l3-layer'), 0);
      const settings = MK.parseLedLayer((await send(`GET LEDLAYER ${layer}`)).lines[0]);
      if (!settings) throw new Error('unexpected reply');
      ui().state().layerLed[layer] = settings;
      showLayerLed(settings);
    } catch (e) { toast('GET LEDLAYER failed: ' + e.message, 'error'); }
  }

  async function writeLedLayer() {
    try {
      const layer = num($('#l3-layer'), 0);
      const settings = {
        layer,
        brightness: gamma(num($('#l3-layer-bright'), 255)),
        effect: +$('#l3-layer-effect').value,
        color: $('#l3-layer-color').value,
      };
      const commands = [
        `LED LAYER ${layer} BRIGHT ${settings.brightness}`,
        `LED LAYER ${layer} EFFECT ${settings.effect}`,
        `LED LAYER ${layer} COLOR ${hexToRgb(settings.color).join(' ')}`,
      ];
      for (const command of commands) await send(command);
      ui().state().layerLed[layer] = settings;
      toast('Layer LED written', 'success');
    } catch (e) { toast('Layer LED write failed: ' + e.message, 'error'); }
  }

  const PAL_NAMES = ['RAINBOW', 'HEAT', 'OCEAN', 'FOREST', 'SUNSET', 'CANDY', 'GRAPE',
    'MINT', 'GOLD', 'ICE', 'CORAL', 'LAGOON', 'MAGMA', 'VIOLET', 'NEON', 'RUST'];

  function buildPaletteUi() {
    const select = $('#pal-index');
    select.innerHTML = '';
    PAL_NAMES.forEach((name, index) => {
      const option = document.createElement('option');
      option.value = String(index);
      option.textContent = `${index + 1} ${name}`;
      select.appendChild(option);
    });
  }

  function currentPalette() {
    const index = +$('#pal-index').value;
    if (!paletteDrafts[index]) paletteDrafts[index] = { index, count: 0, colors: [] };
    return paletteDrafts[index];
  }

  function syncPaletteDraftFromUi() {
    const palette = paletteDrafts[+$('#pal-stops').dataset.index];
    if (!palette) return;
    palette.colors = Array.from(document.querySelectorAll('#pal-stops input[data-stop]'))
      .map((input) => input.value);
    palette.count = palette.colors.length;
  }

  function renderPalette() {
    const palette = currentPalette();
    palette.count = palette.colors.length;
    const root = $('#pal-stops');
    root.dataset.index = String(palette.index);
    root.innerHTML = '';
    palette.colors.forEach((color, index) => {
      const row = document.createElement('label');
      row.className = 'pal-stop field';
      const position = palette.colors.length > 1 ? Math.round(index * 255 / (palette.colors.length - 1)) : 0;
      row.innerHTML = `Stop ${index + 1} <input type="color" data-stop="${index}" value="${color}"> <span class="mono stop-pos">${position}</span>`;
      root.appendChild(row);
    });
    if (!palette.colors.length) root.textContent = 'Empty palette — Add stops or Write to keep it empty.';
    $('#pal-count').textContent = `${palette.colors.length} stop(s)`;
    $('#btn-pal-delete').disabled = palette.colors.length <= 2;
    $('#btn-pal-add').disabled = palette.colors.length >= 8;
  }

  function loadPaletteDrafts(palettes) {
    for (const palette of palettes || []) paletteDrafts[palette.index] = MK.clone(palette);
    renderPalette();
  }

  async function readPalette() {
    try {
      const index = +$('#pal-index').value;
      const palette = MK.parsePalette((await send(`GET PALETTE ${index}`, { ends: 1, timeoutMs: 5000 })).lines);
      if (!palette) throw new Error('unexpected reply');
      paletteDrafts[index] = palette;
      ui().state().palettes[index] = MK.clone(palette);
      renderPalette();
    } catch (e) { toast('GET PALETTE failed: ' + e.message, 'error'); }
  }

  async function writePalette() {
    try {
      const palette = currentPalette();
      syncPaletteDraftFromUi();
      await send(MK.paletteRestoreCommand(palette));
      ui().state().palettes[palette.index] = MK.clone(palette);
      toast('Palette written', 'success');
    } catch (e) { toast('Palette write failed: ' + e.message, 'error'); }
  }

  const SWATCH_COLORS = 35;

  function buildSwatchUi() {
    const select = $('#sw-index');
    select.innerHTML = '';
    for (let i = 0; i < 8; ++i) {
      const option = document.createElement('option');
      option.value = String(i);
      option.textContent = String(i + 1);
      select.appendChild(option);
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

  function showSwatch(s) {
    if (!s) return;
    $('#sw-name').value = s.name;
    $('#sw-count').value = s.count;
    document.querySelectorAll('#sw-grid input[data-sw]').forEach((input) => {
      const color = s.colors[+input.dataset.sw];
      if (color) input.value = color;
    });
    const option = $('#sw-index').options[s.index];
    if (option) option.textContent = `${s.index + 1} ${s.name || 'UNNAMED'}`;
    markSwatchUsage();
  }

  async function readSwatch(index) {
    const swatch = MK.parseSwatch((await send(`GET SWATCH ${index}`, { timeoutMs: 5000 })).lines[0]);
    if (!swatch) throw new Error('unexpected reply');
    ui().state().swatches[index] = swatch;
    return swatch;
  }

  async function readAllSwatches() {
    try {
      for (let index = 0; index < 8; ++index) await readSwatch(index);
      showSwatch(ui().state().swatches[+$('#sw-index').value]);
      toast('Fixed palettes read', 'success');
    } catch (e) { toast('GET SWATCH failed: ' + e.message, 'error'); }
  }

  async function writeSwatch() {
    try {
      const index = +$('#sw-index').value;
      const count = Math.max(0, Math.min(SWATCH_COLORS, num($('#sw-count'), SWATCH_COLORS)));
      const colors = [];
      document.querySelectorAll('#sw-grid input[data-sw]').forEach((input) => {
        if (+input.dataset.sw < count) colors.push(input.value);
      });
      const swatch = {
        index, count, colors,
        name: ($('#sw-name').value || '').trim().toUpperCase().replace(/[^A-Z0-9_-]/g, '_').slice(0, 9),
      };
      for (const command of MK.swatchRestoreCommands(swatch)) await send(command);
      ui().state().swatches[index] = await readSwatch(index);
      showSwatch(ui().state().swatches[index]);
      toast(`Palette ${index + 1} written`, 'success');
    } catch (e) { toast('Palette write failed: ' + e.message, 'error'); }
  }

  async function resetSwatches() {
    try {
      if (!await ui().uiConfirm('Reset all eight fixed palettes to factory defaults?', 'Reset', true)) return;
      await send('SWATCH RESET');
      await readAllSwatches();
      toast('Fixed palettes reset to factory', 'success');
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
      input.value = MK.rgbToHex(f(5), f(3), f(1));
    });
  }

  function fillFade() {
    const count = Math.max(2, Math.min(SWATCH_COLORS, num($('#sw-count'), SWATCH_COLORS)));
    const inputs = Array.from(document.querySelectorAll('#sw-grid input[data-sw]'));
    const a = hexToRgb(inputs[0].value);
    const b = hexToRgb(inputs[count - 1].value);
    for (let i = 0; i < count; ++i) {
      const t = i / (count - 1);
      inputs[i].value = MK.rgbToHex(...a.map((v, c) => Math.round(v + (b[c] - v) * t)));
    }
  }

  const UI_FIELDS = [
    ['ui-sel-min', 'sel_min', 'SEL_MIN'], ['ui-sel-max', 'sel_max', 'SEL_MAX'], ['ui-sel-ms', 'sel_ms', 'SEL_MS'],
    ['ui-nav-bright', 'nav_bright', 'NAV_BRIGHT'], ['ui-nav-hue', 'nav_hue', 'NAV_HUE'],
    ['ui-nav-ms', 'nav_ms', 'NAV_MS'], ['ui-nav-every', 'nav_every', 'NAV_EVERY'],
  ];

  function fillUi(values) {
    if (!values) return;
    for (const [id, key] of UI_FIELDS) $('#' + id).value = values[key];
  }

  async function readUiFx() {
    try {
      const values = MK.parseUi((await send('GET UI', { timeoutMs: 5000 })).lines[0]);
      if (!values) throw new Error('unexpected reply');
      ui().state().ui = values;
      fillUi(values);
    } catch (e) { toast('GET UI failed: ' + e.message, 'error'); }
  }

  async function writeUiFx() {
    try {
      for (const [id, , field] of UI_FIELDS) await send(`SET UI ${field} ${num($('#' + id), 0)}`);
      await readUiFx();
      toast('Picker LED effects written', 'success');
    } catch (e) { toast('SET UI failed: ' + e.message, 'error'); }
  }

  async function reloadAfterSlot(message) {
    await ui().reload();
    toast(message, 'success');
  }

  function buildSlots() {
    const root = $('#mk-slots');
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
        try { await send(`MULTIKEY SLOT LOAD ${i + 1}`); await reloadAfterSlot(`Multikey slot ${i + 1} loaded`); }
        catch (e) { toast(e.message, 'error'); }
      };
      root.append(save, load);
    }
  }

  function buildFirmwarePresets() {
    const root = $('#fw-preset-slots');
    root.innerHTML = '';
    for (let i = 0; i < 6; ++i) {
      const row = document.createElement('div');
      row.className = 'row wrap fw-preset-row';
      const status = document.createElement('span');
      status.id = `fw-preset-status-${i}`;
      status.className = 'mono';
      status.textContent = `Slot ${i + 1}: ?`;
      const save = document.createElement('button');
      save.className = 'btn small needs-conn';
      save.textContent = 'Save';
      save.onclick = async () => {
        try {
          if (!await ui().uiConfirm(`Overwrite firmware preset slot ${i + 1} with the current global and LED settings?`, 'Save', true)) return;
          await send(`PRESET SAVE ${i + 1}`);
          await readFirmwarePresets();
          toast(`Firmware preset ${i + 1} saved`, 'success');
        } catch (e) { toast(e.message, 'error'); }
      };
      const load = document.createElement('button');
      load.className = 'btn small needs-conn';
      load.textContent = 'Load';
      load.onclick = async () => {
        try {
          if (!await ui().uiConfirm(`Load firmware preset slot ${i + 1}? Current global and LED settings will be replaced.`, 'Load', false)) return;
          await send(`PRESET LOAD ${i + 1}`);
          await reloadAfterSlot(`Firmware preset ${i + 1} loaded`);
        } catch (e) { toast(e.message, 'error'); }
      };
      row.append(status, save, load);
      root.appendChild(row);
    }
  }

  async function readFirmwarePresets() {
    try {
      const res = await send('PRESET LIST', { ends: 1, timeoutMs: 5000 });
      const occupied = [];
      for (const line of res.lines) {
        const match = /^SLOT (\d+) (SET|EMPTY)$/.exec(line);
        if (match) occupied[+match[1] - 1] = match[2] === 'SET';
      }
      for (let i = 0; i < 6; ++i) {
        $(`#fw-preset-status-${i}`).textContent = `Slot ${i + 1}: ${occupied[i] === undefined ? '?' : occupied[i] ? 'SET' : 'EMPTY'}`;
      }
    } catch (e) { toast('PRESET LIST failed: ' + e.message, 'error'); }
  }

  function refresh(state) {
    fillGlobals(state.globals);
    fillLed3(state.led);
    rebuildLayerOptions(state);
    loadPaletteDrafts(state.palettes);
    const index = +$('#sw-index').value || 0;
    for (const swatch of state.swatches || []) {
      const option = $('#sw-index').options[swatch.index];
      if (option) option.textContent = `${swatch.index + 1} ${swatch.name || 'UNNAMED'}`;
    }
    showSwatch(state.swatches[index]);
    fillUi(state.ui);
  }

  function wire() {
    if (!ui()) return;
    buildPaletteUi();
    buildSwatchUi();
    buildSlots();
    buildFirmwarePresets();

    const navRoot = $('#g-navkeys');
    NAV_NAMES.forEach((name, i) => {
      const label = document.createElement('label');
      label.className = 'field';
      label.innerHTML = `${name} picture key <input id="g-nav-${i}" type="number" min="1" max="35" step="1" style="width:5em">`;
      navRoot.appendChild(label);
    });

    $('#btn-globals-read').onclick = readGlobals;
    $('#btn-globals-write').onclick = writeGlobals;
    $('#btn-led3-read').onclick = readLed3;
    $('#btn-led3-write').onclick = writeLed3;
    $('#btn-led3-layer-write').onclick = writeLedLayer;
    $('#l3-layer').onchange = readLedLayer;
    $('#btn-pal-read').onclick = readPalette;
    $('#btn-pal-write').onclick = writePalette;
    $('#pal-index').onchange = () => { syncPaletteDraftFromUi(); renderPalette(); };
    $('#btn-pal-add').onclick = () => {
      syncPaletteDraftFromUi();
      const palette = currentPalette();
      if (!palette.colors.length) palette.colors.push('#000000', '#ffffff');
      else if (palette.colors.length < 8) palette.colors.push(palette.colors[palette.colors.length - 1]);
      renderPalette();
    };
    $('#btn-pal-delete').onclick = () => {
      syncPaletteDraftFromUi();
      currentPalette().colors.pop();
      currentPalette().count = currentPalette().colors.length;
      renderPalette();
    };
    $('#btn-pal-clear').onclick = () => { currentPalette().colors = []; renderPalette(); };
    $('#sw-index').onchange = () => showSwatch(ui().state().swatches[+$('#sw-index').value]);
    $('#btn-sw-read').onclick = readAllSwatches;
    $('#btn-sw-write').onclick = writeSwatch;
    $('#btn-sw-reset').onclick = resetSwatches;
    $('#btn-sw-hues').onclick = fillHues;
    $('#btn-sw-fade').onclick = fillFade;
    $('#btn-ui-read').onclick = readUiFx;
    $('#btn-ui-write').onclick = writeUiFx;
    $('#btn-fw-presets-read').onclick = readFirmwarePresets;
    $('.tab[data-tab="presets"]').addEventListener('click', () => {
      if (client() && client().port) readFirmwarePresets();
    });
    $('#btn-mk-push').onclick = async () => {
      try { await send('MULTIKEY PUSH'); toast('Config pushed to slaves', 'success'); }
      catch (e) { toast(e.message, 'error'); }
    };

    wireFader($('#l3-brightness'), $('#l3-brightness-val'), 50);
    wireFader($('#l3-backlight'), $('#l3-backlight-val'), 0);
    wireFader($('#l3-layer-bright'), $('#l3-layer-bright-val'), 255);
    window.MKConfigUI = { refresh, readFirmwarePresets };
  }

  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', wire);
  else wire();
})();
