// Type declarations for the RYTE extension API.
// `require('ryte')` and `require('vscode')` return the same object: the API
// follows VS Code's names, so most VS Code extension code runs unchanged.
// Extensions run in RYTE's extension host (QuickJS, modern JavaScript) — not
// Node.js: use ryte.workspace.fs, ryte.net.fetch and ryte.process.exec instead
// of 'fs', 'http' and 'child_process' ('path', 'os' and 'events' are available).

declare module 'ryte' {
	export const version: string;

	// ------------------------------------------------------------ basics
	export class Disposable {
		constructor(callOnDispose: () => void);
		static from(...disposables: { dispose(): any }[]): Disposable;
		dispose(): void;
	}

	export type Event<T> = (listener: (e: T) => any, thisArgs?: any, disposables?: Disposable[]) => Disposable;

	export class EventEmitter<T> {
		event: Event<T>;
		fire(data: T): void;
		dispose(): void;
	}

	export class Position {
		readonly line: number;
		readonly character: number;
		constructor(line: number, character: number);
		isBefore(other: Position): boolean;
		isAfter(other: Position): boolean;
		isEqual(other: Position): boolean;
		compareTo(other: Position): number;
		translate(lineDelta?: number, characterDelta?: number): Position;
		with(line?: number, character?: number): Position;
	}

	export class Range {
		readonly start: Position;
		readonly end: Position;
		constructor(start: Position, end: Position);
		constructor(startLine: number, startCharacter: number, endLine: number, endCharacter: number);
		readonly isEmpty: boolean;
		readonly isSingleLine: boolean;
		contains(positionOrRange: Position | Range): boolean;
		isEqual(other: Range): boolean;
		intersection(range: Range): Range | undefined;
		union(other: Range): Range;
		with(start?: Position, end?: Position): Range;
	}

	export class Selection extends Range {
		readonly anchor: Position;
		readonly active: Position;
		constructor(anchor: Position, active: Position);
		constructor(anchorLine: number, anchorCharacter: number, activeLine: number, activeCharacter: number);
		readonly isReversed: boolean;
	}

	export class Uri {
		static file(path: string): Uri;
		static parse(value: string): Uri;
		static joinPath(base: Uri, ...pathSegments: string[]): Uri;
		readonly scheme: string;
		readonly authority: string;
		readonly path: string;
		readonly query: string;
		readonly fragment: string;
		readonly fsPath: string;
		with(change: { scheme?: string; authority?: string; path?: string; query?: string; fragment?: string }): Uri;
		toString(): string;
	}

	export class MarkdownString {
		value: string;
		isTrusted: boolean;
		constructor(value?: string, supportThemeIcons?: boolean);
		appendText(value: string): MarkdownString;
		appendMarkdown(value: string): MarkdownString;
		appendCodeblock(value: string, language?: string): MarkdownString;
	}

	export class SnippetString {
		value: string;
		constructor(value?: string);
		appendText(string: string): SnippetString;
		appendTabstop(number?: number): SnippetString;
		appendPlaceholder(value: string, number?: number): SnippetString;
		appendChoice(values: string[], number?: number): SnippetString;
		appendVariable(name: string, defaultValue: string): SnippetString;
	}

	export class TextEdit {
		range: Range;
		newText: string;
		constructor(range: Range, newText: string);
		static replace(range: Range, newText: string): TextEdit;
		static insert(position: Position, newText: string): TextEdit;
		static delete(range: Range): TextEdit;
	}

	export class WorkspaceEdit {
		replace(uri: Uri, range: Range, newText: string): void;
		insert(uri: Uri, position: Position, newText: string): void;
		delete(uri: Uri, range: Range): void;
		set(uri: Uri, edits: TextEdit[]): void;
		has(uri: Uri): boolean;
		readonly size: number;
		entries(): [Uri, TextEdit[]][];
	}

	export class ThemeIcon {
		static readonly File: ThemeIcon;
		static readonly Folder: ThemeIcon;
		readonly id: string;
		constructor(id: string, color?: ThemeColor);
	}
	export class ThemeColor {
		constructor(id: string);
	}

