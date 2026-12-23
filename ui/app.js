// Noodle's screens. The sound is made elsewhere (src/engine); this asks for changes and shows what comes back.
'use strict';
const $ = (id) => document.getElementById(id);
const host = window.chrome && window.chrome.webview;
const tell = (t, more) => host && host.postMessage(JSON.stringify({ t, ...more }));
const el = (tag, props, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };

const INSTRUMENTS = [['Guitar', [['g6', '6-string guitar'], ['g7', '7-string guitar'], ['g8', '8-string guitar'], ['bar', 'Baritone guitar'], ['g12', '12-string guitar'], ['ac', 'Acoustic guitar']]], ['Bass', [['b4', '4-string bass'], ['b5', '5-string bass'], ['b6', '6-string bass']]], ['Other', [['uke', 'Ukulele']]]];
const kindOf = (i) => (i === 'uke' || i === 'ac' ? 'acoustic' : i[0] === 'b' && i !== 'bar' ? 'bass' : 'guitar');
const STANDARD = [['Standard', 'E2 A2 D3 G3 B3 E4'], ['Drop D', 'D2 A2 D3 G3 B3 E4'], ['Half step down', 'Eb2 Ab2 Db3 Gb3 Bb3 Eb4']];
const SIX = [...STANDARD, ['Whole step down', 'D2 G2 C3 F3 A3 D4'], ['Drop C', 'C2 G2 C3 F3 A3 D4'], ['DADGAD', 'D2 A2 D3 G3 A3 D4'], ['Open G', 'D2 G2 D3 G3 B3 D4']];
const TUNE = {
	g6: SIX, ac: SIX, g12: STANDARD,
	g7: [['Standard', 'B1 E2 A2 D3 G3 B3 E4'], ['Drop A', 'A1 E2 A2 D3 G3 B3 E4'], ['Half step down', 'Bb1 Eb2 Ab2 Db3 Gb3 Bb3 Eb4']],
	g8: [['Standard', 'F#1 B1 E2 A2 D3 G3 B3 E4'], ['Drop E', 'E1 B1 E2 A2 D3 G3 B3 E4']],
	bar: [['B standard', 'B1 E2 A2 D3 F#3 B3'], ['A standard', 'A1 D2 G2 C3 E3 A3'], ['Drop A', 'A1 E2 A2 D3 F#3 B3']],
	b4: [['Standard', 'E1 A1 D2 G2'], ['Drop D', 'D1 A1 D2 G2'], ['Half step down', 'Eb1 Ab1 Db2 Gb2']],
	b5: [['Standard', 'B0 E1 A1 D2 G2'], ['High C', 'E1 A1 D2 G2 C3']],
	b6: [['Standard', 'B0 E1 A1 D2 G2 C3']],
	uke: [['Standard', 'G4 C4 E4 A4'], ['Low G', 'G3 C4 E4 A4'], ['Baritone', 'D3 G3 B3 E4']],
};
const SEMI = { C: 0, Db: 1, D: 2, Eb: 3, E: 4, F: 5, 'F#': 6, Gb: 6, G: 7, Ab: 8, A: 9, Bb: 10, B: 11 }, NOTES = ['C', 'C#', 'D', 'Eb', 'E', 'F', 'F#', 'G', 'Ab', 'A', 'Bb', 'B'];

