# RYTE 확장 시스템

RYTE 확장(Extension)은 RYTE에 기능을 더하는 폴더 하나, 또는 그 폴더를 묶은 `.rytex` 파일입니다. 구조와 API는 VS Code 확장을 따릅니다. 매니페스트 형식, 기여 지점, 활성화 이벤트, `vscode` API 이름이 같아서 VS Code 확장을 만들어 본 사람은 바로 쓸 수 있습니다.

- **기본으로 깔려 있는 확장은 없습니다.** 확장 뷰도 처음에는 비어 있습니다. 확장 목록이나 마켓플레이스를 보여 주지 않습니다.
- 직접 만든 확장을 **파일(.rytex / .vsix), 폴더, 다운로드 링크**로 설치하고, 켜고 끄고, 제거합니다.
- IDE 안에서 템플릿으로 확장을 만들고(*새 확장…*), 저장할 때마다 다시 불러오며 개발하고, `.rytex`로 묶어 공유합니다.

---

## 1. 구조

```
RYTE (Qt)                                   ryte-exthost (QuickJS)
├─ ExtensionManager  ── JSON-RPC 2.0 ──►    ├─ prelude.js  (ryte / vscode API)
│   검색·설치·활성화·권한·상태               └─ 확장의 extension.js …
├─ 기여 적용: 설정, 테마, 스니펫, 언어,
│   문법, 언어 서버, 명령, 단축키, 메뉴, 뷰
└─ MainWindow: 에디터·대화상자·뷰·웹뷰 요청 처리
```

| 부분 | 파일 |
|---|---|
| 확장 호스트 (별도 프로세스, QuickJS-ng) | `src/exthost/main.cpp`, `src/exthost/prelude.js` |
| 매니페스트 | `src/extensions/ExtensionManifest.*` |
| 관리자 (설치, 활성화, 요청 처리, 템플릿) | `src/extensions/ExtensionManager.cpp`, `ExtensionFeatures.cpp` |
| 호스트 프로세스 연결 | `src/extensions/ExtensionHost.*` |
| when 절 | `src/extensions/WhenClause.*` |
| 확장 뷰, 상세 페이지, 트리 뷰, 새 확장 대화상자 | `src/extensions/ExtensionsPanel.*`, `ExtensionDetails.*`, `ExtensionViews.*`, `NewExtensionDialog.*` |
| 창 연결 | `src/ui/MainWindowExtensions.cpp` |
| 웹뷰 | `src/web/ExtensionWebview.*` (Qt WebEngine) |
| VS Code 테마 변환 | `src/theme/VsCodeTheme.*` |
| 템플릿 | `resources/extension-templates/` |

- **확장 호스트**는 `ryte-exthost`(Windows: `ryte-exthost.exe`, macOS: `RYTE.app/Contents/MacOS/ryte-exthost`)입니다. 확장 코드가 멈추거나 죽어도 RYTE는 그대로 동작합니다.
  - 15초마다 응답을 확인하고, 응답이 없으면 다시 시작합니다.
  - 1분 안에 세 번 넘게 죽으면 더 이상 다시 시작하지 않습니다.
- JavaScript 엔진은 **QuickJS-ng**(MIT)입니다. async/await, 클래스, 스프레드, 정규식 명명 그룹 같은 최신 문법을 쓸 수 있습니다. 빌드할 때 CMake가 FetchContent로 소스(고정 태그 v0.17.0)를 받습니다. `-DRYTE_EXTENSION_HOST=OFF`로 끌 수 있으며, 그러면 코드 없는 확장만 동작합니다.
- 메시지 형식은 한 줄에 하나씩 보내는 JSON-RPC 2.0이고 stdin/stdout으로 주고받습니다.
  - 호스트가 문서 텍스트나 설정처럼 바로 답이 필요한 값을 물을 때는 동기 호출을 씁니다. 이때 음수 id를 씁니다.
- 코드 없는 확장(테마, 스니펫, 언어 등)은 호스트를 띄우지 않습니다.

## 2. 위치

| 범위 | 위치 |
|---|---|
| 설치된 확장 | `<AppData>/extensions/<id>-<버전>/` — Windows `%APPDATA%\korscripterdev\RYTE\extensions`, macOS `~/Library/Application Support/korscripterdev/RYTE/extensions`. 첫 확장을 설치할 때 만들어집니다. |
| 개발 폴더 | 설정 `extensions.developmentFolders` (소스에서 바로 불러옴, 파일이 바뀌면 다시 불러옴) |
| 작업 영역 | `<작업 영역>/.ryte/extensions/*` — 설정 `extensions.allowWorkspaceExtensions`를 켰을 때만 |
| 상태 | `extensions/extensions.json` (꺼 둔 확장, 허용한 권한), `extensions/.storage/<id>/` (globalState, 비밀 값), `extensions/.workspaceStorage/<해시>/<id>/` |

