# RYTE Workspace 전환 계획과 진행 상태

> Historical development notes. For current usage, see the [documentation index](../README.md).

"RYTE Workspace 중심 통합 개발·디자인 플랫폼" 요구사항을 기존 코드 위에 안전하게 쌓기 위한 문서입니다.
**완료**는 코드와 테스트로 확인한 것만 적습니다. 화면만 있고 동작하지 않는 기능은 만들지 않습니다.

## Phase 1 — 기존 구조 분석 (완료)

| 항목 | 지금 상태 | 재사용 |
|---|---|---|
| Qt / C++ | Qt 6.7 이상(CI 6.8.3, 개발 PC 6.11), C++20, CMake + Ninja 프리셋(`debug`, `release`, `macos-universal`) | 그대로 |
| UI 구조 | `MainWindow`(기능별 `MainWindow*.cpp` 40여 개, 합계 약 1만 7천 줄), 편집기 그룹·탭(`EditorTab` 상속), 활동 막대 + 사이드 패널, 하단 패널, `ThemeManager` 테마·아이콘 | Studio는 이 구조의 탭·패널로 붙입니다 |
| 시작 화면 | `WelcomePage`(탭) → **Workspace Home**으로 확장 | 확장함 |
| 프로젝트·탐색기 | 폴더 = 프로젝트, 멀티 루트 `.code-workspace`(`core/Workspace`), `explorer/`, 최근 폴더(QSettings `recentFolders`), 세션 복원 | `.ryproj`가 이 위에 얹힙니다 |
| 편집기 | `CodeEditor`(KSyntaxHighlighting + TextMate), LSP(`lsp/`), 오프라인 자동완성 엔진(`completion/`, 0.21.0) | Code Studio 그대로 |
| AI | `ai/`: 공급자 추상화(Anthropic·OpenAI 호환), 채팅 패널, 도구·권한·변경 기록·롤백(0.21.0), MCP, 스킬 | Studio별 채팅의 공통 서비스 |
| 빌드·디버그 | 작업·실행(`ProjectTools`), DAP 디버거(`debug/`), 문제 패널·문제 매처 | 그대로 |
| 리버싱 | `reverse/`: ELF·PE·Mach-O 파서, Capstone 디스어셈블리, CFG, Ghidra 디컴파일러(F5), JAR 디컴파일, 어셈블리·메모리 레이아웃(0.22.0) | 그대로 |
| 데이터·미디어 뷰어 | 이미지, SVG, PDF, 폰트, 오디오·영상 재생, 헥스, CSV 표, JSON 트리, SQLite, HTML·Markdown·셰이더 미리보기 | Designer Studio 출발점(대부분 **보기 전용**) |
| 터미널·Git | `terminal/`(PTY), `git/`(그래프, 리베이스, GitHub) | 그대로 |
| 확장 | `extensions/` + 별도 프로세스 `ryte-exthost`(QuickJS), VS Code 스타일 API, `.rytex`·`.vsix` | Plugin SDK의 기반 |
| 설정 | `scripts/settings_schema.py` → `resources/settings/schema.json`, 10개 언어 | 그대로 |
| 테스트·CI | `tests/`(Qt Test 12개 대상), GitHub Actions(macOS·Windows·Debian, 크로스 빌드) | 새 모듈마다 테스트 추가 |
| **Android SDK·ADB·Logcat** | **없음** (프롬프트의 가정과 다름) | 새로 만들어야 합니다 |
| **"RYTE IDE"라는 이름** | **없음**: 제품명은 이미 RYTE | 리브랜딩할 이름이 없습니다 |

### 호환성 위험

- 설정·세션 경로 `korscripterdev/RYTE`(QSettings, AppData)와 `settings.json` 키는 **바꾸지 않습니다**. 바꾸면 사용자 데이터가 사라집니다.
- 실행 파일 이름 `RYTE`, 터미널판 `ryte`, 번들 ID, 설치 경로도 유지합니다.
- `.code-workspace`와 폴더 열기는 그대로 동작해야 하며, `.ryproj`는 그 위에 **선택적으로** 얹습니다.