	export interface CancellationToken {
		isCancellationRequested: boolean;
		onCancellationRequested: Event<any>;
	}
	export class CancellationTokenSource {
		token: CancellationToken;
		cancel(): void;
		dispose(): void;
	}

	export type ProviderResult<T> = T | undefined | null | Thenable<T | undefined | null>;
	export interface Thenable<T> extends PromiseLike<T> {}

	// ------------------------------------------------------------ enums
	export enum StatusBarAlignment { Left = 1, Right = 2 }
	export enum ViewColumn { Active = -1, Beside = -2, One = 1, Two = 2, Three = 3 }
	export enum ProgressLocation { SourceControl = 1, Window = 10, Notification = 15 }
	export enum ConfigurationTarget { Global = 1, Workspace = 2, WorkspaceFolder = 3 }
	export enum FileType { Unknown = 0, File = 1, Directory = 2, SymbolicLink = 64 }
	export enum EndOfLine { LF = 1, CRLF = 2 }
	export enum DiagnosticSeverity { Error = 0, Warning = 1, Information = 2, Hint = 3 }
	export enum TreeItemCollapsibleState { None = 0, Collapsed = 1, Expanded = 2 }
	export enum ExtensionMode { Production = 1, Development = 2, Test = 3 }
	export enum ColorThemeKind { Light = 1, Dark = 2, HighContrast = 3, HighContrastLight = 4 }
	export enum QuickPickItemKind { Separator = -1, Default = 0 }
	export enum TextEditorRevealType { Default = 0, InCenter = 1, InCenterIfOutsideViewport = 2, AtTop = 3 }
	export enum CompletionItemKind {
		Text = 0, Method = 1, Function = 2, Constructor = 3, Field = 4, Variable = 5, Class = 6, Interface = 7, Module = 8, Property = 9,
		Unit = 10, Value = 11, Enum = 12, Keyword = 13, Snippet = 14, Color = 15, File = 16, Reference = 17, Folder = 18, EnumMember = 19,
		Constant = 20, Struct = 21, Event = 22, Operator = 23, TypeParameter = 24, User = 25, Issue = 26,
	}

	// ------------------------------------------------------------ documents and editors
	export interface TextLine {
		readonly lineNumber: number;
		readonly text: string;
		readonly range: Range;
		readonly rangeIncludingLineBreak: Range;
		readonly firstNonWhitespaceCharacterIndex: number;
		readonly isEmptyOrWhitespace: boolean;
	}

	export interface TextDocument {
		readonly uri: Uri;
		readonly fileName: string;
		readonly isUntitled: boolean;
		readonly languageId: string;
		readonly version: number;
		readonly isDirty: boolean;
		readonly isClosed: boolean;
		readonly eol: EndOfLine;
		readonly lineCount: number;
		save(): Thenable<boolean>;
		lineAt(line: number | Position): TextLine;
		offsetAt(position: Position): number;
		positionAt(offset: number): Position;
		getText(range?: Range): string;
		getWordRangeAtPosition(position: Position, regex?: RegExp): Range | undefined;
		validateRange(range: Range): Range;
		validatePosition(position: Position): Position;
	}

	export interface TextEditorEdit {
		replace(location: Position | Range | Selection, value: string): void;
		insert(location: Position, value: string): void;
		delete(location: Range | Selection): void;
	}

	export interface TextEditorDecorationType {
		readonly key: string;
		dispose(): void;
	}

	export interface ThemableDecorationAttachmentRenderOptions {
		contentText?: string;
		color?: string | ThemeColor;
	}

	export interface DecorationRenderOptions {
		backgroundColor?: string | ThemeColor;
		color?: string | ThemeColor;
		border?: string;
		borderColor?: string | ThemeColor;
		fontWeight?: string;
		fontStyle?: string;
		textDecoration?: string;
		isWholeLine?: boolean;
		overviewRulerColor?: string | ThemeColor;
		gutterIconPath?: string | Uri;
		after?: ThemableDecorationAttachmentRenderOptions;
	}

