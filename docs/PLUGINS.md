# RYTE 플러그인 시스템 설계

> 상태: **설계 초안**. 아직 구현되지 않았습니다.
> 목표: 마인크래프트 서버에 `.jar` 플러그인을 넣듯이, RYTE의 `plugins` 폴더에 플러그인을 넣으면 기능이 늘어나게 합니다. 구조와 API는 VS Code 확장(Extension)을 본뜹니다.

---

## 1. 목표와 원칙

| 원칙 | 설명 |
|---|---|
| **넣으면 바로 동작** | 폴더나 `.rytex` 파일을 `plugins` 폴더에 넣거나 플러그인 관리자에서 설치하면 다시 시작하지 않고 켜집니다(핫 리로드). |
| **VS Code와 비슷하게** | 매니페스트, 기여 지점(contribution points), 활성화 이벤트, API 이름을 VS Code와 최대한 같게 맞춰서 VS Code 확장 개발자가 금방 익숙해지게 합니다. |
| **RYTE는 죽지 않는다** | 스크립트 플러그인은 별도 프로세스(**플러그인 호스트**)에서 실행합니다. 플러그인이 멈추거나 죽어도 에디터는 계속 동작합니다. |
| **선언형 먼저** | 테마, 스니펫, 언어, 단축키, 설정처럼 코드가 필요 없는 기능은 JSON만으로 기여할 수 있습니다. 코드가 없는 플러그인은 호스트 프로세스를 띄우지 않습니다. |
| **Windows·macOS 동일** | 같은 플러그인 파일이 두 OS에서 그대로 동작합니다. 네이티브 바이너리를 쓰는 플러그인만 OS별 파일을 넣습니다. |
| **10개 언어** | 플러그인도 RYTE처럼 ko, en, ja, zh_CN, zh_TW, es, fr, de, ru, pt_BR 번역을 넣을 수 있습니다. |
| **권한은 명시적으로** | 파일 시스템, 네트워크, 프로세스 실행 같은 위험한 기능은 매니페스트에 선언해야 하고, 설치할 때 사용자에게 보여 줍니다. |

---

## 2. 용어

| 용어 | 뜻 | VS Code 대응 |
|---|---|---|
| 플러그인 (Plugin) | RYTE에 기능을 더하는 묶음 하나 | Extension |
| 매니페스트 | 플러그인 정보와 기여 내용을 적은 `ryte-plugin.json` | `package.json` |
| 기여 지점 (Contribution) | 매니페스트의 `contributes`에 선언하는 명령, 메뉴, 테마 등 | contribution points |
| 활성화 이벤트 | 플러그인 코드를 언제 불러올지 정하는 조건 | activation events |
| 플러그인 호스트 | 스크립트 플러그인을 실행하는 별도 프로세스 `ryte-pluginhost` | Extension Host |
| `.rytex` | 플러그인 하나를 담은 zip 파일 | `.vsix` |
---

## 3. 설치 위치와 폴더 구조

### 3.1 플러그인 폴더

| 범위 | 위치 | 용도 |
|---|---|---|
| 사용자 | `<AppData>/RYTE/plugins/` | 일반 설치. Windows: `%APPDATA%\korscripterdev\RYTE\plugins`, macOS: `~/Library/Application Support/korscripterdev/RYTE/plugins` |
| 워크스페이스 | `<프로젝트>/.ryte/plugins/` | 이 프로젝트에서만 쓰는 플러그인. 처음 열 때 *이 워크스페이스의 플러그인을 신뢰할까요?* 확인 |
| 개발 | `--plugin-dev <폴더>` 실행 인자 | 개발 중인 플러그인을 복사 없이 불러오고 저장할 때마다 다시 불러옴 |

마인크래프트처럼 `plugins` 폴더에 다음 중 하나를 넣으면 됩니다.

- 플러그인 폴더 그대로 (`plugins/hello-world/ryte-plugin.json`)
- `.rytex` 파일 (`plugins/hello-world-1.0.0.rytex`) — RYTE가 처음 볼 때 `plugins/.unpacked/`에 풀어서 씁니다.

