/* TEST-ONLY: drives the real UI end-to-end against mock-serial.js. */
(function () {
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  const results = [];

  function report(ok, label) {
    results.push((ok ? 'PASS' : 'FAIL') + ' ' + label);
    const el = document.getElementById('test-results');
    if (el) el.textContent = results.join('\n');
    document.title = results.some((r) => r.startsWith('FAIL')) ? 'FAIL' : `DONE ${results.length}`;
  }

  async function waitFor(fn, timeoutMs, label) {
    const t0 = Date.now();
    for (;;) {
      try { if (await fn()) return; } catch (_) { /* retry */ }
      if (Date.now() - t0 > timeoutMs) throw new Error('waitFor timeout: ' + label);
      await sleep(50);
    }
  }

  function busyHidden() { return document.getElementById('busy').classList.contains('hidden'); }

  async function waitBusy() {
    await waitFor(() => !busyHidden(), 5000, 'busy to appear');
    await waitFor(busyHidden, 30000, 'busy to clear');
  }

  function idbCount(store) {
    return new Promise((resolve, reject) => {
      const req = indexedDB.open('multikey-configurator');
      req.onsuccess = () => {
        const r = req.result.transaction(store, 'readonly').objectStore(store).count();
        r.onsuccess = () => resolve(r.result);
        r.onerror = () => reject(r.error);
      };
      req.onerror = () => reject(req.error);
    });
  }

  function idbRecords(store) {
    return new Promise((resolve, reject) => {
      const req = indexedDB.open('multikey-configurator');
      req.onsuccess = () => {
        const db = req.result;
        const r = db.transaction(store, 'readonly').objectStore(store).getAll();
        r.onsuccess = () => { db.close(); resolve(r.result); };
        r.onerror = () => reject(r.error);
      };
      req.onerror = () => reject(req.error);
    });
  }

  function modalButton(text) {
    return [...document.querySelectorAll('#modal-root button')].find((b) => b.textContent.trim() === text);
  }

  function switchTab(name) {
    document.querySelector(`.tab[data-tab="${name}"]`).click();
  }

  async function runScenario() {
    const S = () => window.__mockState;
    try {
      document.title = 'RUNNING';

      /* Delete the old test database; the app recreates both stores on first use. */
      await new Promise((resolve, reject) => {
        const req = indexedDB.deleteDatabase('multikey-configurator');
        req.onsuccess = () => resolve();
        req.onerror = () => reject(req.error);
        req.onblocked = () => reject(new Error('IndexedDB reset blocked by another connection'));
      });

      /* --- T1: connect (board boots ~1.6 s after port open, like real hardware) - */
      document.getElementById('btn-connect').click();
      await waitFor(() => !document.body.classList.contains('offline'), 15000, 'connect');
      report(true, 'T1 connect (through boot window)');

      /* --- T2: initial render ------------------------------------------------ */
      await waitFor(() => document.querySelectorAll('#matrix .kb-key').length === 35, 3000, 'matrix render');
      report(document.querySelectorAll('#matrix .kb-key').length === 35, 'T2a matrix renders 35 keys');
      report(document.querySelectorAll('#layer-tabs .layer-tab').length === 4, 'T2b 4 layer tabs');
      report(document.getElementById('device-summary').textContent.includes('3.1.0'), 'T2c device summary shows firmware');
      const firstCap = document.querySelector('#matrix .kb-key .k-main').textContent;
      report(firstCap === 'Del', 'T2d factory keymap shown (key 1 = Del), got "' + firstCap + '"');
      report(document.querySelector('#led-brightness-val').textContent === '50', 'T2e LED status read (brightness 50)');
      const navPictureKeys = Array.from({ length: 5 }, (_, i) => +document.getElementById(`g-nav-${i}`).value);
      report(JSON.stringify(navPictureKeys) === JSON.stringify([11, 17, 19, 25, 18]), 'T2f navigation keys use firmware order and picture indices');
      report(document.querySelectorAll('#l3-layer option').length === 4, 'T2g four per-layer LED options loaded');

      /* --- T2h: OLED brightness and navigation write/read ---------------------- */
      switchTab('globals');
      document.getElementById('g-oledbright').value = '93';
      document.getElementById('g-menuhold').value = '0';
      document.getElementById('btn-globals-write').click();
      await waitFor(() => S().globals.oledBright === 93 && document.getElementById('g-oledbright').value === '93' &&
        S().globals.menuHold === 0 && document.getElementById('g-menuhold').value === '0', 10000, 'OLED brightness and corner-hold write/read');
      report(S().globals.oledBright === 93, 'T2h OLED brightness written and read back');
      report(S().globals.menuHold === 0, 'T2h2 corner-key hold setting written and read back');
      report(JSON.stringify(S().globals.nav) === JSON.stringify([16, 12, 22, 18, 17]), 'T2i navigation picture keys converted back to matrix indices');

      /* --- T2j: palette positions, draft preservation, clear/add/delete/write -- */
      const paletteSelect = document.getElementById('pal-index');
      paletteSelect.value = '1';
      paletteSelect.dispatchEvent(new Event('change'));
      const heatPositions = [...document.querySelectorAll('#pal-stops .stop-pos')].map((el) => +el.textContent);
      report(JSON.stringify(heatPositions) === JSON.stringify([0, 51, 102, 153, 204, 255]), 'T2j HEAT has six evenly spaced stops');
      document.querySelector('#pal-stops input[data-stop="0"]').value = '#123456';
      document.getElementById('btn-pal-add').click();
      report(document.querySelectorAll('#pal-stops input[data-stop]').length === 7 &&
        document.querySelector('#pal-stops input[data-stop="0"]').value === '#123456', 'T2k Add preserves unsaved colour edits');
      document.getElementById('btn-pal-delete').click();
      report(document.querySelectorAll('#pal-stops input[data-stop]').length === 6, 'T2l Delete removes the last stop');
      paletteSelect.value = '0';
      paletteSelect.dispatchEvent(new Event('change'));
      paletteSelect.value = '1';
      paletteSelect.dispatchEvent(new Event('change'));
      report(document.querySelector('#pal-stops input[data-stop="0"]').value === '#123456', 'T2m palette switching preserves the draft');
      document.getElementById('btn-pal-clear').click();
      report(document.getElementById('pal-count').textContent.startsWith('0 '), 'T2n Clear creates an empty palette draft');
      document.getElementById('btn-pal-add').click();
      document.querySelector('#pal-stops input[data-stop="0"]').value = '#102030';
      document.querySelector('#pal-stops input[data-stop="1"]').value = '#405060';
      document.getElementById('btn-pal-write').click();
      await waitFor(() => S().palettes[1] === '102030405060', 5000, 'palette write');
      report(S().palettes[1] === '102030405060', 'T2o two-stop palette written to firmware');

      /* --- T2p: empty fixed palette ------------------------------------------- */
      document.getElementById('sw-index').value = '0';
      document.getElementById('sw-index').dispatchEvent(new Event('change'));
      document.getElementById('sw-name').value = 'EMPTY';
      document.getElementById('sw-count').value = '0';
      document.getElementById('sw-count').dispatchEvent(new Event('input'));
      document.getElementById('btn-sw-write').click();
      await waitFor(() => S().swatches[0].colors === '' && S().swatches[0].name === 'EMPTY', 5000, 'empty swatch write');
      report(S().swatches[0].colors === '', 'T2p empty fixed palette written to firmware');
      switchTab('keymap');

      /* --- T3: edit key 0 -> LAYER 3 MODAL ----------------------------------- */
      document.querySelectorAll('#matrix .kb-key')[0].click();
      await sleep(150);
      modalButton('Layer').click();
      await sleep(100);
      const targetSel = document.querySelector('#modal-root select');
      targetSel.value = '2';
      targetSel.dispatchEvent(new Event('change'));
      await sleep(50);
      [...document.querySelectorAll('#modal-root .km-mode')].find((d) => d.textContent.includes('Modal')).click();
      await sleep(80);
      modalButton('Save').click();
      await sleep(100);
      report(document.getElementById('dirty-status').textContent.includes('1 key'), 'T3 key edit marks 1 changed key');

      /* --- T4: apply (auto-backup, flash, verify, save) ---------------------- */
      const savesBefore = S().saveCount;
      document.getElementById('btn-apply').click();
      await waitBusy();
      const a = S().keymaps[0][0];
      report(a.type === 'LAYER' && a.target === 2 && a.mode === 'MODAL', 'T4a device received layer action');
      report(S().saveCount === savesBefore + 1, 'T4b SAVE ALL executed');
      report((await idbCount('backups')) === 1, 'T4c auto-backup stored');
      const fullBackup = (await idbRecords('backups'))[0];
      report(fullBackup.schemaVersion === 2 && fullBackup.baseLayer === 0 &&
        fullBackup.led.custom.length === 35 && fullBackup.globals.oled_bright === '93' &&
        fullBackup.globals.menu_hold === '0' &&
        fullBackup.layerLed.length === 4 && fullBackup.palettes.length === 16 &&
        fullBackup.palettes[1].colors.join(',') === '#102030,#405060' &&
        fullBackup.swatches.length === 8 && fullBackup.swatches[0].count === 0 &&
        fullBackup.ui.sel_ms === '900', 'T4d backup contains every protocol-2 configuration section');

      /* --- T5: add a layer + rename it, then apply ---------------------------- */
      document.getElementById('btn-add-layer').click();
      await sleep(80);
      report(document.querySelectorAll('#layer-tabs .layer-tab').length === 5, 'T5a layer tab added');
      document.getElementById('layer-name').value = 'games';
      document.getElementById('layer-name').dispatchEvent(new Event('change'));
      await sleep(80);
      document.getElementById('btn-apply').click();
      await waitBusy();
      report(S().layerCount === 5, 'T5b device layer count = 5');
      report(S().names[4] === 'games', 'T5c device layer 5 named "games"');

      /* --- T6: LED settings --------------------------------------------------- */
      const eff = document.getElementById('led-effect');
      eff.value = 'RAINBOW';
      eff.dispatchEvent(new Event('change'));
      await sleep(150);
      report(S().led.effect === 2, 'T6 LED base effect = RAINBOW on device');

      /* --- T6b/T6c/T6d: explicit save + persistence across reconnect ---------- */
      document.getElementById('btn-led-save').click();
      await sleep(400);
      report(S().ledSaveCount >= 1, 'T6b LED SAVE executed');
      document.getElementById('btn-connect').click(); // disconnect
      await waitFor(() => document.body.classList.contains('offline'), 5000, 'disconnect');
      document.getElementById('btn-connect').click(); // reconnect (board "reboots")
      await waitFor(() => !document.body.classList.contains('offline'), 15000, 'reconnect');
      report(S().led.effect === 2, 'T6c LED effect persisted across reconnect');
      report(document.getElementById('led-effect').value === 'RAINBOW', 'T6d GUI shows persisted LED effect');

      /* --- T7: hold threshold ------------------------------------------------- */
      const hold = document.getElementById('hold-ms');
      hold.value = '250';
      hold.dispatchEvent(new Event('change'));
      await sleep(80);
      document.getElementById('btn-apply').click();
      await waitBusy();
      report(S().holdMs === 250, 'T7 hold threshold = 250 ms on device');

      /* --- T8: restore the OLDEST backup (the T4 one, sorted last) ------------- */
      switchTab('backups');
      await sleep(200);
      report((await idbCount('backups')) === 3, 'T8a three backups exist before restore');
      const restoreButtons = document.querySelectorAll('#backup-list .list-item button.primary');
      restoreButtons[restoreButtons.length - 1].click();
      await sleep(150);
      modalButton('Restore').click();
      await waitBusy();
      const a8 = S().keymaps[0][0];
      report(a8.type === 'HID' && a8.usage === 0x4C, 'T8b key 1 restored to Del');
      report(S().layerCount === 4, 'T8c layer count restored to 4');
      report(S().holdMs === 500, 'T8d hold threshold restored to 500');
      report((await idbCount('backups')) === 4, 'T8e restore created its own backup first');
      report(S().globals.oledBright === 93 && S().globals.menuHold === 0 &&
        S().palettes[1] === '102030405060' && S().swatches[0].colors === '' &&
        document.getElementById('g-oledbright').value === '93' && document.getElementById('g-menuhold').value === '0',
      'T8f full restore includes OLED, gradients, fixed palettes, and refreshed UI');

      /* --- T9: presets --------------------------------------------------------- */
      switchTab('presets');
      await sleep(200);
      document.getElementById('btn-preset-keymap').click();
      await sleep(150);
      modalButton('Save').click();
      await sleep(200);
      report((await idbCount('presets')) === 1, 'T9a browser keymap preset saved');

      /* --- T9b: firmware preset save/load and complete UI refresh -------------- */
      const firstFirmwareSlot = document.querySelector('#fw-preset-slots .fw-preset-row');
      firstFirmwareSlot.querySelectorAll('button')[0].click();
      await sleep(100);
      modalButton('Save').click();
      await waitFor(() => document.getElementById('fw-preset-status-0').textContent.endsWith('SET'), 5000, 'firmware preset save');
      report(S().presets[0] && S().presets[0].led.effect === 1, 'T9b firmware preset saved with global LED state');
      const ledEffect = document.getElementById('led-effect');
      ledEffect.value = 'BREATHE';
      ledEffect.dispatchEvent(new Event('change'));
      document.getElementById('g-navbright').value = '77';
      document.getElementById('btn-globals-write').click();
      await waitFor(() => S().led.effect === 3 && S().globals.navBright === 77, 5000, 'settings changed before preset load');
      firstFirmwareSlot.querySelectorAll('button')[1].click();
      await sleep(100);
      modalButton('Load').click();
      await waitFor(() => S().led.effect === 1 && S().globals.navBright === 128 &&
        document.getElementById('led-effect').value === 'STATIC' &&
        document.getElementById('g-navbright').value === '128', 15000, 'firmware preset load and UI refresh');
      report(document.getElementById('led-effect').value === 'STATIC' &&
        document.getElementById('g-navbright').value === '128', 'T9c firmware preset load refreshes LED and global panels');
      report(S().globals.oledBright === 93, 'T9d firmware preset leaves independent OLED brightness unchanged');

      /* --- T10: log sanity ------------------------------------------------------ */
      const logText = document.getElementById('log-lines').textContent;
      report(!logText.includes('Timeout') && !logText.includes('Flash failed'), 'T10 no timeouts/errors in log');

      document.title = `DONE ${results.filter((r) => r.startsWith('PASS')).length}/${results.length}` +
        (results.some((r) => r.startsWith('FAIL')) ? ' FAIL' : '');
      results.push('SCENARIO COMPLETE');
      document.getElementById('test-results').textContent = results.join('\n');
      /* Mirror results into the log panel so they are easy to read from the DOM. */
      document.getElementById('log-lines').textContent = results.join('\n');
    } catch (err) {
      report(false, 'EXCEPTION: ' + err.message);
      document.title = 'FAIL';
    }
  }

  window.addEventListener('load', () => setTimeout(runScenario, 400));
})();