## Phase 2 — 리브랜딩 (확인 완료, 바꿀 것 없음)

창 제목, 시작 화면, 정보 창, 설치 프로그램, 앱 메타데이터 모두 이미 "RYTE"입니다. 사용자 데이터 경로는 그대로 둡니다.

## Phase 3 — Workspace Home과 `.ryproj` (구현·테스트 완료)

- **Workspace Home**: 시작 탭. 새 프로젝트(템플릿: 빈 프로젝트, C++/CMake, Python, 웹 페이지), 프로젝트 열기(`.ryproj`), 폴더·파일 열기, 이전 작업 복원, 최근 프로젝트 검색, 설정, 확장, 설정 마법사, 런처.
- **시작 동작**(설정 › 워크벤치 › 시작): Workspace Home / 마지막 프로젝트 / Code Studio(빈 편집기) / 지정한 프로젝트(`workbench.startupProject`). 기존 "세션 복원"은 기본값 그대로 켜져 있어 업그레이드한 사용자의 동작은 바뀌지 않습니다.
- **`.ryproj`**: `src/project/RyProject.{h,cpp}`, 테스트 `tests/tst_project.cpp`(생성·저장·열기·다시 열기·마이그레이션·악성 입력·기존 폴더 변환).
- **파일 연결**: macOS(`UTExportedTypeDeclarations` + 문서 형식 Owner), Windows(파일 연결 대화상자 목록), Linux(.deb의 MIME 형식 `application/x-ryte-project`).

### `.ryproj` 형식 (formatVersion 1)

```json
{
    "formatVersion": 1,
    "id": "2d4e…-uuid",
    "name": "My Game",
    "type": "game",
    "studios": { "code": true, "dev": false, "designer": false },
    "paths": { "sources": ["src"], "scenes": [], "assets": ["assets"], "docs": ["docs"] },
    "build": { "windows": {}, "macos": {}, "linux": {}, "android": {} },
    "plugins": [ { "id": "publisher.name", "version": "1.0.0" } ],
    "dependencies": []
}
```

- **읽을 때 검증**
  - 1MB 제한, JSON 객체가 아니면 거부, 이름 필수.
  - 더 새로운 형식 버전은 거부합니다.
  - 경로는 프로젝트 안 상대 경로만 받습니다. 절대 경로, 드라이브 문자, `..`, 바깥을 가리키는 심볼릭 링크는 버리고 경고합니다.
  - 비밀 값처럼 보이는 키(password, secret, token, apiKey, privateKey, credential)는 읽지도 쓰지도 않습니다.
  - 모르는 키는 보존합니다.
- **마이그레이션**: 예전 형식은 메모리에서 바꾼 뒤, 원본을 `<이름>.ryproj.v<옛 버전>.bak`으로 복사하고 나서 원자적으로(`QSaveFile`) 저장합니다.
- **신뢰**: 열기만으로는 아무것도 실행·설치하지 않습니다. `plugins`는 목록만 알려 주고, `build`는 사용자가 실행할 때까지 데이터일 뿐입니다.
- **사용자별 상태**: UI 배치, AI 대화, 캐시, 백업, 롤백 기록은 `.ryproj`에 넣지 않습니다(기존대로 앱 데이터 폴더, 앞으로는 `.ryte/`).
- **기존 폴더 변환**: *파일 › 프로젝트: 이 폴더의 .ryproj 만들기*. `.ryproj` 하나만 새로 쓰고, 이미 있으면 거부합니다.

### `.rypack` 형식 (formatVersion 1, 구현·테스트 완료: `src/project/RyPack.{h,cpp}`)

```
"RYPACK" 0x00 0x01 | 매니페스트 길이 (uint32, big endian) | 매니페스트 JSON | 파일 데이터
매니페스트: { "formatVersion": 1, "name", "files": [ { "path", "size", "sha256" } ] }
파일 데이터: 매니페스트 순서대로, 파일마다 최대 1MB 조각의 zlib 블록(uint32 길이 + qCompress)
```

