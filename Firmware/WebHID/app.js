const RID = 0x05;
const OP = { CFG:0, CPI:1, DOF:2, POLL:3, SCRL:4, BLND:5, LED:6, CHRD:7, BOOT:8, SAVE:15, BENCH:16, SLP:17, TELEM:18 };
let dev = null, q = Promise.resolve(), bench = false, timer = null, slp = false, buf = '';
let cfg = { cpi:1, poll:0, proto:0, res:1, step:90, gain:200, b0:10, c0:18, s0:20, la:14, lb:14, mt:15, pm:4, kmt:0, kkt:0, kmp:0, kkp:0, dof:0 };
let base = { ...cfg };

const $ = id => document.getElementById(id);
const tx = (c, b = []) => {
  if (!dev?.opened) return Promise.resolve();
  const p = new Uint8Array(62); p[0] = c; b.forEach((v, i) => p[i + 1] = v & 255);
  return q = q.then(() => dev.sendReport(RID, p)).catch(() => {});
};

function setOnline(ok) {
  $('statusTxt').textContent = ok ? 'Connected' : 'Disconnected';
  $('saveBtn').style.display = ok ? '' : 'none';
  document.querySelectorAll('.card').forEach((c, idx) => {
    if (idx > 0) c.style.display = ok ? '' : 'none';
  });
}

function refreshSave() {
  const b = $('saveBtn'), on = !!dev?.opened;
  const mod = on && Object.keys(cfg).some(k => k !== 'dof' && cfg[k] !== base[k]);
  b.disabled = !mod; b.textContent = mod ? 'Save & Reboot *' : 'Save & Reboot';
  b.style.background = mod ? '#16a34a' : '#334155'; b.style.color = mod ? '#fff' : '#94a3b8';
  const bootMod = on && ['poll','proto','res'].some(k => cfg[k] !== base[k]);
  if ($('bootRebootNote')) $('bootRebootNote').style.display = bootMod ? 'block' : 'none';
  [['pollSel','poll'], ['protoSel','proto'], ['resSel','res']].forEach(([id, k]) => {
    const badge = $(id + 'Badge');
    if (badge) badge.classList.toggle('active', on && cfg[k] !== base[k]);
  });
}

function mkGrid(parent, cols) {
  const g = document.createElement('div');
  g.style.cssText = `display:grid;grid-template-columns:repeat(${cols},1fr);colum-gap:22px;row-gap:10px;margin-bottom:12px`;
  parent.appendChild(g); return g;
}

function mkSel(parent, id, title, opts, req, fn) {
  const box = document.createElement('div');
  const lbl = document.createElement('label'); lbl.style.cssText = 'display:block;font-size:12px;margin-bottom:4px';
  lbl.textContent = title + ' ';
  if (req) { const sp = document.createElement('span'); sp.className = 'badge-reboot'; sp.id = id + 'Badge'; sp.textContent = '!'; lbl.appendChild(sp); }
  const s = document.createElement('select'); s.id = id; s.style.width = '100%';
  opts.forEach(([v, t]) => { const o = document.createElement('option'); o.value = v; o.textContent = t; s.appendChild(o); });
  s.onchange = () => { fn(+s.value); refreshSave(); };
  box.append(lbl, s); parent.appendChild(box);
}

function mkRng(parent, id, title, min, max, fn) {
  const box = document.createElement('div');
  const lbl = document.createElement('label'); lbl.style.cssText = 'display:block;font-size:12px;margin-bottom:2px';
  const vSp = document.createElement('span'); vSp.id = id + 'V';
  lbl.append(title + ': ', vSp);
  const r = document.createElement('input'); r.type = 'range'; r.id = id; r.min = min; r.max = max; r.style.width = '100%';
  r.oninput = () => { vSp.textContent = r.value; fn(+r.value); refreshSave(); };
  box.append(lbl, r); parent.appendChild(box);
}

$('connectBtn').onclick = async () => {
  const devs = await navigator.hid.requestDevice({ filters: [{ usagePage: 0xFF00, usage: 0x01 }] });
  if (!devs.length) return;
  const ok = devs[0].collections.some(c => c.usagePage === 0xFF00 && c.usage === 0x01 &&
    c.inputReports.some(r => r.reportId === 5) && c.outputReports.some(r => r.reportId === 5));
  if (!ok) { alert('Selected device is not Trackball Pro.'); await devs[0].forget(); return; }
  dev = devs[0]; await dev.open(); dev.oninputreport = onRx;
  setOnline(true); $('benchBtn').disabled = false;
  await tx(OP.CFG);
};