// Noodle's own amps, and the starting rigs made with them. Only what differs from BASE is said.
const VOICES = [['Noodle clean', 'Clean guitar amp'], ['Noodle crunch', 'Guitar amp, breaking up'], ['Noodle lead', 'Guitar amp, high gain'], ['Noodle bass', 'Warm bass amp'], ['Noodle acoustic', 'Flat and natural']];
const BASE = { 'gate.on': 1, 'gate.threshold': 3, 'gate.release': 4, 'drive.on': 0, 'drive.drive': 3, 'drive.tone': 6, 'drive.level': 5, 'amp.on': 1, 'amp.voice': 1, 'amp.input': 5, 'amp.bass': 5, 'amp.middle': 5, 'amp.treble': 5, 'amp.output': 5, 'cab.on': 1, 'cab.low': 2, 'cab.high': 8, 'delay.on': 0, 'delay.time': 400, 'delay.repeats': 3, 'delay.mix': 3, 'reverb.on': 1, 'reverb.size': 3, 'reverb.mix': 2 };
const RIGS = {
	crunch: ['Velvet crunch', { 'amp.middle': 6 }],
	clean: ['Clear and clean', { 'amp.voice': 0, 'reverb.mix': 2.5 }],
	fingers: ['Clean fingers', { 'amp.voice': 0, 'amp.input': 4, 'amp.treble': 4.5, 'reverb.size': 5, 'reverb.mix': 3.5, 'gate.threshold': 1 }],
	heavy: ['Tight and heavy', { 'amp.voice': 2, 'drive.on': 1, 'drive.drive': 1, 'drive.level': 6, 'amp.middle': 4.5, 'gate.threshold': 5, 'gate.release': 2, 'cab.low': 4, 'reverb.on': 0 }],
	lead: ['Singing lead', { 'amp.voice': 2, 'amp.input': 6, 'amp.middle': 6.5, 'delay.on': 1, 'delay.mix': 2.5, 'reverb.size': 5, 'reverb.mix': 2.5 }],
	slide: ['Slow burn', { 'amp.input': 4, 'drive.on': 1, 'drive.drive': 4, 'delay.on': 1, 'delay.time': 320, 'delay.mix': 2, 'gate.on': 0 }],
	fingersB: ['Warm low end', { 'amp.voice': 3, 'cab.low': 0, 'cab.high': 6, 'reverb.on': 0, 'gate.threshold': 2 }],
	pickB: ['Growling pick', { 'amp.voice': 3, 'amp.input': 7, 'drive.on': 1, 'drive.drive': 4, 'drive.tone': 7, 'amp.middle': 6, 'cab.low': 0, 'reverb.on': 0 }],
	slapB: ['Slap and snap', { 'amp.voice': 3, 'amp.input': 3, 'amp.bass': 6, 'amp.middle': 3.5, 'amp.treble': 7, 'cab.on': 0, 'reverb.on': 0 }],
	natural: ['Natural acoustic', { 'amp.voice': 4, 'cab.on': 0, 'gate.on': 0, 'reverb.size': 4, 'reverb.mix': 2.5 }],
	tapA: ['Close and quick', { 'amp.voice': 4, 'cab.on': 0, 'gate.on': 0, 'amp.bass': 4, 'amp.middle': 4, 'amp.treble': 6, 'reverb.mix': 1.5 }],
};
const STYLES = {
	guitar: { Picking: 'crunch', Strumming: 'clean', Fingerstyle: 'fingers', 'Palm muting': 'heavy', Tapping: 'lead', 'Sweep picking': 'lead', Slide: 'slide' },
	acoustic: { Strumming: 'natural', Fingerstyle: 'natural', Percussive: 'tapA', Picking: 'tapA', Slide: 'natural' },
	bass: { Fingers: 'fingersB', Pick: 'pickB', 'Slap and pop': 'slapB', Tapping: 'slapB' },
};
const STAGES = [
	['gate', 'Gate', 'Keeps hum and strings quiet when you stop. Turn the threshold up until the hum goes.', [['threshold', 'Threshold'], ['release', 'Release']]],
	['drive', 'Drive', 'An overdrive pedal in front of the amp. Low drive and high level tightens a heavy amp.', [['drive', 'Drive'], ['tone', 'Tone'], ['level', 'Level']]],
	['amp', 'Amp', '', [['input', 'Input'], ['bass', 'Bass'], ['middle', 'Middle'], ['treble', 'Treble'], ['output', 'Output']]],
	['cab', 'Cab', 'The speaker, and what’s cut off below and above.', [['low', 'Low cut'], ['high', 'High cut']]],
	['delay', 'Delay', 'Repeats what you play.', [['time', 'Time', 60, 1200, 10, ' ms'], ['repeats', 'Repeats'], ['mix', 'Mix']]],
	['reverb', 'Reverb', 'A room around you.', [['size', 'Size'], ['mix', 'Mix']]],
];