- ZIP 대신 단순한 자체 컨테이너: 외부 라이브러리 없이 Qt의 zlib만 쓰고, 항목 종류가 "일반 파일" 하나뿐이라 심볼릭 링크·권한 비트·장치 파일 같은 항목이 존재할 수 없습니다.
- **내보내기**: 스냅샷과 같은 파일 목록(`.git`·`.ryte`·빌드 결과물·의존성 폴더·심볼릭 링크 제외)에서 비밀처럼 보이는 파일(`.env`, `.env.*`(예시 파일 제외), `*.pem`·`*.key`·`*.p12`·`*.pfx`·`*.jks`·`*.keystore`·`*.ppk`, `id_rsa*` 등, `.npmrc`·`.pypirc`·`.netrc`·`.git-credentials`·`credentials.json`·`secrets.json`)과 다른 `.rypack`을 빼고, 목록·크기·제외 항목을 먼저 보여 줍니다. 쓰는 동안 바뀐 파일은 해시가 맞지 않아 실패합니다(원자적 쓰기).
- **가져오기**
  - 매니페스트 32MB·파일 20만 개 제한, 더 새 형식 거부.
  - 경로 하나라도 안전하지 않으면 전체 거부: 절대 경로, `..`, `\`, 드라이브 문자, NUL, `.git/`·`.ryte/` 아래, 대소문자만 다른 중복.
  - 파일·전체 크기는 *설정 › 워크벤치*의 스냅샷 제한(기본 200MB / 2048MB)을 그대로 씁니다.
  - 압축 폭탄: 블록이 주장하는 원래 크기(최대 1MB, 남은 크기 이하)를 압축 해제 전에 확인.
  - 대상 폴더 안의 임시 폴더에 모두 풀고 SHA-256을 확인한 뒤에만 옮깁니다. 실패하면 대상은 그대로입니다.
  - 대상 경로 중간에 심볼릭 링크·정션이 있으면 거부, 덮어쓸 파일은 먼저 목록으로 묻습니다. 실행 권한은 붙지 않고, 아무것도 실행하지 않습니다.

## Phase 5 — Studio별 AI 채팅 (구현 완료)

- `AiChatPanel::setStudio()`: Studio가 바뀌면 지금 채팅을 저장하고 그 Studio의 마지막 채팅을 엽니다. 채팅 파일에 `studio`가 기록되고, 기록 화면은 현재 Studio만 보여 주며 검색·이름 바꾸기·삭제가 됩니다.
- 컨텍스트 어댑터: `MainWindowAi`가 활성 탭에서 `studioContext`(UI 디자인 JSON + 선택 요소, 또는 그림 크기·색·레이어·프레임)를 채웁니다.
- Dev Studio: 도구 `ui_apply`(`UiDocument::applyChanges` — add/update/remove/screen, 전부 아니면 무적용). 먼저 dry run으로 바뀔 내용을 보여 주고, `ai.permissions.editFile` 권한에 따라 묻고 적용, 실행 취소 한 단계.
- Designer Studio: 조언만. 그리는 도구는 주지 않고, 시스템 프롬프트에 "편집했다고 말하지 말 것"을 넣었습니다.
- 확인: 가짜 OpenAI 호환 서버로 "둥근 버튼에 파란 그라데이션" 요청 → `ui_apply` 호출 → 캔버스에 버튼 추가까지 앱에서 확인.

## Phase 4 — Studio (완료)

- 상단 Code / Dev / Designer, Studio별 마지막 탭 기억(상태 유지), 기본 단축키 **Ctrl+Alt+1/2/3**(키보드 단축키에서 바꿀 수 있음).
- **Studio를 새 창으로**: *Studio: 새 창에서 Dev(Designer) Studio 열기* → `RYTE --new-window --studio dev <프로젝트>`. 창마다 독립 프로세스라 서로 막지 않습니다.
- **파일 종류별 자동 선택**(`workbench.studioFollowsFile`): 그림·글꼴·소리·영상·3D·도면 → Designer, `.ryui`·`.ryflow` → Dev.
- 알려진 한계: 한 창 안에서 Studio 둘을 동시에 띄우는 분할은 기존 편집기 그룹 분할로 대신합니다.

## Phase 6 — Visual UI Designer (완료)

- 그라데이션, 그림자, AI 변경 세트, 다중 선택, 정렬·균등 배치, 가로/세로/격자 배치, 앵커(반응형), **중첩 레이아웃 컨테이너**(행/열/줄바꿈, 간격·안쪽 여백, 편집할 때마다 자동 배치, 순환 부모 차단), **여러 화면과 화면 간 이동**(요소의 `link` → 같은 폴더의 다른 `.ryui`; 미리 보기·HTML은 연결된 화면까지 함께 내보냄, React `onNavigate`, QML `navigate` 신호), 내보내기 **HTML · QML · React(JSX)**.
- 테스트: `tst_assets`의 `uiLayoutAndExport`, `uiContainersAndScreens`(qmllint 통과, `qml` 실행 확인).
- 알려진 한계: HTML·React는 컨테이너를 계산된 절대 위치로 내보냅니다(flex가 아님). QML 그라데이션은 네 방향으로 반올림. JSX는 문법 검사 도구가 없어 문자열 검사로만 확인했습니다.

## Phase 7 — Pixel Studio (완료)

- 레이어(불투명도·혼합 7종), 프레임, 어니언 스킨, 재생, 스프라이트 시트, GIF 내보내기·**가져오기**(모든 프레임, 속도), `.rypix`, 픽셀 브러시와 **부드러운 브러시**(안티앨리어싱), 펜 압력, 사각형·**올가미**·**마법봉**(허용 오차, 연속/전체) 선택과 Shift 추가·반전, 이동, 클립보드, 뒤집기·회전, **자유 변형**(배율·임의 각도, 선명/부드럽게), **사진 보정**(밝기·대비·채도, 반전, 흑백, 흐림 — 실시간 미리 보기), **팔레트 파일**(GIMP `.gpl`, JASC `.pal`, `.hex`), 캔버스 크기.
- 선택은 임의 모양(`QRegion`)이고 모든 연산이 그 모양 안에서만 바뀝니다(`PixelOps`, 테스트 `pixelRegionsAndAdjustments`).
- 알려진 한계: 레이어 마스크는 없습니다(텍스트는 Phase 11의 사진 메뉴에 추가).

## Phase 8 — Dev Studio 런타임: 흐름(Flow) (완료)

- **공통 중간 표현**(`src/studio/Flow.{h,cpp}`, `.ryflow`): 단계(start, print, set, if, while, end)와 이름 있는 출구(next, then/else, loop/done)의 그래프. 노드 편집기·블록 보기·코드 내보내기가 모두 이 하나를 씁니다.
- **식**: Python 문법의 부분집합(정수/실수 구분, `//`·`%`의 Python식 내림, 반올림은 짝수 쪽, `and`/`or`는 피연산자 반환, 문자열 연산, `len str int float round abs min max`). 결과 표시도 Python `print`와 같습니다(`3.0`, `0.30000000000000004`).
- **실행기**: 한 단계씩, 중단점, 변수 보기, 무한 루프 한도(10만 단계), 오류가 난 단계 강조.
- **노코딩·블록**: 같은 그래프를 if/then/else·while 블록으로 구조화해 보여 주고, 구조로 표현할 수 없는 그래프(루프 몸통 한가운데로 뛰어들기 등)는 이유를 알려 줍니다.
- **코드 내보내기**: Python 스크립트. 테스트가 RYTE 실행기 출력과 `python3`로 실행한 출력이 같음을 확인합니다(`flowProgram`).
- 알려진 한계: 디버거는 흐름 편집기 안의 자체 디버거입니다(DAP 연결 아님). 단계 종류는 여섯 가지(입력, 목록, 함수 호출 없음).