	export interface DecorationOptions {
		range: Range;
		hoverMessage?: string | MarkdownString | (string | MarkdownString)[];
		renderOptions?: { after?: ThemableDecorationAttachmentRenderOptions };
	}

	export interface TextEditor {
		readonly document: TextDocument;
		selection: Selection;
		selections: Selection[];
		readonly visibleRanges: Range[];
		readonly options: { tabSize?: number; insertSpaces?: boolean };
		readonly viewColumn: ViewColumn | undefined;
		edit(callback: (editBuilder: TextEditorEdit) => void): Thenable<boolean>;
		insertSnippet(snippet: SnippetString, location?: Position | Range): Thenable<boolean>;
		setDecorations(decorationType: TextEditorDecorationType, rangesOrOptions: Range[] | DecorationOptions[]): void;
		revealRange(range: Range, revealType?: TextEditorRevealType): void;
		show(column?: ViewColumn): void;
	}

	export interface TextDocumentChangeEvent {
		readonly document: TextDocument;
		readonly contentChanges: readonly any[];
	}

	export interface TextEditorSelectionChangeEvent {
		readonly textEditor: TextEditor;
		readonly selections: readonly Selection[];
	}

	export interface ConfigurationChangeEvent {
		affectsConfiguration(section: string): boolean;
	}

	// ------------------------------------------------------------ extension context
	export interface Memento {
		get<T>(key: string): T | undefined;
		get<T>(key: string, defaultValue: T): T;
		update(key: string, value: any): Thenable<void>;
		keys(): readonly string[];
	}

	export interface SecretStorage {
		get(key: string): Thenable<string | undefined>;
		store(key: string, value: string): Thenable<void>;
		delete(key: string): Thenable<void>;
		onDidChange: Event<{ key: string }>;
	}

	export interface Extension<T> {
		readonly id: string;
		readonly extensionUri: Uri;
		readonly extensionPath: string;
		readonly isActive: boolean;
		readonly packageJSON: any;
		readonly exports: T;
		activate(): Thenable<T>;
	}

	export interface ExtensionContext {
		readonly subscriptions: { dispose(): any }[];
		readonly workspaceState: Memento;
		readonly globalState: Memento;
		readonly secrets: SecretStorage;
		readonly extensionUri: Uri;
		readonly extensionPath: string;
		readonly extension: Extension<any>;
		readonly extensionMode: ExtensionMode;
		readonly storageUri: Uri | undefined;
		readonly globalStorageUri: Uri;
		readonly logUri: Uri;
		asAbsolutePath(relativePath: string): string;
	}

	// ------------------------------------------------------------ commands
	export namespace commands {
		function registerCommand(command: string, callback: (...args: any[]) => any, thisArg?: any): Disposable;
		function registerTextEditorCommand(command: string, callback: (textEditor: TextEditor, edit: TextEditorEdit, ...args: any[]) => void, thisArg?: any): Disposable;
		/** Runs an extension's command or a RYTE command (by its English name, e.g. "Format Document", or a VS Code id such as "editor.action.formatDocument"). */
		function executeCommand<T = unknown>(command: string, ...rest: any[]): Thenable<T>;
		function getCommands(filterInternal?: boolean): Thenable<string[]>;
	}

	// ------------------------------------------------------------ window
	export interface MessageOptions { modal?: boolean; detail?: string }
	export interface MessageItem { title: string; isCloseAffordance?: boolean }

	export interface QuickPickItem {
		label: string;
		kind?: QuickPickItemKind;
		description?: string;
		detail?: string;
		picked?: boolean;
	}
	export interface QuickPickOptions { title?: string; placeHolder?: string; canPickMany?: boolean }

	export interface InputBoxOptions {
		title?: string;
		value?: string;
		prompt?: string;
		placeHolder?: string;
		password?: boolean;
		validateInput?(value: string): string | undefined | null | Thenable<string | undefined | null>;
	}