let S = null; // what the program last said
let ui = { inst: 'g6', style: 'Picking', rigs: [], rig: 'Velvet crunch', tuning: {}, quiet: true, lefty: false };
let P = {}, sel = 'amp', kind = 'All', muted = false, screen = 'rig', lock = -1, before = null;
const keep = () => tell('keep', { ui });
const param = (id, v) => { P[id] = v; tell('param', { id, v }); };
const say = (text, bad, action, run) => { const s = $('say'); s.className = bad ? 'bad' : ''; s.textContent = text; if (action) s.append(el('button', { textContent: action, onclick: () => { s.hidden = true; run(); } })); s.hidden = false; clearTimeout(say.t); say.t = setTimeout(() => { s.hidden = true; }, bad ? 8000 : 5000); };

// ---- rigs ----
const fileOf = (path) => S.files.find((f) => f.path === path);
const SOUND = Object.keys(BASE);
const now = () => ({ params: Object.fromEntries(SOUND.map((k) => [k, P[k]])), amp: S.amp, cab: S.cab });
const starter = (key) => ({ name: RIGS[key][0], params: { ...BASE, ...RIGS[key][1] }, amp: '', cab: '' });
const starters = () => [...new Set(Object.values(STYLES[kindOf(ui.inst)]))].map(starter);
const findRig = (name) => ui.rigs.find((r) => r.name === name) || Object.keys(RIGS).map(starter).find((r) => r.name === name);
const same = (a, b) => a.amp === b.amp && a.cab === b.cab && SOUND.every((k) => Math.abs((a.params[k] ?? BASE[k]) - b.params[k]) < 0.01);
const edited = () => { const r = findRig(ui.rig); return !r || !same(r, now()); };
function useRig(r) {
	const was = { ...now(), name: ui.rig }, lost = edited();
	ui.rig = r.name; keep(); tell('rig', { params: { ...BASE, ...r.params }, amp: r.amp || '', cab: r.cab || '' });
	if (lost) say('Your changes to ' + was.name + ' weren’t saved.', false, 'Bring them back', () => { ui.rig = was.name; keep(); tell('rig', was); });
}
function drawTop() {
	const mine = ui.rigs.some((r) => r.name === ui.rig), e = edited();
	$('rigName').textContent = ui.rig + (e ? ' *' : ''); $('rigName').title = e ? 'Changed since it was saved' : '';
	const opts = [];
	if (ui.rigs.length) opts.push(el('optgroup', { label: 'Yours' }, ...ui.rigs.map((r) => new Option(r.name, r.name))));
	opts.push(el('optgroup', { label: 'To start from' }, ...starters().filter((r) => !ui.rigs.some((m) => m.name === r.name)).map((r) => new Option(r.name, r.name))));
	$('rigs').replaceChildren(...opts); $('rigs').value = ui.rig;
	if ($('rigs').selectedIndex < 0) { $('rigs').prepend(new Option(ui.rig, ui.rig)); $('rigs').selectedIndex = 0; }
	$('inst').value = $('tInst').value = ui.inst;
	const styles = Object.keys(STYLES[kindOf(ui.inst)]);
	$('style').replaceChildren(...styles.map((s) => new Option(s, s))); $('style').value = ui.style;
	$('drop').hidden = !mine;
}
function setInst(inst) {
	const other = kindOf(inst) !== kindOf(ui.inst); ui.inst = inst; lock = -1;
	const styles = STYLES[kindOf(inst)]; if (!styles[ui.style]) ui.style = Object.keys(styles)[0];
	keep(); if (other) useRig(starter(styles[ui.style])); drawTop(); drawTuner();
}
$('rigs').onchange = (e) => useRig(findRig(e.target.value));
$('style').onchange = (e) => { ui.style = e.target.value; useRig(starter(STYLES[kindOf(ui.inst)][ui.style])); };
$('inst').onchange = $('tInst').onchange = (e) => setInst(e.target.value);
$('save').onclick = () => { $('nameIn').value = ui.rig; $('nameBox').returnValue = ''; $('nameBox').showModal(); $('nameIn').select(); };
$('nameNo').onclick = () => $('nameBox').close();
$('nameBox').onclose = () => {
	const name = $('nameIn').value.trim(); if ($('nameBox').returnValue !== 'yes' || !name) return;
	const r = { name, ...now() }, at = ui.rigs.findIndex((x) => x.name === name);
	if (at < 0) ui.rigs.push(r); else ui.rigs[at] = r;
	ui.rig = name; keep(); drawTop(); say(name + ' is saved.');
};
$('drop').onclick = () => { const at = ui.rigs.findIndex((r) => r.name === ui.rig), r = ui.rigs[at]; if (!r) return; ui.rigs.splice(at, 1); keep(); drawTop(); say(r.name + ' is deleted.', false, 'Undo', () => { ui.rigs.splice(at, 0, r); keep(); drawTop(); }); };