navigator.hid.addEventListener('disconnect', e => {
  if (dev && e.device === dev) { clearInterval(timer); timer = null; bench = false; dev = null; setOnline(false); }
});

$('saveBtn').onclick = async () => {
  await tx(OP.SAVE);
  clearInterval(timer); timer = null; bench = false; dev = null; setOnline(false);
};

function onRx(e) {
  if (e.reportId !== RID) return;
  const d = e.data, c = d.getUint8(0);
  if (c === OP.CFG) {
    Object.assign(cfg, {
      cpi: d.getUint8(1), poll: d.getUint8(2), proto: d.getUint8(3), res: d.getUint8(4),
      step: d.getInt16(5, true), gain: d.getUint16(7, true),
      b0: d.getUint8(9), c0: d.getUint8(10), s0: d.getUint8(11),
      la: d.getUint8(12), lb: d.getUint8(13), mt: d.getUint8(14), pm: d.getUint8(15),
      kmt: d.getUint8(16), kkt: d.getUint8(17), kmp: d.getUint8(18), kkp: d.getUint8(19), dof: d.getUint8(20)
    });
    syncUi(); base = { ...cfg }; refreshSave();
  } else if (c === OP.TELEM) renderTelem(d);
}

const bDiv = $('bootControls'), g1 = mkGrid(bDiv, 2);
mkSel(g1, 'cpiSel', 'CPI', [[0,'800'],[1,'1200'],[2,'1600'],[3,'2400']], false, v => { cfg.cpi = v; tx(OP.CPI, [v]); });
mkSel(g1, 'pollSel', 'Polling Rate', [[0,'125 Hz'],[1,'500 Hz'],[2,'1000 Hz']], true, v => { cfg.poll = v; tx(OP.POLL, [v]); });
mkSel(g1, 'protoSel', 'Multi-Axis', [[0,'Std (0x08)'],[1,'SpaceMouse']], true, v => { cfg.proto = v; tx(OP.BOOT, [cfg.proto, cfg.res]); });
mkSel(g1, 'resSel', 'Scroll Mode', [[1,'120x Hi-Res'],[0,'Legacy 1x']], true, v => { cfg.res = v; tx(OP.BOOT, [cfg.proto, cfg.res]); });
const bNote = document.createElement('div'); bNote.id = 'bootRebootNote';
bNote.style.cssText = 'display:none;font-size:12px;color:#f87171;margin-top:4px';
bNote.innerHTML = '<span class="badge-reboot active">!</span> Staged — click <b>Save &amp; Reboot</b> to apply.';
bDiv.appendChild(bNote);

const tDiv = $('tuneControls'), g2 = mkGrid(tDiv, 2), g3 = mkGrid(tDiv, 3);
const txScrl = () => tx(OP.SCRL, [cfg.step & 255, cfg.step >> 8, cfg.gain & 255, cfg.gain >> 8]);
const txBlnd = () => tx(OP.BLND, [cfg.b0, cfg.c0, cfg.s0]);
mkRng(g2, 'step', 'Ring Step', 10, 240, v => { cfg.step = v; txScrl(); });
mkRng(g2, 'gain', 'Twist Gain', 20, 500, v => { cfg.gain = v; txScrl(); });
mkRng(g3, 'b0', 'Blend Start', 5, 25, v => { cfg.b0 = v; txBlnd(); });
mkRng(g3, 'c0', 'Cursor Zero', 8, 30, v => { cfg.c0 = v; txBlnd(); });
mkRng(g3, 's0', 'Scroll Full', 10, 35, v => { cfg.s0 = v; txBlnd(); });