RYTE는 `plugins` 폴더를 감시하다가 파일이 추가·삭제·변경되면 해당 플러그인을 켜고 끄거나 다시 불러옵니다.

### 3.2 플러그인 내부 구조

```
hello-world/
├── ryte-plugin.json        # 매니페스트 (필수)
├── main.js                 # 스크립트 진입점 (선택)
├── icon.png                # 128x128 아이콘 (선택)
├── README.md               # 플러그인 관리자에 보이는 설명
├── CHANGELOG.md
├── l10n/                   # 번역 (선택)
│   ├── ryte-plugin.ko.json   # 매니페스트 문자열 번역
│   ├── bundle.ko.json        # 코드에서 쓰는 문자열 번역
│   └── ...                   # ja, zh_CN, zh_TW, es, fr, de, ru, pt_BR
├── themes/
├── snippets/
├── syntaxes/
└── native/                 # 네이티브 실행 파일 (선택, OS별)
    ├── windows-x64/
    ├── macos-arm64/
    └── macos-x64/
```

---

## 4. 매니페스트 `ryte-plugin.json`

```jsonc
{
  "id": "korscripterdev.hello-world",     // 게시자.이름, 소문자와 - 만
  "name": "Hello World",
  "displayName": "%displayName%",         // %키% 는 l10n/ryte-plugin.<lang>.json 에서 번역
  "description": "%description%",
  "version": "1.0.0",                     // SemVer
  "publisher": "korscripterdev",
  "license": "MIT",
  "icon": "icon.png",
  "repository": "https://github.com/korscripterdev/ryte-hello-world",
  "categories": ["Other"],

  "engines": { "ryte": "^0.9.0" },        // 지원하는 RYTE 버전
  "apiVersion": 1,                        // 플러그인 API 버전
  "main": "main.js",                      // 없으면 선언형 플러그인
  "platforms": ["windows-x64", "macos-arm64", "macos-x64"], // 생략하면 전부

  "dependencies": { "korscripterdev.common-utils": "^1.2.0" },

  "activationEvents": [
    "onCommand:helloWorld.sayHello",
    "onLanguage:python"
  ],

  "permissions": ["workspace.read", "workspace.write"],

  "contributes": {
    "commands": [
      { "command": "helloWorld.sayHello", "title": "%command.sayHello%", "icon": "smile" }
    ],
    "keybindings": [
      { "command": "helloWorld.sayHello", "key": "Ctrl+Alt+H", "mac": "Cmd+Alt+H", "when": "editorTextFocus" }
    ],
    "menus": {
      "editor/context": [ { "command": "helloWorld.sayHello", "group": "navigation" } ]
    },
    "configuration": {
      "title": "Hello World",
      "properties": {
        "helloWorld.greeting": {
          "type": "string", "default": "Hello", "description": "%config.greeting%"
        }
      }
    }
  }
}
```

### 4.1 필수 필드

`id`, `name`, `version`, `publisher`, `engines.ryte`. 나머지는 선택입니다.

### 4.2 버전 호환

- `engines.ryte`가 현재 RYTE 버전과 맞지 않으면 플러그인을 끄고 관리자에 *RYTE x.y 이상이 필요합니다*라고 표시합니다.
- `apiVersion`이 올라갈 때(호환이 깨질 때) 이전 버전 API는 최소 두 번의 minor 업데이트 동안 유지하고, 사용 시 출력 패널에 경고를 남깁니다.

---

## 5. 기여 지점 (contributes)

코드 없이 JSON만으로 기여할 수 있는 항목입니다. RYTE 안의 기존 구조에 그대로 연결됩니다.