## Phase 9 — 스냅샷·Recovery Center (완료)

- 콘텐츠 주소 저장, 원자적 쓰기, 복원 전 안전 스냅샷, 손상 검사, 자동 스냅샷 정리.
- **AI 변경 기록 통합**: AI 채팅이 이 프로젝트에서 바꾼 파일이 스냅샷과 같은 타임라인에 시간순으로 나오고, 전후 비교와 되돌리기(이후 다시 바뀐 파일은 확인 후)를 합니다.
- **원격(폴더) 백업**: 클라우드 동기화 폴더·네트워크 공유·디스크로 증분 백업(객체는 내용 해시 이름이라 새것만 복사), 자동 스냅샷 뒤 자동 백업(`snapshots.backupFolder`), 가져올 때 모든 객체의 SHA-256과 스냅샷 JSON을 확인(변조·불완전한 스냅샷 제외). 테스트 `snapshotBackup`.
- 알려진 한계: 클라우드 서비스 API에 직접 올리지 않습니다(동기화 폴더를 씀).

## Phase 10 — 3D, CAD, 문서, 시트, 프레젠테이션, 영상, 오디오 (완료)

외부 라이브러리 없이 구현했습니다(라이선스 검토 대상 없음). ZIP·DEFLATE(`src/core/Zip.cpp`, puff 방식), OLE 복합 파일, XML은 Qt로 읽습니다. 압축 폭탄(크기·비율), 경로, CRC-32를 검사합니다.