// ---- the chain and its knobs ----
const ampName = () => (S.amp ? (fileOf(S.amp) || {}).name || 'A capture' : VOICES[P['amp.voice']][0]);
const cabName = () => (S.cab ? (fileOf(S.cab) || {}).name || 'A cabinet' : 'Plain cabinet');
const what = (id) => ({ gate: 'Quiet hum', drive: 'Overdrive', amp: ampName(), cab: cabName(), delay: P['delay.time'] + ' ms', reverb: P['reverb.size'] < 3.5 ? 'Small room' : P['reverb.size'] < 7 ? 'Big room' : 'Hall' }[id]);
function drawChain() {
	$('chain').replaceChildren(...STAGES.map(([id, name]) => {
		const b = el('button', { onclick: () => { sel = id; drawChain(); drawKnobs(); $('chain').querySelector('[aria-pressed=true]').focus(); }, ondblclick: () => flip(id) }, el('i'), el('span', {}, el('b', { textContent: name }), el('span', { textContent: what(id) })));
		b.setAttribute('aria-pressed', sel === id); b.setAttribute('aria-label', `${name}, ${what(id)}, ${P[id + '.on'] ? 'on' : 'off'}`);
		return el('div', { className: 'stage' + (P[id + '.on'] ? ' on' : '') + (id === 'amp' ? ' big' : '') }, b);
	}));
}
const flip = (id) => { param(id + '.on', P[id + '.on'] ? 0 : 1); drawChain(); drawKnobs(); drawTop(); };
function drawKnobs() {
	const [id, name, about, knobs] = STAGES.find((s) => s[0] === sel), on = !!P[id + '.on'], f = id === 'amp' && S.amp && fileOf(S.amp);
	const sw = el('button', { className: 'switch', textContent: on ? 'ON' : 'OFF', onclick: () => flip(id) }); sw.setAttribute('aria-pressed', on); sw.setAttribute('aria-label', name);
	const text = id === 'amp' ? (f ? [f.name, f.what, f.by && 'captured by ' + f.by].filter(Boolean).join(', ') + '. At 5, every knob leaves it as it was captured.' : VOICES[P['amp.voice']][1] + ', made by Noodle.') : about;
	$('knobs').replaceChildren(el('div', { className: 'row' }, el('h2', { textContent: name }), sw), el('p', { textContent: text }), ...knobs.map(([k, label, min = 0, max = 10, step = 0.5, unit = '']) => {
		const key = id + '.' + k, v = el('b', { textContent: P[key] + unit });
		const r = el('input', { type: 'range', min, max, step, value: P[key], oninput: () => { param(key, Number(r.value)); v.textContent = P[key] + unit; drawTop(); if (id === 'delay' || id === 'reverb') drawChain(); }, ondblclick: () => { r.value = BASE[key]; r.oninput(); } });
		return el('label', {}, el('span', {}, label, v), r);
	}));
}

