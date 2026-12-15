/* TEST-ONLY: protocol-2 firmware mock behind the Web Serial API surface. */
(function () {
  const ROWS = 7, COLS = 5, KEYS = 35, MAX_LAYERS = 8;
  const EFFECTS = ['OFF', 'STATIC', 'RAINBOW', 'BREATHE', 'CUSTOM'];
  const KEYPRESS = ['OFF', 'PULSE', 'SPARKLE', 'RIPPLE', 'CROSS', 'RING', 'FIREWORK', 'COMET', 'RAIN', 'HEARTBEAT', 'BLOOM', 'ORBIT', 'RAINBOW', 'STROBE'];
  const SLEEP = ['OFF', 'BREATHE', 'RAINBOW'];
  const clone = (value) => JSON.parse(JSON.stringify(value));
  const hex2 = (n) => n.toString(16).toUpperCase().padStart(2, '0');

  const PALETTES = [
    ['FF0000', 'FF8000', 'FFFF00', '00FF00', '00FFFF', '0000FF', '8000FF', 'FF0080'],
    ['200000', '800000', 'E02000', 'FF6000', 'FFB000', 'FFE080'],
    ['000020', '002060', '0040A0', '0080C0', '00C0C0', '80FFE0'],
    ['001800', '084808', '108010', '30B030', '70D040', 'C0F080'],
    ['301060', '7010A0', 'C02080', 'F04060', 'FF8040', 'FFC060'],
    ['FF4080', 'FF70A0', 'FFA0C0', 'C080FF', '8060FF', '5090FF'],
    ['300050', '6000A0', '9020D0', 'C050E0', 'E080FF'],
    ['003020', '008060', '00B090', '40E0B0', 'A0FFD0'],
    ['201000', '604010', 'A07020', 'D0A040', 'FFE090'],
    ['102040', '2050A0', '3080D0', '60B0F0', 'A0D8FF', 'E0F4FF'],
    ['801020', 'C03040', 'F06060', 'FF9070', 'FFC0A0'],
    ['003030', '008080', '00B0A0', '40D080', '90E060', 'E0F0A0'],
    ['200000', '600000', 'A01000', 'E04000', 'FF9000', 'FFE040'],
    ['200040', '500090', '8020C0', 'B060E0', 'E0A0FF'],
    ['00FF40', '80FF00', 'FFFF00', 'FF8000', 'FF2080', 'B000FF'],
    ['301000', '702008', 'B04018', 'D07030', 'F0A860'],
  ];

  function factoryState() {
    const L0 = [
      [0x4C, 0], [0x27, 0], [0xE2, 0], [0x17, 0], [0x4F, 0],
      [0x2C, 0], [0x25, 0], [0x10, 0], [0x52, 0], [0x51, 0],
      [0x3D, 0], [0x23, 0], [0x15, 0], [0x09, 0], [0x50, 0],
      [0x3C, 0], [0x21, 0], [0x08, 0], [0x07, 0], [0x05, 0],
      [0x3B, 0], [0x1F, 0], [0x1A, 0], [0x16, 0], [0x1B, 0],
      [0x3A, 0], [0x1E, 0], [0x14, 0], [0x04, 0], [0x1D, 0],
      [0x29, 0], [0x35, 0x02], [0x2B, 0], [0xE1, 0], [0xE0, 0],
    ];
    const tr = () => ({ type: 'TRANSPARENT', usage: 0, mods: 0, target: 0, mode: 'MOMENTARY' });
    const keymaps = [];
    for (let l = 0; l < MAX_LAYERS; ++l) keymaps.push(Array.from({ length: KEYS }, tr));
    L0.forEach(([u, m], i) => { keymaps[0][i] = { type: 'HID', usage: u, mods: m, target: 0, mode: 'MOMENTARY' }; });
    return {
      layerCount: 4, baseLayer: 0, holdMs: 500,
      names: ['base', 'numbers', 'layer 3', 'system', 'layer 5', 'layer 6', 'layer 7', 'layer 8'],
      keymaps, saveCount: 0, setKeyCount: 0, ledSaveCount: 0,
      led: {
        enabled: 1, brightness: 50, effect: 1, fxSpeed: 128, color: '001400', keypress: 1,
        kpSpeed: 128, sleep: 1, sleepSpeed: 128, sleepTimeout: 60000, sleeping: 0, ble: 1,
        mix: 0, backlight: 0, backlightColor: '003C28', flash: 1, next: '00A000', prev: 'A03C00',
        fade: 700, rate: 100, dither: 1, ditherBits: 0, ditherMin: 0, clock: 'MAX', jitter: 1,
        kpColor: 'CYCLE', kpRgb: '00A0FF', kpStep: 47, custom: '000000'.repeat(KEYS),
      },
      globals: {
        rollover: 0, usb: 1, bt: 0, btPower: 3, mk: 0, mkId: 0, mkLayout: 0,
        saveSlave: 1, showAll: 0, lang: 0, oledSleep: 0, nav: [16, 12, 22, 18, 17],
        boot: 1, bootMs: 2000, navBright: 128, oledBright: 207, menuHold: 1,
      },
      layerLed: Array.from({ length: MAX_LAYERS }, () => ({ brightness: 255, effect: 255, color: '000000' })),
      palettes: PALETTES.map((colors) => colors.join('')),
      swatches: ['BASIC', 'VIVID', 'PASTEL', 'WARM', 'COOL', 'DEEP', 'NEON', 'WHITES']
        .map((name) => ({ name, colors: '000000'.repeat(KEYS) })),
      ui: { selMin: 40, selMax: 255, selMs: 900, navBright: 140, navHue: 24, navMs: 350, navEvery: 2000 },
      presets: Array(6).fill(null), multikeySlots: Array(6).fill(null),
    };
  }

  function capturePreset(s) {
    const led = {};
    for (const key of ['enabled', 'brightness', 'effect', 'fxSpeed', 'color', 'keypress', 'kpSpeed',
      'sleep', 'sleepSpeed', 'sleepTimeout', 'ble', 'mix', 'backlight', 'backlightColor',
      'flash', 'next', 'prev', 'fade', 'custom']) led[key] = s.led[key];
    const globals = clone(s.globals);
    delete globals.oledBright;
    delete globals.menuHold;
    return { led, globals };
  }

  function applyPreset(s, preset) {
    Object.assign(s.led, clone(preset.led));
    Object.assign(s.globals, clone(preset.globals));
  }

  function actionLine(s, layer, index, okPrefix) {
    const a = s.keymaps[layer][index];
    return `${okPrefix ? 'OK ' : ''}KEY layer=${layer} index=${index} row=${Math.floor(index / COLS)} col=${index % COLS} ` +
      `type=${a.type} usage=0x${hex2(a.usage || 0)} mods=0x${hex2(a.mods || 0)} target=${a.target || 0} mode=${a.mode || 'MOMENTARY'}`;
  }

  function colors(value, max, allowEmpty) {
    if (value === '-' && allowEmpty) return '';
    if (!/^(?:[0-9A-Fa-f]{6})+$/.test(value || '') || value.length / 6 > max) return null;
    return value.toUpperCase();
  }

  class MockPort {
    constructor() {
      this.state = factoryState();
      window.__mockState = this.state;
      this._listeners = {};
      this._ctrl = null;
      this._rx = '';
      this._rs = null;
      this._opened = false;
      this._enc = new TextEncoder();
      this._bootTimer = null;
      this._bootUntil = 0;
      this._lossBudget = 1;
    }
    addEventListener(t, fn) { (this._listeners[t] = this._listeners[t] || []).push(fn); }
    async open() {
      this._opened = true;
      this._bootUntil = Date.now() + 1600;
      clearTimeout(this._bootTimer);
      this._bootTimer = setTimeout(() => {
        if (this._ctrl && this._opened) this._ctrl.enqueue(this._enc.encode('OK READY version=3.1.0 protocol=2\n'));
      }, 1300);
    }
    async close() {
      this._opened = false;
      clearTimeout(this._bootTimer);
      if (this._ctrl) {
        try { this._ctrl.close(); } catch (_) { /* already closed */ }
      }
      this._ctrl = null;
      this._rs = null;
    }
    get writable() {
      const port = this;
      return new WritableStream({ write(chunk) { port.feed(new TextDecoder().decode(chunk)); } });
    }
    get readable() {
      if (!this._rs) {
        const port = this;
        this._rs = new ReadableStream({ start(c) { port._ctrl = c; } });
      }
      return this._rs;
    }
    emit(lines) {
      lines.forEach((line, i) => setTimeout(() => {
        if (this._ctrl && this._opened) this._ctrl.enqueue(this._enc.encode(line + '\n'));
      }, 2 * (i + 1)));
    }
    feed(text) {
      this._rx += text;
      let i;
      while ((i = this._rx.search(/[\r\n]/)) !== -1) {
        const line = this._rx.slice(0, i);
        this._rx = this._rx.slice(i + 1);
        if (line.trim()) this.command(line.trim());
      }
    }
    command(line) {
      if (Date.now() < this._bootUntil) return;
      const s = this.state;
      const args = line.split(/\s+/);
      const cmd = args[0].toUpperCase();
      const num = (x) => parseInt(x, 10);
      const reply = [];
      switch (cmd) {
        case 'PING': reply.push('OK PING'); break;
        case 'INFO':
          reply.push(`OK INFO version=3.1.0 protocol=2 rows=${ROWS} cols=${COLS} keys=${KEYS} max_layers=${MAX_LAYERS} layers=${s.layerCount} nkro=0 storage=1`);
          break;
        case 'HELP': reply.push('OK HELP', 'PING | INFO', 'END HELP'); break;
        case 'GET': {
          const what = (args[1] || '').toUpperCase();
          if (what === 'LAYERS') {
            reply.push(`OK LAYERS count=${s.layerCount} active=${s.baseLayer} base=${s.baseLayer}`);
            for (let l = 0; l < s.layerCount; ++l) reply.push(`LAYER layer=${l} name=${s.names[l]}`);
            reply.push('END LAYERS');
          } else if (what === 'KEYMAP' || what === 'KEYMAPS') {
            const sel = args[2];
            const layers = (sel === undefined || sel.toUpperCase() === 'ALL' || sel === '*')
              ? Array.from({ length: s.layerCount }, (_, l) => l) : [num(sel)];
            const lines = [];
            for (const l of layers) {
              lines.push(`OK KEYMAP layer=${l} entries=${KEYS}`);
              for (let k = 0; k < KEYS; ++k) lines.push(actionLine(s, l, k, false));
              lines.push(`END KEYMAP layer=${l}`);
            }
            if (layers.length > 1 && this._lossBudget > 0) {
              this._lossBudget--;
              this.emit(lines.slice(5));
            } else this.emit(lines);
          } else if (what === 'KEY') reply.push(actionLine(s, num(args[2]), num(args[3]), true));
          else if (what === 'HOLD') reply.push(`OK HOLD ms=${s.holdMs}`);
          else if (what === 'DIRTY') reply.push('OK DIRTY mask=0x00 metadata=0');
          else if (what === 'EVENTS') reply.push('OK EVENTS enabled=0');
          else if (what === 'STATE') reply.push('OK STATE pressed=0000000000000000 active=0 base=0 ble=ADVERTISING');
          else if (what === 'LEDLAYER') {
            const layer = num(args[2]), settings = s.layerLed[layer];
            reply.push(`OK LEDLAYER layer=${layer} brightness=${settings.brightness} effect=${settings.effect} color=${settings.color}`);
          } else if (what === 'GLOBAL') {
            const g = s.globals;
            reply.push(`OK GLOBAL rollover=${g.rollover} usb=${g.usb} bt=${g.bt} bt_power=${g.btPower} mk=${g.mk} mk_id=${g.mkId} mk_layout=${g.mkLayout} save_slave=${g.saveSlave} show_all=${g.showAll} lang=${g.lang} oled_sleep=${g.oledSleep} nav=${g.nav.join(',')} boot=${g.boot} boot_ms=${g.bootMs} nav_bright=${g.navBright} oled_bright=${g.oledBright} menu_hold=${g.menuHold}`);
          } else if (what === 'SWATCH') {
            const index = num(args[2]), p = s.swatches[index];
            reply.push(`OK SWATCH index=${index} count=${p.colors.length / 6} name=${p.name || '-'} colors=${p.colors}`);
          } else if (what === 'UI') {
            const u = s.ui;
            reply.push(`OK UI sel_min=${u.selMin} sel_max=${u.selMax} sel_ms=${u.selMs} nav_bright=${u.navBright} nav_hue=${u.navHue} nav_ms=${u.navMs} nav_every=${u.navEvery}`);
          } else if (what === 'PALETTE') {
            const index = num(args[2]), hex = s.palettes[index], count = hex.length / 6;
            reply.push(`OK PALETTE index=${index} stops=${count}`);
            for (let i = 0; i < count; ++i) {
              const color = hex.slice(i * 6, i * 6 + 6);
              reply.push(`STOP ${i} ${[0, 2, 4].map((p) => parseInt(color.slice(p, p + 2), 16)).join(' ')}`);
            }
            reply.push('END PALETTE');
          } else reply.push('ERR GET unknown_argument');
          break;
        }
        case 'SET': {
          const what = (args[1] || '').toUpperCase();
          if (what === 'KEY') {
            const l = num(args[2]), k = num(args[3]), type = (args[4] || '').toUpperCase();
            if (type === 'HID') s.keymaps[l][k] = { type: 'HID', usage: num(args[5]), mods: num(args[6]), target: 0, mode: 'MOMENTARY' };
            else if (type === 'NONE') s.keymaps[l][k] = { type: 'HID', usage: 0, mods: 0, target: 0, mode: 'MOMENTARY' };
            else if (type === 'LAYER') s.keymaps[l][k] = { type: 'LAYER', usage: 0, mods: 0, target: num(args[5]), mode: (args[6] || 'MOMENTARY').toUpperCase() };
            else if (type === 'TRANSPARENT') s.keymaps[l][k] = { type: 'TRANSPARENT', usage: 0, mods: 0, target: 0, mode: 'MOMENTARY' };
            s.setKeyCount++;
            reply.push(`OK SET KEY layer=${l} index=${k}`);
          } else if (what === 'LAYER_COUNT') {
            s.layerCount = num(args[2]);
            if (s.baseLayer >= s.layerCount) s.baseLayer = 0;
            reply.push(`OK SET LAYER_COUNT count=${s.layerCount}`);
          } else if (what === 'LAYER_NAME') {
            const l = num(args[2]);
            s.names[l] = line.slice(line.indexOf(args[3])).slice(0, 15);
            reply.push(`OK SET LAYER_NAME layer=${l} name=${s.names[l]}`);
          } else if (what === 'HOLD') {
            s.holdMs = num(args[2]); reply.push(`OK SET HOLD ms=${s.holdMs}`);
          } else if (what === 'LAYER') {
            s.baseLayer = num(args[2]); reply.push(`OK SET LAYER base=${s.baseLayer} active=${s.baseLayer}`);
          } else if (what === 'GLOBAL') {
            const field = (args[2] || '').toUpperCase(), value = args[3], g = s.globals;
            const fields = { ROLLOVER: 'rollover', USB: 'usb', BT: 'bt', BTPOWER: 'btPower', MKID: 'mkId', MKLAYOUT: 'mkLayout', LANG: 'lang', BOOTTIME: 'bootMs', NAVBRIGHT: 'navBright', OLEDBRIGHT: 'oledBright' };
            if (fields[field]) g[fields[field]] = num(value);
            else if (field === 'MK') g.mk = value.toUpperCase() === 'ON' ? 1 : 0;
            else if (field === 'SAVECHANGES') g.saveSlave = value.toUpperCase() === 'ON' ? 1 : 0;
            else if (field === 'SHOWALL') g.showAll = value.toUpperCase() === 'ON' ? 1 : 0;
            else if (field === 'OLEDSLEEP') g.oledSleep = num(value) * 1000;
            else if (field === 'BOOTMENU') g.boot = value === '1' || value.toUpperCase() === 'ON' ? 1 : 0;
            else if (field === 'MENUHOLD') g.menuHold = value === '1' || value.toUpperCase() === 'ON' ? 1 : 0;
            else if (field === 'NAVKEYS') g.nav = args.slice(3, 8).map(num);
            else { reply.push('ERR SET GLOBAL invalid_field'); break; }
            reply.push('OK SET GLOBAL');
          } else if (what === 'SWATCH') {
            const p = s.swatches[num(args[2])], field = (args[3] || '').toUpperCase();
            if (field === 'NAME') p.name = args[4] === '-' ? '' : args[4].toUpperCase();
            else if (field === 'COLORS') {
              const parsed = colors(args[4], KEYS, true);
              if (parsed === null) { reply.push('ERR SET SWATCH invalid_colors'); break; }
              p.colors = parsed;
            } else { reply.push('ERR SET SWATCH unknown_field'); break; }
            reply.push('OK SET SWATCH');
          } else if (what === 'UI') {
            const fields = { SEL_MIN: 'selMin', SEL_MAX: 'selMax', SEL_MS: 'selMs', NAV_BRIGHT: 'navBright', NAV_HUE: 'navHue', NAV_MS: 'navMs', NAV_EVERY: 'navEvery' };
            const key = fields[(args[2] || '').toUpperCase()];
            if (!key) { reply.push('ERR SET UI unknown_field'); break; }
            s.ui[key] = num(args[3]); reply.push('OK SET UI');
          } else if (what === 'PALETTE') {
            const index = num(args[2]);
            if ((args[3] || '').toUpperCase() === 'STOPS') {
              const parsed = args[4] === '-' ? '' : colors(args[4], 8, true);
              const count = parsed && parsed.length / 6;
              if (parsed === null || count === 1) { reply.push('ERR SET PALETTE invalid_colors'); break; }
              s.palettes[index] = parsed;
            } else {
              const stop = num(args[3]), rgb = args.slice(4, 7).map((v) => hex2(num(v))).join('');
              const count = s.palettes[index].length / 6 || 2;
              if (stop >= count) { reply.push('ERR SET PALETTE invalid_stop'); break; }
              if (!s.palettes[index]) s.palettes[index] = '000000'.repeat(2);
              s.palettes[index] = s.palettes[index].slice(0, stop * 6) + rgb + s.palettes[index].slice(stop * 6 + 6);
            }
            reply.push('OK SET PALETTE');
          } else reply.push('ERR SET invalid_syntax');
          break;
        }
        case 'SAVE': s.saveCount++; reply.push('OK SAVE layer=ALL'); break;
        case 'RECALL': case 'LOAD': reply.push(`OK ${cmd} layer=ALL`); break;
        case 'RESET':
          this.state = factoryState(); window.__mockState = this.state; reply.push('OK RESET layer=ALL'); break;
        case 'LED': {
          const sub = (args[1] || '').toUpperCase(), L = s.led;
          if (sub === 'STATUS') {
            const bits = L.ditherBits || (L.clock === 'MAX' ? 2 : 1);
            const subframes = L.clock === 'MAX' ? (L.rate === 100 ? 8 : 16) : (L.rate === 100 ? 4 : 8);
            reply.push(`OK LED enabled=${L.enabled} brightness=${L.brightness} effect=${L.effect} fx_speed=${L.fxSpeed} color=0x${L.color} keypress=${L.keypress} kp_speed=${L.kpSpeed} sleep=${L.sleep} sleep_speed=${L.sleepSpeed} sleep_timeout=${L.sleepTimeout} sleeping=${L.sleeping} ble_indicators=${L.ble} mix=${L.mix} backlight=${L.backlight}#${L.backlightColor} flash=${L.flash} next=${L.next} prev=${L.prev} fade=${L.fade} rate=${L.rate} dither=${L.dither} dither_bits=${L.ditherBits} dither_min=${L.ditherMin} clock=${L.clock} jitter=${L.jitter} bits_now=${bits} subframes=${subframes} kp_color=${L.kpColor} kp_rgb=${L.kpRgb} kp_step=${L.kpStep} custom=${L.custom}`);
          } else {
            if (sub === 'ENABLE') L.enabled = args[2].toUpperCase() === 'ON' ? 1 : 0;
            else if (sub === 'BRIGHTNESS') L.brightness = num(args[2]);
            else if (sub === 'EFFECT') L.effect = EFFECTS.indexOf(args[2].toUpperCase());
            else if (sub === 'COLOR') L.color = args.slice(2, 5).map((v) => hex2(num(v))).join('');
            else if (sub === 'KEYPRESS') L.keypress = /^\d+$/.test(args[2]) ? num(args[2]) : KEYPRESS.indexOf(args[2].toUpperCase());
            else if (sub === 'SLEEP') L.sleep = SLEEP.indexOf(args[2].toUpperCase());
            else if (sub === 'SLEEP_TIMEOUT') L.sleepTimeout = num(args[2]);
            else if (sub === 'BLE') L.ble = args[2].toUpperCase() === 'ON' ? 1 : 0;
            else if (sub === 'SAVE') s.ledSaveCount++;
            else if (sub === 'CUSTOM') {
              const parsed = colors(args[2], KEYS, false);
              if (parsed === null || parsed.length !== KEYS * 6) { reply.push('ERR LED CUSTOM invalid_colors'); break; }
              L.custom = parsed; L.effect = 4;
            } else if (sub === 'SET') {
              const index = num(args[2]), rgb = args.slice(3, 6).map((v) => hex2(num(v))).join('');
              L.custom = L.custom.slice(0, index * 6) + rgb + L.custom.slice(index * 6 + 6); L.effect = 4;
            } else if (sub === 'CLEAR') { L.custom = '000000'.repeat(KEYS); L.effect = 4; }
            else if (sub === 'SPEED') {
              if (args[2].toUpperCase() === 'EFFECT') L.fxSpeed = num(args[3]);
              else if (args[2].toUpperCase() === 'KEYPRESS') L.kpSpeed = num(args[3]);
              else L.sleepSpeed = num(args[3]);
            } else if (sub === 'MIX') L.mix = num(args[2]);
            else if (sub === 'RATE') L.rate = num(args[2]);
            else if (sub === 'DITHER') L.dither = num(args[2]);
            else if (sub === 'DITHERBITS') L.ditherBits = num(args[2]);
            else if (sub === 'DITHERMIN') L.ditherMin = num(args[2]);
            else if (sub === 'CLOCK') L.clock = args[2].toUpperCase();
            else if (sub === 'JITTER') L.jitter = num(args[2]);
            else if (sub === 'KPCOLOR') {
              L.kpColor = args[2].toUpperCase();
              if (L.kpColor === 'FIXED' && args.length > 3) L.kpRgb = args.slice(3, 6).map((v) => hex2(num(v))).join('');
              if (L.kpColor === 'CYCLE' && args.length > 3) L.kpStep = num(args[3]);
            } else if (sub === 'BACKLIGHT') {
              L.backlight = num(args[2]); if (args.length > 3) L.backlightColor = args.slice(3, 6).map((v) => hex2(num(v))).join('');
            } else if (sub === 'LAYERFLASH') {
              L.flash = args[2].toUpperCase() === 'ON' ? 1 : 0;
              L.next = args.slice(3, 6).map((v) => hex2(num(v))).join('');
              L.prev = args.slice(6, 9).map((v) => hex2(num(v))).join(''); L.fade = num(args[9]);
            } else if (sub === 'LAYER') {
              const layer = num(args[2]), field = args[3].toUpperCase(), p = s.layerLed[layer];
              if (field === 'BRIGHT') p.brightness = num(args[4]);
              else if (field === 'EFFECT') p.effect = num(args[4]);
              else p.color = args.slice(4, 7).map((v) => hex2(num(v))).join('');
            }
            reply.push(`OK LED ${sub}`);
          }
          break;
        }
        case 'HELLO': reply.push('OK LED HELLO'); break;
        case 'BLE': reply.push('OK BLE state=DISCONNECTED advertising=1'); break;
        case 'EVENTS': reply.push(`OK EVENTS enabled=${args[1].toUpperCase() === 'ON' ? 1 : 0}`); break;
        case 'PRESET': {
          const action = (args[1] || '').toUpperCase();
          if (action === 'LIST') {
            reply.push('OK PRESET');
            s.presets.forEach((p, i) => reply.push(`SLOT ${i + 1} ${p ? 'SET' : 'EMPTY'}`));
            reply.push('END PRESET');
          } else {
            const slot = num(args[2]) - 1;
            if (action === 'SAVE') s.presets[slot] = capturePreset(s);
            else if (action === 'LOAD' && s.presets[slot]) applyPreset(s, s.presets[slot]);
            reply.push(`OK PRESET ${action} slot=${slot + 1}`);
          }
          break;
        }
        case 'MULTIKEY': {
          if ((args[1] || '').toUpperCase() === 'SLOT') {
            const action = args[2].toUpperCase(), slot = num(args[3]) - 1;
            if (action === 'SAVE') s.multikeySlots[slot] = capturePreset(s);
            else if (s.multikeySlots[slot]) applyPreset(s, s.multikeySlots[slot]);
            reply.push(`OK MULTIKEY SLOT ${action} slot=${slot + 1}`);
          } else reply.push(`OK MULTIKEY ${(args[1] || '').toUpperCase()}`);
          break;
        }
        case 'SWATCH':
          s.swatches = factoryState().swatches; reply.push('OK SWATCH RESET'); break;
        case 'RT': reply.push(args[1] && args[1].toUpperCase() === 'RESET' ? 'OK RT RESET' : 'OK RT slots=0 scan_us=0'); break;
        default: reply.push(`ERR ${cmd} unknown_command`);
      }
      this.emit(reply);
    }
  }

  const fakeSerial = {
    _port: null,
    async requestPort() { if (!this._port) this._port = new MockPort(); return this._port; },
    async getPorts() { return this._port ? [this._port] : []; },
    addEventListener() {},
  };
  Object.defineProperty(navigator, 'serial', { value: fakeSerial, configurable: true });
})();