| 형식 | 미리보기 | 읽기 | 편집 | 원본 저장 | 내보내기 | 서식 보존 |
|---|---|---|---|---|---|---|
| DOCX | ✔ | 텍스트·제목·굵게/기울임/밑줄·목록·표 | ✘ | ✘ | Markdown, HTML | 부분(그림·쪽 배치 없음) |
| HWPX | ✔ | 텍스트·표 | ✘ | ✘ | Markdown, HTML | 텍스트만 |
| HWP 5 | ✔ | 텍스트(표는 문단으로) | ✘ | ✘ | Markdown, HTML | 텍스트만, 암호·배포용 문서 거부 |
| XLSX | ✔ | 모든 시트(5000행 × 200열까지), 공유 문자열, 숫자, 참/거짓 | ✘ | ✘ | CSV | 값만(수식은 마지막 결과, 날짜는 숫자) |
| PPTX | ✔ | 슬라이드 순서대로 텍스트 | ✘ | ✘ | Markdown 개요 | 텍스트만 |
| OBJ · STL(텍스트/바이너리) · PLY(텍스트/바이너리 LE) | ✔ 회전·확대·와이어프레임 | 모양(꼭짓점·면) | ✘ | ✘ | PNG | 재질·텍스처 없음 |
| DXF(텍스트) | ✔ 이동·확대·레이어 | 선·원·호·폴리라인·타원·점·글자·레이어 색 | ✘ | ✘ | SVG, PNG | 해치·치수·블록은 그리지 않음(개수 표시) |
| WAV(PCM 8/16/24/32, float) | ✔ 파형 | ✔ | 구간 자르기 | ✔(잘라 낸 새 파일) | WAV | 무손실 |
| 기타 오디오·영상 | 재생, 파형 | RYTE 안(MediaCodec) | 정확한 구간 자르기 | 새 파일 | 쓸 수 있으면 원래 형식, 아니면 WAV·MP4 | 다시 인코딩 |

- 테스트: `zipAndOfficeFiles`(실제 형식대로 만든 DOCX·HWPX·HWP(OLE 미니 스트림)·XLSX·PPTX, 이 Mac에 있는 Apple의 실제 XLSX), `meshesAndDrawings`, `audioEditing`.
- 이 표는 읽기 전용 뷰어입니다. 편집기와 추가 형식은 Phase 11(설정 *오피스, 3D 및 CAD › 문서·시트·슬라이드·3D·CAD 편집*을 끄면 이 뷰어로 엽니다).