// ---- amps and cabs ----
function drawTones() {
	$('kinds').replaceChildren(...['All', 'Amps', 'Cabs'].map((k) => { const b = el('button', { className: 'box', textContent: k, onclick: () => { kind = k; drawTones(); } }); b.setAttribute('aria-pressed', kind === k); return b; }));
	const files = S.files.map((f) => ({ ...f, on: S[f.kind] === f.path, note: f.gone ? 'Its file isn’t there' : f.kind === 'cab' ? 'Cabinet file' : ['Capture', f.what].filter(Boolean).join(': ') + (f.cabIn ? ', cab included' : ''), use: () => tell('load', { which: f.kind, path: f.path }) })).reverse();
	const own = VOICES.map(([name, note], i) => ({ name, note, kind: 'amp', on: !S.amp && P['amp.voice'] === i, use: () => { param('amp.voice', i); if (S.amp) tell('load', { which: 'amp', path: '' }); else draw(); } }));
	own.push({ name: 'Plain cabinet', note: 'Speaker, made by Noodle', kind: 'cab', on: !S.cab, use: () => tell('load', { which: 'cab', path: '' }) });
	const at = $('list').scrollTop;
	$('list').replaceChildren(...[...files, ...own].filter((t) => kind === 'All' || t.kind === (kind === 'Amps' ? 'amp' : 'cab')).map((t) => {
		const use = el('button', { className: 'use', disabled: !!t.gone, onclick: () => { sel = t.kind; t.use(); } }, el('b', { textContent: t.name, title: t.path || '' }), el('span', { textContent: t.note }), el('span', { textContent: t.on ? 'In use' : t.gone ? '' : 'Use' })); use.setAttribute('aria-pressed', t.on);
		const row = el('div', { className: 'tone' + (t.on ? ' on' : '') + (t.gone ? ' gone' : '') }, use);
		if (t.path) { const x = el('button', { className: 'x', textContent: '×', title: 'Take off this list (the file stays where it is)', onclick: () => tell('unlist', { path: t.path }) }); x.setAttribute('aria-label', 'Take ' + t.name + ' off this list'); row.append(x); }
		return row;
	}));
	$('list').scrollTop = at;
}
$('open').onclick = () => tell('pick');
$('more').onclick = () => tell('link', { to: 'tone3000' });