const txChrd = () => { tx(OP.CHRD, [cfg.mt, cfg.pm, cfg.kmt, cfg.kkt, cfg.kmp, cfg.kkp]); refreshSave(); };
function mkChrd(lbl, key) {
  const r = document.createElement('div'); r.className = 'row';
  const w = document.createElement('div');
  [['L',1],['R',2],['M',4],['UR',8]].forEach(([n, b]) => {
    const c = document.createElement('input'); c.type = 'checkbox'; c.dataset.k = key; c.dataset.b = b;
    c.onchange = () => { cfg[key] = c.checked ? (cfg[key] | b) : (cfg[key] & ~b); txChrd(); };
    w.append(n, c);
  });
  const l = document.createElement('label'); l.textContent = lbl;
  r.append(l, w); tDiv.appendChild(r);
}
mkChrd('6DOF Toggle Chord', 'mt');
mkChrd('Pan Shift Chord', 'pm');

const scanKey = e => e.code === 'Space' ? 44 : e.code === 'Enter' ? 40 : e.code === 'Tab' ? 43 :
  e.code.startsWith('Key') ? e.code.charCodeAt(3) - 61 : e.code.startsWith('Digit') ? (e.code === 'Digit0' ? 39 : +e.code[5] + 29) : 0;
function mkKey(lbl, mk, kk) {
  const r = document.createElement('div'); r.className = 'row';
  const b = document.createElement('input'); b.readOnly = true; b.id = mk + 'In';
  b.onfocus = () => b.value = 'Press key (Esc=Clear)';
  b.onkeydown = e => {
    e.preventDefault();
    cfg[mk] = e.key === 'Escape' ? 0 : (e.ctrlKey?1:0)|(e.shiftKey?2:0)|(e.altKey?4:0)|(e.metaKey?8:0);
    cfg[kk] = e.key === 'Escape' ? 0 : scanKey(e);
    syncUi(); txChrd();
  };
  const l = document.createElement('label'); l.textContent = lbl; r.append(l, b); tDiv.appendChild(r);
}
mkKey('6DOF Toggle Shortcut', 'kmt', 'kkt');
mkKey('Pan Shift Shortcut', 'kmp', 'kkp');

const g4 = mkGrid($('ledControls'), 2);
mkRng(g4, 'la', 'Sensor A LED (0-25)', 0, 25, v => { cfg.la = v; tx(OP.LED, [cfg.la, cfg.lb]); });
mkRng(g4, 'lb', 'Sensor B LED (0-25)', 0, 25, v => { cfg.lb = v; tx(OP.LED, [cfg.la, cfg.lb]); });

async function setBench(on) {
  bench = on; clearInterval(timer); timer = null;
  await tx(OP.BENCH, [bench ? 1 : 0]);
  $('benchBtn').textContent = bench ? 'Esc to exit' : 'Enter';
  if (bench) timer = setInterval(() => tx(OP.TELEM), 250);
  $('benchBtn').blur();
}
$('benchBtn').onclick = () => setBench(!bench);

function renderTelem(d) {
  const b = $('telemetryBox');
  b.style.cssText = 'white-space:pre-line;background:#0f172a;border:1px solid #334155;border-radius:6px;padding:10px 12px;font-family:monospace;font-size:13px;line-height:1.5;color:#38bdf8';
  const uA = (d.getUint8(3) * 0.512 + 2.6).toFixed(1), uB = (d.getUint8(7) * 0.512 + 2.6).toFixed(1);
  b.textContent = `A[Step ${d.getUint8(9)}] Avg:${d.getUint8(1)} IQ:${d.getUint8(2)} Shut:${uA}us OVF:${d.getUint8(4)}\n` +
    `B[Step ${d.getUint8(10)}] Avg:${d.getUint8(5)} IQ:${d.getUint8(6)} Shut:${uB}us OVF:${d.getUint8(8)} | Sleep:${d.getUint8(11) ? 'ON' : 'OFF'}`;
}

function fmtKey(m, k) {
  if (!m && !k) return 'Click to record...';
  return [m&1?'Ctrl':'', m&2?'Shift':'', m&4?'Alt':'', m&8?'Win':'', k?'0x'+k.toString(16).toUpperCase().padStart(2,'0'):''].filter(Boolean).join(' + ');
}

function syncUi() {
  [['cpiSel','cpi'],['pollSel','poll'],['protoSel','proto'],['resSel','res']].forEach(([id, k]) => $(id).value = cfg[k]);
  ['step','gain','b0','c0','s0','la','lb'].forEach(k => { $(k).value = cfg[k]; $(k + 'V').textContent = cfg[k]; });
  document.querySelectorAll('input[type="checkbox"]').forEach(c => c.checked = (cfg[c.dataset.k] & +c.dataset.b) !== 0);
  $('kmtIn').value = fmtKey(cfg.kmt, cfg.kkt); $('kmpIn').value = fmtKey(cfg.kmp, cfg.kkp);
}