| 기여 지점 | 내용 | 연결되는 RYTE 구조 |
|---|---|---|
| `commands` | 명령 ID, 제목, 아이콘. 명령 팔레트에 나타남 | `MainWindow::addCommand`의 QAction (`commandId` 속성) |
| `keybindings` | 기본 단축키, `mac` 별도 지정, `when` 조건 | `Keybindings` (사용자가 `keybindings.json`에서 덮어쓸 수 있음) |
| `menus` | 메뉴 위치: `editor/context`, `explorer/context`, `editor/title`, `view/title`, `commandPalette`, `menuBar/<메뉴>` | 각 패널의 컨텍스트 메뉴 |
| `configuration` | 설정 항목 (JSON 스키마 형식) | `Settings` 스키마에 *플러그인* 범주로 추가, 설정 UI와 `settings.json` 모두 지원 |
| `themes` | RYTE 테마 JSON (`resources/themes`와 같은 형식) | `ThemeManager` |
| `iconThemes` | 파일 아이콘 테마 | 탐색기·탭 아이콘 |
| `snippets` | 언어별 스니펫 (VS Code 스니펫 형식 그대로) | `Snippets::forLanguage` |
| `languages` | 언어 ID, 확장자, 주석 기호, 괄호 쌍, 들여쓰기 규칙 | `Languages` (`languages.json`과 같은 필드) |
| `grammars` | 구문 강조 정의 (KSyntaxHighlighting XML) | `CodeHighlighter` |
| `languageServers` | LSP 서버 실행 방법과 다운로드 주소 | `LanguageServers` |
| `debuggers` | DAP 어댑터 실행 방법, `launch.json` 템플릿 | `DebugManager` |
| `taskDefinitions`, `problemMatchers` | 작업 종류와 출력 해석 규칙 | `Tasks` |
| `views` | 사이드 바·패널에 들어가는 트리 뷰 | 탐색기 섹션, 하단 패널 탭 |
| `viewsContainers` | 활동 표시줄의 새 아이콘과 사이드 바 | `ActivityBar` |
| `statusBarItems` | 상태 표시줄 항목 (정적인 것만, 동적인 것은 API로) | 상태 표시줄 |
| `walkthroughs` | 시작 페이지에 보이는 안내 단계 | `WelcomePage` |
| `fileAssociations` | 특정 파일을 플러그인 에디터로 열기 | 커스텀 에디터 (6.8) |

**VS Code와의 차이**: 구문 강조는 TextMate(`.tmLanguage`) 대신 KSyntaxHighlighting XML을 씁니다. 플러그인 도구(`ryte-plugin convert-grammar`)로 TextMate 문법 일부를 변환할 수 있게 하는 것을 목표로 합니다.

### 5.1 `when` 조건

VS Code와 같은 문법의 조건식을 지원합니다.

```
editorTextFocus && resourceLangId == python && !inDebugMode
explorerResourceIsFolder
resourceExtname =~ /\.(md|markdown)$/
config.helloWorld.enabled
```

RYTE가 제공하는 컨텍스트 키: `editorTextFocus`, `editorHasSelection`, `editorLangId`, `resourceLangId`, `resourceExtname`, `resourceFilename`, `explorerViewletFocus`, `explorerResourceIsFolder`, `terminalFocus`, `inDebugMode`, `gitOpenRepositoryCount`, `isWindows`, `isMac`, `config.<설정 키>`. 플러그인은 `ryte.commands.executeCommand('setContext', key, value)`로 자기 키를 만들 수 있습니다.

---

## 6. 스크립트 플러그인

### 6.1 실행 방식

```
┌──────────────────────┐   JSON-RPC (로컬 소켓)   ┌──────────────────────────┐
│ RYTE (Qt, C++)       │ <──────────────────────> │ ryte-pluginhost          │
│ - PluginManager      │                          │ - JavaScript 엔진 (QJS)  │
│ - PluginApiBridge    │                          │ - 플러그인 A, B, C ...   │
└──────────────────────┘                          └──────────────────────────┘
```

- 언어: **JavaScript (ES2020+)**. 엔진은 Qt의 `QJSEngine`을 씁니다(Qt Qml 모듈 — 빌드에 추가하려면 별도 허락 필요).
- 플러그인 호스트는 RYTE가 필요할 때 띄우는 별도 프로세스 하나이며, 모든 스크립트 플러그인이 그 안에서 돌아갑니다.
- RYTE와 호스트는 LSP처럼 JSON-RPC 2.0 메시지를 주고받습니다. 그래서 나중에 **다른 언어로 만든 외부 플러그인**(Python, Rust 등 아무 실행 파일)도 같은 프로토콜로 붙일 수 있습니다(`"main": "native/..."`, `"runtime": "external"`).
- 호스트가 죽으면 RYTE가 알림을 띄우고 최대 3번까지 다시 시작합니다. 특정 플러그인이 5초 넘게 응답하지 않으면 *Hello World 플러그인이 응답하지 않습니다 — 기다리기 / 끄기*를 보여 줍니다.
- TypeScript는 개발 도구(`ryte-plugin build`)로 JS로 바꿔서 배포합니다.

