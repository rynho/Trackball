const RID_WEBHID = 0x05;
const CMD = {
  GET_CONFIG: 0x00, SET_CPI: 0x01, SET_3DOF: 0x02, STAGE_POLL: 0x03,
  SET_SCROLL: 0x04, SET_BLEND: 0x05, SET_LED: 0x06, SET_CHORDS: 0x07,
  STAGE_BOOT: 0x08, COMMIT_REBOOT: 0x0F, TUNING_MODE: 0x10,
  TUNING_SLEEP: 0x11, GET_TELEM: 0x12
};

let device = null;
let state = {
  cpi: 1, poll: 0, proto: 0, resMult: 1, encStep: 90, twistGain: 200,
  bStart: 10, cZero: 18, sFull: 20, ledA: 14, ledB: 15,
  mTog: 0, pMod: 0, kModT: 0, kKeyT: 0, kModP: 0, kKeyP: 0, is3Dof: 0
};

let sendQueue = Promise.resolve();
let savedState = { ...state };
function updateSaveState() {
  const btn = document.getElementById('saveBtn');
  if (!btn) return;
  const connected = !!(device && device.opened);
  const dirty = connected && Object.keys(state).some(k => k !== 'is3Dof' && state[k] !== savedState[k]);
  btn.disabled = !dirty;
  btn.textContent = dirty ? 'Save & Reboot *' : 'Save & Reboot';
  btn.style.background = dirty ? '#16a34a' : '#334155';
  btn.style.color = dirty ? '#ffffff' : '#94a3b8';
  btn.style.cursor = dirty ? 'pointer' : 'not-allowed';
  const bootDirty = connected && ['poll','proto','resMult'].some(k => state[k] !== savedState[k]);
  const note = document.getElementById('bootRebootNote');
  if (note) note.style.display = bootDirty ? 'block' : 'none';
}

function sendCmd(cmdId, bytes = []) {
  if (!device || !device.opened) return Promise.resolve();
  const payload = new Uint8Array(62);
  payload[0] = cmdId;
  bytes.forEach((b, idx) => { payload[idx + 1] = b & 0xFF; });
  sendQueue = sendQueue.then(() => device.sendReport(RID_WEBHID, payload)).catch(() => {});
  return sendQueue;
}

document.getElementById('connectBtn').onclick = async () => {
  const devs = await navigator.hid.requestDevice({
    filters: [{ usagePage: 0xFF00, usage: 0x01 }]
  });
  if (!devs.length) return;
  const chosen = devs[0];
  const isTrackball = chosen.collections.some(c =>
    c.usagePage === 0xFF00 && c.usage === 0x01 &&
    c.inputReports.some(r => r.reportId === 5) &&
    c.outputReports.some(r => r.reportId === 5)
  );
  if (!isTrackball) {
    alert('Selected device is not Trackball Pro.');
    await chosen.forget();
    return;
  }
  device = chosen;

  await device.open();
  device.oninputreport = onReport;
  document.getElementById('statusTxt').textContent = 'Connected';
  document.getElementById('cpiSelect').disabled = false;
  document.getElementById('benchBtn').disabled = false;
  await sendCmd(CMD.GET_CONFIG);
};

function onReport(e) {
  if (e.reportId !== RID_WEBHID) return;
  const d = e.data;
  const cmd = d.getUint8(0);
  if (cmd === CMD.GET_CONFIG) {
    state.cpi = d.getUint8(1); state.poll = d.getUint8(2);
    state.proto = d.getUint8(3); state.resMult = d.getUint8(4);
    state.encStep = d.getInt16(5, true); state.twistGain = d.getUint16(7, true);
    state.bStart = d.getUint8(9); state.cZero = d.getUint8(10); state.sFull = d.getUint8(11);
    state.ledA = d.getUint8(12); state.ledB = d.getUint8(13);
    state.mTog = d.getUint8(14); state.pMod = d.getUint8(15);
    state.kModT = d.getUint8(16); state.kKeyT = d.getUint8(17);
    state.kModP = d.getUint8(18); state.kKeyP = d.getUint8(19);
    state.is3Dof = d.getUint8(20);
    syncUiFromState();
    savedState = { ...state };
    updateSaveState();
    console.log('Loaded NVS config:', state);
  } else if (cmd === CMD.GET_TELEM) {
    renderTelemetry(d);
  }
}

function addSelectRow(parent, id, label, options, rebootReq, onChange) {
  const row = document.createElement('div');
  row.className = 'row';
  const lbl = document.createElement('label');
  lbl.textContent = label;
  const badge = document.createElement('span');
  badge.className = 'badge-reboot';
  badge.textContent = '!';
  if (rebootReq) lbl.appendChild(badge);
  const sel = document.createElement('select');
  sel.id = id;
  options.forEach(([val, txt]) => {
    const o = document.createElement('option');
    o.value = val; o.textContent = txt; sel.appendChild(o);
  });
  sel.onchange = () => {
    if (rebootReq) badge.classList.add('active');
    onChange(parseInt(sel.value, 10));
    updateSaveState();
  };
  row.append(lbl, sel);
  parent.appendChild(row);
}

