// ${displayName}: an HTML page in an editor tab (a webview panel).
const ryte = require('ryte');

/** @type {ryte.WebviewPanel | undefined} */
let panel;

/** @param {ryte.ExtensionContext} context */
function activate(context) {
	context.subscriptions.push(ryte.commands.registerCommand('${name}.open', async () => {
		if (panel) {
			panel.reveal();
			return;
		}
		panel = ryte.window.createWebviewPanel('${name}', '${displayName}', ryte.ViewColumn.One, { enableScripts: true });
		// Relative links in the HTML (media/style.css, media/main.js) load from the extension folder.
		panel.webview.html = await ryte.workspace.readTextFile(ryte.Uri.joinPath(context.extensionUri, 'media', 'index.html'));

		// Messages from the page.
		panel.webview.onDidReceiveMessage(async (message) => {
			switch (message.type) {
			case 'ready':
			case 'refresh':
				panel.webview.postMessage({ type: 'files', files: await listFiles() });
				break;
			case 'open':
				ryte.window.showTextDocument(ryte.Uri.file(message.path));
				break;
			case 'hello':
				ryte.window.showInformationMessage(`The page says: ${message.text}`);
				break;
			}
		}, undefined, context.subscriptions);

		panel.onDidDispose(() => {
			panel = undefined;
		}, undefined, context.subscriptions);
	}));
}

async function listFiles() {
	const files = await ryte.workspace.findFiles('**/*.{js,ts,py,md,json}', '**/node_modules/**', 200);
	return files.map((uri) => ({ path: uri.fsPath, name: ryte.workspace.asRelativePath(uri) }));
}

module.exports = { activate };