### 6.2 진입점

```js
// main.js
/** @param {ryte.PluginContext} context */
export function activate(context) {
  const disposable = ryte.commands.registerCommand('helloWorld.sayHello', async () => {
    const greeting = ryte.workspace.getConfiguration('helloWorld').get('greeting');
    const name = await ryte.window.showInputBox({ prompt: ryte.l10n.t('Your name?') });
    if (name) {
      ryte.window.showInformationMessage(`${greeting}, ${name}!`);
    }
  });
  context.subscriptions.push(disposable);
}

export function deactivate() {
  // 정리 작업. context.subscriptions 는 RYTE가 알아서 dispose 합니다.
}
```

### 6.3 활성화 이벤트

| 이벤트 | 언제 |
|---|---|
| `onStartupFinished` | RYTE 시작이 끝난 뒤 (시작 속도에 영향 없음) |
| `*` | 바로 (권장하지 않음, 관리자에 경고 표시) |
| `onCommand:<id>` | 명령을 처음 실행할 때 |
| `onLanguage:<langId>` | 그 언어 파일을 처음 열 때 |
| `workspaceContains:<glob>` | 워크스페이스에 맞는 파일이 있을 때 (예: `**/Cargo.toml`) |
| `onView:<viewId>` | 뷰를 처음 펼칠 때 |
| `onFileSystem:<scheme>` | 그 스킴의 파일을 열 때 |
| `onDebug`, `onDebugResolve:<type>` | 디버깅을 시작할 때 |
| `onUri` | `ryte://<플러그인 id>/...` 링크를 열 때 |

`contributes.commands`에 있는 명령은 `onCommand`가 자동으로 추가됩니다(VS Code와 같음).

### 6.4 API 개요 (`ryte` 네임스페이스)

VS Code의 `vscode` 네임스페이스와 이름과 모양을 맞춥니다. 모든 비동기 함수는 `Promise`를 돌려주고, 등록 함수는 `Disposable`을 돌려줍니다.

| 네임스페이스 | 주요 기능 |
|---|---|
| `ryte.commands` | `registerCommand`, `executeCommand` (RYTE 내장 명령도 ID로 실행), `getCommands` |
| `ryte.window` | `showInformationMessage` / `Warning` / `Error` (RYTE 토스트), `showQuickPick` (명령 팔레트 UI), `showInputBox`, `showOpenDialog`, `createOutputChannel` (출력 패널), `createStatusBarItem`, `createTerminal`, `activeTextEditor`, `onDidChangeActiveTextEditor`, `withProgress`, `createTreeView`, `createWebviewPanel` |
| `ryte.workspace` | `workspaceFolders`, `getConfiguration`, `onDidChangeConfiguration`, `openTextDocument`, `findFiles`, `fs` (읽기/쓰기/감시), `applyEdit`, `onDidSaveTextDocument`, `onDidOpenTextDocument`, `createFileSystemWatcher` |
| `ryte.editor` (`TextEditor`) | `document`, `selections`, `edit(builder => ...)`, `insertSnippet`, `revealRange`, `setDecorations` (색, 배경, 줄 끝 텍스트, 거터 아이콘) |
| `ryte.languages` | `registerCompletionItemProvider`, `registerHoverProvider`, `registerDefinitionProvider`, `registerCodeActionsProvider`, `registerCodeLensProvider`, `registerInlayHintsProvider`, `registerDocumentFormattingEditProvider`, `registerDocumentSymbolProvider`, `createDiagnosticCollection` (문제 패널, 파일 이름 빨강/노랑 표시와 연결), `setLanguageConfiguration` |
| `ryte.debug` | `startDebugging`, `registerDebugConfigurationProvider`, `activeDebugSession`, `onDidStartDebugSession` |
| `ryte.tasks` | `registerTaskProvider`, `executeTask` |
| `ryte.scm` / `ryte.git` | Git 상태 읽기, 커밋 메시지 입력란 접근, 소스 제어 공급자 등록 |
| `ryte.env` | `appName`, `appVersion`, `language` (UI 언어), `clipboard`, `openExternal`, `os` |
| `ryte.l10n` | `t('문자열')` — `l10n/bundle.<lang>.json` 에서 번역 |
| `ryte.theme` | 현재 테마 색 읽기 (`getColor('accent')`), `onDidChangeTheme` |