	export interface OpenDialogOptions { canSelectFiles?: boolean; canSelectFolders?: boolean; canSelectMany?: boolean; filters?: { [name: string]: string[] }; title?: string; openLabel?: string }
	export interface SaveDialogOptions { defaultUri?: Uri; title?: string }

	export interface OutputChannel {
		readonly name: string;
		append(value: string): void;
		appendLine(value: string): void;
		replace(value: string): void;
		clear(): void;
		show(preserveFocus?: boolean): void;
		hide(): void;
		dispose(): void;
	}
	export enum LogLevel { Off = 0, Trace = 1, Debug = 2, Info = 3, Warning = 4, Error = 5 }
	/** A log output channel: its lines also go to the RYTE log (Workspace › Log Center, category Extension). */
	export interface LogOutputChannel extends OutputChannel {
		readonly logLevel: LogLevel;
		readonly onDidChangeLogLevel: Event<LogLevel>;
		trace(message: string, ...args: any[]): void;
		debug(message: string, ...args: any[]): void;
		info(message: string, ...args: any[]): void;
		warn(message: string, ...args: any[]): void;
		error(error: string | Error, ...args: any[]): void;
	}

	export interface StatusBarItem {
		readonly alignment: StatusBarAlignment;
		readonly priority: number | undefined;
		name: string | undefined;
		/** Text, with $(icon) names RYTE knows (e.g. "$(check) Ready"). */
		text: string;
		tooltip: string | MarkdownString | undefined;
		color: string | ThemeColor | undefined;
		backgroundColor: ThemeColor | undefined;
		command: string | { command: string; arguments?: any[] } | undefined;
		show(): void;
		hide(): void;
		dispose(): void;
	}

	export interface Terminal {
		readonly name: string;
		sendText(text: string, addNewLine?: boolean): void;
		show(preserveFocus?: boolean): void;
		hide(): void;
		dispose(): void;
	}
	export interface TerminalOptions { name?: string; cwd?: string | Uri }

	export interface Progress<T> { report(value: T): void }

	export class TreeItem {
		label?: string | { label: string };
		id?: string;
		iconPath?: string | Uri | ThemeIcon | { light: string | Uri; dark: string | Uri };
		description?: string | boolean;
		resourceUri?: Uri;
		tooltip?: string | MarkdownString;
		command?: { command: string; title?: string; arguments?: any[] };
		collapsibleState?: TreeItemCollapsibleState;
		contextValue?: string;
		constructor(label: string, collapsibleState?: TreeItemCollapsibleState);
		constructor(resourceUri: Uri, collapsibleState?: TreeItemCollapsibleState);
	}

	export interface TreeDataProvider<T> {
		onDidChangeTreeData?: Event<T | T[] | undefined | null | void>;
		getTreeItem(element: T): TreeItem | Thenable<TreeItem>;
		getChildren(element?: T): ProviderResult<T[]>;
	}

	export interface TreeView<T> extends Disposable {
		readonly visible: boolean;
		readonly selection: readonly T[];
		title?: string;
		message?: string;
		reveal(element: T, options?: any): Thenable<void>;
		onDidChangeSelection: Event<any>;
		onDidChangeVisibility: Event<any>;
	}

	export interface Webview {
		/** The page. Inside it, `const api = acquireRyteApi()` (or acquireVsCodeApi()) gives postMessage, getState and setState. Theme colors are CSS variables (--ryte-background, --vscode-editor-background …). */
		html: string;
		readonly options: WebviewOptions;
		readonly cspSource: string;
		asWebviewUri(localResource: Uri): Uri;
		postMessage(message: any): Thenable<boolean>;
		onDidReceiveMessage: Event<any>;
	}
	export interface WebviewOptions { enableScripts?: boolean; localResourceRoots?: Uri[]; retainContextWhenHidden?: boolean }

	export interface WebviewPanel {
		readonly viewType: string;
		title: string;
		readonly webview: Webview;
		readonly visible: boolean;
		readonly active: boolean;
		reveal(viewColumn?: ViewColumn, preserveFocus?: boolean): void;
		dispose(): void;
		onDidDispose: Event<void>;
		onDidChangeViewState: Event<any>;
	}