// ---- tuner ----
const midiOf = (n) => 12 * (Number(n.slice(-1)) + 1) + SEMI[n.slice(0, -1)];
const tuningNow = () => { const l = TUNE[ui.inst]; return l.find((t) => t[0] === ui.tuning[ui.inst]) || l[0]; };
const strings = () => tuningNow()[1].split(' ');
const spoke = (c, r0, r1) => { const a = (-90 + c * 1.35) * Math.PI / 180; return `M${280 + Math.cos(a) * r0} ${245 + Math.sin(a) * r0}L${280 + Math.cos(a) * r1} ${245 + Math.sin(a) * r1}`; };
const svg = (d, c, w) => { const p = document.createElementNS('http://www.w3.org/2000/svg', 'path'); p.setAttribute('d', d); p.setAttribute('stroke', c); p.setAttribute('stroke-width', w); return p; };
const needle = svg(spoke(0, 70, 182), '#3a3a38', 6);
for (let c = -50; c <= 50; c += 5) $('dial').append(svg(spoke(c, c === 0 ? 190 : c % 25 === 0 ? 205 : 215, 235), c === 0 ? '#4cc38a' : '#8a8a86', c === 0 ? 5 : 2));
$('dial').append(needle);
function drawTuner() {
	$('tuning').replaceChildren(...TUNE[ui.inst].map(([n]) => new Option(n, n))); $('tuning').value = tuningNow()[0];
	$('quiet').checked = ui.quiet; $('lefty').checked = ui.lefty;
	const list = strings().map((n, i) => { const name = n.replace(/\d/, ''), b = el('button', { textContent: ui.inst === 'g12' ? name + name : name, title: 'Listen for this string only', onclick: () => { lock = lock === i ? -1 : i; drawTuner(); } }); b.dataset.i = i; b.setAttribute('aria-pressed', lock === i); return b; });
	$('strings').replaceChildren(...(ui.lefty ? list.reverse() : list));
}
$('tuning').onchange = (e) => { ui.tuning[ui.inst] = e.target.value; lock = -1; keep(); drawTuner(); };
$('quiet').onchange = (e) => { ui.quiet = e.target.checked; keep(); hush(); };
$('lefty').onchange = (e) => { ui.lefty = e.target.checked; keep(); drawTuner(); };
let heard = [], still = 0, shown = 0;
function hear(hz) {
	if (!hz) { if (++still === 12) { heard = []; $('note').className = 'none'; $('note').textContent = '–'; $('advice').textContent = 'Play a string'; $('hz').textContent = ''; needle.setAttribute('d', spoke(0, 70, 182)); needle.setAttribute('stroke', '#3a3a38'); $('strings').querySelectorAll('.near').forEach((b) => b.classList.remove('near')); } return; }
	still = 0;
	const midi = 69 + 12 * Math.log2(hz / 440);
	if (heard.length && Math.abs(midi - heard[heard.length - 1]) > 0.6) heard = [];
	heard.push(midi); if (heard.length > 5) heard.shift();
	if (heard.length < 2) return; // (one odd reading isn't a note)
	const m = [...heard].sort((a, b) => a - b)[heard.length >> 1], list = strings().map(midiOf);
	const i = lock >= 0 ? lock : list.reduce((b, s, k) => (Math.abs(s - m) < Math.abs(list[b] - m) ? k : b), 0);
	const off = m - list[i], far = Math.abs(off) > 1.5 && lock < 0, target = far ? Math.round(m) : list[i], cents = Math.round((m - target) * 100), ok = Math.abs(cents) <= 3;
	shown += (Math.max(-50, Math.min(50, cents)) - shown) * 0.5;
	const color = ok ? '#4cc38a' : '#ff6a5f';
	$('note').className = ok ? 'in' : ''; $('note').textContent = far ? NOTES[((target % 12) + 12) % 12] : strings()[i].replace(/\d/, '');
	$('advice').textContent = ok ? 'In tune' : cents < 0 ? `Tune up, ${-cents} cents flat` : `Tune down, ${cents} cents sharp`;
	$('hz').textContent = (440 * 2 ** ((m - 69) / 12)).toFixed(1) + ' Hz';
	needle.setAttribute('d', spoke(shown, 70, 182)); needle.setAttribute('stroke', color);
	$('strings').querySelectorAll('button').forEach((b) => b.classList.toggle('near', !far && Number(b.dataset.i) === i));
}