플러그인 간 통신: `activate()`가 돌려준 객체를 다른 플러그인이 `ryte.plugins.getPlugin('id').exports`로 받습니다.

### 6.5 플러그인 상태 저장

- `context.globalState` / `context.workspaceState` — 키-값 저장 (JSON).
- `context.secrets` — 토큰 같은 비밀 값. Windows 자격 증명 관리자 / macOS 키체인에 저장합니다.
- `context.storagePath`, `context.globalStoragePath` — 플러그인 전용 폴더.

### 6.6 데이터 이동 방식

에디터 문서는 처음 열 때 전체 텍스트를 호스트에 보내고 이후에는 바뀐 부분(증분)만 보냅니다(LSP의 `didChange`와 같은 방식). 큰 파일(설정 `plugins.maxDocumentSizeMB`, 기본 10MB)은 플러그인에 보내지 않습니다.

### 6.7 웹뷰

복잡한 UI는 웹뷰 패널(HTML/CSS/JS)로 만듭니다. RYTE의 기존 웹 뷰(WebView2 / WKWebView / Qt WebEngine)를 그대로 쓰고, `postMessage`로 플러그인과 통신합니다. 웹뷰에는 RYTE 테마 색이 CSS 변수(`--ryte-accent` 등)로 들어가서 RYTE 스타일과 어울리게 만들 수 있습니다.

### 6.8 커스텀 에디터

`fileAssociations` + `registerCustomEditorProvider`로 특정 확장자를 웹뷰 기반 에디터로 열 수 있습니다(예: `.drawio` 편집기). RYTE의 기존 에디터 탭(`EditorTab`) 안에 들어갑니다.

---

## 7. 권한과 보안

### 7.1 권한 목록

| 권한 | 허용 내용 |
|---|---|
| (없음) | 명령 등록, UI 표시, 열린 문서 읽기, 자기 설정·저장소 |
| `workspace.read` | 워크스페이스 파일 읽기, 검색 |
| `workspace.write` | 워크스페이스 파일 쓰기, 삭제 |
| `filesystem` | 워크스페이스 밖 파일 접근 |
| `network` | HTTP 요청 (`ryte.net.fetch`) |
| `process` | 외부 프로그램 실행, 터미널 만들기 |
| `clipboard` | 클립보드 읽기 (쓰기는 기본 허용) |
| `native` | `native/` 폴더의 실행 파일 실행 |

- 설치할 때 권한 목록을 보여 주고 동의를 받습니다. 업데이트에서 권한이 늘면 다시 묻습니다.
- 선언하지 않은 API를 부르면 오류를 던지고 출력 패널 *플러그인* 채널에 기록합니다.
- 호스트 프로세스 안의 JS에는 `require('fs')` 같은 Node API가 없습니다. 파일·네트워크·프로세스는 모두 권한 검사를 거치는 `ryte.*` API로만 접근합니다.

### 7.2 신뢰

- 워크스페이스 플러그인(`.ryte/plugins`)은 그 폴더를 신뢰한다고 한 뒤에만 켭니다.
- 플러그인 관리자에서 *제한 모드*를 켜면 권한이 필요한 플러그인을 모두 끕니다.
- 서명: 공식 저장소에서 받은 `.rytex`는 서명을 확인하고, 직접 넣은 파일은 *확인되지 않은 플러그인* 표시를 붙입니다.