const bootDiv = document.getElementById('bootControls');
addSelectRow(bootDiv, 'pollSel', 'USB Polling Rate', [[0,'125 Hz'],[1,'500 Hz'],[2,'1000 Hz']], true,
  v => { state.poll = v; sendCmd(CMD.STAGE_POLL, [v]); });
addSelectRow(bootDiv, 'protoSel', 'Multi-Axis Protocol', [[0,'Std Multi-Axis (0x08)'],[1,'SpaceMouse (0x00)']], true,
  v => { state.proto = v; sendCmd(CMD.STAGE_BOOT, [state.proto, state.resMult]); });
addSelectRow(bootDiv, 'resSel', 'Boot High-Res Scroll', [[1,'120x High-Res'],[0,'Legacy 1x']], true,
  v => { state.resMult = v; sendCmd(CMD.STAGE_BOOT, [state.proto, state.resMult]); });
  
const bootNote = document.createElement('div');
bootNote.id = 'bootRebootNote';
bootNote.style.cssText = 'display:none;font-size:12px;color:#f87171;margin-top:8px';
bootNote.innerHTML = '<span class="badge-reboot active">!</span> Staged in RAM — click <b>Save &amp; Reboot</b> at the top to apply.';
bootDiv.appendChild(bootNote);

document.getElementById('cpiSelect').onchange = e => {
  state.cpi = parseInt(e.target.value, 10);
  sendCmd(CMD.SET_CPI, [state.cpi]);
  updateSaveState();
};
document.getElementById('saveBtn').onclick = () => sendCmd(CMD.COMMIT_REBOOT);

function addSliderRow(parent, id, label, min, max, onInput) {
  const row = document.createElement('div');
  row.className = 'row';
  const lbl = document.createElement('label');
  const valSpan = document.createElement('span');
  valSpan.id = id + 'Val';
  lbl.textContent = label + ': ';
  lbl.appendChild(valSpan);
  const inp = document.createElement('input');
  inp.type = 'range'; inp.id = id; inp.min = min; inp.max = max;
  inp.oninput = () => { valSpan.textContent = inp.value; onInput(parseInt(inp.value, 10)); updateSaveState();};
  row.append(lbl, inp);
  parent.appendChild(row);
}

const tuneDiv = document.getElementById('tuneControls');
addSliderRow(tuneDiv, 'encStep', 'Ring Step', 10, 240, v => {
  state.encStep = v;
  sendCmd(CMD.SET_SCROLL, [v & 0xFF, (v >> 8) & 0xFF, state.twistGain & 0xFF, (state.twistGain >> 8) & 0xFF]);
});
addSliderRow(tuneDiv, 'twistGain', 'Twist Gain (Q8)', 20, 500, v => {
  state.twistGain = v;
  sendCmd(CMD.SET_SCROLL, [state.encStep & 0xFF, (state.encStep >> 8) & 0xFF, v & 0xFF, (v >> 8) & 0xFF]);
});
addSliderRow(tuneDiv, 'bStart', 'Blend Start (r*10)', 5, 25, v => {
  state.bStart = v; sendCmd(CMD.SET_BLEND, [state.bStart, state.cZero, state.sFull]);
});
addSliderRow(tuneDiv, 'cZero', 'Cursor Zero (r*10)', 8, 30, v => {
  state.cZero = v; sendCmd(CMD.SET_BLEND, [state.bStart, state.cZero, state.sFull]);
});
addSliderRow(tuneDiv, 'sFull', 'Scroll Full (r*10)', 10, 35, v => {
  state.sFull = v; sendCmd(CMD.SET_BLEND, [state.bStart, state.cZero, state.sFull]);
});

const ledDiv = document.getElementById('ledControls');
addSliderRow(ledDiv, 'ledA', 'Sensor A LED (0-25)', 0, 25, v => { state.ledA = v; sendCmd(CMD.SET_LED, [state.ledA, state.ledB]); });
addSliderRow(ledDiv, 'ledB', 'Sensor B LED (0-25)', 0, 25, v => { state.ledB = v; sendCmd(CMD.SET_LED, [state.ledA, state.ledB]); });

let benchOn = false, telemTimer = null;
async function setTuningBench(enable) {
  benchOn = enable;
  if (telemTimer) { clearInterval(telemTimer); telemTimer = null; }
  await sendCmd(CMD.TUNING_MODE, [benchOn ? 1 : 0]);
  document.getElementById('benchBtn').textContent = benchOn ? 'Exit Tuning Bench (Esc)' : 'Enter Tuning Bench';
  if (benchOn) telemTimer = setInterval(() => sendCmd(CMD.GET_TELEM), 250);
  document.getElementById('benchBtn').blur();
}
document.getElementById('benchBtn').onclick = () => setTuningBench(!benchOn);

