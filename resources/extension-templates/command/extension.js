// ${displayName}: the entry point. RYTE calls activate() when one of the
// activationEvents in ryte-extension.json happens (here: right after startup).
// Save this file and RYTE reloads the extension at once.
const ryte = require('ryte');

/** @param {ryte.ExtensionContext} context */
async function activate(context) {
	const config = () => ryte.workspace.getConfiguration('${name}');

	// A command (also in the Command Palette, Ctrl+Shift+P, and on Ctrl+Alt+H).
	context.subscriptions.push(ryte.commands.registerCommand('${name}.helloWorld', async (path) => {
		const who = await ryte.window.showInputBox({ prompt: ryte.l10n.t('What is your name?'), value: 'RYTE' });
		if (who === undefined) {
			return;
		}
		const where = typeof path === 'string' ? ` (${ryte.workspace.asRelativePath(path)})` : '';
		const choice = await ryte.window.showInformationMessage(`${config().get('greeting', 'Hello')}, ${who}!${where}`, ryte.l10n.t('Again'));
		if (choice === ryte.l10n.t('Again')) {
			ryte.commands.executeCommand('${name}.helloWorld');
		}
	}));

	// Editing the active document.
	context.subscriptions.push(ryte.commands.registerTextEditorCommand('${name}.insertDate', (editor, edit) => {
		const now = new Date();
		const text = config().get('dateFormat') === 'local' ? now.toLocaleDateString() : now.toISOString().slice(0, 10);
		for (const selection of editor.selections) {
			edit.replace(selection, text);
		}
	}));

	context.subscriptions.push(ryte.commands.registerCommand('${name}.countWords', () => {
		const editor = ryte.window.activeTextEditor;
		if (!editor) {
			return;
		}
		const words = countWords(editor.document.getText(editor.selection));
		ryte.window.showInformationMessage(ryte.l10n.t('{0} words selected', words));
	}));

	// A status bar item that follows the active editor.
	const status = ryte.window.createStatusBarItem(ryte.StatusBarAlignment.Right, 100);
	status.command = '${name}.countWords';
	context.subscriptions.push(status);
	const update = () => {
		const editor = ryte.window.activeTextEditor;
		if (!editor || !config().get('showWordCount', true)) {
			status.hide();
			return;
		}
		status.text = `$(file-code) ${countWords(editor.document.getText())}`;
		status.tooltip = ryte.l10n.t('Words in this file');
		status.show();
	};
	context.subscriptions.push(
		ryte.window.onDidChangeActiveTextEditor(update),
		ryte.workspace.onDidChangeTextDocument(update),
		ryte.workspace.onDidChangeConfiguration((e) => {
			if (e.affectsConfiguration('${name}')) {
				update();
			}
		}),
	);
	update();

	// Remembered between sessions.
	const runs = context.globalState.get('runs', 0) + 1;
	await context.globalState.update('runs', runs);
	console.log(`${displayName} activated (${runs} times so far)`);
}

function countWords(text) {
	const words = text.match(/[\p{L}\p{N}_]+/gu);
	return words ? words.length : 0;
}

function deactivate() {
	// Everything in context.subscriptions is cleaned up for you.
}

module.exports = { activate, deactivate };