// ---- footer ----
const hush = () => { const m = muted || (screen === 'tuner' && ui.quiet); tell('param', { id: 'mute', v: m ? 1 : 0 }); $('mute').setAttribute('aria-pressed', muted); $('mute').textContent = muted ? 'Muted' : 'Mute'; };
$('mute').onclick = () => { muted = !muted; hush(); };
$('trim').oninput = () => { param('input', Number($('trim').value)); foot(); };
$('trim').ondblclick = () => { param('input', 0); foot(); };
$('vol').oninput = () => { param('volume', Number($('vol').value)); foot(); };
const foot = () => { $('trim').value = P.input; $('trimV').textContent = (P.input > 0 ? '+' : '') + P.input + ' dB'; $('vol').value = P.volume; $('volV').textContent = P.volume; };
let clipT = 0, level = 0, drops = 0, dropT = 0;
function meters(m) {
	level = Math.max(m.in, level * 0.8);
	const db = 20 * Math.log10(level + 1e-6), i = $('mIn');
	if (m.clip) clipT = 40; else if (clipT) clipT--;
	if (m.drops > drops) dropT = 100; else if (dropT) dropT--;
	drops = m.drops;
	i.style.transform = `scaleX(${Math.max(0, Math.min(1, (db + 60) / 60))})`; i.className = clipT ? 'clip' : db > -6 ? 'hot' : '';
	const hint = clipT ? 'Too loud: turn the gain down on your interface' : m.load > 0.75 ? 'This rig is nearly too much for this PC' : dropT ? 'The sound skipped: try a bigger buffer in Sound' : '';
	if ($('hint').textContent !== hint) $('hint').textContent = hint;
	if (m.delay) showDelay(m.delay);
	if ('hz' in m) hear(m.hz);
}
const showDelay = (ms) => { $('delay').textContent = (ms < 10 ? ms.toFixed(1) : Math.round(ms)) + ' ms'; $('delay').className = ms > 20 ? 'slow' : ''; $('delay').title = 'From string to speaker, as your sound driver tells it'; };

// ---- sound settings ----
function drawSound() {
	const a = S.audio, c = a.choice, form = $('soundForm'), i = a.info;
	const pick = (label, opts, value, set) => { const s = el('select', { onchange: () => set(s.value) }, ...opts.map(([v, t]) => new Option(t, v))); s.value = String(value); if (s.selectedIndex < 0) s.selectedIndex = 0; return el('label', {}, label, s); };
	const change = (more) => tell('audio', { choice: { ...c, ...more } });
	const now = c.kind === 'asio' ? 'asio:' + c.driver : c.kind || '';
	const ways = [...(c.kind ? [] : [['', 'Choose…']]), ...a.asio.map((n) => ['asio:' + n, n + ' (ASIO)']), ['shared', 'Windows audio'], ['exclusive', 'Windows audio, to itself']];
	if (c.kind === 'asio' && !a.asio.includes(c.driver)) ways.unshift([now, c.driver + ' (not installed)']);
	form.replaceChildren(pick('Through', ways, now, (v) => { if (v) change(v.startsWith('asio:') ? { kind: 'asio', driver: v.slice(5), inChannel: 0, outChannel: 0, buffer: 0 } : { kind: v, driver: '', in: '', out: '', inChannel: 0, outChannel: 0, buffer: 0 }); }));
	const wa = c.kind === 'shared' || c.kind === 'exclusive', dev = (l) => [['', 'Whatever Windows uses'], ...l.map((d) => [d.id, d.name])];
	if (wa) form.append(pick('Guitar in', dev(a.ins), c.in || '', (v) => change({ in: v, inChannel: 0 })));
	if (i && i.ins.length > 1) form.append(pick(wa ? 'Side' : 'Guitar in', i.ins.map((n, k) => [k, wa ? n : `${k + 1}: ${n}`]), c.inChannel || 0, (v) => change({ inChannel: Number(v) })));
	if (wa) form.append(pick('Sound out', dev(a.outs), c.out || '', (v) => change({ out: v, outChannel: 0 })));
	if (i && i.outs.length > 2) form.append(pick(wa ? 'Speakers' : 'Sound out', i.outs.flatMap((n, k) => (k % 2 || k + 1 >= i.outs.length ? [] : [[k, `${k + 1} + ${k + 2}${wa ? '' : ': ' + n}`]])), c.outChannel || 0, (v) => change({ outChannel: Number(v) })));
	if (i && i.buffers.length > 1) form.append(pick('Buffer', i.buffers.map((b) => [b, `${b} samples (${(1000 * b / i.rate).toFixed(1)} ms)`]), i.buffer, (v) => change({ buffer: Number(v) })));
	if (i && i.panel) form.append(el('div', { className: 'row end' }, el('button', { className: 'box', textContent: 'Open its own settings', onclick: () => tell('panel') })));
	$('soundSay').textContent = a.trouble || (!c.kind ? (a.asio.length ? 'Plug your guitar into your interface and choose its ASIO driver: that has the shortest delay.' : 'Choose how your guitar comes in. If you have an audio interface, install its ASIO driver for the shortest delay; Windows audio works with anything.') : wa ? 'Use headphones if your input is a microphone, or it will howl. An interface’s ASIO driver has a shorter delay.' : 'A smaller buffer means less delay. Go back up a step if it crackles.');
	$('soundInfo').textContent = i ? `${i.name}, ${i.rate / 1000} kHz, about ${i.delay.toFixed(1)} ms from string to speaker.` : '';
}
$('soundClose').onclick = () => $('soundBox').close();
$('again').onclick = () => tell('reopen');