const benchHelp = document.createElement('div');
benchHelp.style.cssText = 'font-size:12px;color:#94a3b8;margin-top:8px;line-height:1.4';
benchHelp.innerHTML = '<b>Tuning Bench Shortcuts:</b> Cursor is frozen so you can roll the ball.<br>' +
  '- "<b>14.</b>" to set both LEDs, accept 0–25; <b>Note:</b> Ending "." is necessary to register.<br>' +
  '- "<b>a14.</b>" to set Sensor A only;<br>' +
  '- "<b>b15.</b>" to set Sensor B only;<br>' +
  '- "<b>+</b>" and "<b>-</b>" to adjust both sensors up or down for 1 step;<br>' +
  '- "<b>s</b>" to toggle sleep1/2/3; and<br>' +
  '- "<b>Esc</b>" to exit.<br><br>' +
  '<b>Ideal PAW3805 Targets</b> (while rolling ball):<br>' +
  '- <b>Step:</b> 12–18 (IR LED Current - Lower value save energy and improve sensor life.)<br>' +
  '- <b>Avg:</b> 60–110 (Average Brightness - &lt;50 too dim, &gt;130 saturated.)<br>' +
  '- <b>IQ:</b> &gt; 40 (Image Quality - Surface tracking quality, higher is better.)<br>' +
  '- <b>Shut:</b> 10–60&micro;s (Exposure - Lower when faster tracking, higher is preferable that indicates low stress.)<br>' +
  '- <b>OVF:</b> 0 (Overflow - 0 indicates no sensor clipping or overflow.)<br>' +
  '- <b>Sleep:</b> OFF while tuning, ON for normal battery/idle power saving.';
$('ledControls').parentNode.appendChild(benchHelp);

window.addEventListener('keydown', e => {
  if (!bench || ['INPUT', 'SELECT'].includes(document.activeElement.tagName)) return;
  if (e.key === 'Escape') { e.preventDefault(); buf = ''; setBench(false); return; }
  if (e.key.toLowerCase() === 's') {
    e.preventDefault(); buf = '';
    slp = !slp;
    tx(OP.SLP, [slp ? 1 : 0]);
    return;
  }
  if (e.key === '.') {
    const m = buf.trim().toLowerCase();
    buf = '';
    if (/^\d{1,2}$/.test(m)) {
      const val = Math.min(25, Math.max(0, parseInt(m, 10)));
      cfg.la = val; cfg.lb = val;
      tx(OP.LED, [cfg.la, cfg.lb]); syncUi();
      refreshSave();
    } else if (/^a\d{1,2}$/.test(m)) {
      cfg.la = Math.min(25, Math.max(0, parseInt(m.slice(1), 10)));
      tx(OP.LED, [cfg.la, cfg.lb]); syncUi();
      refreshSave();
    } else if (/^b\d{1,2}$/.test(m)) {
      cfg.lb = Math.min(25, Math.max(0, parseInt(m.slice(1), 10)));
      tx(OP.LED, [cfg.la, cfg.lb]); syncUi();
      refreshSave();
    }
    return;
  }
  if (e.key === '+') {
    if (Math.max(cfg.la, cfg.lb)<25) {
      cfg.la = cfg.la+1; cfg.lb = cfg.lb+1;
    }
    tx(OP.LED, [cfg.la, cfg.lb]); syncUi();
    refreshSave();
    return;
  }
  if (e.key === '-') {
    if (Math.min(cfg.la, cfg.lb)>0) {
      cfg.la = cfg.la-1; cfg.lb = cfg.lb-1;
    }
    tx(OP.LED, [cfg.la, cfg.lb]); syncUi();
    refreshSave();
    return;
  }
  if (e.key.length === 1) buf += e.key;
});

syncUi(); setOnline(false);
$('telemetryBox').style.cssText = 'white-space:pre-line;background:#0f172a;border:1px solid #334155;border-radius:6px;padding:10px 12px;font-family:monospace;font-size:13px;line-height:1.5;color:#38bdf8';
refreshSave();