	export interface QuickPick<T extends QuickPickItem> {
		items: readonly T[];
		placeholder: string | undefined;
		title: string | undefined;
		canSelectMany: boolean;
		readonly selectedItems: readonly T[];
		onDidAccept: Event<void>;
		onDidHide: Event<void>;
		show(): void;
		hide(): void;
		dispose(): void;
	}
	export interface InputBox {
		value: string;
		prompt: string | undefined;
		placeholder: string | undefined;
		password: boolean;
		title: string | undefined;
		onDidAccept: Event<void>;
		onDidHide: Event<void>;
		show(): void;
		hide(): void;
		dispose(): void;
	}

	export namespace window {
		const activeTextEditor: TextEditor | undefined;
		const visibleTextEditors: readonly TextEditor[];
		const activeColorTheme: { kind: ColorThemeKind };
		const onDidChangeActiveTextEditor: Event<TextEditor | undefined>;
		const onDidChangeTextEditorSelection: Event<TextEditorSelectionChangeEvent>;
		const onDidChangeActiveColorTheme: Event<{ kind: ColorThemeKind }>;

		function showInformationMessage<T extends string | MessageItem>(message: string, ...items: T[]): Thenable<T | undefined>;
		function showInformationMessage<T extends string | MessageItem>(message: string, options: MessageOptions, ...items: T[]): Thenable<T | undefined>;
		function showWarningMessage<T extends string | MessageItem>(message: string, ...items: T[]): Thenable<T | undefined>;
		function showWarningMessage<T extends string | MessageItem>(message: string, options: MessageOptions, ...items: T[]): Thenable<T | undefined>;
		function showErrorMessage<T extends string | MessageItem>(message: string, ...items: T[]): Thenable<T | undefined>;
		function showErrorMessage<T extends string | MessageItem>(message: string, options: MessageOptions, ...items: T[]): Thenable<T | undefined>;
		function showQuickPick(items: string[] | Thenable<string[]>, options?: QuickPickOptions): Thenable<string | undefined>;
		function showQuickPick<T extends QuickPickItem>(items: T[] | Thenable<T[]>, options?: QuickPickOptions): Thenable<T | undefined>;
		function showInputBox(options?: InputBoxOptions): Thenable<string | undefined>;
		function showOpenDialog(options?: OpenDialogOptions): Thenable<Uri[] | undefined>;
		function showSaveDialog(options?: SaveDialogOptions): Thenable<Uri | undefined>;
		function showTextDocument(document: TextDocument | Uri, options?: { selection?: Range; preview?: boolean }): Thenable<TextEditor>;
		function createQuickPick<T extends QuickPickItem>(): QuickPick<T>;
		function createInputBox(): InputBox;
		function createOutputChannel(name: string): OutputChannel;
		function createOutputChannel(name: string, options: { log: true }): LogOutputChannel;
		function createStatusBarItem(alignment?: StatusBarAlignment, priority?: number): StatusBarItem;
		function createStatusBarItem(id: string, alignment?: StatusBarAlignment, priority?: number): StatusBarItem;
		function setStatusBarMessage(text: string, hideAfterTimeout?: number): Disposable;
		function createTerminal(name?: string): Terminal;
		function createTerminal(options: TerminalOptions): Terminal;
		function withProgress<R>(options: { location: ProgressLocation; title?: string; cancellable?: boolean },
			task: (progress: Progress<{ message?: string; increment?: number }>, token: CancellationToken) => Thenable<R>): Thenable<R>;
		function registerTreeDataProvider<T>(viewId: string, treeDataProvider: TreeDataProvider<T>): Disposable;
		function createTreeView<T>(viewId: string, options: { treeDataProvider: TreeDataProvider<T> }): TreeView<T>;
		function createWebviewPanel(viewType: string, title: string, showOptions: ViewColumn | { viewColumn: ViewColumn }, options?: WebviewOptions): WebviewPanel;
		function createTextEditorDecorationType(options: DecorationRenderOptions): TextEditorDecorationType;
	}

