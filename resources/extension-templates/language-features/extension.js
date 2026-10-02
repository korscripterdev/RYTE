// ${displayName}: language features for .env files, all in JavaScript.
const ryte = require('ryte');

const KNOWN = {
	NODE_ENV: 'Which environment the app runs in: development, production or test.',
	PORT: 'The TCP port the server listens on.',
	DATABASE_URL: 'Connection string of the database, e.g. postgres://user:pass@host:5432/db',
	API_KEY: 'A secret key for an external API. Never commit real keys.',
	LOG_LEVEL: 'How much to log: error, warn, info, debug.',
	DEBUG: 'Turns on debug output (true / false).',
};

/** Parses KEY=value lines. */
function parse(document) {
	const entries = [];
	for (let i = 0; i < document.lineCount; i++) {
		const text = document.lineAt(i).text;
		const m = /^\s*(export\s+)?([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(.*)$/.exec(text);
		if (m) {
			const start = text.indexOf(m[2]);
			entries.push({ line: i, key: m[2], value: m[3], range: new ryte.Range(i, start, i, start + m[2].length) });
		}
	}
	return entries;
}

/** @param {ryte.ExtensionContext} context */
function activate(context) {
	const selector = { language: 'dotenv' };

	// Completions: known variable names at the start of a line.
	context.subscriptions.push(ryte.languages.registerCompletionItemProvider(selector, {
		provideCompletionItems(document, position) {
			const before = document.lineAt(position.line).text.slice(0, position.character);
			if (before.includes('=')) {
				// After "NODE_ENV=": its values.
				if (/^\s*NODE_ENV\s*=/.test(before)) {
					return ['development', 'production', 'test'].map((v) => new ryte.CompletionItem(v, ryte.CompletionItemKind.EnumMember));
				}
				return [];
			}
			return Object.entries(KNOWN).map(([key, doc]) => {
				const item = new ryte.CompletionItem(key, ryte.CompletionItemKind.Variable);
				item.detail = 'environment variable';
				item.documentation = new ryte.MarkdownString(doc);
				item.insertText = new ryte.SnippetString(`${key}=\${1}`);
				return item;
			});
		},
	}, '='));

	// Hovers: what a known variable means, and where it is defined again.
	context.subscriptions.push(ryte.languages.registerHoverProvider(selector, {
		provideHover(document, position) {
			const entry = parse(document).find((e) => e.range.contains(position));
			if (!entry) {
				return undefined;
			}
			const md = new ryte.MarkdownString().appendCodeblock(`${entry.key}=${entry.value}`, 'properties');
			if (KNOWN[entry.key]) {
				md.appendMarkdown(KNOWN[entry.key]);
			}
			return new ryte.Hover(md, entry.range);
		},
	}));

	// Go to definition: the first line that sets the variable.
	context.subscriptions.push(ryte.languages.registerDefinitionProvider(selector, {
		provideDefinition(document, position) {
			const word = document.getText(document.getWordRangeAtPosition(position));
			const entry = parse(document).find((e) => e.key === word);
			return entry ? new ryte.Location(document.uri, entry.range) : undefined;
		},
	}));

	// Formatting (Shift+Alt+F): KEY=value without spaces around "=".
	context.subscriptions.push(ryte.languages.registerDocumentFormattingEditProvider(selector, {
		provideDocumentFormattingEdits(document) {
			return parse(document)
				.map((e) => ({ e, line: document.lineAt(e.line) }))
				.filter(({ e, line }) => line.text !== `${e.key}=${e.value.trim()}`)
				.map(({ e, line }) => ryte.TextEdit.replace(line.range, `${e.key}=${e.value.trim()}`));
		},
	}));

	// Diagnostics: duplicates and lower-case names, updated while typing.
	const diagnostics = ryte.languages.createDiagnosticCollection('${name}');
	context.subscriptions.push(diagnostics);
	const lint = (document) => {
		if (document.languageId !== 'dotenv') {
			return;
		}
		const seen = new Map();
		const problems = [];
		const warnLower = ryte.workspace.getConfiguration('${name}').get('warnOnLowercase', true);
		for (const e of parse(document)) {
			if (seen.has(e.key)) {
				problems.push(new ryte.Diagnostic(e.range, `${e.key} is already set on line ${seen.get(e.key) + 1}.`, ryte.DiagnosticSeverity.Warning));
			}
			seen.set(e.key, e.line);
			if (warnLower && e.key !== e.key.toUpperCase()) {
				problems.push(new ryte.Diagnostic(e.range, 'Environment variables are usually UPPER_CASE.', ryte.DiagnosticSeverity.Information));
			}
		}
		diagnostics.set(document.uri, problems);
	};
	context.subscriptions.push(
		ryte.workspace.onDidOpenTextDocument(lint),
		ryte.workspace.onDidChangeTextDocument((e) => lint(e.document)),
		ryte.workspace.onDidCloseTextDocument((d) => diagnostics.delete(d.uri)),
	);
	ryte.workspace.textDocuments.forEach(lint);

	// Decorations: secrets are shown dimmed with a note after them.
	const secret = ryte.window.createTextEditorDecorationType({ color: '#88888888', fontStyle: 'italic', after: { contentText: '  ← secret' } });
	const decorate = (editor) => {
		if (!editor || editor.document.languageId !== 'dotenv') {
			return;
		}
		const ranges = parse(editor.document)
			.filter((e) => /KEY|SECRET|TOKEN|PASSWORD/.test(e.key) && e.value)
			.map((e) => ({ range: new ryte.Range(e.line, editor.document.lineAt(e.line).text.indexOf('=') + 1, e.line, editor.document.lineAt(e.line).text.length),
				hoverMessage: 'Looks like a secret: keep it out of version control.' }));
		editor.setDecorations(secret, ranges);
	};
	context.subscriptions.push(
		ryte.window.onDidChangeActiveTextEditor(decorate),
		ryte.workspace.onDidChangeTextDocument(() => decorate(ryte.window.activeTextEditor)),
	);
	decorate(ryte.window.activeTextEditor);

	// Inline suggestion (gray text, Tab to accept) after "PORT=".
	context.subscriptions.push(ryte.languages.registerInlineCompletionItemProvider(selector, {
		provideInlineCompletionItems(document, position) {
			const before = document.lineAt(position.line).text.slice(0, position.character);
			return /^\s*PORT=$/.test(before) ? [new ryte.InlineCompletionItem('3000')] : [];
		},
	}));
}

module.exports = { activate };