---

## 8. 번역 (10개 언어)

- 매니페스트의 `%키%` 문자열은 `l10n/ryte-plugin.<lang>.json`에서 찾습니다.
- 코드의 `ryte.l10n.t('Hello {0}', name)`은 `l10n/bundle.<lang>.json`에서 찾습니다.
- 언어 코드는 RYTE와 같습니다: `ko`, `en`, `ja`, `zh_CN`, `zh_TW`, `es`, `fr`, `de`, `ru`, `pt_BR`. 번역이 없으면 영어(`en` 또는 원문)를 씁니다.
- `ryte-plugin check`가 빠진 번역을 알려 줍니다(RYTE의 `scripts/translations.py check`와 같은 역할).

```jsonc
// l10n/ryte-plugin.ko.json
{
  "displayName": "헬로 월드",
  "description": "인사하는 예제 플러그인",
  "command.sayHello": "인사하기",
  "config.greeting": "인사말"
}
```

---

## 9. 플러그인 관리자 UI

활동 표시줄에 **플러그인** 아이콘(Ctrl+Shift+X)을 추가합니다.

- **설치됨**: 켜기/끄기, 워크스페이스에서만 끄기, 제거, 업데이트, 설정 열기, 단축키 보기, 권한 보기.
- **추천**: 열린 파일 종류에 맞는 플러그인 (예: `.rs` → Rust 플러그인).
- **둘러보기**: 공식 저장소 검색 (나중 단계).
- **파일에서 설치…**: `.rytex` 선택. 파일을 RYTE 창에 끌어다 놓아도 설치됩니다.
- 상세 페이지: README, 변경 기록, 기여 내용(명령·설정·단축키 목록), 권한, 활성화 시간, 오류 로그.
- 각 플러그인의 활성화 시간을 측정해서 *시작을 느리게 하는 플러그인*을 표시합니다.

명령 팔레트 명령: *플러그인: 설치*, *플러그인: 모든 플러그인 끄기*, *플러그인: 다시 불러오기*, *플러그인: 플러그인 폴더 열기*, *플러그인: 새 플러그인 만들기*, *개발자: 플러그인 호스트 다시 시작*.

---

## 10. 추가할 설정

`scripts/settings_schema.py`에 새 범주 **Plugins** 로 넣습니다.

| 키 | 기본값 | 설명 |
|---|---|---|
| `plugins.enabled` | `true` | 플러그인 시스템 전체 사용 |
| `plugins.autoUpdate` | `false` | 플러그인 자동 업데이트 (다운로드이므로 기본 꺼짐) |
| `plugins.autoCheckUpdates` | `true` | 업데이트 확인만 |
| `plugins.hotReload` | `true` | `plugins` 폴더가 바뀌면 바로 다시 불러오기 |
| `plugins.workspacePlugins` | `"ask"` | `.ryte/plugins` 처리: `ask` / `always` / `never` |
| `plugins.restrictedMode` | `false` | 권한이 필요한 플러그인 끄기 |
| `plugins.unresponsiveTimeout` | `5000` | 응답 없음 판정 시간(ms) |
| `plugins.maxDocumentSizeMB` | `10` | 이보다 큰 문서는 플러그인에 보내지 않음 |
| `plugins.showActivationTime` | `false` | 상태 표시줄에 플러그인 활성화 시간 표시 |
| `plugins.recommendations` | `true` | 파일 종류에 맞는 플러그인 추천 |

---

## 11. 패키징과 개발 도구

`ryte-plugin` 명령줄 도구 (RYTE와 함께 배포):

| 명령 | 하는 일 |
|---|---|
| `ryte-plugin new <이름>` | 템플릿 생성 (JS / TS / 선언형 / 테마 / 언어 지원) |
| `ryte-plugin check` | 매니페스트 검사, 빠진 번역, 사용하지 않는 권한, `engines` 확인 |
| `ryte-plugin build` | TypeScript 변환, 번들링 |
| `ryte-plugin pack` | `.rytex` 만들기 (`.rytexignore` 반영) |
| `ryte-plugin convert-grammar` | TextMate 문법 → KSyntaxHighlighting XML (가능한 범위) |
| `ryte-plugin convert-vscode <폴더>` | VS Code 테마·스니펫·언어 설정만 있는 확장을 RYTE 플러그인으로 변환 |