	// ------------------------------------------------------------ workspace
	export interface WorkspaceConfiguration {
		get<T>(section: string): T | undefined;
		get<T>(section: string, defaultValue: T): T;
		has(section: string): boolean;
		update(section: string, value: any, configurationTarget?: ConfigurationTarget | boolean): Thenable<void>;
		inspect<T>(section: string): { key: string; globalValue?: T } | undefined;
	}

	export interface WorkspaceFolder { readonly uri: Uri; readonly name: string; readonly index: number }

	export interface FileStat { type: FileType; ctime: number; mtime: number; size: number }

	export interface FileSystem {
		stat(uri: Uri): Thenable<FileStat>;
		readDirectory(uri: Uri): Thenable<[string, FileType][]>;
		createDirectory(uri: Uri): Thenable<void>;
		readFile(uri: Uri): Thenable<Uint8Array>;
		writeFile(uri: Uri, content: Uint8Array): Thenable<void>;
		delete(uri: Uri, options?: { recursive?: boolean }): Thenable<void>;
		rename(source: Uri, target: Uri, options?: { overwrite?: boolean }): Thenable<void>;
		copy(source: Uri, target: Uri, options?: { overwrite?: boolean }): Thenable<void>;
	}

	export namespace workspace {
		const workspaceFolders: readonly WorkspaceFolder[] | undefined;
		const rootPath: string | undefined;
		const name: string | undefined;
		const textDocuments: readonly TextDocument[];
		/** Files: inside the workspace, the extension and its storage freely; elsewhere after the user allows it ("filesystem" permission). */
		const fs: FileSystem;
		const isTrusted: boolean;
		function getConfiguration(section?: string): WorkspaceConfiguration;
		function getWorkspaceFolder(uri: Uri): WorkspaceFolder | undefined;
		function asRelativePath(pathOrUri: string | Uri): string;
		function openTextDocument(uri: Uri | string): Thenable<TextDocument>;
		function openTextDocument(options?: { language?: string; content?: string }): Thenable<TextDocument>;
		function findFiles(include: string, exclude?: string | null, maxResults?: number): Thenable<Uri[]>;
		function applyEdit(edit: WorkspaceEdit): Thenable<boolean>;
		function saveAll(includeUntitled?: boolean): Thenable<boolean>;
		/** RYTE: a text file as a string (UTF-8). */
		function readTextFile(uri: Uri | string): Thenable<string>;
		/** RYTE: writes a string as UTF-8. */
		function writeTextFile(uri: Uri | string, text: string): Thenable<void>;
		const onDidChangeConfiguration: Event<ConfigurationChangeEvent>;
		const onDidOpenTextDocument: Event<TextDocument>;
		const onDidChangeTextDocument: Event<TextDocumentChangeEvent>;
		const onDidSaveTextDocument: Event<TextDocument>;
		const onDidCloseTextDocument: Event<TextDocument>;
		const onDidChangeWorkspaceFolders: Event<any>;
	}

	// ------------------------------------------------------------ languages
	export type DocumentSelector = string | { language?: string; scheme?: string; pattern?: string } | (string | { language?: string; scheme?: string; pattern?: string })[];

	export class CompletionItem {
		label: string | { label: string; detail?: string; description?: string };
		kind?: CompletionItemKind;
		detail?: string;
		documentation?: string | MarkdownString;
		sortText?: string;
		filterText?: string;
		preselect?: boolean;
		insertText?: string | SnippetString;
		range?: Range | { inserting: Range; replacing: Range };
		commitCharacters?: string[];
		constructor(label: string, kind?: CompletionItemKind);
	}
	export class CompletionList {
		isIncomplete?: boolean;
		items: CompletionItem[];
		constructor(items?: CompletionItem[], isIncomplete?: boolean);
	}
	export interface CompletionItemProvider {
		provideCompletionItems(document: TextDocument, position: Position, token: CancellationToken, context: { triggerKind: number; triggerCharacter?: string }): ProviderResult<CompletionItem[] | CompletionList>;
	}