## Phase 11 — 편집기, 게임 엔진, 앱 실행, 확장 Studio API (완료)

모두 외부 라이브러리 없이 Qt만으로 구현했습니다(게임과 앱 스크립트는 Qt QML의 `QJSEngine`). 소리·영상은 RYTE와 함께 배포되는 Qt 미디어 백엔드로 RYTE 안에서 읽고 씁니다(0.25.0부터 ffmpeg 설치 불필요). DWG는 ODA File Converter 또는 LibreDWG가 설치되어 있을 때 씁니다.

| 형식 | 편집 | 원본 저장 | 내보내기 | 비고 |
|---|---|---|---|---|
| DOCX | ✔ 스타일·글꼴·목록·표·그림·링크·쪽 나누기 | ✔ | PDF, ODT, HTML, Markdown, 텍스트 | 머리글·바닥글·각주·주석은 읽지 않음, 변경 내용 추적은 삽입된 글을 그대로 받아들임 |
| DOC(Word 97–2003) · HWP · HWPX · RTF · ODT | ✔(텍스트와 구조) | ✘ 새 파일(DOCX) | 위와 같음 | `.doc`는 텍스트·표만(서식 없음). 실제 Word 97 문서 1개로 확인 |
| XLSX · XLSM | ✔ 수식 약 140개·서식·병합·차트·정렬·필터 | ✔ | CSV, TSV, HTML, 차트 PNG | 틀 고정은 파일에 저장되지만 화면 격자는 한 번에 스크롤. 피벗·조건부 서식·매크로 없음 |
| XLS(BIFF8) | ✔ | ✘ 새 파일(XLSX) | 위와 같음 | 값과 수식 결과만. 실제 `.xls` 파일로는 확인하지 못함 |
| PPTX | ✔ 레이아웃·테마·텍스트·도형·그림·노트·전환·슬라이드 쇼 | ✔ | PDF, PNG, Markdown | 애니메이션·차트·SmartArt 없음. 노트는 PPTX에 다시 쓰지 않음 |
| PPT(97–2003) | 텍스트만 | ✘ 새 파일(PPTX) | 위와 같음 | 실제 `.ppt` 파일로는 확인하지 못함 |
| glTF · GLB · OBJ · STL · PLY · .ryscene3d | ✔ 개체 변형·기본 도형·메시 도구 | ✔ | 각 형식 | 텍스처·애니메이션·스키닝 없음 |
| FBX(바이너리·ASCII) | ✔ | ✘ 새 파일 | GLB 등 | 메시와 변형만 |
| DXF | ✔ 그리기·스냅·수정·레이어·배열 | ✔(R12) | DWG, SVG, PNG, PDF | 해치·치수·블록은 그리지 않음 |
| DWG | 변환기 있으면 ✔ | 변환기로 | 위와 같음 | 이 PC에 변환기가 없어 실제 변환은 확인하지 못함 |
| WAV · MP3 · FLAC · OGG · M4A … | ✔ 파형·스펙트럼·효과·녹음 | ✔(WAV, MP3, M4A, FLAC; 쓸 수 없는 형식은 새 파일) | WAV, MP3, M4A, FLAC | 한 파일 편집기(멀티트랙 세션·실시간 이펙트 체인 없음) |
| `.ryvideo` | ✔ 트랙·클립·자르기·제목·효과·전환 | ✔ | MP4(H.264+AAC), GIF, PNG, 소리 파일 | RYTE 안에서 합성·인코딩(VideoCompositor·VideoRenderer). 실제 H.264 영상 내보내기와 프레임 순서를 테스트로 확인. WebM은 이 백엔드에 인코더가 없어 빠짐 |
| `.ryscene` | ✔ 개체·컴포넌트·비헤이비어·이벤트·스크립트·플레이 | ✔ | HTML5 한 파일 | `docs/GAME-ENGINE.md`. 회전 충돌·타일맵·파티클 없음 |
| `.ryui` 앱 실행 | ✔ 창 설정·앱/클릭 스크립트 | ✔ | (HTML·QML·React 내보내기는 Phase 6) | 스크립트는 HTML 내보내기에 들어가지 않음 |
| 그림(Pixel Studio) | ✔ 필터·보정·그라디언트·복구·텍스트·크기 | ✔ | PNG, GIF, .rypix | 최대 12000×12000. 레이어 마스크 없음 |