function renderTelemetry(d) {
  const box = document.getElementById('telemetryBox');
  box.style.whiteSpace = 'pre-line';
  const usA = (d.getUint8(3) * 4 * 0.128 + 2.6).toFixed(1);
  const usB = (d.getUint8(7) * 4 * 0.128 + 2.6).toFixed(1);
  document.getElementById('telemetryBox').textContent =
    `A[Step ${d.getUint8(9)}] Avg:${d.getUint8(1)} IQ:${d.getUint8(2)} Shut:${usA}us OVF:${d.getUint8(4)}\n` +
    `B[Step ${d.getUint8(10)}] Avg:${d.getUint8(5)} IQ:${d.getUint8(6)} Shut:${usB}us OVF:${d.getUint8(8)} | ` +
    `Sleep:${d.getUint8(11) ? 'ON' : 'OFF'}` ;
}

function sendChords() {
  sendCmd(CMD.SET_CHORDS, [state.mTog, state.pMod, state.kModT, state.kKeyT, state.kModP, state.kKeyP]);
  updateSaveState();
}

function addChordRow(label, stateKey) {
  const row = document.createElement('div');
  row.className = 'row';
  const lbl = document.createElement('label'); lbl.textContent = label;
  const boxWrap = document.createElement('div');
  [['L', 1], ['R', 2], ['M', 4], ['UR', 16]].forEach(([name, bit]) => {
    const cb = document.createElement('input'); cb.type = 'checkbox'; cb.dataset.key = stateKey; cb.dataset.bit = bit;
    cb.onchange = () => { state[stateKey] = cb.checked ? (state[stateKey] | bit) : (state[stateKey] & ~bit); sendChords(); };
    boxWrap.append(name, cb);
  });
  row.append(lbl, boxWrap);
  tuneDiv.appendChild(row);
}
addChordRow('6DOF Toggle Chord', 'mTog');
addChordRow('Pan Shift Chord', 'pMod');

function syncUiFromState() {
  ['cpiSelect','pollSel','protoSel','resSel'].forEach((id, i) => {
    document.getElementById(id).value = [state.cpi, state.poll, state.proto, state.resMult][i];
  });
  ['encStep','twistGain','bStart','cZero','sFull','ledA','ledB'].forEach(k => {
    document.getElementById(k).value = state[k];
    document.getElementById(k + 'Val').textContent = state[k];
  });
  document.querySelectorAll('input[type="checkbox"]').forEach(cb => {
    cb.checked = (state[cb.dataset.key] & parseInt(cb.dataset.bit, 10)) !== 0;
  });
  document.getElementById('kModTInp').value = formatShortcut(state.kModT, state.kKeyT);
  document.getElementById('kModPInp').value = formatShortcut(state.kModP, state.kKeyP);
}

const KEY_MAP = {
  Space: 0x2C, Enter: 0x28, Escape: 0x29, Tab: 0x2B, Backspace: 0x2A,
  ArrowUp: 0x52, ArrowDown: 0x51, ArrowLeft: 0x50, ArrowRight: 0x4F
};
function codeToHid(code) {
  if (KEY_MAP[code]) return KEY_MAP[code];
  if (/^Key[A-Z]$/.test(code)) return 0x04 + (code.charCodeAt(3) - 65);
  if (/^Digit[1-9]$/.test(code)) return 0x1E + (code.charCodeAt(5) - 49);
  if (code === 'Digit0') return 0x27;
  if (/^F([1-9]|1[0-2])$/.test(code)) return 0x3A + (parseInt(code.slice(1), 10) - 1);
  return 0;
}
function formatShortcut(mods, key) {
  if (!mods && !key) return 'Click to record...';
  const parts = [];
  if (mods & 1) parts.push('Ctrl'); if (mods & 2) parts.push('Shift');
  if (mods & 4) parts.push('Alt');  if (mods & 8) parts.push('Win/Cmd');
  if (key) parts.push('0x' + key.toString(16).toUpperCase().padStart(2, '0'));
  return parts.join(' + ');
}