비밀 값(`context.secrets`)은 Windows에서는 DPAPI로 사용자 계정에 묶어 암호화합니다. macOS에서는 사용자만 읽을 수 있는 파일(0600)에 저장합니다.

## 3. 설치·관리

- **확장 뷰** (Ctrl+Shift+X): 설치된 확장과 개발 중인 확장만 보입니다. 하나도 없으면 설치·만들기 버튼만 보입니다.
  - 다운로드 아이콘: *파일에서 설치 (.rytex, .vsix)*, *폴더에서 설치*, *다운로드 링크에서 설치*
  - 톱니: 사용/사용 안 함, 다시 불러오기, 제거, 확장 설정, ID 복사, 폴더 열기, (개발 확장) 패키지 만들기, 개발 폴더 제거
  - 확장을 누르면 상세 페이지가 열립니다(README, 기능, 변경 로그, 실행 상태·로그).
- **확장 메뉴**: 같은 작업과 *확장 호스트 로그 보기*, *확장 폴더 열기*, *확장 다시 불러오기*.
- **명령줄**: 스크립트나 설치 프로그램에서 씁니다.

```
RYTE --install-extension my-ext-1.0.0.rytex
RYTE --uninstall-extension me.my-ext
RYTE --list-extensions
```

- **패키지**: *확장 패키지 만들기*로 `<이름>-<버전>.rytex`를 만듭니다.
  - zip 형식이며, Windows 10 이상과 macOS에 들어 있는 `tar`로 만들고 풉니다.
  - `.git`, `.vscode`, `.ryte`, 기존 `.rytex`/`.vsix`는 빠집니다.
  - `.vsix`는 안의 `extension/` 폴더를 설치합니다.

## 4. 매니페스트

`ryte-extension.json`을 먼저 찾고, 없으면 VS Code의 `package.json`을 읽습니다. `package.json`은 `engines` 필드가 있을 때만 확장으로 인정합니다. ID는 `publisher.name`을 소문자로 바꾼 값입니다. `"%키%"` 문자열은 `package.nls.<언어>.json`과 `package.nls.json`에서 찾아 바꿉니다.

```json
{
  "name": "my-ext",
  "publisher": "me",
  "displayName": "My Extension",
  "version": "1.0.0",
  "engines": { "ryte": "^0.9.0" },
  "main": "./extension.js",
  "activationEvents": ["onStartupFinished"],
  "permissions": ["network"],
  "l10n": "./l10n",
  "contributes": { }
}
```

### 기여 지점 (`contributes`)

| 항목 | 내용 |
|---|---|
| `commands` | 명령 팔레트에 들어갑니다. `category`, `icon`(RYTE 아이콘 이름, `$(codicon)`, 파일), `enablement` |
| `keybindings` | `key`, `mac`, `when`, `args`. 사용자 단축키 설정(keybindings.json)으로 바꿀 수 있습니다. `when`이 거짓이면 같은 키의 RYTE 명령이 실행됩니다. |
| `menus` | `editor/context`, `explorer/context`, `view/title`, `view/item/context`, `commandPalette` (`"when": "false"`면 팔레트에서 숨김). `group`의 `이름@순서`로 정렬합니다. |
| `configuration` | 설정 페이지에 확장 이름의 카테고리로 나옵니다. boolean, integer, number, string(`format: "color"`), enum(`enumDescriptions`, `enumItemLabels`), 문자열 배열, 그 밖의 값은 JSON 편집기로 보여 줍니다. |
| `themes` | RYTE 테마 파일 또는 VS Code 색 테마. VS Code 테마는 `colors`, `tokenColors`, `include`, `semanticTokenColors`를 RYTE 색으로 바꿉니다. |
| `snippets` | VS Code 스니펫 JSON / `.code-snippets`. `"language": "*"`이면 각 스니펫의 `scope`를 따릅니다. |
| `languages` | 언어 ID, `extensions`, `filenames`, `aliases`, `configuration`(주석 표시, 자동 닫힘 쌍). 이미 있는 언어 ID면 확장자를 덧붙입니다. |
| `grammars` | KSyntaxHighlighting `.xml` 정의. RYTE를 시작할 때 읽습니다. TextMate 문법은 건너뛰고 로그를 남깁니다. |
| `languageServers` (RYTE) | `{ id, languages, command, args }` — `${extensionPath}` 사용 가능. RYTE의 LSP 클라이언트가 그대로 씁니다. |
| `viewsContainers` / `views` | 액티비티 바 아이콘과 트리 뷰, `explorer`에 넣으면 탐색기 섹션, `panel`은 아래 패널 탭 |
| `icons` (RYTE) | `"이름": "icons/x.svg"` — `currentColor`를 쓴 SVG는 테마 색을 따릅니다. |