- **확장 Studio API**(`docs/EXTENSION-STUDIO-API.md`): 모든 편집기가 `Scriptable`(상태 JSON + 연산, 한 번 적용이 실행 취소 한 단계)을 구현하고, 확장은 `ryte.studio`로 읽기·변경, JavaScript 시트 함수, *Studio: 확장 도구 실행…* 도구, 변경 이벤트, 파일 생성·열기, Studio 전환, 창 스타일 시트·제목을 씁니다. 실제 앱에서 예제 확장으로 시트 함수(`=DOUBLE(A1)` → 42), 적용·상태·도구·이벤트·스타일 시트를 확인했습니다.
- **OS 파일 연결**: `.ryscene`, `.ryvideo`, `.ryscene3d`를 Windows(자기 형식은 기본 프로그램, 다른 프로그램이 이미 정했으면 건드리지 않음)·macOS(UTI)·Debian(MIME)에 추가. `.rypack`·`.rypix`·`.ryflow`·`.ryui`·`.ryproj`도 같은 방식.
- 테스트: `tst_office`(수식·XLSX/CSV/DOCX/PPTX 왕복·3D·FBX·도면·사진 필터·ZIP 쓰기, 선택: 실제 옛 Office 파일), `tst_media`(WAV·편집·레벨·시간/음높이·필터·다이내믹·노이즈 감소·효과·음량·동영상 프로젝트), `tst_game`(물리·비헤이비어·이벤트·생성·오류·악의적 장면).
- 알려진 한계: macOS·Debian에서는 아직 빌드하지 않았습니다. 위 표의 비고 외에, 오디오 재생·녹음 장치는 오프스크린 테스트에서 확인하지 못했습니다.

## 별도 — Android ADB·Logcat (완료)

- `src/android/`: adb 찾기(PATH, `ANDROID_HOME`, `ANDROID_SDK_ROOT`, Android Studio 기본 SDK 위치), 기기 목록(`adb devices -l` 해석), 실시간 logcat(threadtime 해석, 최소 수준·텍스트 필터, 수준별 색, 최근 2만 줄), APK 설치, 화면 캡처(사진 폴더에 저장 후 열기). 테스트 `androidAdb`.
- 알려진 한계: 이 개발 PC에는 adb가 없어 실제 기기와의 연결은 확인하지 못했습니다(출력 해석은 테스트로 확인).

## 진행 상태

| 단계 | 상태 |
|---|---|
| Phase 1 기존 구조 분석 | 완료 |
| Phase 2 리브랜딩 | 완료(바꿀 것 없음) |
| Phase 3 Workspace Home, `.ryproj`, `.rypack` | 완료 |
| Phase 4 Studio | 완료 |
| Phase 5 Studio별 AI 채팅 | 완료 |
| Phase 6 Visual UI Designer | 완료 |
| Phase 7 Pixel Studio | 완료 |
| Phase 8 Dev Studio 런타임(흐름) | 완료 |
| Phase 9 스냅샷·Recovery Center | 완료 |
| Phase 10 3D·CAD·문서·시트·프레젠테이션·영상·오디오 | 완료(형식별 지원 수준은 위 표) |
| Phase 11 편집기·게임 엔진·앱 실행·확장 Studio API | 완료(형식별 수준과 한계는 위 표) |
| 별도: Android ADB·Logcat | 완료 |