function addKeyRecorderRow(label, modKey, codeKey) {
  const row = document.createElement('div'); row.className = 'row';
  const lbl = document.createElement('label'); lbl.textContent = label;
  const box = document.createElement('input'); box.type = 'text'; box.readOnly = true; box.id = modKey + 'Inp';
  box.onfocus = () => { box.value = 'Press shortcut (Esc=Clear)...'; };
  box.onkeydown = e => {
    e.preventDefault();
    if (e.code === 'Escape' && !e.ctrlKey && !e.shiftKey && !e.altKey) {
      state[modKey] = 0; state[codeKey] = 0;
    } else {
      state[modKey] = (e.ctrlKey?1:0) | (e.shiftKey?2:0) | (e.altKey?4:0) | (e.metaKey?8:0);
      state[codeKey] = codeToHid(e.code);
    }
    box.value = formatShortcut(state[modKey], state[codeKey]);
    sendChords();
  };
  row.append(lbl, box); tuneDiv.appendChild(row);
}
addKeyRecorderRow('6DOF Toggle Shortcut', 'kModT', 'kKeyT');
addKeyRecorderRow('Pan Shift Shortcut', 'kModP', 'kKeyP');

let benchSleepOn = false;
const benchHelp = document.createElement('div');
benchHelp.style.cssText = 'font-size:12px;color:#94a3b8;margin-top:8px;line-height:1.4';
benchHelp.innerHTML = '<b>Tuning Bench Shortcuts:</b> Cursor is frozen so you can roll the ball.<br>' +
  '- "<b>14.</b>" To set both LEDs, accept 0–25;<br>' +
  '- "<b>a14.</b>" to set Sensor A only;<br>' +
  '- "<b>b15.</b>" to set Sensor B only;<br>' +
  'Note: Ending "<b>.</b>" is necessary to register.<br><br>' +
  '- "<b>+</b>" and "<b>-</b>" to adjust both sensors up or down for 1 step;<br>' +
  '- "<b>s</b>" to toggle sleep1/2/3; and<br>' +
  '- "<b>Esc</b>" to exit.<br><br>' +
  '<b>Ideal PAW3805 Targets</b> (while rolling ball):<br>' +
  '- <b>Step:</b> 12–18 (IR LED Current - Lower value save energy and improve sensor life.)<br>' +
  '- <b>Avg:</b> 60–110 (Average Brightness - &lt;50 too dim, &gt;130 saturated.)<br>' +
  '- <b>IQ:</b> &gt; 40 (Image Quality - Surface tracking quality, higher is better.)<br>' +
  '- <b>Shut:</b> 10–60&micro;s (Shutter/Exposure - While lower means faster tracking, higher is generally preferable, indicates less stress.)<br>' +
  '- <b>OVF:</b> 0 (Overflow - 0 indicates no sensor clipping or overflow.)<br>' +
  '- <b>Sleep:</b> OFF while tuning, ON for normal battery/idle power saving.';
ledDiv.parentNode.appendChild(benchHelp);

let cliBuf = '';
window.addEventListener('keydown', e => {
  if (!benchOn || ['INPUT', 'SELECT'].includes(document.activeElement.tagName)) return;
  if (e.key === 'Escape') { e.preventDefault(); cliBuf = ''; setTuningBench(false); return; }
  if (e.key.toLowerCase() === 's') {
    e.preventDefault(); cliBuf = '';
    benchSleepOn = !benchSleepOn;
    sendCmd(CMD.TUNING_SLEEP, [benchSleepOn ? 1 : 0]);
    return;
  }
  if (e.key === '.') {
    const m = cliBuf.trim().toLowerCase();
    cliBuf = '';
    if (/^\d{1,2}$/.test(m)) {
      const val = Math.min(25, Math.max(0, parseInt(m, 10)));
      state.ledA = val; state.ledB = val;
      sendCmd(CMD.SET_LED, [state.ledA, state.ledB]); syncUiFromState();
      updateSaveState();
    } else if (/^a\d{1,2}$/.test(m)) {
      state.ledA = Math.min(25, Math.max(0, parseInt(m.slice(1), 10)));
      sendCmd(CMD.SET_LED, [state.ledA, state.ledB]); syncUiFromState();
      updateSaveState();
    } else if (/^b\d{1,2}$/.test(m)) {
      state.ledB = Math.min(25, Math.max(0, parseInt(m.slice(1), 10)));
      sendCmd(CMD.SET_LED, [state.ledA, state.ledB]); syncUiFromState();
      updateSaveState();
    }
    return;
  }
  if (e.key === '+') {
    if (Math.max(state.ledA, state.ledB)<25) {
      state.ledA = state.ledA+1; state.ledB = state.ledB+1;
    }
    sendCmd(CMD.SET_LED, [state.ledA, state.ledB]); syncUiFromState();
    updateSaveState();
    return;
  }
  if (e.key === '-') {
    if (Math.min(state.ledA, state.ledB)>0) {
      state.ledA = state.ledA-1; state.ledB = state.ledB-1;
    }
    sendCmd(CMD.SET_LED, [state.ledA, state.ledB]); syncUiFromState();
    updateSaveState();
    return;
  }
  if (e.key.length === 1) cliBuf += e.key;
});

syncUiFromState(); updateSaveState();