	export class Hover {
		contents: (MarkdownString | string)[];
		range?: Range;
		constructor(contents: MarkdownString | string | (MarkdownString | string)[], range?: Range);
	}
	export interface HoverProvider {
		provideHover(document: TextDocument, position: Position, token: CancellationToken): ProviderResult<Hover>;
	}

	export class Location {
		uri: Uri;
		range: Range;
		constructor(uri: Uri, rangeOrPosition: Range | Position);
	}
	export interface DefinitionProvider {
		provideDefinition(document: TextDocument, position: Position, token: CancellationToken): ProviderResult<Location | Location[]>;
	}

	export interface DocumentFormattingEditProvider {
		provideDocumentFormattingEdits(document: TextDocument, options: { tabSize: number; insertSpaces: boolean }, token: CancellationToken): ProviderResult<TextEdit[]>;
	}

	export class InlineCompletionItem {
		insertText: string | SnippetString;
		range?: Range;
		constructor(insertText: string | SnippetString, range?: Range);
	}
	export interface InlineCompletionItemProvider {
		provideInlineCompletionItems(document: TextDocument, position: Position, context: { triggerKind: number }, token: CancellationToken): ProviderResult<InlineCompletionItem[] | { items: InlineCompletionItem[] }>;
	}

	export class Diagnostic {
		range: Range;
		message: string;
		severity: DiagnosticSeverity;
		source?: string;
		code?: string | number;
		constructor(range: Range, message: string, severity?: DiagnosticSeverity);
	}
	export interface DiagnosticCollection {
		readonly name: string;
		set(uri: Uri, diagnostics: readonly Diagnostic[] | undefined): void;
		set(entries: readonly [Uri, readonly Diagnostic[] | undefined][]): void;
		delete(uri: Uri): void;
		clear(): void;
		get(uri: Uri): readonly Diagnostic[] | undefined;
		has(uri: Uri): boolean;
		forEach(callback: (uri: Uri, diagnostics: readonly Diagnostic[], collection: DiagnosticCollection) => any): void;
		dispose(): void;
	}

	export namespace languages {
		function registerCompletionItemProvider(selector: DocumentSelector, provider: CompletionItemProvider, ...triggerCharacters: string[]): Disposable;
		function registerHoverProvider(selector: DocumentSelector, provider: HoverProvider): Disposable;
		function registerDefinitionProvider(selector: DocumentSelector, provider: DefinitionProvider): Disposable;
		function registerDocumentFormattingEditProvider(selector: DocumentSelector, provider: DocumentFormattingEditProvider): Disposable;
		function registerInlineCompletionItemProvider(selector: DocumentSelector, provider: InlineCompletionItemProvider): Disposable;
		function createDiagnosticCollection(name?: string): DiagnosticCollection;
		function getLanguages(): Thenable<string[]>;
		function setTextDocumentLanguage(document: TextDocument, languageId: string): Thenable<TextDocument>;
		function match(selector: DocumentSelector, document: TextDocument): number;
	}

	// ------------------------------------------------------------ env, l10n, extensions
	export namespace env {
		const appName: string;
		const appRoot: string;
		/** The UI language, e.g. "ko", "en", "zh_TW". */
		const language: string;
		const machineId: string;
		const sessionId: string;
		const shell: string;
		const uriScheme: string;
		const clipboard: { readText(): Thenable<string>; writeText(value: string): Thenable<void> };
		function openExternal(target: Uri | string): Thenable<boolean>;
	}

	export namespace l10n {
		/** Translates with the extension's l10n/bundle.l10n.<language>.json ("l10n" in the manifest). {0} / {name} placeholders. */
		function t(message: string, ...args: (string | number | boolean)[]): string;
		function t(message: string, args: Record<string, any>): string;
		function t(options: { message: string; args?: (string | number | boolean)[] | Record<string, any>; comment?: string | string[] }): string;
		const bundle: { [key: string]: string } | undefined;
	}

	export namespace extensions {
		function getExtension<T = any>(extensionId: string): Extension<T> | undefined;
		const all: readonly Extension<any>[];
	}

