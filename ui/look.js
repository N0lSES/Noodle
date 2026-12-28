// Nabbit's look for this window: the parts CSS can't draw by itself, on one grid of 2 px cells with one dither pattern.
// The same as Nabbit's own (its src/look.js): the light main button whose end breaks up into dots, titles that drift,
// the grunge and the big faint name behind the page, points tied to the mouse, and the light under it. look.css has the rest.
(() => {
	'use strict';
	const PICS = {"Noodle": [299, "iVBORw0KGgoAAAANSUhEUgAAASsAAABYCAQAAAAHbBnkAAAEH0lEQVR42u2dUZKkIAyG0117I+ZMeCY4k5zJfdipmtqZVqIkgD3f36+2MfiJkEB8bIKQtZ40AQIrBFYIrBACKwRWCKwQAisEVgisEAIrBFaoRUGSBMPjzPWHe3QzoKIECSKSTY4DK4D6BMXmOLACqPsABVZ3UJSoAkV7HEN2JKLufaaC6idWSbbdX2yytO6eF/3qAENqBAuBFWChfmOryd7h6D2wGha3Re+dvAEs5BJgCJJoOGQftwqy0nTIPhwKWMglys6rELkkbyJgIXFINUcRWaRXbuxffux4FlpEpHz+7min9bz+PotkxbV9S9Cl7aziJqrfunuG2j/jwX/3taqvbE47qXI/grJ1g4vP6djHdqy0YF3DKlxy+8v9oLzVM9pZnbFq9Tn6YqVr1CtYpa1dGuh72TnbN6xqXM5jFQ18Tp5Y6cA6j5XFzT50vrOduFmqDSsrn9fXvj677gSRIasljmesvezMNG+OZj7vxC/1WJWuUaxougRn/2y97MwU5bO9lpdn02OVq2CtppsCrJ/PkXZkqghf8u/7zvRWSzew7F+pr5/Q+9qZqW2lBSuRUt3KaNO9+mxK+rkAsZcdmWohURCfLWcNyZtcjalbDEy9FjbHYXbmwcrrWmJbTjBXe6x2sEKn57SXnZnW/8c+Pp8PMCzVjFDb7Cp0ut3h9vjO9Mh+A/ZK3OqjClZLLCgc9pWP6i8rzz27nQ+HZHOrz4v2mq6FQzVg2T8XRbVa4sj1cCM7xQGs0DBqrg2BgsV6q8UNrCPXLQK389gpilbupWJ73NOt5xi3Q6e8jZ1+q66SclXP6r06VAcWuscjIvMsOs6K8CgbKYS17OdHWICFHOpb1YfugAVWLsEGxlhg5dJjsfULrC7NCQsFjJB17dAypvo3MpMmdVNL7DiUpM0dI8IyLJ0q06aQJ/Plach7dg4ARtMmGm8n3LCi8oAC2otzTFg3o0xNWbjZ7IRuMXvbVJt6/1ho3Lu8KfcJhs1PI+yIk41r+wS9lDz2CZ6JYo1Lr5YhdubK65W7fkViMQDr3re7XFxo02fG18Xnp4OBPKnreZidMhFW5Z5YtQcbfF5P+UVvVTrduF/3Gnw6PRN5sjnl69Vh97Uz23y99PlC19IEln3UPg+1IxMFiz1e/qXfh9/anops6vz+2XrZKROBlf0nEZ7fE2wLNixmzh+P9XrZyRPNCBfjayl9P1O5TADWUu0n+tlpaQ/bDV6Lc+9pHGW/Up/SvmTq+ZqecfIapenH/RldO/SwwKU3VprShlQ6riEV/oMhDa90XMXqsWm3uV/vgmtb5x9CXfbXo5WyM1cNEr/Fx9bd69UsCtf5fGIU/eBTyYgvyyOwQmCFEFghsEJghRBYIbBCYIUQWCGwQmCFEFghsEJghRBYIbBCb6S/CeVjBPfQpksAAAAASUVORK5CYII="]}; // the titles, drawn (name: width, picture)
	const PANELS = 'section, .stage button, dialog, .card, footer', NAME = 'Noodle';
	const BAYER = [0, 32, 8, 40, 2, 34, 10, 42, 48, 16, 56, 24, 50, 18, 58, 26, 12, 44, 4, 36, 14, 46, 6, 38, 60, 28, 52, 20, 62, 30, 54, 22, 3, 35, 11, 43, 1, 33, 9, 41, 51, 19, 59, 27, 49, 17, 57, 25, 15, 47, 7, 39, 13, 45, 5, 37, 63, 31, 55, 23, 61, 29, 53, 21];
	const at = (x, y) => (BAYER[(y & 7) * 8 + (x & 7)] + .5) / 64, calm = matchMedia('(prefers-reduced-motion: reduce)'), root = document.documentElement;
	const canvas = (w, h) => Object.assign(document.createElement('canvas'), { width: w, height: h }), INK = [235, 235, 230], ink = `rgb(${INK})`;
	const add = (tag, cls, to = document.body) => { const e = document.createElement(tag); e.className = cls; e.setAttribute('aria-hidden', 'true'); to.append(e); return e; };

	// ---------- The stroke under what's picked, and the fading end of a picked row ----------
	function stroke(w, h) { const c = canvas(w, h), g = c.getContext('2d'); g.fillStyle = ink; for (let y = 0; y < h; y++) { const wob = .78 + .5 * Math.abs(Math.sin((y + 1) * 12.9898) % 1); for (let x = 0; x < w; x++) if (at(x, y) < Math.min(1, (1 - x / w) * 1.7) * wob) g.fillRect(x, y, 1, 1); } return `url(${c.toDataURL()})`; }
	function fade() { const c = canvas(24, 8), g = c.getContext('2d'); g.fillStyle = `rgba(${INK},.1)`; for (let y = 0; y < 8; y++) for (let x = 0; x < 24; x++) if (at(x, y) < 1 - (x + .5) / 24) g.fillRect(x, y, 1, 1); return `url(${c.toDataURL()})`; }
	root.style.setProperty('--stroke', stroke(24, 4)); root.style.setProperty('--stroke-s', stroke(12, 3)); root.style.setProperty('--pick', fade());

	// ---------- The main button ----------
	const FRAMES = 16, END = 28, made = new Map();
	function raise(b) { const w = b.offsetWidth, h = b.offsetHeight, key = `${w},${h}`; if (w < 8 || h < 8 || b.kKey === key) return; b.kKey = key; if (!made.has(key)) made.set(key, block(w, h, INK)); b.style.setProperty('--rs', made.get(key)); }
	function block(w, h, c) {
		const lum = c[0] + c[1] + c[2] > 384, mix = (k, to) => c.map((v) => Math.round(v + (to - v) * k)), tiny = w < 40;
		const T = lum ? [mix(1, 255), mix(0.5, 255), mix(0.04, 0), mix(0.19, 0), mix(0.36, 0)] : [mix(0.32, 255), mix(0.15, 255), mix(0.03, 255), mix(0.18, 0), mix(0.5, 0)];
		const cv = canvas(w, h * FRAMES), g = cv.getContext('2d'), im = g.createImageData(w, h * FRAMES), fall = (d) => Math.max(0, Math.min(1, 1.3 - (d + 0.5) / 4));
		for (let f = 0; f < FRAMES; f++) for (let y = 0; y < h; y++) {
			const row = y >> 1, ph = row * 0.55, ebb = tiny ? 0 : (Math.sin(f / FRAMES * Math.PI * 2 + ph) - Math.sin(ph)) * 5;
			for (let x = 0; x < w; x++) {
				const e = (x & ~1) - (w - END) - ebb; if (!tiny && e >= 0 && at((x >> 1) - f, row) >= 1.06 - (e + 1) / (END - ebb)) continue;
				const v = (fall(Math.min(x, y)) - fall(h - 1 - y)) * 2, n = Math.sign(v) * Math.min(2, Math.floor(Math.abs(v) + at(x - f, y) * 0.98));
				im.data.set([...T[2 - n], 255], ((f * h + y) * w + x) * 4);
			}
		}
		g.putImageData(im, 0, 0); return `url(${cv.toDataURL()})`;
	}
	const sized = new ResizeObserver((l) => l.forEach((e) => raise(e.target)));

	// ---------- Titles ----------
	const heads = new Map(), FONT = "'Sui Generis', Michroma, sans-serif";
	function written(words) { const g = canvas(1, 1).getContext('2d'), f = `700 68px ${FONT}`; g.font = f; const c = canvas(Math.ceil(g.measureText(words).width) + 12, 88), k = c.getContext('2d'); k.font = f; k.textBaseline = 'middle'; k.fillStyle = k.strokeStyle = '#fff'; k.lineWidth = 7; k.fillText(words, 4, 44); if (!document.fonts.check("20px 'Sui Generis'")) k.lineJoin = 'round', k.strokeText(words, 4, 44); return c; }
	function heading(el) {
		const words = [...el.childNodes].filter((n) => n.nodeType === 3).map((n) => n.data).join('').trim(), p = PICS[words], had = heads.get(el);
		if (!words || (had && had.words === words && had.cv.isConnected)) return; if (had) had.cv.remove();
		const me = { words, el, cv: add('canvas', 'k-head', el), last: -1e9 }; heads.set(el, me); el.classList.add('k-titled');
		if (p) { const i = new Image(); i.src = `data:image/png;base64,${p[1]}`; i.decode().then(() => { me.pic = i; run(); }, () => el.classList.remove('k-titled')); } else document.fonts.load(`20px ${FONT}`).then(() => { me.pic = written(words); run(); }, () => el.classList.remove('k-titled')); // (a name you gave it)
	}
	function fitHead(me) {
		if (!me.pic || !me.el.offsetWidth) return false; const cells = Math.round(parseFloat(getComputedStyle(me.el).fontSize) / 2), S = 4, w = me.pic.width * cells * S / 68, h = me.pic.height * cells * S / 68, W = Math.ceil(w / S) + 8, H = Math.round(cells * 1.6) + 4, big = canvas(W * S, H * S);
		big.getContext('2d').drawImage(me.pic, 4 * S, (H * S - h) / 2, w, h); Object.assign(me, { src: big, W, H, mid: canvas(W, H) }); me.cv.width = W; me.cv.height = H; Object.assign(me.cv.style, { width: `${W * 2}px`, height: `${H * 2}px` }); me.el.style.width = `${Math.ceil(w / S) * 2}px`; return true;
	}
	function drawHead(me, ms) {
		const { W, H, src, mid, cv } = me, t = ms / 1000, wave = (s) => Math.sin(t * 2 * Math.PI / s), m = mid.getContext('2d', { willReadFrequently: true });
		m.setTransform(1, 0, 0, 1, 0, 0); m.clearRect(0, 0, W, H); m.imageSmoothingQuality = 'high';
		m.translate(W / 2 + wave(11.3) * 1.2, H / 2 + wave(8.1) * 0.7); m.rotate(wave(13.7) * (W > 220 ? 0.35 : 0.6) * Math.PI / 180); m.drawImage(src, -W / 2, -H / 2, W, H);
		const a = m.getImageData(0, 0, W, H), d = a.data, c = INK;
		for (let y = 0, i = 0; y < H; y++) for (let x = 0; x < W; x++, i += 4) { if (d[i + 3] / 255 < 0.42 + at(x, y) * 0.2) { d[i + 3] = 0; continue; } d[i] = c[0]; d[i + 1] = c[1]; d[i + 2] = c[2]; d[i + 3] = 255; }
		cv.getContext('2d').putImageData(a, 0, 0);
	}

	// ---------- Behind the page ----------
	const back = add('canvas', 'k-back'), dust = new Image(); document.body.prepend(back);
	// The grunge picture has edges. Each piece runs into the next through a band of scattered dots, and every other row starts elsewhere.
	function grime(W, H) {
		const w = dust.width, h = dust.height, B = 88, X = w - B, Y = h - B, t = canvas(w, h).getContext('2d', { willReadFrequently: true }), out = new Uint8Array(W * H); t.drawImage(dust, 0, 0); const a = t.getImageData(0, 0, w, h).data;
		const chance = (x, y) => { const n = Math.sin(x * 12.9898 + y * 78.233) * 43758.5453; return n - Math.floor(n); };
		for (let y = 0, i = 0; y < H; y++) for (let x = 0; x < W; x++, i++) {
		  const c = chance(x, y); let r = Math.floor(y / Y), v = y - r * Y; if (r && v < B && c > v / B) { r--; v += Y; }
		  let u = x + (r % 3) * 184, k = Math.floor(u / X); u -= k * X; if (k && u < B && chance(y, x) > u / B) u += X;
		  out[i] = a[(v * w + u) * 4 + 3];
		}
		return out;
	}
	async function paintBack() {
		const W = Math.ceil(innerWidth / 2), H = Math.ceil(innerHeight / 2), p = PICS[NAME], big = new Image(); big.src = `data:image/png;base64,${p[1]}`; dust.src ||= getComputedStyle(root).getPropertyValue('--grunge').trim().slice(5, -2);
		try { await dust.decode(); await big.decode(); } catch { return; }
		const g = canvas(W, H).getContext('2d'), n = canvas(W, H).getContext('2d'), S = 1.44; g.drawImage(big, 8, H - big.height * S - 4, big.width * S, big.height * S); n.filter = 'blur(9px)'; n.drawImage(g.canvas, 0, 0); n.drawImage(g.canvas, 0, 0);
		const word = g.getImageData(0, 0, W, H).data, near = n.getImageData(0, 0, W, H).data, dirt = grime(W, H), im = g.createImageData(W, H), o = im.data;
		for (let y = 0, i = 0; y < H; y++) for (let x = 0; x < W; x++, i += 4) { const a = word[i + 3] > 128 ? (at(x, y) < .55 ? 23 : 0) : dirt[i >> 2] && near[i + 3] / 255 * .9 < at(x, y) ? 26 : 0; o[i] = INK[0]; o[i + 1] = INK[1]; o[i + 2] = INK[2]; o[i + 3] = a; }
		back.width = W; back.height = H; back.getContext('2d').putImageData(im, 0, 0);
	}
	let later = 0; addEventListener('resize', () => { clearTimeout(later); later = setTimeout(paintBack, 120); }); paintBack();

	// ---------- Points tied to the mouse, and the light under it ----------
	const net = add('canvas', 'k-net'), lamp = add('canvas', 'k-lamp'), R = 44, REACH = 92, dots = []; back.after(net); lamp.width = lamp.height = R * 2;
	let mouse = null, moved = 0;
	function points(dt) {
		const W = Math.ceil(innerWidth / 2), H = Math.ceil(innerHeight / 2), g = net.getContext('2d'); if (net.width !== W || net.height !== H) { net.width = W; net.height = H; }
		const want = Math.round(W * H / 3500); while (dots.length < want) dots.push({ x: Math.random() * W, y: Math.random() * H, vx: (Math.random() - .5) * 5, vy: (Math.random() - .5) * 5, big: Math.random() < .25 }); dots.length = want; g.clearRect(0, 0, W, H);
		const mx = mouse ? mouse.clientX / 2 : 0, my = mouse ? mouse.clientY / 2 : 0;
		for (const p of dots) {
			p.x = (p.x + p.vx * dt + W) % W; p.y = (p.y + p.vy * dt + H) % H; const x = Math.round(p.x), y = Math.round(p.y), d = mouse ? Math.hypot(mx - x, my - y) : 1e9;
			if (d < REACH) { const near = 1 - d / REACH, k = Math.ceil(Math.max(Math.abs(mx - x), Math.abs(my - y))) || 1; g.fillStyle = `rgba(${INK},.62)`; for (let i = 0; i <= k; i++) { const f = i / k, a = Math.round(mx + (x - mx) * f), b = Math.round(my + (y - my) * f); if (at(a, b) < Math.min(1, near * 1.15 + .12) * (1 - f * .35)) g.fillRect(a, b, 1, 1); } const s = near > .5 ? 3 : 2; g.fillRect(x - (s >> 1), y - (s >> 1), s, s); }
			else { g.fillStyle = `rgba(${INK},.3)`; const s = p.big ? 2 : 1; g.fillRect(x, y, s, s); }
		}
	}
	function shine() {
		const p = mouse && !calm.matches && mouse.target.closest?.(PANELS); lamp.style.visibility = p ? 'visible' : 'hidden'; if (!p) return;
		const q = p.getBoundingClientRect(), cx = mouse.clientX >> 1, cy = mouse.clientY >> 1, g = lamp.getContext('2d'), D = R * 2; lamp.style.transform = `translate(${(cx - R) * 2}px, ${(cy - R) * 2}px)`; g.clearRect(0, 0, D, D); g.fillStyle = ink;
		for (let y = Math.max(0, Math.ceil(q.top / 2) - cy + R); y < Math.min(D, Math.floor(q.bottom / 2) - cy + R); y++) for (let x = Math.max(0, Math.ceil(q.left / 2) - cx + R); x < Math.min(D, Math.floor(q.right / 2) - cx + R); x++) { const f = 1 - Math.hypot(x - R, y - R) / R; if (f > 0 && at(x + cx - R, y + cy - R) < f * f * (3 - 2 * f) * .8) g.fillRect(x, y, 1, 1); }
	}
	addEventListener('mousemove', (e) => { mouse = e; moved = performance.now(); shine(); run(); }, { passive: true }); root.addEventListener('mouseleave', () => { mouse = null; shine(); });

	// ---------- One clock (16 pictures a second for titles, 30 for the points, every frame while the mouse moves; none in the background) ----------
	let raf = 0, lastNet = 0;
	function frame(ms) {
		raf = 0; if (document.hidden) return; const quiet = calm.matches;
		for (const [el, h] of heads) { if (!el.isConnected) { heads.delete(el); continue; } if (!el.offsetWidth || (!h.src && !fitHead(h))) continue; if (quiet ? h.last === -1e9 : ms - h.last > 60) { drawHead(h, quiet ? 0 : ms); h.last = ms; } }
		if (!quiet && (ms - lastNet > 31 || performance.now() - moved < 400)) { points(Math.min(.1, (ms - lastNet) / 1000)); lastNet = ms; }
		if (!quiet) { if (document.hasFocus()) raf = requestAnimationFrame(frame); else setTimeout(run, 500); }
	}
	function run() { if (!raf) raf = requestAnimationFrame(frame); }
	addEventListener('focus', run); document.addEventListener('visibilitychange', run);

	// ---------- Sliders' filled part (--a to --b), and what's new on the page ----------
	const fill = (r) => { const lo = +r.min || 0, hi = +(r.max || 100), p = (v) => `${(v - lo) / (hi - lo || 1) * 100}%`, z = lo < 0 && hi > 0 ? 0 : lo; r.style.setProperty('--a', p(Math.min(z, r.value))); r.style.setProperty('--b', p(Math.max(z, r.value))); };
	const value = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, 'value'); Object.defineProperty(HTMLInputElement.prototype, 'value', { ...value, set(v) { value.set.call(this, v); if (this.type === 'range') fill(this); } });
	addEventListener('input', (e) => { if (e.target.type === 'range') fill(e.target); }, true);
	let soon = false;
	function scan() { soon = false; document.querySelectorAll('button.go, #open, #nameBox .box.strong').forEach((b) => { if (!b.kSized) { b.kSized = true; sized.observe(b); } }); document.querySelectorAll('h1, .brand b').forEach(heading); document.querySelectorAll('input[type=range]').forEach(fill); run(); }
	new MutationObserver(() => { if (!soon) { soon = true; setTimeout(scan, 30); } }).observe(document.body, { childList: true, subtree: true, attributes: true, attributeFilter: ['class', 'hidden', 'max', 'min'], characterData: true }); scan();
})();