### 활성화 이벤트

| 이벤트 | 동작 |
|---|---|
| `*` | 시작할 때 |
| `onStartupFinished` | 창이 뜬 직후 |
| `onCommand:<id>` | 기여한 명령은 자동으로 추가됩니다. |
| `onLanguage:<id>` | 기여한 언어는 자동으로 추가됩니다. |
| `onView:<id>` | 기여한 뷰는 자동으로 추가됩니다. |
| `workspaceContains:<glob>` | 작업 영역에 일치하는 파일이 있을 때 |

`extensionDependencies`에 적은 확장은 먼저 활성화합니다.

### when 절

`!` `&&` `||` `()` `==` `!=` `=~ /정규식/` `<` `<=` `>` `>=` `in` `not in`, 그리고 다음 키를 씁니다.

- 에디터: `editorTextFocus`, `editorLangId`, `editorHasSelection`, `editorReadonly`
- 리소스: `resourceFilename`, `resourceExtname`, `resourceLangId`, `resourcePath`, `explorerResourceIsFolder`
- 뷰: `view`, `viewItem`
- 설정: `config.<키>`
- 플랫폼: `isWindows`, `isMac`
- 작업 영역: `workspaceFolderCount`
- 확장이 직접 정한 값: `setContext`

## 5. API

`require('ryte')`와 `require('vscode')`는 같은 객체를 돌려줍니다. 템플릿에 들어 있는 `types/ryte.d.ts`에 API 전체가 정의되어 있어서, 확장 코드를 쓸 때 자동 완성이 됩니다.

| 네임스페이스 | 내용 |
|---|---|
| `commands` | `registerCommand`, `registerTextEditorCommand`, `executeCommand`(확장 명령, RYTE 명령의 영어 이름, 주요 VS Code 명령 ID, `setContext`, `vscode.open`), `getCommands` |
| `window` | 메시지(버튼, modal), `showQuickPick`/`createQuickPick`(여러 개 선택), `showInputBox`/`createInputBox`, 열기/저장 대화상자, `showTextDocument`, `activeTextEditor`, 출력 채널(출력 탭의 채널 선택), 상태 표시줄 항목(`$(아이콘)`, 우선순위, 명령), `setStatusBarMessage`, 터미널, `withProgress`, 트리 뷰, 웹뷰 패널, 데코레이션 |
| `workspace` | `workspaceFolders`, `getConfiguration`(+`update`, 작업 영역 대상), `onDidChangeConfiguration`, 문서 열기/변경/저장/닫기 이벤트, `openTextDocument`, `findFiles`(glob), `applyEdit`, `fs`, `readTextFile`/`writeTextFile`(RYTE) |
| `languages` | 자동 완성(트리거 문자), 호버, 정의로 이동, 문서 서식, 인라인 제안 공급자, 진단 컬렉션(문제 패널), `setTextDocumentLanguage` |
| `env` | `language`(UI 언어), `clipboard`, `openExternal`(http, https, mailto), `machineId`, `shell` |
| `l10n` | `t(메시지, …)` — `l10n/bundle.l10n.<언어>.json` |
| `extensions` | `getExtension`, `all` |
| `log` (RYTE 전용) | RYTE 로그(*Log Center*)에 기록: `write(level, message, {category, data, code})`, `trace`…`critical`, `registerCategory`(확장이 멈추면 사라짐), `getLevel`, `categories`, `onDidLog`(일반 로그만, 자기 확장이 쓴 이벤트는 오지 않음). `createOutputChannel(이름, {log: true})`의 `trace`…`error`와 `console.log`도 Extension 범주로 기록됩니다. 자세한 내용: `docs/LOGGING.md` |
| RYTE 전용 | `theme.getColor` / `isDark`, `net.fetch`, `process.exec` |
| 타입 | `Position`, `Range`, `Selection`, `Uri`, `MarkdownString`, `SnippetString`, `TextEdit`, `WorkspaceEdit`, `CompletionItem`, `Hover`, `Location`, `Diagnostic`, `TreeItem`, `ThemeIcon`, `EventEmitter`, `Disposable` … |