// ---- all of it ----
function go(to) {
	if (to === 'sound') { tell('look'); if (!$('soundBox').open) $('soundBox').showModal(); return; }
	$('soundBox').close();
	screen = to; $('rig').hidden = to !== 'rig'; $('tuner').hidden = to !== 'tuner';
	document.querySelectorAll('nav button').forEach((b) => (b.dataset.go === to ? b.setAttribute('aria-current', 'page') : b.removeAttribute('aria-current')));
	tell('tuner', { on: to === 'tuner' }); hush();
}
window.noodleGo = go;
document.querySelectorAll('[data-go]').forEach((b) => { b.addEventListener('click', () => go(b.dataset.go)); });
function draw() {
	const a = S.audio;
	drawTop(); drawChain(); drawKnobs(); drawTones(); foot(); if (a) drawSound();
	$('soundName').textContent = a.info ? a.info.name : a.choice.kind ? 'No sound' : 'Choose your sound'; if (a.info) showDelay(a.info.delay); else $('delay').textContent = '';
	$('trouble').hidden = !a.trouble; $('trouble').firstElementChild.textContent = a.trouble;
}
function got(m) {
	if (m.t === 'now') { if (S) meters(m); return; }
	if (m.t === 'say') { say(m.text, m.bad); return; }
	if (m.t !== 'state') return;
	const first = !S; S = m; P = m.params;
	if (first) {
		if (m.ui && m.ui.inst && TUNE[m.ui.inst]) ui = { ...ui, ...m.ui };
		if (!Object.keys(STYLES[kindOf(ui.inst)]).includes(ui.style)) ui.style = Object.keys(STYLES[kindOf(ui.inst)])[0];
		if (!m.ui || !m.ui.inst) { ui.rig = 'Velvet crunch'; tell('rig', starter('crunch')); keep(); }
	}
	draw();
	if (first) { drawTuner(); go('rig'); if (!m.audio.choice.kind) go('sound'); }
}
for (const id of ['inst', 'tInst']) $(id).replaceChildren(...INSTRUMENTS.map(([label, l]) => el('optgroup', { label }, ...l.map(([v, t]) => new Option(t, v)))));
addEventListener('keydown', (e) => {
	if (e.ctrlKey || e.altKey || document.querySelector('dialog[open]') || /^(SELECT|TEXTAREA)$/.test(e.target.tagName)) return;
	const k = e.key.toLowerCase();
	if (k === 't') go(screen === 'tuner' ? 'rig' : 'tuner'); else if (k === 'm') $('mute').click();
});
let over = 0;
addEventListener('dragenter', (e) => { e.preventDefault(); over++; $('dropHere').hidden = false; });
addEventListener('dragleave', () => { if (--over <= 0) { over = 0; $('dropHere').hidden = true; } });
addEventListener('dragover', (e) => e.preventDefault());
addEventListener('drop', (e) => { e.preventDefault(); over = 0; $('dropHere').hidden = true; const f = e.dataTransfer.files; if (host && f.length) host.postMessageWithAdditionalObjects('drop', f); });
if (host) host.addEventListener('message', (e) => got(e.data));
tell('ready');