디버깅: RYTE를 `--plugin-dev <폴더>`로 실행하면 플러그인 호스트가 디버그 포트를 열고, RYTE 디버거로 `main.js`에 중단점을 걸 수 있습니다. `console.log`는 출력 패널 *플러그인: <이름>* 채널로 갑니다.

---

## 12. RYTE 내부 구현 계획

| 구성 요소 | 위치 (예정) | 역할 |
|---|---|---|
| `PluginManifest` | `src/plugins/PluginManifest.*` | `ryte-plugin.json` 파싱·검증, `%키%` 번역 |
| `PluginManager` | `src/plugins/PluginManager.*` | 폴더 검색·감시, `.rytex` 풀기, 의존성 순서, 켜기/끄기, 활성화 이벤트 처리 |
| `ContributionRegistry` | `src/plugins/Contributions.*` | 선언형 기여를 기존 `Settings`, `Keybindings`, `ThemeManager`, `Snippets`, `Languages`, `LanguageServers`, `Tasks`에 등록·해제 |
| `WhenContext` | `src/plugins/WhenContext.*` | `when` 조건식 파서와 컨텍스트 키 |
| `PluginHostConnection` | `src/plugins/PluginHost.*` | 호스트 프로세스 실행, JSON-RPC, 재시작, 응답 없음 감지 |
| `PluginApiBridge` | `src/plugins/PluginApi*.cpp` | RPC 요청을 RYTE 기능 호출로 바꾸고 권한 검사 |
| `ryte-pluginhost` | `src/pluginhost/` (별도 실행 파일) | `QJSEngine`, `ryte` API의 JS 쪽, 모듈 로더 |
| `PluginsPanel` | `src/ui/PluginsPanel.*` | 플러그인 관리자 UI |

핫 리로드를 위해 모든 등록은 **해제 가능**해야 합니다. 지금 RYTE의 `Settings`, `Keybindings`, `Snippets`, 테마 목록은 정적으로 한 번 불러오므로, 플러그인 출처별로 추가·제거할 수 있게 바꿔야 합니다.

---

## 13. 단계별 로드맵

| 단계 | 내용 |
|---|---|
| **P1 — 선언형 플러그인** | 매니페스트, `plugins` 폴더 감시·핫 리로드, `.rytex`, 테마·스니펫·언어·문법·단축키·설정·LSP 서버 기여, 10개 언어 번역, 플러그인 관리자(설치됨 목록) |
| **P2 — 스크립트 플러그인** | 플러그인 호스트, 활성화 이벤트, `commands` / `window` / `workspace` / `editor` / `l10n` API, 권한, 출력 채널 |
| **P3 — 언어 기능 API** | 완성, 호버, 진단, 코드 액션, 코드 렌즈, 인레이 힌트, 서식, 장식(decorations), 작업·문제 매처 |
| **P4 — UI 확장** | 트리 뷰, 활동 표시줄 컨테이너, 웹뷰, 커스텀 에디터, 상태 표시줄 항목 |
| **P5 — 생태계** | `ryte-plugin` 도구, VS Code 변환기, 공식 저장소·검색·자동 업데이트, 서명 |

---

## 14. 예제: 선언형 테마 플러그인

```
ocean-theme/
├── ryte-plugin.json
└── themes/ocean.json
```

```jsonc
{
  "id": "someone.ocean-theme",
  "name": "ocean-theme",
  "displayName": "Ocean Theme",
  "version": "1.0.0",
  "publisher": "someone",
  "engines": { "ryte": "^0.9.0" },
  "categories": ["Themes"],
  "contributes": {
    "themes": [ { "id": "ocean", "label": "Ocean", "path": "themes/ocean.json" } ]
  }
}
```

이 폴더를 `plugins`에 넣으면 RYTE를 다시 시작하지 않아도 테마 목록에 *Ocean*이 나타납니다.