	// ------------------------------------------------------------ RYTE extras
	export namespace theme {
		/** A RYTE theme color ("accent", "editorBackground", "syntaxKeyword" …) as #rrggbb. */
		function getColor(key: string): string | undefined;
		const isDark: boolean;
		const onDidChangeTheme: Event<{ kind: ColorThemeKind }>;
	}

	export interface FetchResponse {
		readonly ok: boolean;
		readonly status: number;
		readonly statusText: string;
		readonly headers: { [name: string]: string };
		readonly url: string;
		text(): Promise<string>;
		json(): Promise<any>;
	}
	export namespace net {
		/** HTTP(S) request. Needs the "network" permission (RYTE asks the user the first time). */
		function fetch(url: string, options?: { method?: string; headers?: { [name: string]: string }; body?: string | object }): Promise<FetchResponse>;
	}

	/** RYTE's log levels, lowest first. */
	export type RyteLogLevel = 'trace' | 'debug' | 'verbose' | 'info' | 'notice' | 'warning' | 'error' | 'critical' | 'fatal';
	export interface LogEvent {
		/** Unique within RYTE's session; the private and general logs share it. */
		id: string;
		/** Milliseconds since 1970 (UTC). */
		time: number;
		level: RyteLogLevel;
		category: string;
		/** The part of RYTE or the extension id that wrote it. */
		module?: string;
		studio?: string;
		message: string;
		data?: { [key: string]: any };
		code?: string;
		traceId?: string;
	}
	export interface LogWriteOptions {
		/** Extension or one of yours from registerCategory (default: Extension). */
		category?: string;
		/** Structured fields shown in the Log Center's Data tab. */
		data?: { [key: string]: any };
		/** An error code to search for, e.g. "E_TIMEOUT". */
		code?: string;
		file?: string;
		line?: number;
	}
	/**
	 * The RYTE log (Workspace › Log Center). Events are kept on this computer only; user names, paths and
	 * secrets are masked in the general log. Listeners see the general log only, and not the events their
	 * own extension wrote.
	 */
	export namespace log {
		function write(level: RyteLogLevel, message: string | Error, options?: LogWriteOptions): void;
		function trace(message: string, data?: { [key: string]: any }): void;
		function debug(message: string, data?: { [key: string]: any }): void;
		function verbose(message: string, data?: { [key: string]: any }): void;
		function info(message: string, data?: { [key: string]: any }): void;
		function notice(message: string, data?: { [key: string]: any }): void;
		function warn(message: string, data?: { [key: string]: any }): void;
		function warning(message: string, data?: { [key: string]: any }): void;
		function error(message: string | Error, data?: { [key: string]: any }): void;
		function critical(message: string | Error, data?: { [key: string]: any }): void;
		/** A category of your own (letters, digits, . _ -); it goes away when the extension stops. False if taken. */
		function registerCategory(name: string, description?: string): boolean;
		/** The lowest level recorded, for a category or in general. */
		function getLevel(category?: string): RyteLogLevel;
		const level: RyteLogLevel;
		const categories: { name: string; description: string; owner: string; enabled: boolean }[];
		/** Events as they are written, in batches. */
		function onDidLog(listener: (event: LogEvent) => any, options?: { minimum?: RyteLogLevel; categories?: string[] }, disposables?: Disposable[]): Disposable;
	}

	export namespace process {
		/** Runs a program and collects its output. Needs the "process" permission (RYTE asks the user the first time). */
		function exec(command: string, args?: string[], options?: { cwd?: string | Uri; env?: { [name: string]: string }; timeout?: number }): Promise<{ code: number; stdout: string; stderr: string }>;
	}
}

declare module 'vscode' {
	export * from 'ryte';
}

/** Inside a webview page. */
declare function acquireRyteApi(): { postMessage(message: any): void; getState(): any; setState<T>(state: T): T };
declare function acquireVsCodeApi(): { postMessage(message: any): void; getState(): any; setState<T>(state: T): T };
