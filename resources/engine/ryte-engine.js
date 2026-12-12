// RYTE game engine runtime. One file runs the same game in two places: inside RYTE (Qt's
// JavaScript engine; RYTE draws the display list with QPainter) and in a browser (the exported
// HTML page draws it on a canvas). Nothing here touches a DOM, a file or the network.
//
// A scene is JSON (.ryscene): entities with a transform and components (sprite, shape, text,
// body, collider, camera, behaviours, events, script). See docs/GAME-ENGINE.md.
(function (root) {
	'use strict';

	function clone(v) { return JSON.parse(JSON.stringify(v)); }
	var plugins = {}; // type -> definition, from defineBehavior
	// A plugin behaviour's settings: its fields' defaults, then what the scene stores.
	function pluginSettings(def, b) { var out = {}; (def.fields || []).forEach(function (f) { if (f && f.key) out[f.key] = f['default']; }); for (var k in b) out[k] = b[k]; return out; }
	function num(v, d) { return typeof v === 'number' && isFinite(v) ? v : d; }
	// Named clips of a sprite sheet: "idle 0-3, run 4-9@12, jump 10-12 once" → { idle: { from, to, fps, loop } }.
	function clips(frames) {
		var text = typeof frames.clips === 'string' ? frames.clips : '';
		if (frames._clipsText === text) return frames._clips;
		var out = {};
		text.split(',').forEach(function (part) {
			var m = /^\s*([\w-]+)\s+(\d+)(?:\s*-\s*(\d+))?(?:\s*@\s*(\d+(?:\.\d+)?))?(\s+once)?\s*$/.exec(part);
			if (m) out[m[1]] = { from: +m[2], to: m[3] !== undefined ? +m[3] : +m[2], fps: m[4] !== undefined ? +m[4] : num(frames.fps, 8), loop: !m[5] };
		});
		Object.defineProperty(frames, '_clipsText', { value: text, writable: true, configurable: true });
		Object.defineProperty(frames, '_clips', { value: out, writable: true, configurable: true });
		return out;
	}
	// Tilemap: `map` rows of characters, split by new lines or | (top-left at the entity), `colors` "#:#6b4f3a =:#2e8b57", `solid` the characters that block.
	function tileInfo(tm) {
		var key = [tm.map, tm.colors, tm.solid, tm.tileSize, tm.tileset, tm.tiles].join('\u0001');
		if (tm._key === key) return tm._info;
		var colors = {}, frames = {};
		String(tm.colors || '').split(/\s+/).forEach(function (pair) { var i = pair.indexOf(':'); if (i > 0) colors[pair.slice(0, i)] = pair.slice(i + 1); });
		// With a tileset picture, `tiles` gives each character a tile of it ("#:0 =:5", counted left to right, then down).
		if (tm.tileset) String(tm.tiles || '').split(/\s+/).forEach(function (pair) { var i = pair.indexOf(':'); var f = parseInt(pair.slice(i + 1), 10); if (i > 0 && f >= 0) frames[pair.slice(0, i)] = f; });
		var rows = String(tm.map || '').split(/\r?\n|\|/), tiles = [], size = Math.max(1, num(tm.tileSize, 32)), solid = String(tm.solid === undefined ? '#' : tm.solid);
		for (var r = 0; r < rows.length; r++) {
			for (var c = 0; c < rows[r].length; c++) {
				var ch = rows[r][c];
				if (ch === ' ' || ch === '.') continue;
				tiles.push({ col: c, row: r, ch: ch, color: colors[ch] || '#808080', solid: solid.indexOf(ch) >= 0, frame: frames[ch] });
			}
		}
		var info = { size: size, tiles: tiles, rows: rows.length, cols: rows.reduce(function (m, row) { return Math.max(m, row.length); }, 0) };
		Object.defineProperty(tm, '_key', { value: key, writable: true, configurable: true });
		Object.defineProperty(tm, '_info', { value: info, writable: true, configurable: true });
		return info;
	}
	// A* over a tilemap's grid: solid tiles block, diagonal steps may not cut a corner.
	// Returns world points (tile centres) from the tile after `from` to the goal tile, or null.
	function findPath(tme, fx, fy, tx, ty, limit) {
		var info = tileInfo(tme.components.tilemap), size = info.size, blocked = {}, maxC = info.cols - 1, maxR = info.rows - 1;
		for (var i = 0; i < info.tiles.length; i++) if (info.tiles[i].solid) blocked[info.tiles[i].col + ',' + info.tiles[i].row] = true;
		var cell = function (x, y) { return [Math.floor((x - tme.x) / size), Math.floor((y - tme.y) / size)]; };
		var a = cell(fx, fy), b = cell(tx, ty);
		var inside = function (c, r) { return c >= 0 && r >= 0 && c <= maxC && r <= maxR && !blocked[c + ',' + r]; }; // inside the map
		if (!inside(b[0], b[1])) return null;
		var key = function (c, r) { return c + ',' + r; };
		var h = function (c, r) { var dx = Math.abs(c - b[0]), dy = Math.abs(r - b[1]); return Math.max(dx, dy) + 0.41421356 * Math.min(dx, dy); };
		var open = [{ c: a[0], r: a[1], g: 0, f: h(a[0], a[1]) }], from = {}, cost = {}, seen = 0;
		cost[key(a[0], a[1])] = 0;
		while (open.length && seen++ < (limit || 20000)) {
			var best = 0;
			for (var o = 1; o < open.length; o++) if (open[o].f < open[best].f) best = o;
			var cur = open.splice(best, 1)[0];
			if (cur.c === b[0] && cur.r === b[1]) {
				var path = [], k = key(cur.c, cur.r);
				while (from[k]) { var parts = k.split(','); path.unshift({ x: tme.x + (+parts[0] + 0.5) * size, y: tme.y + (+parts[1] + 0.5) * size }); k = from[k]; }
				return path;
			}
			if (cur.g > cost[key(cur.c, cur.r)]) continue;
			for (var dc = -1; dc <= 1; dc++) {
				for (var dr = -1; dr <= 1; dr++) {
					if (!dc && !dr) continue;
					var nc = cur.c + dc, nr = cur.r + dr;
					if (!inside(nc, nr) || (dc && dr && (!inside(cur.c + dc, cur.r) || !inside(cur.c, cur.r + dr)))) continue;
					var g = cur.g + (dc && dr ? 1.41421356 : 1), nk = key(nc, nr);
					if (cost[nk] !== undefined && cost[nk] <= g) continue;
					cost[nk] = g; from[nk] = key(cur.c, cur.r);
					open.push({ c: nc, r: nr, g: g, f: g + h(nc, nr) });
				}
			}
		}
		return null;
	}
	// Keyframes: tracks { x: [[t, v], …] } of tweenable fields, straight lines between keys.
	function keyValue(keys, t) {
		if (!keys.length) return undefined;
		if (t <= keys[0][0]) return keys[0][1];
		for (var i = 1; i < keys.length; i++) {
			if (t <= keys[i][0]) {
				var a = keys[i - 1], b = keys[i], span = b[0] - a[0];
				return span > 0 ? a[1] + (b[1] - a[1]) * (t - a[0]) / span : b[1];
			}
		}
		return keys[keys.length - 1][1];
	}
	// Easing for tweens: t from 0 to 1.
	var easings = {
		linear: function (t) { return t; },
		easeIn: function (t) { return t * t * t; },
		easeOut: function (t) { return 1 - Math.pow(1 - t, 3); },
		easeInOut: function (t) { return t < 0.5 ? 4 * t * t * t : 1 - Math.pow(-2 * t + 2, 3) / 2; },
		bounce: function (t) {
			var n = 7.5625, d = 2.75;
			if (t < 1 / d) return n * t * t;
			if (t < 2 / d) return n * (t -= 1.5 / d) * t + 0.75;
			if (t < 2.5 / d) return n * (t -= 2.25 / d) * t + 0.9375;
			return n * (t -= 2.625 / d) * t + 0.984375;
		},
		back: function (t) { var c = 1.70158; return 1 + (c + 1) * Math.pow(t - 1, 3) + c * Math.pow(t - 1, 2); }
	};
	var tweenable = { x: 0, y: 0, rotation: 0, scaleX: 1, scaleY: 1, alpha: 1 };
	function clamp(v, a, b) { return v < a ? a : v > b ? b : v; }

	// ---- Expressions for no-code events ----------------------------------------------------
	// A small, safe evaluator: numbers, strings, variables (score), entity fields (self.x),
	// + - * / % comparisons && || ! ( ) and the functions in FUNCS. No property assignment.
	function tokenize(src) {
		var out = [], i = 0;
		while (i < src.length) {
			var c = src[i];
			if (/\s/.test(c)) { i++; continue; }
			if (/[0-9.]/.test(c)) {
				var j = i; while (j < src.length && /[0-9.]/.test(src[j])) j++;
				out.push({ t: 'n', v: parseFloat(src.slice(i, j)) }); i = j; continue;
			}
			if (c === '"' || c === "'") {
				var k = i + 1, s = '';
				while (k < src.length && src[k] !== c) { s += src[k]; k++; }
				out.push({ t: 's', v: s }); i = k + 1; continue;
			}
			if (/[A-Za-z_]/.test(c)) {
				var m = i; while (m < src.length && /[A-Za-z0-9_.]/.test(src[m])) m++;
				out.push({ t: 'id', v: src.slice(i, m) }); i = m; continue;
			}
			var two = src.substr(i, 2);
			if (['<=', '>=', '==', '!=', '&&', '||'].indexOf(two) >= 0) { out.push({ t: 'op', v: two }); i += 2; continue; }
			if ('+-*/%<>!(),'.indexOf(c) >= 0) { out.push({ t: 'op', v: c }); i++; continue; }
			throw new Error('Unexpected "' + c + '" in ' + src);
		}
		return out;
	}
	var RAD = Math.PI / 180;
	// Angles are in degrees, like rotation. count(tag) is answered by the game (scope.count).
	var FUNCS = {
		random: function (a, b) { return a + Math.random() * (b - a); },
		randint: function (a, b) { return Math.floor(a + Math.random() * (Math.floor(b) - a + 1)); },
		min: Math.min, max: Math.max, abs: Math.abs, floor: Math.floor, ceil: Math.ceil, round: Math.round, sqrt: Math.sqrt,
		sin: function (d) { return Math.sin(d * RAD); }, cos: function (d) { return Math.cos(d * RAD); },
		atan2: function (y, x) { return Math.atan2(y, x) / RAD; },
		distance: function (x1, y1, x2, y2) { return Math.sqrt((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1)); },
		clamp: function (v, a, b) { return clamp(v, a, b); }
	};
	function evaluate(src, scope) {
		if (typeof src === 'number' || typeof src === 'boolean') return src;
		if (src === undefined || src === null || src === '') return 0;
		var toks = tokenize(String(src)), pos = 0;
		function peek() { return toks[pos]; }
		function take() { return toks[pos++]; }
		function isOp(v) { var t = peek(); return t && t.t === 'op' && t.v === v; }
		function primary() {
			var t = take();
			if (!t) throw new Error('Unfinished expression: ' + src);
			if (t.t === 'n' || t.t === 's') return t.v;
			if (t.t === 'id') {
				if (t.v === 'true') return true;
				if (t.v === 'false') return false;
				if (isOp('(')) {
					take();
					var args = [];
					if (!isOp(')')) { args.push(or()); while (isOp(',')) { take(); args.push(or()); } }
					if (!isOp(')')) throw new Error('Missing ) after ' + t.v);
					take();
					var fn = t.v === 'count' ? scope.count : FUNCS.hasOwnProperty(t.v) ? FUNCS[t.v] : null;
					if (!fn) throw new Error('No function ' + t.v + '()');
					return fn.apply(null, args);
				}
				return scope(t.v);
			}
			if (t.v === '(') { var v = or(); take(); return v; }
			if (t.v === '-') return -primary();
			if (t.v === '!') return !primary();
			throw new Error('Unexpected ' + t.v);
		}
		function mul() { var v = primary(); while (isOp('*') || isOp('/') || isOp('%')) { var o = take().v, r = primary(); v = o === '*' ? v * r : o === '/' ? v / r : v % r; } return v; }
		function add() { var v = mul(); while (isOp('+') || isOp('-')) { var o = take().v, r = mul(); v = o === '+' ? v + r : v - r; } return v; }
		function cmp() {
			var v = add();
			while (peek() && peek().t === 'op' && ['<', '>', '<=', '>=', '==', '!='].indexOf(peek().v) >= 0) {
				var o = take().v, r = add();
				v = o === '<' ? v < r : o === '>' ? v > r : o === '<=' ? v <= r : o === '>=' ? v >= r : o === '==' ? v == r : v != r; // eslint-disable-line eqeqeq
			}
			return v;
		}
		function and() { var v = cmp(); while (isOp('&&')) { take(); var r = cmp(); v = v && r; } return v; }
		function or() { var v = and(); while (isOp('||')) { take(); var r = and(); v = v || r; } return v; }
		var result = or();
		if (pos < toks.length) throw new Error('Unexpected ' + toks[pos].v + ' in ' + src);
		return result;
	}

	// ---- The game ---------------------------------------------------------------------------
	function Game(sceneJson, host) {
		this.host = host || {};
		this.errors = [];
		this.load(sceneJson);
	}

	Game.prototype.load = function (sceneJson) {
		var scene = typeof sceneJson === 'string' ? JSON.parse(sceneJson) : clone(sceneJson);
		this.scene = scene;
		this.width = num(scene.width, 960);
		this.height = num(scene.height, 540);
		this.background = scene.background || '#20242c';
		this.gravity = scene.gravity || [0, 980];
		this.vars = clone(scene.variables || {});
		this.templates = scene.templates || {};
		this.entities = [];
		this.byId = {};
		this.time = 0;
		this.frame = 0;
		this.keys = {};
		this.pressed = {};
		this.mouse = { x: 0, y: 0, down: false, clicked: false };
		this.camera = { x: this.width / 2, y: this.height / 2, zoom: 1 };
		this.timeScale = 1;
		this.fired = [];
		this.breakHit = null;
		this.shake = null; // { strength, left, total }
		this.shakeOffset = { x: 0, y: 0 };
		this.nextId = 1;
		this.started = false;
		this.pendingScene = null;
		var list = scene.entities || [];
		for (var i = 0; i < list.length; i++) this.add(list[i], true);
	};

	Game.prototype.add = function (data, keepId) {
		var e = clone(data);
		e.id = keepId && e.id ? String(e.id) : 'e' + (this.nextId++) + '_' + Math.floor(Math.random() * 1e6);
		e.x = num(e.x, 0); e.y = num(e.y, 0);
		e.rotation = num(e.rotation, 0);
		e.scaleX = num(e.scaleX, 1); e.scaleY = num(e.scaleY, 1);
		e.visible = e.visible !== false;
		e.layer = num(e.layer, 0);
		e.components = e.components || {};
		e.tags = e.tags || [];
		var body = e.components.body;
		e.vx = body ? num(body.vx, 0) : 0;
		e.vy = body ? num(body.vy, 0) : 0;
		e.grounded = false;
		e.timers = {};
		e.state = {};
		e.dead = false;
		e.animTime = 0;
		this.entities.push(e);
		this.byId[e.id] = e;
		if (this.started) this.startEntity(e);
		return e;
	};

	Game.prototype.find = function (name) {
		for (var i = 0; i < this.entities.length; i++) if (!this.entities[i].dead && this.entities[i].name === name) return this.entities[i];
		return null;
	};
	Game.prototype.findAll = function (tag) {
		return this.entities.filter(function (e) { return !e.dead && e.tags.indexOf(tag) >= 0; });
	};
	Game.prototype.spawn = function (template, x, y) {
		var t = this.templates[template];
		if (!t) { this.error('No template "' + template + '"'); return null; }
		var e = this.add(t, false);
		e.x = num(x, e.x); e.y = num(y, e.y);
		return e;
	};
	Game.prototype.destroy = function (e) { if (e) e.dead = true; };
	// The path from one point to another around the solid tiles of a tilemap (its name, or the first tilemap).
	Game.prototype.findPath = function (fx, fy, tx, ty, tilemap) {
		var tme = tilemap ? this.find(tilemap) : null;
		for (var i = 0; !tme && i < this.entities.length; i++) if (!this.entities[i].dead && this.entities[i].components.tilemap) tme = this.entities[i];
		if (!tme || !tme.components.tilemap) return null;
		return findPath(tme, num(fx, 0), num(fy, 0), num(tx, 0), num(ty, 0));
	};
	Game.prototype.key = function (k) { return !!this.keys[k]; };
	Game.prototype.keyPressed = function (k) { return !!this.pressed[k]; };
	Game.prototype.error = function (message) {
		if (this.errors.length < 50) this.errors.push(String(message));
		if (this.host.log) this.host.log('error', String(message));
	};
	Game.prototype.log = function () {
		var parts = [];
		for (var i = 0; i < arguments.length; i++) parts.push(typeof arguments[i] === 'object' ? JSON.stringify(arguments[i]) : String(arguments[i]));
		if (this.host.log) this.host.log('info', parts.join(' '));
	};
	Game.prototype.playSound = function (name) { if (this.host.playSound) this.host.playSound(String(name)); };
	Game.prototype.playMusic = function (name, loop, volume) { if (this.host.playMusic) this.host.playMusic(String(name), loop !== false, clamp(num(volume, 1), 0, 1)); };
	Game.prototype.stopMusic = function () { if (this.host.stopMusic) this.host.stopMusic(); };
	// Saving keeps the variables; the host decides where (the editor's app data, the browser's storage).
	Game.prototype.save = function () { if (this.host.saveGame) this.host.saveGame(JSON.stringify(this.vars)); };
	Game.prototype.loadSave = function () {
		var text = this.host.loadGame ? this.host.loadGame() : '';
		if (!text) return false;
		try {
			var saved = JSON.parse(text);
			for (var k in saved) if (saved.hasOwnProperty(k)) this.vars[k] = saved[k];
			return true;
		} catch (err) { this.error('The saved game is damaged: ' + err.message); return false; }
	};
	Game.prototype.setMusicVolume = function (v) { if (this.host.setMusicVolume) this.host.setMusicVolume(clamp(num(v, 1), 0, 1)); };
	// Particles start at the entity and fly on their own: `angle` (degrees, 0 = right, -90 = up) ± `spread` / 2.
	Game.prototype.emit = function (e, count) {
		var pc = e.components.particles;
		if (!pc) return;
		e.particles = e.particles || [];
		var max = Math.max(1, num(pc.max, 500));
		for (var i = 0; i < count && e.particles.length < max; i++) {
			var a = (num(pc.angle, -90) + (Math.random() - 0.5) * num(pc.spread, 360)) * Math.PI / 180, sp = num(pc.speed, 120) * (0.5 + Math.random() * 0.5);
			e.particles.push({ x: e.x + num(pc.offsetX, 0), y: e.y + num(pc.offsetY, 0), vx: Math.cos(a) * sp, vy: Math.sin(a) * sp, age: 0 });
		}
	};
	Game.prototype.changeScene = function (name) { this.pendingScene = String(name); };

	// Scripts: the entity's code defines onStart(self, game), onUpdate(self, game, dt),
	// onCollide(self, other, game), onKey(self, key, game), onClick(self, game).
	Game.prototype.compile = function (e) {
		var code = e.components.script;
		if (!code || typeof code !== 'string') return null;
		try {
			var factory = new Function('game', 'Math', code + '\n;return { onStart: typeof onStart === "function" ? onStart : null, onUpdate: typeof onUpdate === "function" ? onUpdate : null,' +
				' onCollide: typeof onCollide === "function" ? onCollide : null, onKey: typeof onKey === "function" ? onKey : null, onClick: typeof onClick === "function" ? onClick : null };');
			return factory(this, Math);
		} catch (err) {
			this.error((e.name || e.id) + ': ' + err.message);
			return null;
		}
	};
	Game.prototype.call = function (e, fn, args) {
		if (!e.script || !e.script[fn]) return;
		try { e.script[fn].apply(null, args); } catch (err) { this.error((e.name || e.id) + ' ' + fn + ': ' + err.message); }
	};

	Game.prototype.startEntity = function (e) {
		e.script = this.compile(e);
		this.call(e, 'onStart', [e, this]);
		this.runEvents(e, 'start', null);
	};

	Game.prototype.start = function () {
		this.started = true;
		var list = this.entities.slice();
		for (var i = 0; i < list.length; i++) this.startEntity(list[i]);
	};

	// ---- No-code events ---------------------------------------------------------------------
	Game.prototype.scope = function (e, other) {
		var game = this;
		var scope = function (name) {
			var dot = name.indexOf('.');
			if (dot > 0) {
				var head = name.slice(0, dot), field = name.slice(dot + 1);
				var target = head === 'self' ? e : head === 'other' ? other : head === 'mouse' ? game.mouse : game.find(head);
				if (!target) return 0;
				return target[field] !== undefined ? target[field] : 0;
			}
			if (name === 'time') return game.time;
			if (name === 'width') return game.width;
			if (name === 'height') return game.height;
			if (game.vars[name] !== undefined) return game.vars[name];
			return 0;
		};
		scope.count = function (tag) { return game.findAll(String(tag)).length; };
		return scope;
	};

	// Animator: `transitions` [{ from ('*' = any), to, if }] switch the sprite's clip, first match wins.
	// Conditions see vx, vy, speed, grounded, finished (a clip that plays once has ended), state and the game's names;
	// an empty condition waits for finished.
	Game.prototype.animate = function (e, anim, frames) {
		var cur = frames.play || '', list = anim.transitions || [], clip = clips(frames)[cur];
		var finished = !!clip && !clip.loop && e.animTime * clip.fps >= clip.to - clip.from + 1;
		var base = this.scope(e, null);
		var s = function (n) {
			if (n === 'vx' || n === 'vy' || n === 'x' || n === 'y') return num(e[n], 0);
			if (n === 'grounded') return !!e.grounded;
			if (n === 'speed') return Math.sqrt(num(e.vx, 0) * num(e.vx, 0) + num(e.vy, 0) * num(e.vy, 0));
			if (n === 'finished') return finished;
			if (n === 'state') return cur;
			return base(n);
		};
		s.count = base.count;
		for (var i = 0; i < list.length; i++) {
			var t = list[i] || {};
			if (!t.to || t.to === cur || (t.from && t.from !== '*' && t.from !== cur)) continue;
			var ok;
			try { ok = t['if'] === undefined || t['if'] === '' ? finished : evaluate(t['if'], s); } catch (err) { this.error(err.message); ok = false; }
			if (ok) { frames.play = t.to; e.animTime = 0; return; }
		}
	};

	Game.prototype.runLogicGraph = function (e, when, other, match) {
		var graph = e.components.logicGraph, nodes = graph && graph.nodes;
		if (!nodes || !nodes.length) return;
		if (nodes.length > 512) { this.error('logic graph exceeds 512 nodes'); return; }
		var map = {}, budget = 4096, self = this;
		nodes.forEach(function (n) { map[n.id] = n; });
		for (var i = 0; i < nodes.length; ++i) {
			var root = nodes[i];
			if (root.type !== 'event' || !(match ? match(root.when) : this.matches(e, root.when, when, other))) continue;
			var id = root.next;
			while (id && budget-- > 0) {
				var node = map[id];
				if (!node) { this.error('logic graph: missing node ' + id); break; }
				try {
					if (node.type === 'condition') id = evaluate(node['if'], this.scope(e, other)) ? node.yes : node.no;
					else if (node.type === 'action') { this.act(e, node['do'] || {}, other); id = node.next; }
					else { this.error('logic graph: invalid target ' + id); break; }
				} catch (err) { this.error('logic graph: ' + err.message); break; }
			}
		}
		if (budget <= 0) this.error('logic graph: execution limit reached');
	};

	Game.prototype.runEvents = function (e, when, other) {
		var self = this, matched = {};
		function match(pattern) { if (!Object.prototype.hasOwnProperty.call(matched, pattern)) matched[pattern] = self.matches(e, pattern, when, other); return matched[pattern]; }
		this.runLogicGraph(e, when, other, match);
		var events = e.components.events;
		if (!events || !events.length) return;
		for (var i = 0; i < events.length; i++) {
			var ev = events[i];
			if (!match(ev.when)) continue;
			if (ev['if'] !== undefined && ev['if'] !== '') {
				var ok;
				try { ok = evaluate(ev['if'], this.scope(e, other)); } catch (err) { this.error(err.message); ok = false; }
				if (!ok) continue;
			}
			// For the editor's debugger: what fired this frame, and a breakpoint that was reached.
			if (this.fired) this.fired.push({ id: e.id, event: i });
			if (ev.breakpoint && !this.breakHit) this.breakHit = { id: e.id, event: i };
			var actions = ev['do'] || [];
			for (var k = 0; k < actions.length; k++) this.act(e, actions[k], other);
		}
	};

	Game.prototype.matches = function (e, pattern, when, other) {
		if (!pattern) return false;
		if (pattern === when) return true;
		var parts = String(pattern).split(':');
		if (when === 'update' && parts[0] === 'keydown') return this.key(parts[1]);
		if (when === 'update' && parts[0] === 'key') return this.keyPressed(parts[1]);
		if (when === 'update' && parts[0] === 'every') {
			var period = parseFloat(parts[1]) || 1;
			var last = e.timers[pattern] || 0;
			if (this.time - last >= period) { e.timers[pattern] = this.time; return this.time > 0; }
			return false;
		}
		if (when === 'collide' && parts[0] === 'collide') {
			return !parts[1] || (other && (other.tags.indexOf(parts[1]) >= 0 || other.name === parts[1]));
		}
		return false;
	};

	Game.prototype.act = function (e, a, other) {
		var s = this.scope(e, other), self = this;
		function v(x, d) { try { return x === undefined ? d : evaluate(x, s); } catch (err) { self.error(err.message); return d; } }
		var target = a.target ? (a.target === 'other' ? other : a.target === 'self' ? e : this.find(a.target)) : e;
		switch (a.action) {
		case 'setVar': this.vars[a.name] = v(a.value, 0); break;
		case 'addVar': this.vars[a.name] = num(this.vars[a.name], 0) + v(a.value, 1); break;
		case 'move': if (target) { target.x += v(a.dx, 0); target.y += v(a.dy, 0); } break;
		case 'moveTo': if (target) { target.x = v(a.x, target.x); target.y = v(a.y, target.y); } break;
		case 'setVelocity': if (target) { if (a.vx !== undefined) target.vx = v(a.vx, 0); if (a.vy !== undefined) target.vy = v(a.vy, 0); } break;
		case 'impulse': if (target) { target.vx += v(a.vx, 0); target.vy += v(a.vy, 0); } break;
		case 'rotate': if (target) target.rotation += v(a.degrees, 0); break;
		case 'destroy': this.destroy(target); break;
		case 'spawn': {
			var sp = this.spawn(a.template, v(a.x, e.x), v(a.y, e.y));
			if (sp && a.vx !== undefined) sp.vx = v(a.vx, 0);
			if (sp && a.vy !== undefined) sp.vy = v(a.vy, 0);
			break;
		}
		case 'playSound': this.playSound(a.sound); break;
		case 'playAnim': {
			var fr = target && target.components.sprite && target.components.sprite.frames;
			if (fr && fr.play !== a.name) { fr.play = a.name || ''; target.animTime = 0; } // the same clip again keeps playing
			break;
		}
		case 'playMusic': this.playMusic(a.sound, a.loop, v(a.volume, 1)); break;
		case 'stopMusic': this.stopMusic(); break;
		case 'setMusicVolume': this.setMusicVolume(v(a.volume, 1)); break;
		case 'burst': if (target) this.emit(target, Math.max(0, Math.floor(v(a.count, 20)))); break;
		case 'tween': {
			var prop = a.property || 'x';
			if (!target || !(prop in tweenable)) { if (target) this.error('Cannot tween "' + prop + '"'); break; }
			var from = num(target[prop], tweenable[prop]), to = v(a.to, from);
			if (a.relative) to = from + to;
			target.tweens = (target.tweens || []).filter(function (tw) { return tw.prop !== prop; }); // the newest wins
			target.tweens.push({ prop: prop, from: from, to: to, t: 0, dur: Math.max(0.001, v(a.seconds, 1)), ease: easings[a.ease] || easings.easeInOut });
			break;
		}
		case 'setText': if (target && target.components.text) target.components.text.text = String(a.text !== undefined ? this.format(a.text, s) : ''); break;
		case 'show': if (target) target.visible = true; break;
		case 'hide': if (target) target.visible = false; break;
		case 'changeScene': this.changeScene(a.scene); break;
		case 'restart': this.pendingScene = '__restart'; break;
		case 'shake': { var sec = Math.max(0, v(a.seconds, 0.3)); this.shake = sec > 0 ? { strength: Math.max(0, v(a.strength, 8)), left: sec, total: sec } : null; break; }
		case 'setTimeScale': this.timeScale = clamp(v(a.value, 1), 0, 10); break;
		case 'save': this.save(); break;
		case 'load': this.loadSave(); break;
		case 'log': this.log(this.format(a.text || '', s)); break;
		default: this.error('Unknown action "' + a.action + '"');
		}
	};

	// "Score: {score}" → "Score: 12"
	Game.prototype.format = function (text, scope) {
		var self = this;
		return String(text).replace(/\{([^}]+)\}/g, function (_, expr) {
			try { var r = evaluate(expr, scope); return typeof r === 'number' && !Number.isInteger(r) ? r.toFixed(2) : String(r); } catch (err) { self.error(err.message); return '?'; }
		});
	};

	// ---- Behaviours -------------------------------------------------------------------------
	Game.prototype.behave = function (e, dt) {
		var list = e.components.behaviors || [];
		for (var i = 0; i < list.length; i++) {
			var b = list[i];
			switch (b.type) {
			case 'platformer': {
				var speed = num(b.speed, 260), jump = num(b.jump, 520);
				var dir = (this.key('ArrowRight') || this.key('d') ? 1 : 0) - (this.key('ArrowLeft') || this.key('a') ? 1 : 0);
				e.vx = dir * speed;
				if (dir !== 0 && e.components.sprite) e.components.sprite.flipX = dir < 0;
				if ((this.keyPressed('ArrowUp') || this.keyPressed(' ') || this.keyPressed('w')) && e.grounded) e.vy = -jump;
				break;
			}
			case 'topdown': {
				var sp = num(b.speed, 220);
				var dx = (this.key('ArrowRight') || this.key('d') ? 1 : 0) - (this.key('ArrowLeft') || this.key('a') ? 1 : 0);
				var dy = (this.key('ArrowDown') || this.key('s') ? 1 : 0) - (this.key('ArrowUp') || this.key('w') ? 1 : 0);
				var len = Math.sqrt(dx * dx + dy * dy) || 1;
				e.vx = dx / len * sp; e.vy = dy / len * sp;
				if (dx !== 0 || dy !== 0) e.rotation = b.turn ? Math.atan2(dy, dx) * 180 / Math.PI : e.rotation;
				break;
			}
			case 'rotate': e.rotation += num(b.speed, 90) * dt; break;
			case 'move': e.x += num(b.vx, 0) * dt; e.y += num(b.vy, 0) * dt; break;
			case 'follow': {
				var t = this.find(b.target);
				if (t) {
					var fx = t.x - e.x, fy = t.y - e.y, d = Math.sqrt(fx * fx + fy * fy);
					if (d > num(b.distance, 4)) { var s2 = Math.min(d, num(b.speed, 120) * dt); e.x += fx / d * s2; e.y += fy / d * s2; }
				}
				break;
			}
			case 'pathfind': {
				// Walks to the target around solid tiles; the path is worked out again every `repath` seconds.
				var goal = this.find(b.target);
				if (!goal) break;
				e.state.pathClock = num(e.state.pathClock, 1e9) + dt;
				if (e.state.pathClock >= num(b.repath, 0.5)) {
					e.state.pathClock = 0;
					e.state.path = this.findPath(e.x, e.y, goal.x, goal.y, b.tilemap) || [];
				}
				var path = e.state.path || [], step = num(b.speed, 120) * dt;
				while (path.length && step > 0) {
					var px = path[0].x - e.x, py = path[0].y - e.y, pd = Math.sqrt(px * px + py * py);
					if (pd <= step) { e.x = path[0].x; e.y = path[0].y; step -= pd; path.shift(); }
					else { e.x += px / pd * step; e.y += py / pd * step; step = 0; }
				}
				break;
			}
			case 'wrap':
				if (e.x < 0) e.x += this.width; if (e.x > this.width) e.x -= this.width;
				if (e.y < 0) e.y += this.height; if (e.y > this.height) e.y -= this.height;
				break;
			case 'destroyOffscreen': {
				var m = num(b.margin, 200);
				if (e.x < this.camera.x - this.width / 2 - m || e.x > this.camera.x + this.width / 2 + m || e.y < this.camera.y - this.height / 2 - m || e.y > this.camera.y + this.height / 2 + m) e.dead = true;
				break;
			}
			case 'blink': e.visible = Math.floor(this.time * num(b.rate, 4)) % 2 === 0; break;
			case 'spawner': {
				var period = num(b.interval, 1);
				e.state.spawnClock = num(e.state.spawnClock, 0) + dt;
				if (e.state.spawnClock >= period) { e.state.spawnClock -= period; this.spawn(b.template, e.x, e.y); }
				break;
			}
			default: {
				var pl = plugins[b.type];
				if (pl && typeof pl.update === 'function') {
					try { pl.update(e, pluginSettings(pl, b), dt, this); } catch (err) { this.error(b.type + ': ' + err.message); }
				}
				break;
			}
			}
		}
	};

	// ---- Physics ----------------------------------------------------------------------------
	function aabb(e) {
		var c = e.components.collider;
		if (!c) return null;
		var ox = num(c.offsetX, 0), oy = num(c.offsetY, 0);
		if (c.type === 'circle') {
			var r = num(c.radius, 16) * Math.max(Math.abs(e.scaleX), Math.abs(e.scaleY));
			return { circle: true, x: e.x + ox, y: e.y + oy, r: r, l: e.x + ox - r, t: e.y + oy - r, rr: e.x + ox + r, b: e.y + oy + r };
		}
		var w = num(c.width, 32) * Math.abs(e.scaleX), h = num(c.height, 32) * Math.abs(e.scaleY);
		return { circle: false, x: e.x + ox, y: e.y + oy, w: w, h: h, l: e.x + ox - w / 2, t: e.y + oy - h / 2, rr: e.x + ox + w / 2, b: e.y + oy + h / 2 };
	}
	function overlap(a, b) {
		if (a.circle && b.circle) {
			var dx = b.x - a.x, dy = b.y - a.y, d = Math.sqrt(dx * dx + dy * dy), pen = a.r + b.r - d;
			if (pen <= 0) return null;
			if (d === 0) return { nx: 0, ny: -1, depth: pen };
			return { nx: dx / d, ny: dy / d, depth: pen };
		}
		if (a.circle || b.circle) {
			var c = a.circle ? a : b, box = a.circle ? b : a;
			var px = clamp(c.x, box.l, box.rr), py = clamp(c.y, box.t, box.b);
			var ddx = c.x - px, ddy = c.y - py, dist = Math.sqrt(ddx * ddx + ddy * ddy);
			if (dist >= c.r) return null;
			var nx, ny;
			if (dist === 0) { nx = 0; ny = c.y < box.y ? -1 : 1; } else { nx = ddx / dist; ny = ddy / dist; }
			// The normal points from a to b.
			var sign = a.circle ? -1 : 1;
			return { nx: nx * sign, ny: ny * sign, depth: c.r - dist };
		}
		var ox = Math.min(a.rr, b.rr) - Math.max(a.l, b.l), oy = Math.min(a.b, b.b) - Math.max(a.t, b.t);
		if (ox <= 0 || oy <= 0) return null;
		if (ox < oy) return { nx: a.x < b.x ? 1 : -1, ny: 0, depth: ox };
		return { nx: 0, ny: a.y < b.y ? 1 : -1, depth: oy };
	}

	Game.prototype.physics = function (dt) {
		var g = this.gravity, live = this.entities.filter(function (e) { return !e.dead; });
		var moving = [], solids = [];
		for (var i = 0; i < live.length; i++) {
			var e = live[i], body = e.components.body;
			if (body && body.type === 'dynamic') {
				var gs = num(body.gravityScale, 1);
				e.vy += g[1] * gs * dt;
				e.vx += g[0] * gs * dt;
				var drag = num(body.drag, 0);
				if (drag > 0) { e.vx *= Math.max(0, 1 - drag * dt); e.vy *= Math.max(0, 1 - drag * dt); }
				var maxV = num(body.maxSpeed, 4000);
				e.vx = clamp(e.vx, -maxV, maxV); e.vy = clamp(e.vy, -maxV, maxV);
			}
			if (body && body.type !== 'static') { e.x += e.vx * dt; e.y += e.vy * dt; }
			e.grounded = false;
			if (e.components.collider) (body && body.type === 'dynamic' ? moving : solids).push(e);
		}
		// Solid tiles act as static boxes that belong to their tilemap (events see the tilemap entity).
		for (var ti = 0; ti < live.length; ti++) {
			var tme = live[ti], tm = tme.components.tilemap;
			if (!tm) continue;
			var info = tileInfo(tm);
			for (var tj = 0; tj < info.tiles.length; tj++) {
				var tile = info.tiles[tj];
				if (!tile.solid) continue;
				solids.push({ id: tme.id + '#' + tile.col + ',' + tile.row, owner: tme, x: tme.x + (tile.col + 0.5) * info.size, y: tme.y + (tile.row + 0.5) * info.size,
					scaleX: 1, scaleY: 1, components: { collider: { type: 'box', width: info.size, height: info.size } } });
			}
		}
		var all = moving.concat(solids);
		var touched = {};
		for (var m = 0; m < moving.length; m++) {
			var a = moving[m];
			for (var k = 0; k < all.length; k++) {
				var b = all[k];
				if (a === b) continue;
				var other = b.owner || b;
				var pairKey = a.id < other.id ? a.id + '|' + other.id : other.id + '|' + a.id;
				var A = aabb(a), B = aabb(b);
				var hit = overlap(A, B);
				if (!hit) continue;
				var trigger = a.components.collider.trigger || b.components.collider.trigger;
				if (!touched[pairKey]) {
					touched[pairKey] = true;
					this.collide(a, other);
					this.collide(other, a);
				}
				if (trigger || a.dead || b.dead) continue;
				var bDynamic = b.components.body && b.components.body.type === 'dynamic';
				var share = bDynamic ? 0.5 : 1;
				a.x -= hit.nx * hit.depth * share; a.y -= hit.ny * hit.depth * share;
				if (bDynamic) { b.x += hit.nx * hit.depth * 0.5; b.y += hit.ny * hit.depth * 0.5; }
				var bounce = num(a.components.body.bounce, 0);
				var vn = a.vx * hit.nx + a.vy * hit.ny;
				if (vn > 0) { a.vx -= (1 + bounce) * vn * hit.nx; a.vy -= (1 + bounce) * vn * hit.ny; }
				if (hit.ny > 0.5) {
					a.grounded = true;
					var friction = num(a.components.body.friction, 0);
					if (friction > 0) a.vx *= Math.max(0, 1 - friction * dt * 10);
				}
			}
		}
		// Triggers and overlaps between non-moving things (a coin and a kinematic player).
		for (var s = 0; s < solids.length; s++) {
			for (var t = s + 1; t < solids.length; t++) {
				var p = solids[s], q = solids[t];
				if (p.owner || q.owner || !(p.components.collider.trigger || q.components.collider.trigger)) continue;
				var key2 = p.id < q.id ? p.id + '|' + q.id : q.id + '|' + p.id;
				if (touched[key2]) continue;
				if (overlap(aabb(p), aabb(q))) { this.collide(p, q); this.collide(q, p); }
			}
		}
	};

	Game.prototype.collide = function (e, other) {
		if (e.dead) return;
		this.call(e, 'onCollide', [e, other, this]);
		this.runEvents(e, 'collide', other);
		var list = e.components.behaviors || [];
		for (var i = 0; i < list.length; i++) {
			var b = list[i];
			if (b.type === 'collectible' && (other.tags.indexOf(b.by || 'player') >= 0)) {
				this.vars[b.variable || 'score'] = num(this.vars[b.variable || 'score'], 0) + num(b.amount, 1);
				if (b.sound) this.playSound(b.sound);
				e.dead = true;
			}
			var cp = plugins[b.type];
			if (cp && typeof cp.collide === 'function') {
				try { cp.collide(e, pluginSettings(cp, b), other, this); } catch (err) { this.error(b.type + ': ' + err.message); }
			}
			if (b.type === 'hurt' && other.tags.indexOf(b.target || 'player') >= 0) {
				this.vars[b.variable || 'lives'] = num(this.vars[b.variable || 'lives'], 3) - num(b.amount, 1);
				if (b.restart !== false && num(this.vars[b.variable || 'lives'], 0) <= 0) this.pendingScene = '__restart';
			}
		}
	};

	// ---- The frame --------------------------------------------------------------------------
	Game.prototype.input = function (type, key, x, y) {
		if (type === 'keydown') { if (!this.keys[key]) this.pressed[key] = true; this.keys[key] = true; }
		else if (type === 'keyup') this.keys[key] = false;
		else if (type === 'mousemove') { this.mouse.x = x; this.mouse.y = y; }
		else if (type === 'mousedown') { this.mouse.down = true; this.mouse.clicked = true; this.mouse.x = x; this.mouse.y = y; }
		else if (type === 'mouseup') this.mouse.down = false;
	};

	Game.prototype.toWorld = function (sx, sy) {
		return { x: (sx - this.width / 2) / this.camera.zoom + this.camera.x, y: (sy - this.height / 2) / this.camera.zoom + this.camera.y };
	};

	Game.prototype.update = function (dt) {
		var realDt = clamp(num(dt, 1 / 60), 0, 0.1);
		dt = realDt * this.timeScale; // slow motion; the cap above still keeps fast objects out of walls at <= 1
		if (this.frame > 0) { this.fired = []; this.breakHit = null; } // frame 1 keeps what start events did
		if (!this.started) this.start();
		this.time += dt;
		this.frame++;
		var list = this.entities.slice();
		var clickWorld = this.mouse.clicked ? this.toWorld(this.mouse.x, this.mouse.y) : null;
		for (var i = 0; i < list.length; i++) {
			var e = list[i];
			if (e.dead) continue;
			this.behave(e, dt);
			this.call(e, 'onUpdate', [e, this, dt]);
			this.runEvents(e, 'update', null);
			for (var k in this.pressed) if (this.pressed[k]) this.call(e, 'onKey', [e, k, this]);
			if (clickWorld && this.hitTest(e, clickWorld.x, clickWorld.y)) {
				this.call(e, 'onClick', [e, this]);
				this.runEvents(e, 'click', null);
			}
			var kf = e.components.keyframes;
			if (kf && kf.tracks && kf.playing !== false) {
				var dur = Math.max(0.01, num(kf.duration, 1));
				e.keyTime = num(e.keyTime, 0) + dt;
				var kt = kf.loop === false ? Math.min(e.keyTime, dur) : e.keyTime % dur;
				for (var prop in kf.tracks) {
					if (!kf.tracks.hasOwnProperty(prop) || !tweenable.hasOwnProperty(prop) || !Array.isArray(kf.tracks[prop])) continue;
					var kv = keyValue(kf.tracks[prop], kt);
					if (typeof kv === 'number' && isFinite(kv)) e[prop] = kv;
				}
			}
			var spr = e.components.sprite;
			if (spr && spr.frames && spr.frames.playing !== false) e.animTime += dt;
			if (spr && spr.frames && e.components.animator) this.animate(e, e.components.animator, spr.frames);
			var pc = e.components.particles;
			if (pc) {
				if (pc.emitting !== false) {
					e.emitCarry = num(e.emitCarry, 0) + num(pc.rate, 20) * dt;
					var n = Math.floor(e.emitCarry);
					e.emitCarry -= n;
					this.emit(e, n);
				}
				var life = Math.max(0.01, num(pc.life, 1)), pg = num(pc.gravity, 0);
				e.particles = (e.particles || []).filter(function (q) {
					q.age += dt; q.vy += pg * dt; q.x += q.vx * dt; q.y += q.vy * dt;
					return q.age < life;
				});
			}
		}
		for (var tw = 0; tw < this.entities.length; tw++) {
			var te = this.entities[tw];
			if (te.dead || !te.tweens || !te.tweens.length) continue;
			te.tweens = te.tweens.filter(function (w) {
				w.t = Math.min(w.dur, w.t + dt);
				te[w.prop] = w.from + (w.to - w.from) * w.ease(w.t / w.dur);
				return w.t < w.dur;
			});
		}
		this.physics(dt);
		// The camera follows the first entity with a following camera.
		for (var c = 0; c < this.entities.length; c++) {
			var ce = this.entities[c];
			if (!ce.dead && ce.components.camera) {
				var cam = ce.components.camera, lerp = clamp(num(cam.smooth, 0.15), 0, 1);
				this.camera.zoom = num(cam.zoom, 1);
				this.camera.x += (ce.x - this.camera.x) * (cam.follow === false ? 0 : lerp);
				this.camera.y += (ce.y - this.camera.y) * (cam.follow === false ? 0 : lerp);
				if (cam.bounds) {
					var hw = this.width / 2 / this.camera.zoom, hh = this.height / 2 / this.camera.zoom;
					this.camera.x = clamp(this.camera.x, num(cam.bounds[0], -1e9) + hw, num(cam.bounds[2], 1e9) - hw);
					this.camera.y = clamp(this.camera.y, num(cam.bounds[1], -1e9) + hh, num(cam.bounds[3], 1e9) - hh);
				}
				break;
			}
		}
		// Shaking runs on real time, so it still ends in slow motion or while paused (time scale 0).
		if (this.shake) {
			this.shake.left -= realDt;
			var k = Math.max(0, this.shake.left / this.shake.total) * this.shake.strength;
			this.shakeOffset = { x: (Math.random() * 2 - 1) * k, y: (Math.random() * 2 - 1) * k };
			if (this.shake.left <= 0) { this.shake = null; this.shakeOffset = { x: 0, y: 0 }; }
		}
		this.entities = this.entities.filter(function (e) { return !e.dead; });
		this.byId = {};
		for (var d = 0; d < this.entities.length; d++) this.byId[this.entities[d].id] = this.entities[d];
		this.pressed = {};
		this.mouse.clicked = false;
		if (this.pendingScene) {
			var next = this.pendingScene;
			this.pendingScene = null;
			if (next === '__restart') { this.load(this.scene); this.start(); }
			else if (this.host.loadScene) {
				var json = this.host.loadScene(next);
				if (json) { this.load(json); this.start(); } else this.error('No scene "' + next + '"');
			}
		}
	};

	Game.prototype.hitTest = function (e, x, y) {
		var box = aabb(e);
		if (!box) {
			var sp = e.components.sprite || e.components.shape;
			if (!sp) return false;
			var w = num(sp.width, 32) * Math.abs(e.scaleX), h = num(sp.height, 32) * Math.abs(e.scaleY);
			return x >= e.x - w / 2 && x <= e.x + w / 2 && y >= e.y - h / 2 && y <= e.y + h / 2;
		}
		return box.circle ? (x - box.x) * (x - box.x) + (y - box.y) * (y - box.y) <= box.r * box.r : x >= box.l && x <= box.rr && y >= box.t && y <= box.b;
	};

	// ---- Drawing ----------------------------------------------------------------------------
	// A display list: world-space commands (with the camera) and screen-space ones (HUD).
	Game.prototype.render = function () {
		var out = [], ents = this.entities.slice().sort(function (a, b) { return a.layer - b.layer; });
		for (var i = 0; i < ents.length; i++) {
			var e = ents[i];
			if (e.dead || !e.visible) continue;
			// Parallax: 0 stays with the screen, 0.5 moves at half the camera's speed, 1 is the world.
			// Counted from the camera's start (the scene centre), so objects start where they were placed.
			var par = e.screen ? 1 : num(e.parallax, 1), ox = (this.camera.x - this.width / 2) * (1 - par), oy = (this.camera.y - this.height / 2) * (1 - par);
			var base = { x: e.x + ox, y: e.y + oy, rot: e.rotation, sx: e.scaleX, sy: e.scaleY, screen: !!e.screen, alpha: num(e.alpha, 1), id: e.id };
			var tmr = e.components.tilemap;
			if (tmr) {
				var tinfo = tileInfo(tmr);
				for (var tk = 0; tk < tinfo.tiles.length; tk++) {
					var tl = tinfo.tiles[tk];
					var cell = { x: base.x + (tl.col + 0.5) * tinfo.size, y: base.y + (tl.row + 0.5) * tinfo.size, rot: 0, sx: 1, sy: 1, w: tinfo.size, h: tinfo.size };
					out.push(Object.assign({}, base, cell, tl.frame === undefined ? { t: 'rect', r: 0, color: tl.color, outline: '', round: 0 }
						: { t: 'image', image: tmr.tileset, flip: false, color: tl.color, frame: tl.frame,
							cols: Math.max(1, num(tmr.tilesetColumns, 1)), rows: Math.max(1, num(tmr.tilesetRows, 1)) }));
				}
			}
			var shape = e.components.shape;
			if (shape) {
				out.push(Object.assign({ t: shape.type === 'circle' ? 'circle' : 'rect', w: num(shape.width, 32), h: num(shape.height, 32), r: num(shape.radius, 16),
					color: shape.color || '#4a90e2', outline: shape.outline || '', round: num(shape.round, 0) }, base));
			}
			var spr = e.components.sprite;
			if (spr) {
				var cmd = Object.assign({ t: 'image', image: spr.image || '', w: num(spr.width, 32), h: num(spr.height, 32), flip: !!spr.flipX, color: spr.color || '' }, base);
				if (spr.frames) {
					var cols = Math.max(1, num(spr.frames.cols, 1)), rows = Math.max(1, num(spr.frames.rows, 1)), count = num(spr.frames.count, cols * rows);
					var clip = spr.frames.play ? clips(spr.frames)[spr.frames.play] : null, f;
					if (clip) {
						var n = Math.max(1, clip.to - clip.from + 1), step = Math.floor(e.animTime * clip.fps);
						f = clip.from + (clip.loop ? step % n : Math.min(step, n - 1));
					} else {
						f = Math.floor(e.animTime * num(spr.frames.fps, 8)) % Math.max(1, count);
					}
					cmd.frame = f; cmd.cols = cols; cmd.rows = rows;
				}
				if (spr.repeatX && !e.screen && cmd.w > 0) {
					// A background that repeats sideways: copies across the visible width.
					var tileW = cmd.w * Math.abs(e.scaleX), half = this.width / 2 / this.camera.zoom + tileW;
					var first = Math.floor((this.camera.x - half - cmd.x) / tileW), last = Math.ceil((this.camera.x + half - cmd.x) / tileW);
					for (var rx = first; rx <= last && rx - first < 200; rx++) out.push(Object.assign({}, cmd, { x: cmd.x + rx * tileW }));
				} else out.push(cmd);
			}
			var text = e.components.text;
			if (text) {
				var scope = this.scope(e, null);
				out.push(Object.assign({ t: 'text', text: this.format(text.text || '', scope), size: num(text.size, 24), color: text.color || '#ffffff', align: text.align || 'center',
					bold: !!text.bold }, base));
			}
			var pr = e.components.particles;
			if (pr && e.particles) {
				var plife = Math.max(0.01, num(pr.life, 1)), psize = num(pr.size, 6), fade = pr.fade !== false;
				for (var pi = 0; pi < e.particles.length; pi++) {
					var q = e.particles[pi], k = 1 - q.age / plife;
					out.push(Object.assign({}, base, { t: 'circle', x: q.x + ox, y: q.y + oy, rot: 0, sx: 1, sy: 1, w: 0, h: 0, r: Math.max(0.5, psize / 2 * (fade ? k : 1)),
						color: pr.color || '#ffcc33', outline: '', round: 0, alpha: base.alpha * (fade ? k : 1) }));
				}
			}
		}
		// Lighting: the scene is darkened by `darkness` (0 to 1) except around entities with a light.
		var lighting = null, sl = this.scene.lighting;
		if (sl && num(sl.darkness, 0) > 0) {
			lighting = { darkness: clamp(num(sl.darkness, 0.8), 0, 1), color: sl.color || '#000000', lights: [] };
			for (var li = 0; li < ents.length; li++) {
				var le = ents[li], lc = le.components.light;
				if (le.dead || !le.visible || !lc) continue;
				var lp = le.screen ? 1 : num(le.parallax, 1);
				lighting.lights.push({ x: le.x + num(lc.offsetX, 0) + (this.camera.x - this.width / 2) * (1 - lp), y: le.y + num(lc.offsetY, 0) + (this.camera.y - this.height / 2) * (1 - lp), r: Math.max(1, num(lc.radius, 160)),
					color: lc.color || '#ffd890', intensity: clamp(num(lc.intensity, 1), 0, 1), screen: !!le.screen });
			}
		}
		return { lighting: lighting, background: this.background, camera: { x: this.camera.x + this.shakeOffset.x, y: this.camera.y + this.shakeOffset.y, zoom: this.camera.zoom }, width: this.width, height: this.height, items: out,
			errors: this.errors.slice(-5) };
	};

	// A summary for the editor and tests.
	Game.prototype.snapshot = function () {
		return { time: this.time, frame: this.frame, fired: this.fired || [], breakHit: this.breakHit || null, vars: clone(this.vars), entities: this.entities.map(function (e) { var fr = e.components.sprite && e.components.sprite.frames; return { id: e.id, name: e.name, x: e.x, y: e.y, vx: e.vx, vy: e.vy, grounded: e.grounded, anim: fr ? fr.play || '' : undefined }; }) };
	};

	// Behaviour plugins (the .js files in a scene's plugins folder): RyteEngine.defineBehavior({ type, label,
	// fields: [{ key, label, type, default }], update(entity, settings, dt, game), collide(entity, settings, other, game) }).
	function defineBehavior(def) {
		if (!def || typeof def.type !== 'string' || !def.type) throw new Error('defineBehavior needs a type');
		plugins[def.type] = def;
	}
	var api = { Game: Game, evaluate: evaluate, defineBehavior: defineBehavior, plugins: plugins, version: 1 };
	if (typeof module !== 'undefined' && module.exports) module.exports = api;
	root.RyteEngine = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
