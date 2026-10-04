// ${displayName}: tree views in the side bar and in the Explorer.
const ryte = require('ryte');
const path = require('path');

/** Bookmarked files, kept in the workspace state. */
class BookmarkProvider {
	constructor(context) {
		this.context = context;
		this.changed = new ryte.EventEmitter();
		this.onDidChangeTreeData = this.changed.event;
	}
	get items() {
		return this.context.workspaceState.get('bookmarks', []);
	}
	async set(items) {
		await this.context.workspaceState.update('bookmarks', items);
		this.changed.fire();
	}
	getChildren() {
		return this.items;
	}
	getTreeItem(file) {
		const item = new ryte.TreeItem(path.basename(file), ryte.TreeItemCollapsibleState.None);
		item.description = ryte.workspace.asRelativePath(path.dirname(file));
		item.tooltip = file;
		item.iconPath = new ryte.ThemeIcon('file-code');
		item.contextValue = 'bookmark';
		item.command = { command: '${name}.open', title: 'Open', arguments: [file] };
		return item;
	}
}

/** TODO / FIXME comments in the workspace, grouped by file. */
class TodoProvider {
	constructor() {
		this.changed = new ryte.EventEmitter();
		this.onDidChangeTreeData = this.changed.event;
	}
	async getChildren(element) {
		if (element) {
			return element.todos;
		}
		const files = await ryte.workspace.findFiles('**/*.{js,ts,py,c,cpp,h,java,go,rs,md}', '**/node_modules/**', 500);
		const result = [];
		for (const uri of files) {
			const text = await ryte.workspace.readTextFile(uri);
			const todos = [];
			text.split('\n').forEach((line, i) => {
				const m = /\b(TODO|FIXME)\b[:\s]*(.*)/.exec(line);
				if (m) {
					todos.push({ file: uri.fsPath, line: i, text: `${m[1]}: ${m[2].trim()}` });
				}
			});
			if (todos.length) {
				result.push({ file: uri.fsPath, todos });
			}
		}
		return result;
	}
	getTreeItem(element) {
		if (element.todos) {
			const item = new ryte.TreeItem(ryte.workspace.asRelativePath(element.file), ryte.TreeItemCollapsibleState.Expanded);
			item.description = `${element.todos.length}`;
			item.iconPath = new ryte.ThemeIcon('file');
			return item;
		}
		const item = new ryte.TreeItem(element.text);
		item.description = `:${element.line + 1}`;
		item.iconPath = new ryte.ThemeIcon(element.text.startsWith('FIXME') ? 'warning' : 'info');
		item.command = { command: '${name}.open', title: 'Open', arguments: [element.file, element.line] };
		return item;
	}
}

/** @param {ryte.ExtensionContext} context */
function activate(context) {
	const bookmarks = new BookmarkProvider(context);
	const todos = new TodoProvider();
	const recent = [];
	const recentChanged = new ryte.EventEmitter();

	const view = ryte.window.createTreeView('${name}.bookmarks', { treeDataProvider: bookmarks });
	context.subscriptions.push(
		view,
		ryte.window.registerTreeDataProvider('${name}.todos', todos),
		ryte.window.registerTreeDataProvider('${name}.recent', {
			onDidChangeTreeData: recentChanged.event,
			getChildren: () => recent,
			getTreeItem: (file) => {
				const item = new ryte.TreeItem(path.basename(file));
				item.description = ryte.workspace.asRelativePath(path.dirname(file));
				item.command = { command: '${name}.open', title: 'Open', arguments: [file] };
				return item;
			},
		}),
		ryte.window.onDidChangeActiveTextEditor((editor) => {
			if (!editor || editor.document.isUntitled) {
				return;
			}
			const file = editor.document.fileName;
			const i = recent.indexOf(file);
			if (i >= 0) {
				recent.splice(i, 1);
			}
			recent.unshift(file);
			recent.length = Math.min(recent.length, 15);
			recentChanged.fire();
		}),
		ryte.workspace.onDidSaveTextDocument(() => todos.changed.fire()),

		ryte.commands.registerCommand('${name}.add', async (file) => {
			file = typeof file === 'string' ? file : ryte.window.activeTextEditor?.document.fileName;
			if (file && !bookmarks.items.includes(file)) {
				await bookmarks.set([...bookmarks.items, file]);
			}
		}),
		ryte.commands.registerCommand('${name}.remove', (file) => bookmarks.set(bookmarks.items.filter((f) => f !== file))),
		ryte.commands.registerCommand('${name}.clear', () => bookmarks.set([])),
		ryte.commands.registerCommand('${name}.open', async (file, line = 0) => {
			await ryte.window.showTextDocument(ryte.Uri.file(file), { selection: new ryte.Range(line, 0, line, 0) });
		}),
	);
}

module.exports = { activate };