- `ExtensionContext`가 주는 것: `subscriptions`, `globalState`, `workspaceState`, `secrets`, `extensionPath`/`extensionUri`, `globalStorageUri`, `storageUri`, `extensionMode`(개발 폴더면 Development), `asAbsolutePath`
- Node.js 모듈은 `path`, `os`, `events`만 있습니다. `node_modules` 안의 CommonJS 패키지는 `require`로 불러올 수 있습니다.
- 언어 기능 결과는 언어 서버 결과와 합쳐집니다.
  - 정의로 이동은 언어 서버가 결과를 못 찾았을 때 확장에 묻습니다.
  - 서식은 언어 서버가 없을 때 확장 공급자를 씁니다.

### 웹뷰

`createWebviewPanel`은 에디터 탭에 Qt WebEngine 페이지를 엽니다.

- 페이지와 확장 사이의 통신:
  - 페이지에서: `acquireRyteApi()` / `acquireVsCodeApi()`로 `postMessage`, `getState`, `setState`를 씁니다.
  - 확장에서: `webview.postMessage`를 보내면 페이지에서 `message` 이벤트로 받습니다.
- 테마:
  - 테마 색은 `--ryte-*`(그리고 `--vscode-*`) CSS 변수로 들어갑니다.
  - `body`에 `ryte-dark` / `ryte-light` 클래스가 붙습니다.
- 페이지 안의 상대 경로는 확장 폴더 기준입니다. 웹 링크는 브라우저로 열립니다.

## 6. 권한

| 권한 | 필요할 때 |
|---|---|
| `network` | `ryte.net.fetch` |
| `process` | `ryte.process.exec` |
| `filesystem` | 작업 영역, 확장 폴더, 저장소, 임시 폴더 밖의 파일을 `workspace.fs`로 읽거나 쓸 때 |

처음 사용할 때 확장 이름과 대상(주소, 명령, 경로)을 보여 주고 묻습니다. 허용하면 `extensions.json`에 기억합니다.

- 개발 폴더의 확장은 사용자가 직접 쓴 코드로 보고 묻지 않습니다.
- 설정 `extensions.confirmPermissions`를 끄면 매니페스트에 선언한 권한은 묻지 않고 허용합니다.

## 7. 개발 흐름

1. *확장 › 새 확장…*을 열고 템플릿을 고릅니다.

   | 템플릿 | 내용 |
   |---|---|
   | 명령 | Hello World |
   | 색 테마 | |
   | 스니펫 | |
   | 언어 지원 | KSyntaxHighlighting 문법 포함 |
   | 웹뷰 패널 | |
   | 트리 뷰 | |
   | 언어 기능 | JavaScript로 만드는 IntelliSense |
   | 언어 서버 | |

2. 이름, 게시자, 위치를 정합니다. 만든 확장은 개발 폴더로 등록되고, 이 창의 작업 영역이나 새 창에서 열립니다.
3. 파일을 저장하면 그 확장만 다시 불러옵니다.
   - 오류는 알림과 *출력 › 확장 호스트*에 나옵니다.
   - 상세 페이지의 *실행 상태*에서 로그를 볼 수 있습니다.
4. *확장 패키지 만들기*로 `.rytex`를 만들어 공유합니다. 받는 사람은 *파일에서 설치* 또는 *다운로드 링크에서 설치*로 설치합니다.

## 8. 설정 (`Settings › Extensions`)

| 키 | 기본값 | 설명 |
|---|---|---|
| `extensions.enabled` | true | 확장 코드 실행. 끄면 선언적 기여만 남습니다. |
| `extensions.autoReload` | true | 개발 확장을 파일이 바뀌면 다시 불러오기 |
| `extensions.developmentFolders` | [] | 개발 폴더 목록 |
| `extensions.allowWorkspaceExtensions` | false | 작업 영역 `.ryte/extensions` 불러오기 |
| `extensions.confirmPermissions` | true | 권한을 허용하기 전에 묻기 |

## 9. 제한

- VS Code 확장 가운데 Node.js 모듈(`fs`, `child_process`, `http` 등)이 필요한 코드는 동작하지 않습니다. 테마, 스니펫, 언어, 설정, 명령과 `vscode` API만 쓰는 코드는 동작합니다.
- 다음 기여는 지원하지 않습니다.
  - TextMate 문법
  - 아이콘 테마
  - 웹뷰 뷰(사이드바 웹뷰)
  - 소스 제어 공급자
  - 디버그 어댑터 기여
- 새 문법(.xml)은 RYTE를 다시 시작해야 적용됩니다.
