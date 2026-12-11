// The `ryte` extension API, running inside ryte-exthost (QJSEngine).
// Shapes and names follow VS Code's `vscode` API so extensions port easily;
// `require('vscode')` returns the same object as `require('ryte')`.
//
// Messages to RYTE go through __host (C++): send() for notifications and
// asynchronous requests, call() for answers needed right away.
(function (global) {
	'use strict';
	const host = global.__host;

	// ------------------------------------------------------------------ RPC
	let nextId = 1;
	const pending = new Map();
	function send(message) {
		message.jsonrpc = '2.0';
		host.send(JSON.stringify(message));
	}
	function request(method, params) {
		const id = nextId++;
		return new Promise((resolve, reject) => {
			pending.set(id, { resolve, reject });
			send({ id, method, params: params || {} });
		});
	}
	function notify(method, params) {
		send({ method, params: params || {} });
	}
	function callSync(method, params) {
		const answer = JSON.parse(host.call(method, JSON.stringify(params || {})));
		if (answer.error) {
			throw new Error(answer.error.message);
		}
		return answer.result;
	}

	const handlers = Object.create(null);
	global.__dispatch = function (line) {
		let message;
		try {
			message = JSON.parse(line);
		} catch (e) {
			return;
		}
		if (message.method === undefined) {
			const p = pending.get(message.id);
			if (p) {
				pending.delete(message.id);
				if (message.error) {
					p.reject(new Error(message.error.message));
				} else {
					p.resolve(message.result);
				}
			}
			return;
		}
		const handler = handlers[message.method];
		const reply = (result, error) => {
			if (message.id !== undefined) {
				send(error ? { id: message.id, error: { code: -32000, message: String(error && error.message || error) } }
					: { id: message.id, result: result === undefined ? null : result });
			}
		};
		if (!handler) {
			reply(undefined, 'Unknown method ' + message.method);
			return;
		}
		try {
			Promise.resolve(handler(message.params || {})).then((r) => reply(r), (e) => {
				logError(message.params && message.params.extension, e);
				reply(undefined, e);
			});
		} catch (e) {
			logError(message.params && message.params.extension, e);
			reply(undefined, e);
		}
	};

	function describeError(e) {
		if (!e) {
			return 'Error';
		}
		let text = e.stack || e.message || String(e);
		if (e.fileName) {
			text += ' (' + e.fileName + ':' + e.lineNumber + ')';
		}
		return text;
	}
	function log(extension, level, args) {
		const message = Array.prototype.map.call(args, (a) => {
			if (typeof a === 'string') {
				return a;
			}
			if (a instanceof Error) {
				return describeError(a);
			}
			try {
				return JSON.stringify(a);
			} catch (e) {
				return String(a);
			}
		}).join(' ');
		notify('log', { extension: extension || '', level, message });
	}
	function logError(extension, e) {
		log(extension, 'error', [describeError(e)]);
	}

	// --------------------------------------------------------------- timers
	const timers = new Map();
	global.__fireTimer = function (id) {
		const t = timers.get(id);
		if (!t) {
			return;
		}
		if (!t.repeat) {
			timers.delete(id);
		}
		try {
			t.fn.apply(null, t.args);
		} catch (e) {
			logError(t.extension, e);
		}
	};
	function addTimer(fn, ms, args, repeat) {
		if (typeof fn !== 'function') {
			return 0;
		}
		const id = host.startTimer(Number(ms) || 0, repeat);
		timers.set(id, { fn, args, repeat });
		return id;
	}
	global.setTimeout = (fn, ms, ...args) => addTimer(fn, ms, args, false);
	global.setInterval = (fn, ms, ...args) => addTimer(fn, ms, args, true);
	global.setImmediate = (fn, ...args) => addTimer(fn, 0, args, false);
	global.clearTimeout = global.clearInterval = global.clearImmediate = (id) => {
		if (timers.delete(id)) {
			host.stopTimer(id);
		}
	};
	if (typeof global.queueMicrotask !== 'function') {
		global.queueMicrotask = (fn) => Promise.resolve().then(fn);
	}

	// UTF-8 for fs.readFile / writeFile.
	function utf8Encode(text) {
		const out = [];
		for (let i = 0; i < text.length; i++) {
			let c = text.charCodeAt(i);
			if (c >= 0xd800 && c < 0xdc00 && i + 1 < text.length) {
				c = 0x10000 + ((c - 0xd800) << 10) + (text.charCodeAt(++i) - 0xdc00);
			}
			if (c < 0x80) {
				out.push(c);
			} else if (c < 0x800) {
				out.push(0xc0 | (c >> 6), 0x80 | (c & 63));
			} else if (c < 0x10000) {
				out.push(0xe0 | (c >> 12), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
			} else {
				out.push(0xf0 | (c >> 18), 0x80 | ((c >> 12) & 63), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
			}
		}
		return new Uint8Array(out);
	}
	function utf8Decode(bytes) {
		let out = '';
		for (let i = 0; i < bytes.length;) {
			const b = bytes[i++];
			let c;
			if (b < 0x80) {
				c = b;
			} else if (b < 0xe0) {
				c = ((b & 31) << 6) | (bytes[i++] & 63);
			} else if (b < 0xf0) {
				c = ((b & 15) << 12) | ((bytes[i++] & 63) << 6) | (bytes[i++] & 63);
			} else {
				c = ((b & 7) << 18) | ((bytes[i++] & 63) << 12) | ((bytes[i++] & 63) << 6) | (bytes[i++] & 63);
			}
			out += String.fromCodePoint(c);
		}
		return out;
	}
	function toBase64(bytes) {
		const chars = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
		let out = '';
		for (let i = 0; i < bytes.length; i += 3) {
			const n = (bytes[i] << 16) | ((bytes[i + 1] || 0) << 8) | (bytes[i + 2] || 0);
			out += chars[(n >> 18) & 63] + chars[(n >> 12) & 63] + (i + 1 < bytes.length ? chars[(n >> 6) & 63] : '=') + (i + 2 < bytes.length ? chars[n & 63] : '=');
		}
		return out;
	}
	function fromBase64(text) {
		const chars = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
		const clean = text.replace(/[^A-Za-z0-9+/]/g, '');
		const out = [];
		for (let i = 0; i < clean.length; i += 4) {
			const n = (chars.indexOf(clean[i]) << 18) | (chars.indexOf(clean[i + 1]) << 12) | ((chars.indexOf(clean[i + 2]) & 63) << 6) | (chars.indexOf(clean[i + 3]) & 63);
			out.push((n >> 16) & 255);
			if (clean[i + 2] !== undefined) {
				out.push((n >> 8) & 255);
			}
			if (clean[i + 3] !== undefined) {
				out.push(n & 255);
			}
		}
		return new Uint8Array(out);
	}
	global.TextEncoder = global.TextEncoder || class TextEncoder {
		encode(text) { return utf8Encode(String(text)); }
	};
	global.TextDecoder = global.TextDecoder || class TextDecoder {
		decode(bytes) { return bytes ? utf8Decode(bytes) : ''; }
	};

	// ---------------------------------------------------------- basic types
	class Disposable {
		constructor(fn) { this._fn = fn; }
		static from(...items) {
			return new Disposable(() => items.forEach((d) => d && typeof d.dispose === 'function' && d.dispose()));
		}
		dispose() {
			if (this._fn) {
				const fn = this._fn;
				this._fn = undefined;
				fn();
			}
		}
	}

	class EventEmitter {
		constructor() {
			this._listeners = [];
			this.event = (listener, thisArg, disposables) => {
				const entry = { listener, thisArg };
				this._listeners.push(entry);
				const d = new Disposable(() => {
					const i = this._listeners.indexOf(entry);
					if (i >= 0) {
						this._listeners.splice(i, 1);
					}
				});
				if (Array.isArray(disposables)) {
					disposables.push(d);
				}
				return d;
			};
		}
		fire(data) {
			for (const { listener, thisArg } of this._listeners.slice()) {
				try {
					listener.call(thisArg, data);
				} catch (e) {
					logError('', e);
				}
			}
		}
		dispose() { this._listeners = []; }
	}

	class Position {
		constructor(line, character) {
			this.line = line;
			this.character = character;
		}
		isBefore(o) { return this.line < o.line || (this.line === o.line && this.character < o.character); }
		isAfter(o) { return o.isBefore(this); }
		isEqual(o) { return this.line === o.line && this.character === o.character; }
		isBeforeOrEqual(o) { return this.isBefore(o) || this.isEqual(o); }
		isAfterOrEqual(o) { return this.isAfter(o) || this.isEqual(o); }
		compareTo(o) { return this.isBefore(o) ? -1 : this.isEqual(o) ? 0 : 1; }
		translate(lineDelta, characterDelta) {
			if (typeof lineDelta === 'object') {
				return new Position(this.line + (lineDelta.lineDelta || 0), this.character + (lineDelta.characterDelta || 0));
			}
			return new Position(this.line + (lineDelta || 0), this.character + (characterDelta || 0));
		}
		with(line, character) {
			if (typeof line === 'object') {
				return new Position(line.line === undefined ? this.line : line.line, line.character === undefined ? this.character : line.character);
			}
			return new Position(line === undefined ? this.line : line, character === undefined ? this.character : character);
		}
	}

	class Range {
		constructor(a, b, c, d) {
			if (typeof a === 'number') {
				this.start = new Position(a, b);
				this.end = new Position(c, d);
			} else {
				this.start = a;
				this.end = b;
			}
			if (this.end.isBefore(this.start)) {
				const s = this.start;
				this.start = this.end;
				this.end = s;
			}
		}
		get isEmpty() { return this.start.isEqual(this.end); }
		get isSingleLine() { return this.start.line === this.end.line; }
		contains(x) {
			if (x instanceof Range) {
				return this.contains(x.start) && this.contains(x.end);
			}
			return x.isAfterOrEqual(this.start) && x.isBeforeOrEqual(this.end);
		}
		isEqual(o) { return this.start.isEqual(o.start) && this.end.isEqual(o.end); }
		intersection(o) {
			const start = this.start.isAfter(o.start) ? this.start : o.start;
			const end = this.end.isBefore(o.end) ? this.end : o.end;
			return start.isAfter(end) ? undefined : new Range(start, end);
		}
		union(o) {
			return new Range(this.start.isBefore(o.start) ? this.start : o.start, this.end.isAfter(o.end) ? this.end : o.end);
		}
		with(start, end) {
			if (start && start.start) {
				return new Range(start.start || this.start, start.end || this.end);
			}
			return new Range(start || this.start, end || this.end);
		}
	}

	class Selection extends Range {
		constructor(anchor, active, c, d) {
			if (typeof anchor === 'number') {
				const a = new Position(anchor, active);
				const b = new Position(c, d);
				super(a, b);
				this.anchor = a;
				this.active = b;
			} else {
				super(anchor, active);
				this.anchor = anchor;
				this.active = active;
			}
		}
		get isReversed() { return this.active.isBefore(this.anchor); }
	}

	function toPos(p) { return p ? new Position(p.line, p.character) : new Position(0, 0); }
	function toRange(r) { return new Range(toPos(r.start), toPos(r.end)); }
	function rangeJson(r) {
		if (!r) {
			return undefined;
		}
		if (r instanceof Position || (r.line !== undefined && r.start === undefined)) {
			return { start: { line: r.line, character: r.character }, end: { line: r.line, character: r.character } };
		}
		return { start: { line: r.start.line, character: r.start.character }, end: { line: r.end.line, character: r.end.character } };
	}

	class Uri {
		constructor(scheme, authority, path, query, fragment) {
			this.scheme = scheme || 'file';
			this.authority = authority || '';
			this.path = path || '';
			this.query = query || '';
			this.fragment = fragment || '';
		}
		static file(path) {
			let p = String(path).replace(/\\/g, '/');
			if (/^[A-Za-z]:/.test(p)) {
				p = '/' + p;
			}
			return new Uri('file', '', p);
		}
		static parse(value) {
			const m = /^([a-zA-Z][\w+.-]*):(\/\/([^/?#]*))?([^?#]*)(\?([^#]*))?(#(.*))?$/.exec(String(value));
			if (!m) {
				return Uri.file(value);
			}
			return new Uri(m[1], m[3], decodeURIComponent(m[4]), m[6], m[8]);
		}
		static joinPath(base, ...parts) {
			let p = base.path;
			for (const part of parts) {
				p = (p.endsWith('/') ? p : p + '/') + part;
			}
			return new Uri(base.scheme, base.authority, pathPolyfill.posix.normalize(p), base.query, base.fragment);
		}
		static from(c) { return new Uri(c.scheme, c.authority, c.path, c.query, c.fragment); }
		get fsPath() {
			let p = this.path;
			if (/^\/[A-Za-z]:/.test(p)) {
				p = p.slice(1);
			}
			return host.cleanPath(p);
		}
		with(c) {
			return new Uri(c.scheme !== undefined ? c.scheme : this.scheme, c.authority !== undefined ? c.authority : this.authority,
				c.path !== undefined ? c.path : this.path, c.query !== undefined ? c.query : this.query, c.fragment !== undefined ? c.fragment : this.fragment);
		}
		toString() {
			if (this.scheme === 'file') {
				return 'file://' + encodeURI(this.path);
			}
			return this.scheme + ':' + (this.authority ? '//' + this.authority : '') + this.path + (this.query ? '?' + this.query : '') + (this.fragment ? '#' + this.fragment : '');
		}
		toJSON() { return { scheme: this.scheme, path: this.path, fsPath: this.fsPath, external: this.toString() }; }
	}
	function toPath(x) {
		if (!x) {
			return '';
		}
		if (typeof x === 'string') {
			return x.startsWith('file:') ? Uri.parse(x).fsPath : x;
		}
		if (x.fsPath !== undefined) {
			return x.fsPath;
		}
		if (x.uri) {
			return toPath(x.uri);
		}
		return String(x);
	}

	class MarkdownString {
		constructor(value, supportThemeIcons) {
			this.value = value || '';
			this.isTrusted = false;
			this.supportThemeIcons = !!supportThemeIcons;
		}
		appendText(text) {
			this.value += String(text).replace(/[\\`*_{}[\]()#+\-.!]/g, '\\$&');
			return this;
		}
		appendMarkdown(text) {
			this.value += text;
			return this;
		}
		appendCodeblock(code, language) {
			this.value += '\n```' + (language || '') + '\n' + code + '\n```\n';
			return this;
		}
	}
	function markupText(x) {
		if (x === undefined || x === null) {
			return '';
		}
		if (Array.isArray(x)) {
			return x.map(markupText).filter(Boolean).join('\n\n');
		}
		if (typeof x === 'string') {
			return x;
		}
		if (x.language !== undefined && x.value !== undefined) {
			return '```' + x.language + '\n' + x.value + '\n```';
		}
		return x.value !== undefined ? x.value : String(x);
	}

	class SnippetString {
		constructor(value) { this.value = value || ''; this._tab = 1; }
		appendText(text) { this.value += String(text).replace(/[$}\\]/g, '\\$&'); return this; }
		appendTabstop(n) { this.value += '$' + (n === undefined ? this._tab++ : n); return this; }
		appendPlaceholder(text, n) { this.value += '${' + (n === undefined ? this._tab++ : n) + ':' + (typeof text === 'function' ? '' : text) + '}'; return this; }
		appendChoice(values, n) { this.value += '${' + (n === undefined ? this._tab++ : n) + '|' + values.join(',') + '|}'; return this; }
		appendVariable(name, def) { this.value += '${' + name + (def ? ':' + def : '') + '}'; return this; }
	}

	class TextEdit {
		constructor(range, newText) { this.range = range; this.newText = newText; }
		static replace(range, newText) { return new TextEdit(range, newText); }
		static insert(position, newText) { return new TextEdit(new Range(position, position), newText); }
		static delete(range) { return new TextEdit(range, ''); }
	}

	class WorkspaceEdit {
		constructor() { this._edits = []; }
		replace(uri, range, newText) { this._edits.push({ path: toPath(uri), range: rangeJson(range), newText }); }
		insert(uri, position, newText) { this.replace(uri, new Range(position, position), newText); }
		delete(uri, range) { this.replace(uri, range, ''); }
		set(uri, edits) { for (const e of edits) { this.replace(uri, e.range, e.newText); } }
		has(uri) { return this._edits.some((e) => e.path === toPath(uri)); }
		get size() { return new Set(this._edits.map((e) => e.path)).size; }
		entries() {
			const byPath = new Map();
			for (const e of this._edits) {
				if (!byPath.has(e.path)) {
					byPath.set(e.path, []);
				}
				byPath.get(e.path).push(new TextEdit(toRange(e.range), e.newText));
			}
			return Array.from(byPath, ([p, edits]) => [Uri.file(p), edits]);
		}
	}

	const CompletionItemKind = { Text: 0, Method: 1, Function: 2, Constructor: 3, Field: 4, Variable: 5, Class: 6, Interface: 7, Module: 8,
		Property: 9, Unit: 10, Value: 11, Enum: 12, Keyword: 13, Snippet: 14, Color: 15, File: 16, Reference: 17, Folder: 18, EnumMember: 19,
		Constant: 20, Struct: 21, Event: 22, Operator: 23, TypeParameter: 24, User: 25, Issue: 26 };
	class CompletionItem {
		constructor(label, kind) {
			this.label = label;
			this.kind = kind;
		}
	}
	class CompletionList {
		constructor(items, isIncomplete) { this.items = items || []; this.isIncomplete = !!isIncomplete; }
	}
	class Hover {
		constructor(contents, range) { this.contents = Array.isArray(contents) ? contents : [contents]; this.range = range; }
	}
	class Location {
		constructor(uri, rangeOrPosition) { this.uri = uri; this.range = rangeOrPosition instanceof Position ? new Range(rangeOrPosition, rangeOrPosition) : rangeOrPosition; }
	}
	const DiagnosticSeverity = { Error: 0, Warning: 1, Information: 2, Hint: 3 };
	class Diagnostic {
		constructor(range, message, severity) {
			this.range = range;
			this.message = message;
			this.severity = severity === undefined ? DiagnosticSeverity.Error : severity;
		}
	}
	const TreeItemCollapsibleState = { None: 0, Collapsed: 1, Expanded: 2 };
	class TreeItem {
		constructor(labelOrUri, collapsibleState) {
			if (labelOrUri instanceof Uri) {
				this.resourceUri = labelOrUri;
				this.label = labelOrUri.path.split('/').pop();
			} else {
				this.label = labelOrUri;
			}
			this.collapsibleState = collapsibleState || TreeItemCollapsibleState.None;
		}
	}
	class ThemeIcon {
		constructor(id, color) { this.id = id; this.color = color; }
	}
	ThemeIcon.File = new ThemeIcon('file');
	ThemeIcon.Folder = new ThemeIcon('folder');
	class ThemeColor {
		constructor(id) { this.id = id; }
	}
	class CancellationTokenSource {
		constructor() {
			const emitter = new EventEmitter();
			this.token = { isCancellationRequested: false, onCancellationRequested: emitter.event };
			this._emitter = emitter;
		}
		cancel() { this.token.isCancellationRequested = true; this._emitter.fire(); }
		dispose() {}
	}
	const StatusBarAlignment = { Left: 1, Right: 2 };
	const ViewColumn = { Active: -1, Beside: -2, One: 1, Two: 2, Three: 3 };
	const ProgressLocation = { SourceControl: 1, Window: 10, Notification: 15 };
	const ConfigurationTarget = { Global: 1, Workspace: 2, WorkspaceFolder: 3 };
	const FileType = { Unknown: 0, File: 1, Directory: 2, SymbolicLink: 64 };
	const EndOfLine = { LF: 1, CRLF: 2 };
	const TextEditorRevealType = { Default: 0, InCenter: 1, InCenterIfOutsideViewport: 2, AtTop: 3 };
	const ExtensionMode = { Production: 1, Development: 2, Test: 3 };
	const ColorThemeKind = { Light: 1, Dark: 2, HighContrast: 3, HighContrastLight: 4 };
	const QuickPickItemKind = { Separator: -1, Default: 0 };
	function iconName(icon) {
		if (!icon) {
			return '';
		}
		if (typeof icon === 'string') {
			return icon;
		}
		if (icon instanceof ThemeIcon) {
			return icon.id;
		}
		if (icon instanceof Uri) {
			return icon.fsPath;
		}
		if (icon.dark) {
			return toPath(icon.dark);
		}
		return '';
	}

	// --------------------------------------------------------- path, os
	const envInfo = JSON.parse(host.environment());
	const pathPolyfill = (function () {
		function normalize(p) {
			const abs = p.startsWith('/');
			const parts = [];
			for (const part of p.split('/')) {
				if (part === '' || part === '.') {
					continue;
				}
				if (part === '..') {
					if (parts.length && parts[parts.length - 1] !== '..') {
						parts.pop();
					} else if (!abs) {
						parts.push('..');
					}
				} else {
					parts.push(part);
				}
			}
			return (abs ? '/' : '') + parts.join('/') || (abs ? '/' : '.');
		}
		const sep = envInfo.pathSeparator || '/';
		function fix(p) { return String(p).replace(/\\/g, '/'); }
		function out(p) { return sep === '\\' ? p.replace(/\//g, '\\') : p; }
		function isAbsolute(p) { p = fix(p); return p.startsWith('/') || /^[A-Za-z]:\//.test(p); }
		function join(...parts) { return out(normalize(parts.map(fix).filter(Boolean).join('/'))); }
		function resolve(...parts) {
			let result = '';
			for (const p of parts.map(fix)) {
				result = isAbsolute(p) ? p : (result ? result + '/' + p : p);
			}
			return out(host.cleanPath(normalize(result)));
		}
		function dirname(p) { p = fix(p); const i = p.lastIndexOf('/'); return out(i <= 0 ? (i === 0 ? '/' : '.') : p.slice(0, i)); }
		function basename(p, ext) { p = fix(p); let b = p.slice(p.lastIndexOf('/') + 1); if (ext && b.endsWith(ext)) { b = b.slice(0, -ext.length); } return b; }
		function extname(p) { const b = basename(p); const i = b.lastIndexOf('.'); return i <= 0 ? '' : b.slice(i); }
		function relative(from, to) {
			const a = fix(resolve(from)).split('/');
			const b = fix(resolve(to)).split('/');
			let i = 0;
			while (i < a.length && i < b.length && a[i] === b[i]) {
				i++;
			}
			return out(Array(a.length - i).fill('..').concat(b.slice(i)).join('/'));
		}
		const api = { sep, delimiter: sep === '\\' ? ';' : ':', normalize: (p) => out(normalize(fix(p))), join, resolve, dirname, basename, extname, relative, isAbsolute };
		api.posix = { sep: '/', normalize, join: (...p) => normalize(p.join('/')), dirname: (p) => { const i = p.lastIndexOf('/'); return i <= 0 ? '/' : p.slice(0, i); }, basename: (p) => p.slice(p.lastIndexOf('/') + 1) };
		api.win32 = api;
		return api;
	})();
	const osPolyfill = { platform: () => envInfo.platform, EOL: envInfo.platform === 'win32' ? '\r\n' : '\n', homedir: () => envInfo.home, tmpdir: () => envInfo.temp,
		type: () => (envInfo.platform === 'win32' ? 'Windows_NT' : 'Darwin'), arch: () => envInfo.arch };
	const eventsPolyfill = (function () {
		class NodeEventEmitter {
			constructor() { this._e = {}; }
			on(name, fn) { (this._e[name] = this._e[name] || []).push(fn); return this; }
			once(name, fn) { const w = (...a) => { this.off(name, w); fn(...a); }; return this.on(name, w); }
			off(name, fn) { this._e[name] = (this._e[name] || []).filter((f) => f !== fn); return this; }
			emit(name, ...args) { (this._e[name] || []).slice().forEach((f) => f(...args)); return !!(this._e[name] || []).length; }
		}
		NodeEventEmitter.EventEmitter = NodeEventEmitter;
		return NodeEventEmitter;
	})();

	// ------------------------------------------------------ shared state
	const extensions = new Map();   // id -> record
	const commands = new Map();     // command id -> { fn, thisArg, extension }
	const providers = new Map();    // provider id -> { kind, provider, extension }
	const treeViews = new Map();    // view id -> { provider, extension, handles, nextHandle }
	const webviews = new Map();     // panel id -> panel
	const studioSheetFunctions = new Map(); // NAME -> function(...args)
	const studioProcessors = new Map();     // processor id -> { fn }
	const studioListeners = new Set();      // ryte.studio.onDidChange listeners
	let nextProviderId = 1;
	let nextPanelId = 1;
	let nextStatusId = 1;
	let nextDecorationId = 1;

	const events = {
		configuration: new EventEmitter(),
		activeEditor: new EventEmitter(),
		selection: new EventEmitter(),
		documentOpened: new EventEmitter(),
		documentChanged: new EventEmitter(),
		documentSaved: new EventEmitter(),
		documentClosed: new EventEmitter(),
		folders: new EventEmitter(),
		theme: new EventEmitter(),
		visibleEditors: new EventEmitter(),
	};

	// Documents: text comes from RYTE on demand and is cached per version.
	const documentCache = new Map(); // path -> { version, text, languageId }
	function documentFor(path, info) {
		info = info || {};
		const uri = Uri.file(path);
		const doc = {
			uri,
			fileName: path,
			get isUntitled() { return !!info.untitled; },
			get languageId() { const c = documentCache.get(path); return (c && c.languageId) || info.languageId || 'plaintext'; },
			get version() { const c = documentCache.get(path); return c ? c.version : (info.version || 0); },
			get isDirty() { return !!callSync('ryte/document/info', { path }).dirty; },
			get isClosed() { return !callSync('ryte/document/info', { path }).open; },
			get eol() { return EndOfLine.LF; },
			get lineCount() { return text().split('\n').length; },
			getText(range) {
				const t = text();
				if (!range) {
					return t;
				}
				return t.slice(offsetAt(range.start), offsetAt(range.end));
			},
			lineAt(x) {
				const line = typeof x === 'number' ? x : x.line;
				const lines = text().split('\n');
				const t = lines[line] || '';
				const firstNonWhitespace = t.search(/\S/);
				return {
					lineNumber: line, text: t, range: new Range(line, 0, line, t.length), rangeIncludingLineBreak: new Range(line, 0, line + 1, 0),
					firstNonWhitespaceCharacterIndex: firstNonWhitespace < 0 ? t.length : firstNonWhitespace, isEmptyOrWhitespace: firstNonWhitespace < 0,
				};
			},
			offsetAt(p) { return offsetAt(p); },
			positionAt(offset) {
				const t = text().slice(0, Math.max(0, offset));
				const lines = t.split('\n');
				return new Position(lines.length - 1, lines[lines.length - 1].length);
			},
			getWordRangeAtPosition(position, regex) {
				const line = this.lineAt(position.line).text;
				const re = regex ? new RegExp(regex.source, regex.flags.includes('g') ? regex.flags : regex.flags + 'g') : /[\w$]+/g;
				let m;
				while ((m = re.exec(line)) !== null) {
					if (m.index <= position.character && position.character <= m.index + m[0].length) {
						return new Range(position.line, m.index, position.line, m.index + m[0].length);
					}
					if (m[0].length === 0) {
						re.lastIndex++;
					}
				}
				return undefined;
			},
			validateRange(r) { return r; },
			validatePosition(p) { return p; },
			save() { return request('ryte/document/save', { path }); },
		};
		function text() {
			const c = documentCache.get(path);
			const info = callSync('ryte/document/version', { path });
			if (c && info && c.version === info.version) {
				return c.text;
			}
			const r = callSync('ryte/document/getText', { path });
			documentCache.set(path, { version: r.version, text: r.text, languageId: r.languageId });
			return r.text;
		}
		function offsetAt(p) {
			const lines = text().split('\n');
			let o = 0;
			for (let i = 0; i < p.line && i < lines.length; i++) {
				o += lines[i].length + 1;
			}
			return o + Math.min(p.character, (lines[p.line] || '').length);
		}
		return doc;
	}

	function editorFor(state) {
		if (!state) {
			return undefined;
		}
		const document = documentFor(state.path, state);
		const toSelection = (s) => new Selection(toPos(s.anchor), toPos(s.active));
		const editor = {
			document,
			get selections() { const s = callSync('ryte/editor/state', { path: state.path }); return (s ? s.selections : state.selections).map(toSelection); },
			set selections(list) { notify('ryte/editor/setSelections', { path: state.path, selections: list.map((s) => ({ anchor: s.anchor || s.start, active: s.active || s.end })) }); },
			get selection() { return this.selections[0]; },
			set selection(s) { this.selections = [s]; },
			get options() { return { tabSize: state.tabSize, insertSpaces: state.insertSpaces }; },
			get viewColumn() { return ViewColumn.One; },
			get visibleRanges() { return []; },
			edit(callback) {
				const edits = [];
				const builder = {
					replace(location, value) { edits.push({ range: rangeJson(location), newText: value }); },
					insert(position, value) { edits.push({ range: rangeJson(position), newText: value }); },
					delete(location) { edits.push({ range: rangeJson(location), newText: '' }); },
					setEndOfLine() {},
				};
				callback(builder);
				return request('ryte/editor/edit', { path: state.path, edits });
			},
			insertSnippet(snippet, location) {
				return request('ryte/editor/insertSnippet', { path: state.path, snippet: snippet.value !== undefined ? snippet.value : String(snippet),
					range: location ? rangeJson(Array.isArray(location) ? location[0] : location) : undefined });
			},
			setDecorations(type, items) {
				const ranges = (items || []).map((x) => {
					const range = x.range ? x.range : x;
					return { range: rangeJson(range), hoverMessage: x.hoverMessage ? markupText(x.hoverMessage) : undefined,
						after: x.renderOptions && x.renderOptions.after ? x.renderOptions.after.contentText : undefined };
				});
				notify('ryte/editor/setDecorations', { path: state.path, type: type.key, style: type.style, ranges });
			},
			revealRange(range) { notify('ryte/editor/reveal', { path: state.path, range: rangeJson(range) }); },
			show() { notify('ryte/editor/reveal', { path: state.path }); },
			hide() {},
		};
		return editor;
	}

	// ------------------------------------------------------ per-extension API
	// ------------------------------------------------------------------ ryte.log
	// The RYTE log (Workspace › Log Center). Events go to RYTE as notifications; listeners get the
	// general (de-identified) log in batches, without the events their own extension wrote.
	const LogLevel = { Off: 0, Trace: 1, Debug: 2, Info: 3, Warning: 4, Error: 5 };
	const logLevelNames = ['trace', 'debug', 'verbose', 'info', 'notice', 'warning', 'error', 'critical', 'fatal'];
	const logListeners = new Map(); // listener id -> { extension, minimum, categories, fn, thisArg }
	let nextLogListener = 1;
	let logDispatching = 0;
	function logLevelIndex(name) {
		const n = String(name || 'info').toLowerCase();
		const i = logLevelNames.indexOf(n === 'warn' ? 'warning' : n === 'log' ? 'info' : n === 'err' ? 'error' : n);
		return i < 0 ? 3 : i;
	}
	function logWrite(extension, level, message, options) {
		options = options || {};
		const params = { extension, level: logLevelNames[logLevelIndex(level)], message: '', fromLogListener: logDispatching > 0 };
		if (message instanceof Error) {
			params.message = message.message || String(message);
			params.stack = String(message.stack || '').split('\n').slice(1).map((l) => l.trim()).filter(Boolean);
			if (message.fileName) {
				params.file = message.fileName;
				params.line = message.lineNumber || 0;
			}
		} else {
			params.message = typeof message === 'string' ? message : (() => { try { return JSON.stringify(message); } catch (e) { return String(message); } })();
		}
		if (options.category) {
			params.category = String(options.category);
		}
		if (options.data !== undefined) {
			params.data = serializable(options.data && typeof options.data === 'object' && !Array.isArray(options.data) ? options.data : { value: options.data });
		}
		if (options.code) {
			params.code = String(options.code);
		}
		if (options.file) {
			params.file = String(options.file);
			params.line = options.line || 0;
		}
		notify('ryte/log/write', params);
	}
	function dispatchLog(events) {
		logDispatching++;
		try {
			for (const event of events) {
				const level = logLevelIndex(event.level);
				for (const l of logListeners.values()) {
					if (event.module === l.extension || level < l.minimum || (l.categories.length && !l.categories.includes(event.category))) {
						continue;
					}
					try {
						l.fn.call(l.thisArg, event);
					} catch (e) {
						logWrite(l.extension, 'error', e, { code: 'LogListenerFailed' });
					}
				}
			}
		} finally {
			logDispatching--;
		}
	}
	function makeLog(id, own, sync) {
		const write = (level) => (message, data) => logWrite(id, level, message, data === undefined ? {} : { data });
		return {
			write(level, message, options) { logWrite(id, level, message, options); },
			trace: write('trace'), debug: write('debug'), verbose: write('verbose'), info: write('info'), notice: write('notice'),
			warn: write('warning'), warning: write('warning'), error: write('error'), critical: write('critical'),
			registerCategory(name, description) { return sync('ryte/log/registerCategory', { name: String(name), description: String(description || '') }); },
			getLevel(category) { return sync('ryte/log/level', { category: category ? String(category) : '' }); },
			get level() { return this.getLevel(); },
			get categories() { return sync('ryte/log/categories', {}); },
			onDidLog(listener, thisArgOrOptions, disposables) {
				const options = thisArgOrOptions && (thisArgOrOptions.minimum || thisArgOrOptions.categories) ? thisArgOrOptions : {};
				const thisArg = options === thisArgOrOptions ? undefined : thisArgOrOptions;
				const listenerId = String(nextLogListener++);
				const entry = { extension: id, minimum: logLevelIndex(options.minimum || 'trace'), categories: (options.categories || []).map(String), fn: listener, thisArg };
				logListeners.set(listenerId, entry);
				notify('ryte/log/subscribe', { extension: id, id: listenerId, minimum: logLevelNames[entry.minimum], categories: entry.categories });
				const d = own(new Disposable(() => {
					if (logListeners.delete(listenerId)) {
						notify('ryte/log/unsubscribe', { extension: id, id: listenerId });
					}
				}));
				if (Array.isArray(disposables)) {
					disposables.push(d);
				}
				return d;
			},
		};
	}

	function makeApi(ext) {
		const id = ext.id;
		const own = (d) => {
			ext.disposables.push(d);
			return d;
		};
		const req = (method, params) => request(method, Object.assign({ extension: id }, params || {}));
		const sync = (method, params) => callSync(method, Object.assign({ extension: id }, params || {}));

		function registerCommand(command, fn, thisArg) {
			commands.set(command, { fn, thisArg, extension: id });
			notify('ryte/command/register', { extension: id, command });
			return own(new Disposable(() => {
				commands.delete(command);
				notify('ryte/command/unregister', { extension: id, command });
			}));
		}

		function executeCommand(command, ...args) {
			const local = commands.get(command);
			if (local) {
				try {
					return Promise.resolve(local.fn.apply(local.thisArg, args));
				} catch (e) {
					return Promise.reject(e);
				}
			}
			return req('ryte/command/execute', { command, args: args.map(serializable) });
		}

		function registerProvider(kind, selector, provider, extra) {
			const providerId = id + '#' + kind + '#' + (nextProviderId++);
			providers.set(providerId, { kind, provider, extension: id });
			notify('ryte/languages/register', Object.assign({ extension: id, id: providerId, kind, selector: normalizeSelector(selector) }, extra || {}));
			return own(new Disposable(() => {
				providers.delete(providerId);
				notify('ryte/languages/unregister', { extension: id, id: providerId });
			}));
		}

		function getConfiguration(section) {
			const values = sync('ryte/config/get', { section: section || '' }) || {};
			const prefix = section ? section + '.' : '';
			return {
				get(key, defaultValue) {
					const v = values[key];
					return v === undefined ? defaultValue : v;
				},
				has(key) { return values[key] !== undefined; },
				update(key, value, target) { return req('ryte/config/update', { key: prefix + key, value, target }); },
				inspect(key) { return { key: prefix + key, globalValue: values[key] }; },
			};
		}

		const outputChannels = [];
		const api = {
			version: envInfo.appVersion,
			Disposable, EventEmitter, Position, Range, Selection, Uri, MarkdownString, SnippetString, TextEdit, WorkspaceEdit,
			CompletionItem, CompletionItemKind, CompletionList, Hover, Location, Diagnostic, DiagnosticSeverity, TreeItem,
			TreeItemCollapsibleState, ThemeIcon, ThemeColor, CancellationTokenSource, StatusBarAlignment, ViewColumn, ProgressLocation,
			ConfigurationTarget, FileType, EndOfLine, TextEditorRevealType, ExtensionMode, ColorThemeKind, QuickPickItemKind,
			LogLevel,
			InlineCompletionItem: class InlineCompletionItem { constructor(insertText, range) { this.insertText = insertText; this.range = range; } },

			commands: {
				registerCommand,
				registerTextEditorCommand(command, fn, thisArg) {
					return registerCommand(command, (...args) => {
						const editor = api.window.activeTextEditor;
						if (!editor) {
							return undefined;
						}
						const edits = [];
						const builder = {
							replace(l, v) { edits.push({ range: rangeJson(l), newText: v }); },
							insert(p, v) { edits.push({ range: rangeJson(p), newText: v }); },
							delete(l) { edits.push({ range: rangeJson(l), newText: '' }); },
						};
						const result = fn.call(thisArg, editor, builder, ...args);
						if (edits.length) {
							req('ryte/editor/edit', { path: editor.document.fileName, edits });
						}
						return result;
					});
				},
				executeCommand,
				getCommands() { return req('ryte/command/list', {}); },
			},

			window: {
				get activeTextEditor() { return editorFor(sync('ryte/editor/active', {})); },
				get visibleTextEditors() { const e = editorFor(sync('ryte/editor/active', {})); return e ? [e] : []; },
				get state() { return { focused: true, active: true }; },
				get activeColorTheme() { return { kind: sync('ryte/theme/info', {}).dark ? ColorThemeKind.Dark : ColorThemeKind.Light }; },
				onDidChangeActiveTextEditor: events.activeEditor.event,
				onDidChangeTextEditorSelection: events.selection.event,
				onDidChangeVisibleTextEditors: events.visibleEditors.event,
				onDidChangeActiveColorTheme: events.theme.event,
				onDidChangeWindowState: new EventEmitter().event,
				showInformationMessage(message, ...items) { return showMessage('info', message, items); },
				showWarningMessage(message, ...items) { return showMessage('warning', message, items); },
				showErrorMessage(message, ...items) { return showMessage('error', message, items); },
				showQuickPick: async function (items, options) {
					items = await items;
					options = options || {};
					const list = items.map((x) => (typeof x === 'string' ? { label: x } : x));
					const picked = await req('ryte/window/quickPick', {
						items: list.map((x) => ({ label: x.label, description: x.description || '', detail: x.detail || '', picked: !!x.picked, separator: x.kind === QuickPickItemKind.Separator })),
						placeHolder: options.placeHolder || options.title || '', canPickMany: !!options.canPickMany,
					});
					if (picked === null || picked === undefined) {
						return undefined;
					}
					const chosen = picked.map((i) => items[i]);
					return options.canPickMany ? chosen : chosen[0];
				},
				showInputBox: async function (options) {
					options = options || {};
					for (;;) {
						const value = await req('ryte/window/inputBox', { prompt: options.prompt || options.title || '', value: options.value || '',
							placeHolder: options.placeHolder || '', password: !!options.password });
						if (value === null || value === undefined) {
							return undefined;
						}
						if (options.validateInput) {
							const problem = await options.validateInput(value);
							if (problem) {
								await showMessage('warning', typeof problem === 'string' ? problem : problem.message, []);
								options = Object.assign({}, options, { value });
								continue;
							}
						}
						return value;
					}
				},
				showOpenDialog: async function (options) {
					options = options || {};
					const paths = await req('ryte/window/openDialog', { canSelectFolders: !!options.canSelectFolders, canSelectMany: !!options.canSelectMany,
						title: options.title || options.openLabel || '', filters: options.filters || {} });
					return paths && paths.length ? paths.map((p) => Uri.file(p)) : undefined;
				},
				showSaveDialog: async function (options) {
					options = options || {};
					const path = await req('ryte/window/saveDialog', { title: options.title || '', defaultPath: options.defaultUri ? toPath(options.defaultUri) : '' });
					return path ? Uri.file(path) : undefined;
				},
				showTextDocument: async function (target, options) {
					const path = toPath(target && target.document ? target.document : target);
					const selection = options && options.selection ? rangeJson(options.selection) : undefined;
					const state = await req('ryte/window/showTextDocument', { path, selection, preview: options && options.preview });
					return editorFor(state);
				},
				createOutputChannel(name, options) {
					const toLog = (level, m, a) => logWrite(id, level, m, { data: a.length ? { channel: name, args: serializable(a) } : { channel: name } });
					const channel = {
						name,
						append(text) { notify('ryte/output', { extension: id, channel: name, text: String(text), newline: false }); },
						appendLine(text) { notify('ryte/output', { extension: id, channel: name, text: String(text), newline: true }); },
						replace(text) { this.clear(); this.append(text); },
						clear() { notify('ryte/output', { extension: id, channel: name, clear: true }); },
						show() { notify('ryte/output', { extension: id, channel: name, show: true }); },
						hide() {},
						dispose() {},
						// A log output channel: its lines also go to the RYTE log (category Extension).
						logLevel: LogLevel.Info,
						onDidChangeLogLevel: new EventEmitter().event,
						trace(m, ...a) { this.appendLine('[trace] ' + m); toLog('trace', m, a); },
						debug(m, ...a) { this.appendLine('[debug] ' + m); toLog('debug', m, a); },
						info(m, ...a) { this.appendLine('[info] ' + m); toLog('info', m, a); },
						warn(m, ...a) { this.appendLine('[warn] ' + m); toLog('warning', m, a); },
						error(m, ...a) { this.appendLine('[error] ' + (m && m.message || m)); toLog('error', m, a); },
					};
					outputChannels.push(channel);
					return channel;
				},
				createStatusBarItem(a, b, c) {
					let alignment = StatusBarAlignment.Left;
					let priority = 0;
					if (typeof a === 'string') {
						alignment = b || StatusBarAlignment.Left;
						priority = c || 0;
					} else {
						alignment = a || StatusBarAlignment.Left;
						priority = b || 0;
					}
					const itemId = id + '#status' + (nextStatusId++);
					let visible = false;
					const data = { text: '', tooltip: '', command: '', color: '', alignment, priority };
					const push = () => notify('ryte/statusBar/update', Object.assign({ extension: id, id: itemId, visible }, data));
					const item = {
						get alignment() { return alignment; },
						get priority() { return priority; },
						get text() { return data.text; }, set text(v) { data.text = v; if (visible) { push(); } },
						get tooltip() { return data.tooltip; }, set tooltip(v) { data.tooltip = markupText(v); if (visible) { push(); } },
						get color() { return data.color; }, set color(v) { data.color = v && v.id ? '' : (v || ''); if (visible) { push(); } },
						get backgroundColor() { return undefined; }, set backgroundColor(v) {},
						get command() { return data.command; },
						set command(v) {
							data.command = typeof v === 'string' ? v : (v && v.command) || '';
							data.args = v && v.arguments ? v.arguments.map(serializable) : [];
							if (visible) { push(); }
						},
						name: '',
						show() { visible = true; push(); },
						hide() { visible = false; push(); },
						dispose() { visible = false; push(); },
					};
					own(new Disposable(() => item.dispose()));
					return item;
				},
				setStatusBarMessage(text, timeout) {
					notify('ryte/statusBar/message', { extension: id, text, timeout: typeof timeout === 'number' ? timeout : 5000 });
					return new Disposable(() => {});
				},
				createTerminal(nameOrOptions, shellPath) {
					const options = typeof nameOrOptions === 'object' ? nameOrOptions : { name: nameOrOptions };
					const terminalId = id + '#terminal' + (nextStatusId++);
					notify('ryte/terminal', { extension: id, action: 'create', id: terminalId, name: options.name || '', cwd: options.cwd ? toPath(options.cwd) : '' });
					return {
						name: options.name || '',
						sendText(text, addNewLine) { notify('ryte/terminal', { extension: id, action: 'send', id: terminalId, text: String(text) + (addNewLine === false ? '' : '\n') }); },
						show() { notify('ryte/terminal', { extension: id, action: 'show', id: terminalId }); },
						hide() {},
						dispose() { notify('ryte/terminal', { extension: id, action: 'dispose', id: terminalId }); },
					};
				},
				withProgress: async function (options, task) {
					const progressId = id + '#progress' + (nextStatusId++);
					notify('ryte/progress', { extension: id, id: progressId, title: options.title || '', state: 'start' });
					const source = new CancellationTokenSource();
					try {
						return await task({ report(p) { notify('ryte/progress', { extension: id, id: progressId, title: options.title || '', message: p.message || '', increment: p.increment || 0, state: 'report' }); } }, source.token);
					} finally {
						notify('ryte/progress', { extension: id, id: progressId, state: 'end' });
					}
				},
				registerTreeDataProvider(viewId, provider) {
					return registerTree(viewId, provider);
				},
				createTreeView(viewId, options) {
					const d = registerTree(viewId, options.treeDataProvider);
					const selectionEmitter = new EventEmitter();
					const visibilityEmitter = new EventEmitter();
					const view = {
						get visible() { return true; },
						get selection() { return []; },
						onDidChangeSelection: selectionEmitter.event,
						onDidChangeVisibility: visibilityEmitter.event,
						onDidExpandElement: new EventEmitter().event,
						onDidCollapseElement: new EventEmitter().event,
						set title(v) { notify('ryte/tree/title', { extension: id, viewId, title: v }); },
						set message(v) { notify('ryte/tree/message', { extension: id, viewId, message: v }); },
						set badge(v) {},
						reveal() { return Promise.resolve(); },
						dispose() { d.dispose(); },
					};
					return view;
				},
				createWebviewPanel(viewType, title, showOptions, options) {
					return createWebview(viewType, title, options || {});
				},
				registerWebviewViewProvider() { return new Disposable(() => {}); },
				registerUriHandler() { return new Disposable(() => {}); },
			},

			workspace: {
				get workspaceFolders() {
					const folders = sync('ryte/workspace/folders', {});
					return folders.length ? folders.map((f, index) => ({ uri: Uri.file(f.path), name: f.name, index })) : undefined;
				},
				get rootPath() { const f = sync('ryte/workspace/folders', {}); return f.length ? f[0].path : undefined; },
				get name() { const f = sync('ryte/workspace/folders', {}); return f.length ? f[0].name : undefined; },
				get textDocuments() { return sync('ryte/document/list', {}).map((d) => documentFor(d.path, d)); },
				getWorkspaceFolder(uri) {
					const path = toPath(uri).replace(/\\/g, '/');
					const folders = api.workspace.workspaceFolders || [];
					return folders.find((f) => path.startsWith(f.uri.fsPath.replace(/\\/g, '/')));
				},
				asRelativePath(x) {
					const path = toPath(x).replace(/\\/g, '/');
					for (const f of api.workspace.workspaceFolders || []) {
						const root = f.uri.fsPath.replace(/\\/g, '/');
						if (path.startsWith(root + '/')) {
							return path.slice(root.length + 1);
						}
					}
					return path;
				},
				getConfiguration,
				onDidChangeConfiguration: events.configuration.event,
				onDidChangeWorkspaceFolders: events.folders.event,
				onDidOpenTextDocument: events.documentOpened.event,
				onDidChangeTextDocument: events.documentChanged.event,
				onDidSaveTextDocument: events.documentSaved.event,
				onDidCloseTextDocument: events.documentClosed.event,
				openTextDocument: async function (target) {
					if (target && typeof target === 'object' && target.fsPath === undefined && target.content !== undefined) {
						const r = await req('ryte/document/openUntitled', { content: target.content, language: target.language || 'plaintext' });
						return documentFor(r.path, r);
					}
					const r = await req('ryte/document/open', { path: toPath(target) });
					return documentFor(r.path, r);
				},
				findFiles: async function (include, exclude, maxResults) {
					const pattern = (p) => (p === undefined || p === null ? '' : typeof p === 'string' ? p : p.pattern || '');
					const paths = await req('ryte/workspace/findFiles', { include: pattern(include), exclude: pattern(exclude), max: maxResults || 10000 });
					return paths.map((p) => Uri.file(p));
				},
				applyEdit: async function (edit) { return req('ryte/workspace/applyEdit', { edits: edit._edits || [] }); },
				saveAll() { return req('ryte/workspace/saveAll', {}); },
				createFileSystemWatcher() {
					return { onDidCreate: new EventEmitter().event, onDidChange: new EventEmitter().event, onDidDelete: new EventEmitter().event, dispose() {} };
				},
				fs: {
					readFile: async function (uri) { return fromBase64(await req('ryte/fs/read', { path: toPath(uri) })); },
					writeFile: async function (uri, content) { await req('ryte/fs/write', { path: toPath(uri), data: toBase64(content) }); },
					readDirectory: async function (uri) { return req('ryte/fs/list', { path: toPath(uri) }); },
					stat: async function (uri) { return req('ryte/fs/stat', { path: toPath(uri) }); },
					createDirectory: async function (uri) { await req('ryte/fs/mkdir', { path: toPath(uri) }); },
					delete: async function (uri, options) { await req('ryte/fs/delete', { path: toPath(uri), recursive: !!(options && options.recursive) }); },
					rename: async function (source, target, options) { await req('ryte/fs/rename', { from: toPath(source), to: toPath(target), overwrite: !!(options && options.overwrite) }); },
					copy: async function (source, target, options) { await req('ryte/fs/copy', { from: toPath(source), to: toPath(target), overwrite: !!(options && options.overwrite) }); },
				},
				// RYTE extras: text without the byte juggling.
				readTextFile: async function (uri) { return utf8Decode(await api.workspace.fs.readFile(uri)); },
				writeTextFile: async function (uri, text) { return api.workspace.fs.writeFile(uri, utf8Encode(String(text))); },
				isTrusted: true,
			},

			languages: {
				registerCompletionItemProvider(selector, provider, ...triggerCharacters) {
					return registerProvider('completion', selector, provider, { triggerCharacters });
				},
				registerHoverProvider(selector, provider) { return registerProvider('hover', selector, provider); },
				registerDefinitionProvider(selector, provider) { return registerProvider('definition', selector, provider); },
				registerDocumentFormattingEditProvider(selector, provider) { return registerProvider('formatting', selector, provider); },
				registerInlineCompletionItemProvider(selector, provider) { return registerProvider('inlineCompletion', selector, provider); },
				registerCodeActionsProvider() { return new Disposable(() => {}); },
				registerCodeLensProvider() { return new Disposable(() => {}); },
				registerDocumentSymbolProvider() { return new Disposable(() => {}); },
				registerSignatureHelpProvider() { return new Disposable(() => {}); },
				registerReferenceProvider() { return new Disposable(() => {}); },
				registerRenameProvider() { return new Disposable(() => {}); },
				createDiagnosticCollection(name) {
					const collection = name || id;
					const store = new Map();
					const push = (path) => notify('ryte/diagnostics/set', { extension: id, collection, path, diagnostics: (store.get(path) || []).map((d) => ({
						range: rangeJson(d.range), message: d.message, severity: (d.severity === undefined ? 0 : d.severity) + 1, source: d.source || collection, code: d.code })) });
					const api2 = {
						name: collection,
						set(uri, diagnostics) {
							if (Array.isArray(uri)) {
								for (const [u, d] of uri) {
									api2.set(u, d);
								}
								return;
							}
							const path = toPath(uri);
							store.set(path, diagnostics || []);
							push(path);
						},
						delete(uri) { const path = toPath(uri); store.delete(path); push(path); },
						clear() { for (const path of Array.from(store.keys())) { api2.delete(path); } },
						get(uri) { return store.get(toPath(uri)) || []; },
						has(uri) { return store.has(toPath(uri)); },
						forEach(fn) { store.forEach((d, p) => fn(Uri.file(p), d, api2)); },
						dispose() { api2.clear(); },
					};
					own(new Disposable(() => api2.clear()));
					return api2;
				},
				getLanguages() { return req('ryte/languages/list', {}); },
				setTextDocumentLanguage(document, languageId) { return req('ryte/document/setLanguage', { path: document.fileName, language: languageId }); },
				match(selector, document) {
					const s = normalizeSelector(selector);
					return s.includes('*') || s.includes(document.languageId) ? 10 : 0;
				},
			},

			env: {
				appName: 'RYTE',
				appRoot: envInfo.appRoot,
				get language() { return envInfo.language; },
				uriScheme: 'ryte',
				machineId: envInfo.machineId,
				sessionId: envInfo.sessionId,
				shell: envInfo.shell,
				clipboard: {
					readText() { return req('ryte/env/clipboardRead', {}); },
					writeText(text) { return req('ryte/env/clipboardWrite', { text: String(text) }); },
				},
				openExternal(uri) { return req('ryte/env/openExternal', { url: typeof uri === 'string' ? uri : uri.toString() }); },
				os: osPolyfill,
			},

			l10n: {
				t(message, ...args) {
					let text = message;
					let named = {};
					if (typeof message === 'object') {
						text = message.message;
						named = message.args || {};
						args = Array.isArray(named) ? named : [];
					} else if (args.length === 1 && typeof args[0] === 'object' && args[0] !== null) {
						named = args[0];
					}
					const translated = ext.bundle[text] !== undefined ? (typeof ext.bundle[text] === 'object' ? ext.bundle[text].message : ext.bundle[text]) : text;
					return translated.replace(/\{([\w]+)\}/g, (m, key) => (/^\d+$/.test(key) ? (args[+key] !== undefined ? String(args[+key]) : m) : (named[key] !== undefined ? String(named[key]) : m)));
				},
				get bundle() { return ext.bundle; },
			},

			theme: {
				getColor(key) { return sync('ryte/theme/color', { key }); },
				get isDark() { return !!sync('ryte/theme/info', {}).dark; },
				onDidChangeTheme: events.theme.event,
			},

			// RYTE extras.
			log: makeLog(id, own, sync),
			net: {
				fetch: async function (url, options) {
					options = options || {};
					const r = await req('ryte/net/fetch', { url: String(url), method: options.method || 'GET', headers: options.headers || {},
						body: options.body === undefined ? '' : typeof options.body === 'string' ? options.body : JSON.stringify(options.body) });
					return {
						ok: r.status >= 200 && r.status < 300, status: r.status, statusText: r.statusText || '', headers: r.headers || {}, url: r.url || url,
						text: async () => r.text,
						json: async () => JSON.parse(r.text),
					};
				},
			},
			process: {
				exec(command, args, options) {
					options = options || {};
					return req('ryte/process/exec', { command, args: args || [], cwd: options.cwd ? toPath(options.cwd) : '', env: options.env || {}, timeout: options.timeout || 0 });
				},
			},

			extensions: {
				getExtension(extensionId) {
					const e = extensions.get(extensionId);
					if (e) {
						return { id: e.id, extensionPath: e.path, extensionUri: Uri.file(e.path), isActive: e.active, packageJSON: e.manifest, exports: e.exports,
							activate: () => Promise.resolve(e.exports) };
					}
					const info = sync('ryte/extensions/info', { id: extensionId });
					return info ? { id: info.id, extensionPath: info.path, extensionUri: Uri.file(info.path), isActive: false, packageJSON: info.manifest, exports: undefined,
						activate: () => req('ryte/extensions/activate', { id: info.id }) } : undefined;
				},
				get all() { return sync('ryte/extensions/all', {}).map((info) => api.extensions.getExtension(info.id)); },
				onDidChange: new EventEmitter().event,
			},

			debug: {
				startDebugging() { return req('ryte/command/execute', { command: 'Start Debugging / Continue', args: [] }); },
				registerDebugConfigurationProvider() { return new Disposable(() => {}); },
				get activeDebugSession() { return undefined; },
				onDidStartDebugSession: new EventEmitter().event,
				onDidTerminateDebugSession: new EventEmitter().event,
			},
			tasks: {
				registerTaskProvider() { return new Disposable(() => {}); },
				executeTask(task) { return req('ryte/command/execute', { command: 'Run Task…', args: [] }); },
			},
			scm: {
				createSourceControl() { throw new Error('ryte.scm.createSourceControl is not available yet'); },
			},
		};
		api.window.createQuickPick = function () {
			const accept = new EventEmitter();
			const hide = new EventEmitter();
			const qp = {
				items: [], placeholder: '', title: '', canSelectMany: false, value: '', selectedItems: [], activeItems: [], busy: false, enabled: true,
				onDidAccept: accept.event, onDidHide: hide.event, onDidChangeValue: new EventEmitter().event, onDidChangeSelection: new EventEmitter().event,
				onDidChangeActive: new EventEmitter().event, onDidTriggerButton: new EventEmitter().event, buttons: [],
				show: async function () {
					const chosen = await api.window.showQuickPick(qp.items, { placeHolder: qp.placeholder || qp.title, canPickMany: qp.canSelectMany });
					if (chosen === undefined) {
						hide.fire();
						return;
					}
					qp.selectedItems = qp.activeItems = Array.isArray(chosen) ? chosen : [chosen];
					accept.fire();
				},
				hide() { hide.fire(); },
				dispose() {},
			};
			return qp;
		};
		api.window.createInputBox = function () {
			const accept = new EventEmitter();
			const hide = new EventEmitter();
			const box = {
				value: '', prompt: '', placeholder: '', password: false, title: '', onDidAccept: accept.event, onDidHide: hide.event,
				onDidChangeValue: new EventEmitter().event, onDidTriggerButton: new EventEmitter().event, buttons: [], validationMessage: '',
				show: async function () {
					const v = await api.window.showInputBox({ prompt: box.prompt || box.title, value: box.value, placeHolder: box.placeholder, password: box.password });
					if (v === undefined) {
						hide.fire();
						return;
					}
					box.value = v;
					accept.fire();
				},
				hide() { hide.fire(); },
				dispose() {},
			};
			return box;
		};
		api.window.createTextEditorDecorationType = function (options) {
			const key = id + '#deco' + (nextDecorationId++);
			const pick = (o) => (o === undefined ? '' : typeof o === 'string' ? o : (o.id ? '' : String(o)));
			const style = {
				backgroundColor: pick(options.backgroundColor), color: pick(options.color), border: options.border || '', borderColor: pick(options.borderColor),
				fontWeight: options.fontWeight || '', fontStyle: options.fontStyle || '', textDecoration: options.textDecoration || '',
				isWholeLine: !!options.isWholeLine, after: options.after ? options.after.contentText || '' : '', afterColor: options.after ? pick(options.after.color) : '',
				gutterIconPath: options.gutterIconPath ? toPath(options.gutterIconPath) : '', overviewRulerColor: pick(options.overviewRulerColor),
			};
			return { key, style, dispose() { notify('ryte/editor/disposeDecoration', { extension: id, type: key }); } };
		};

		function showMessage(type, message, items) {
			let options = {};
			if (items.length && typeof items[0] === 'object' && items[0] !== null && items[0].title === undefined) {
				options = items.shift();
			}
			const titles = items.map((x) => (typeof x === 'string' ? x : x.title));
			return req('ryte/window/showMessage', { type, message: String(message), items: titles, modal: !!options.modal, detail: options.detail || '' })
				.then((index) => (index === null || index === undefined || index < 0 ? undefined : items[index]));
		}

		function registerTree(viewId, provider) {
			const tree = { provider, extension: id, handles: new Map(), nextHandle: 1 };
			treeViews.set(viewId, tree);
			notify('ryte/tree/register', { extension: id, viewId });
			let changeSub;
			if (provider.onDidChangeTreeData) {
				changeSub = provider.onDidChangeTreeData((element) => {
					let handle = '';
					if (element) {
						for (const [h, e] of tree.handles) {
							if (e === element) {
								handle = h;
							}
						}
					}
					notify('ryte/tree/refresh', { extension: id, viewId, handle });
				});
			}
			return own(new Disposable(() => {
				if (changeSub) {
					changeSub.dispose();
				}
				treeViews.delete(viewId);
				notify('ryte/tree/unregister', { extension: id, viewId });
			}));
		}

		function createWebview(viewType, title, options) {
			const panelId = id + '#webview' + (nextPanelId++);
			const receive = new EventEmitter();
			const disposed = new EventEmitter();
			const viewState = new EventEmitter();
			let html = '';
			let currentTitle = title;
			const panel = {
				viewType,
				get title() { return currentTitle; },
				set title(v) { currentTitle = v; notify('ryte/webview/update', { extension: id, panelId, title: v }); },
				iconPath: undefined,
				get visible() { return true; },
				get active() { return true; },
				viewColumn: ViewColumn.One,
				options,
				webview: {
					get html() { return html; },
					set html(v) { html = String(v); notify('ryte/webview/update', { extension: id, panelId, html }); },
					options,
					cspSource: 'ryte-webview:',
					asWebviewUri(uri) { return Uri.file(toPath(uri)).with({ scheme: 'file' }); },
					postMessage(message) { return req('ryte/webview/postMessage', { panelId, message: serializable(message) }); },
					onDidReceiveMessage: receive.event,
				},
				onDidDispose: disposed.event,
				onDidChangeViewState: viewState.event,
				reveal() { notify('ryte/webview/update', { extension: id, panelId, reveal: true }); },
				dispose() { notify('ryte/webview/dispose', { extension: id, panelId }); finish(); },
			};
			function finish() {
				if (webviews.delete(panelId)) {
					disposed.fire();
				}
			}
			panel._receive = receive;
			panel._finish = finish;
			webviews.set(panelId, panel);
			notify('ryte/webview/create', { extension: id, panelId, viewType, title, enableScripts: !!options.enableScripts, extensionPath: ext.path });
			own(new Disposable(() => panel.dispose()));
			return panel;
		}


		// RYTE's Studio editors (documents, sheets, slides, 3D, CAD, sound, video, pictures, game
		// scenes, UI designs): their content as JSON and changes as operations. See
		// docs/EXTENSION-STUDIO-API.md for each editor's state and operations.
		api.studio = {
			info: () => req('ryte/studio/info', {}),
			state: (query) => req('ryte/studio/state', { query: query || {} }),
			apply: (operations) => req('ryte/studio/apply', { operations: Array.isArray(operations) ? operations : [operations] }),
			switchTo: (studio) => req('ryte/studio/switch', { studio: String(studio) }),
			open: (path) => req('ryte/studio/open', { path: toPath(path) }),
			create: (kind, path) => req('ryte/studio/create', { kind: String(kind), path: toPath(path) }),
			// A spreadsheet function: =NAME(args) calls fn(...values); it may be async. Cells show
			// #BUSY! until the first answer arrives, then recalculate.
			registerSheetFunction(name, fn) {
				const key = String(name).toUpperCase();
				studioSheetFunctions.set(key, fn);
				// Built-in names (SUM…) and another extension's functions are refused; the reason goes to the log.
				req('ryte/studio/sheetFunction/register', { name: key }).catch((e) => log(id, 'error', ['registerSheetFunction(' + key + '): ' + (e && e.message || e)]));
				return own(new Disposable(() => {
					studioSheetFunctions.delete(key);
					notify('ryte/studio/sheetFunction/unregister', { extension: id, name: key });
				}));
			},
			// A processor shows up as a command ("Extension: title") in the editors of `kind`
			// ('document', 'sheet', 'slides', 'model3d', 'drawing', 'audio', 'video', 'image',
			// 'vector', 'scene', 'ui' or '*'). fn(state) returns operations to apply (or nothing).
			registerProcessor(kind, processorId, title, fn) {
				const key = id + ':' + processorId;
				studioProcessors.set(key, { fn });
				notify('ryte/studio/processor/register', { extension: id, id: key, kind: String(kind), title: String(title) });
				return own(new Disposable(() => {
					studioProcessors.delete(key);
					notify('ryte/studio/processor/unregister', { extension: id, id: key });
				}));
			},
			onDidChange(listener) {
				studioListeners.add(listener);
				return own(new Disposable(() => studioListeners.delete(listener)));
			},
			// Extra Qt style sheet rules over the whole RYTE window (removed when the extension stops).
			setStyleSheet: (css) => req('ryte/studio/styleSheet', { css: String(css || '') }),
			setWindowTitle: (title) => req('ryte/studio/windowTitle', { title: String(title || '') }),
		};
		api.workspace.registerTextDocumentContentProvider = () => new Disposable(() => {});
		api.workspace.registerFileSystemProvider = () => new Disposable(() => {});
		return api;
	}

	function normalizeSelector(selector) {
		const list = Array.isArray(selector) ? selector : [selector];
		return list.map((s) => (typeof s === 'string' ? s : (s && (s.language || (s.pattern ? '*' : '*'))) || '*'));
	}

	// Values that can travel as JSON (Uris become paths, Positions stay objects).
	function serializable(value) {
		if (value instanceof Uri) {
			return value.fsPath;
		}
		if (value === undefined || value === null || typeof value !== 'object') {
			return value;
		}
		try {
			return JSON.parse(JSON.stringify(value));
		} catch (e) {
			return null;
		}
	}

	// --------------------------------------------------------- modules
	function loadModule(ext, file, parentDir) {
		const resolved = resolveModule(ext, file, parentDir);
		if (resolved.builtin !== undefined) {
			return resolved.builtin;
		}
		const path = resolved.path;
		if (ext.modules.has(path)) {
			return ext.modules.get(path).exports;
		}
		if (path.endsWith('.json')) {
			const value = JSON.parse(host.readFile(path));
			ext.modules.set(path, { exports: value });
			return value;
		}
		const module = { exports: {}, id: path, filename: path, loaded: false };
		ext.modules.set(path, module);
		const fn = host.compileCommonJs(path);
		if (fn instanceof Error || typeof fn !== 'function') {
			ext.modules.delete(path);
			throw fn instanceof Error ? fn : new Error('Could not load ' + path);
		}
		const dir = pathPolyfill.dirname(path);
		const require = (name) => loadModule(ext, name, dir);
		require.resolve = (name) => resolveModule(ext, name, dir).path;
		fn.call(module.exports, module.exports, require, module, path, dir, ext.console);
		module.loaded = true;
		return module.exports;
	}

	function resolveModule(ext, name, parentDir) {
		if (name === 'ryte' || name === 'vscode') {
			return { builtin: ext.api };
		}
		if (name === 'path' || name === 'node:path') {
			return { builtin: pathPolyfill };
		}
		if (name === 'os' || name === 'node:os') {
			return { builtin: osPolyfill };
		}
		if (name === 'events' || name === 'node:events') {
			return { builtin: eventsPolyfill };
		}
		const candidates = (base) => [base, base + '.js', base + '.json', pathPolyfill.join(base, 'index.js')];
		if (name.startsWith('./') || name.startsWith('../') || pathPolyfill.isAbsolute(name)) {
			const base = pathPolyfill.isAbsolute(name) ? name : pathPolyfill.join(parentDir, name);
			for (const c of candidates(base)) {
				if (host.exists(c)) {
					return { path: c };
				}
			}
			throw new Error("Cannot find module '" + name + "' from " + parentDir);
		}
		// node_modules inside the extension.
		let dir = parentDir;
		for (let i = 0; i < 40; i++) {
			const pkgDir = pathPolyfill.join(dir, 'node_modules', name);
			if (host.isDir(pkgDir)) {
				const pkg = pathPolyfill.join(pkgDir, 'package.json');
				let main = 'index.js';
				if (host.exists(pkg)) {
					try {
						main = JSON.parse(host.readFile(pkg)).main || main;
					} catch (e) {}
				}
				for (const c of candidates(pathPolyfill.join(pkgDir, main))) {
					if (host.exists(c)) {
						return { path: c };
					}
				}
			} else {
				for (const c of candidates(pathPolyfill.join(dir, 'node_modules', name))) {
					if (host.exists(c)) {
						return { path: c };
					}
				}
			}
			const up = pathPolyfill.dirname(dir);
			if (up === dir || pathPolyfill.relative(ext.path, up).startsWith('..')) {
				break;
			}
			dir = up;
		}
		throw new Error("Cannot find module '" + name + "' (Node.js built-in modules other than path, os and events are not available; use the ryte API)");
	}

	// --------------------------------------------------------- handlers
	handlers.activate = async function (params) {
		const info = params.extension;
		if (extensions.has(info.id) && extensions.get(info.id).active) {
			return { ok: true };
		}
		const ext = { id: info.id, path: info.path, manifest: info.manifest, disposables: [], modules: new Map(), active: false, exports: undefined, bundle: info.bundle || {} };
		ext.console = {
			log: (...a) => log(ext.id, 'info', a), info: (...a) => log(ext.id, 'info', a), debug: (...a) => log(ext.id, 'debug', a),
			warn: (...a) => log(ext.id, 'warning', a), error: (...a) => log(ext.id, 'error', a), trace: (...a) => log(ext.id, 'debug', a),
			assert: (c, ...a) => { if (!c) { log(ext.id, 'error', ['Assertion failed'].concat(a)); } },
			time() {}, timeEnd() {}, group() {}, groupEnd() {}, table: (...a) => log(ext.id, 'info', a), dir: (...a) => log(ext.id, 'info', a),
		};
		ext.api = makeApi(ext);
		extensions.set(info.id, ext);
		const state = (scope) => {
			let values = callSync('ryte/state/load', { extension: info.id, scope }) || {};
			return {
				get(key, defaultValue) { return values[key] === undefined ? defaultValue : values[key]; },
				update(key, value) {
					if (value === undefined) {
						delete values[key];
					} else {
						values[key] = serializable(value);
					}
					return request('ryte/state/save', { extension: info.id, scope, values });
				},
				keys() { return Object.keys(values); },
				setKeysForSync() {},
			};
		};
		const secretsChanged = new EventEmitter();
		const context = {
			subscriptions: ext.disposables,
			extensionPath: info.path,
			extensionUri: Uri.file(info.path),
			extension: { id: info.id, extensionPath: info.path, extensionUri: Uri.file(info.path), packageJSON: info.manifest, isActive: true },
			extensionMode: info.development ? ExtensionMode.Development : ExtensionMode.Production,
			storagePath: info.storagePath,
			globalStoragePath: info.globalStoragePath,
			logPath: info.globalStoragePath,
			storageUri: info.storagePath ? Uri.file(info.storagePath) : undefined,
			globalStorageUri: Uri.file(info.globalStoragePath),
			logUri: Uri.file(info.globalStoragePath),
			globalState: state('global'),
			workspaceState: state('workspace'),
			secrets: {
				get(key) { return request('ryte/secrets/get', { extension: info.id, key }); },
				store(key, value) { return request('ryte/secrets/store', { extension: info.id, key, value: String(value) }).then(() => secretsChanged.fire({ key })); },
				delete(key) { return request('ryte/secrets/delete', { extension: info.id, key }).then(() => secretsChanged.fire({ key })); },
				onDidChange: secretsChanged.event,
			},
			environmentVariableCollection: { replace() {}, append() {}, prepend() {}, get() {}, forEach() {}, delete() {}, clear() {} },
			asAbsolutePath: (rel) => pathPolyfill.join(info.path, rel),
		};
		ext.context = context;
		if (!info.main) {
			ext.active = true;
			return { ok: true };
		}
		const exports = loadModule(ext, pathPolyfill.isAbsolute(info.main) ? info.main : './' + info.main.replace(/^\.\//, ''), info.path);
		ext.module = exports;
		if (typeof exports.activate === 'function') {
			ext.exports = await exports.activate(context);
		}
		ext.active = true;
		return { ok: true };
	};

	handlers.deactivate = async function (params) {
		const ext = extensions.get(params.id);
		if (!ext) {
			return { ok: true };
		}
		try {
			if (ext.module && typeof ext.module.deactivate === 'function') {
				await ext.module.deactivate();
			}
		} finally {
			for (const d of ext.disposables.splice(0)) {
				try {
					d.dispose();
				} catch (e) {
					logError(ext.id, e);
				}
			}
			for (const [k, c] of commands) {
				if (c.extension === ext.id) {
					commands.delete(k);
				}
			}
			for (const [k, p] of providers) {
				if (p.extension === ext.id) {
					providers.delete(k);
				}
			}
			for (const [k, t] of treeViews) {
				if (t.extension === ext.id) {
					treeViews.delete(k);
				}
			}
			extensions.delete(ext.id);
		}
		return { ok: true };
	};

	handlers.executeCommand = async function (params) {
		const c = commands.get(params.command);
		if (!c) {
			throw new Error('command ' + params.command + ' is not registered');
		}
		const result = await c.fn.apply(c.thisArg, params.args || []);
		return serializable(result);
	};

	function documentArg(params) {
		return documentFor(params.path, params);
	}
	const token = new CancellationTokenSource().token;

	handlers.provide = async function (params) {
		const p = providers.get(params.id);
		if (!p) {
			return null;
		}
		const document = documentArg(params);
		const position = toPos(params.position);
		const provider = p.provider;
		switch (p.kind) {
		case 'completion': {
			let result = await provider.provideCompletionItems(document, position, token, { triggerKind: params.triggerCharacter ? 1 : 0, triggerCharacter: params.triggerCharacter || undefined });
			if (!result) {
				return { items: [], incomplete: false };
			}
			const incomplete = !!result.isIncomplete;
			const items = Array.isArray(result) ? result : result.items || [];
			return {
				incomplete,
				items: items.map((item) => {
					const label = typeof item.label === 'string' ? item.label : item.label.label;
					const insert = item.insertText === undefined ? label : item.insertText;
					return {
						label, kind: (item.kind === undefined ? CompletionItemKind.Text : item.kind) + 1, detail: item.detail || (typeof item.label === 'object' ? item.label.description || '' : ''),
						documentation: markupText(item.documentation), insertText: typeof insert === 'string' ? insert : insert.value, isSnippet: typeof insert === 'object',
						filterText: item.filterText || '', sortText: item.sortText || '', preselect: !!item.preselect, commitCharacters: item.commitCharacters || [],
						range: item.range ? rangeJson(item.range.inserting || item.range) : undefined,
					};
				}),
			};
		}
		case 'hover': {
			const hover = await provider.provideHover(document, position, token);
			return hover ? { contents: markupText(hover.contents) } : null;
		}
		case 'definition': {
			let result = await provider.provideDefinition(document, position, token);
			if (!result) {
				return [];
			}
			result = Array.isArray(result) ? result : [result];
			return result.map((l) => {
				const uri = l.targetUri || l.uri;
				const range = l.targetSelectionRange || l.targetRange || l.range;
				return { path: toPath(uri), line: range ? range.start.line : 0, character: range ? range.start.character : 0 };
			});
		}
		case 'formatting': {
			const edits = await provider.provideDocumentFormattingEdits(document, { tabSize: params.tabSize || 4, insertSpaces: params.insertSpaces !== false }, token);
			return (edits || []).map((e) => ({ range: rangeJson(e.range), newText: e.newText }));
		}
		case 'inlineCompletion': {
			let result = await provider.provideInlineCompletionItems(document, position, { triggerKind: params.explicit ? 0 : 1 }, token);
			if (!result) {
				return [];
			}
			const items = Array.isArray(result) ? result : result.items || [];
			return items.map((i) => ({ text: typeof i.insertText === 'string' ? i.insertText : (i.insertText && i.insertText.value) || '',
				range: i.range ? rangeJson(i.range) : undefined }));
		}
		}
		return null;
	};

	handlers['tree/getChildren'] = async function (params) {
		const tree = treeViews.get(params.viewId);
		if (!tree) {
			return [];
		}
		const parent = params.handle ? tree.handles.get(params.handle) : undefined;
		const children = (await tree.provider.getChildren(parent)) || [];
		const out = [];
		for (const element of children) {
			const item = await tree.provider.getTreeItem(element);
			const handle = String(tree.nextHandle++);
			tree.handles.set(handle, element);
			const label = typeof item.label === 'object' && item.label !== null ? item.label.label : item.label;
			out.push({
				handle,
				label: label || (item.resourceUri ? item.resourceUri.path.split('/').pop() : ''),
				description: typeof item.description === 'string' ? item.description : '',
				tooltip: markupText(item.tooltip),
				icon: iconName(item.iconPath) || (item.resourceUri ? (item.collapsibleState ? 'folder' : 'file') : ''),
				collapsible: item.collapsibleState || 0,
				command: item.command ? { command: item.command.command, args: (item.command.arguments || []).map(serializable) } : null,
				contextValue: item.contextValue || '',
				path: item.resourceUri ? item.resourceUri.fsPath : '',
			});
		}
		return out;
	};

	handlers['tree/execute'] = async function (params) {
		// A tree item's command; arguments that were tree elements come back as their element.
		const tree = treeViews.get(params.viewId);
		const element = tree ? tree.handles.get(params.handle) : undefined;
		const c = commands.get(params.command);
		const args = (params.args && params.args.length) ? params.args : (element !== undefined ? [element] : []);
		if (c) {
			return serializable(await c.fn.apply(c.thisArg, args));
		}
		return request('ryte/command/execute', { command: params.command, args: args.map(serializable) });
	};


	handlers['studio/sheetFunction/call'] = async function (params) {
		const fn = studioSheetFunctions.get(params.name);
		if (!fn) {
			return { error: '#NAME?' };
		}
		const result = await fn.apply(null, params.args || []);
		return { value: result === undefined ? null : result };
	};
	handlers['studio/processor/run'] = async function (params) {
		const p = studioProcessors.get(params.id);
		if (!p) {
			return null;
		}
		const ops = await p.fn(params.state);
		return ops === undefined ? null : ops;
	};
	handlers['studio/changed'] = function (params) {
		for (const l of studioListeners) {
			try { l(params); } catch (e) { log('', 'error', [String(e && e.stack || e)]); }
		}
		return true;
	};

	handlers['webview/message'] = function (params) {
		const panel = webviews.get(params.panelId);
		if (panel) {
			panel._receive.fire(params.message);
		}
		return true;
	};
	handlers['webview/disposed'] = function (params) {
		const panel = webviews.get(params.panelId);
		if (panel) {
			panel._finish();
		}
		return true;
	};

	handlers.event = function (params) {
		const data = params.data || {};
		switch (params.name) {
		case 'configuration': {
			const keys = data.keys || [];
			events.configuration.fire({ affectsConfiguration: (section) => keys.some((k) => k === section || k.startsWith(section + '.') || section.startsWith(k + '.')) });
			break;
		}
		case 'activeEditor':
			if (data.path) {
				documentCache.delete(data.path);
			}
			events.activeEditor.fire(data.path ? editorFor(data) : undefined);
			break;
		case 'selection':
			events.selection.fire({ textEditor: editorFor(data), selections: (data.selections || []).map((s) => new Selection(toPos(s.anchor), toPos(s.active))), kind: 1 });
			break;
		case 'documentOpened':
			events.documentOpened.fire(documentFor(data.path, data));
			break;
		case 'documentChanged':
			events.documentChanged.fire({ document: documentFor(data.path, data), contentChanges: [], reason: undefined });
			break;
		case 'documentSaved':
			events.documentSaved.fire(documentFor(data.path, data));
			break;
		case 'documentClosed':
			documentCache.delete(data.path);
			events.documentClosed.fire(documentFor(data.path, data));
			break;
		case 'folders':
			events.folders.fire({ added: [], removed: [] });
			break;
		case 'theme':
			events.theme.fire({ kind: data.dark ? ColorThemeKind.Dark : ColorThemeKind.Light });
			break;
		case 'log':
			dispatchLog(data.events || []);
			break;
		}
		return true;
	};

	handlers.ping = function () {
		return 'pong';
	};
	handlers.shutdown = async function () {
		for (const id of Array.from(extensions.keys())) {
			try {
				await handlers.deactivate({ id });
			} catch (e) {}
		}
		setTimeout(() => host.exit(0), 0);
		return true;
	};
	// Evaluates a snippet (extension development: the debug console).
	handlers.evaluate = function (params) {
		// eslint-disable-next-line no-eval
		return serializable((0, eval)(params.code));
	};

	global.console = {
		log: (...a) => log('', 'info', a), info: (...a) => log('', 'info', a), warn: (...a) => log('', 'warning', a),
		error: (...a) => log('', 'error', a), debug: (...a) => log('', 'debug', a),
	};
})(this);
