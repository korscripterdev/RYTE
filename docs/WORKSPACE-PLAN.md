# RYTE Workspace 전환 계획과 진행 상태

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

## Phase 6 — Visual UI Designer (대부분 완료)

- 완료: 그라데이션 배경, 그림자, AI 변경 세트, 다중 선택과 함께 이동, 정렬·균등 배치, 가로/세로/격자 배치, 앵커(반응형 제약: left/right/center/stretch × top/bottom/center/stretch, `UiDocument::resizeScreen`), 반응형 HTML, QML(Qt Quick) 코드 내보내기(앵커·그라데이션·그림자 포함, qmllint·`qml` 실행 확인). 모델은 `UiDocument`의 순수 함수(`align`, `distribute`, `arrange`, `resizeScreen`, `toQml`)로 테스트합니다.
- 남은 것: 요소를 담는 실시간 레이아웃 컨테이너(중첩, 자동 줄 바꿈), 웹 프레임워크(React 등) 컴포넌트 내보내기, 여러 화면과 화면 간 이동. QML 그라데이션은 네 방향으로만 반올림됩니다.

## Phase 7 — Pixel Studio (대부분 완료)

- 완료: 레이어(보이기·이름·순서·불투명도·혼합 모드 7종), 프레임, 어니언 스킨, 재생, 스프라이트 시트, GIF 내보내기(자체 LZW 인코더, 프레임별 색표, 투명), `.rypix`, 브러시 크기와 펜 태블릿 압력(`QTabletEvent`), 사각형 선택·이동, 클립보드, 좌우/상하 뒤집기, 90° 회전, 캔버스 크기, 문서 전체 단위 실행 취소.
- 남은 것: 부드러운(안티앨리어싱) 페인트 브러시와 일반 사진 편집(밝기·대비·필터), 선택 영역 크기 조절·임의 각도 회전, 올가미·마법봉 선택, 팔레트 파일 가져오기, GIF 가져오기(지금은 첫 프레임만 이미지로 열림).

## Phase 9 — 스냅샷·Recovery Center (구현 완료)

- `src/project/Snapshots.{h,cpp}`: 콘텐츠 주소 저장(`objects/<sha256>`), 스냅샷 JSON, 원자적 쓰기, 복사 중 해시 재검사, 안전하지 않은 경로·id 거부, 손상 검사, 삭제 후 쓰지 않는 객체 정리, 자동 스냅샷 개수 제한(수동 체크포인트는 남김).
- 복원: 복원 직전 상태를 먼저 스냅샷으로 저장, 스냅샷에 없는 파일은 지우지 않음(목록으로 알림), 심볼릭 링크·바깥 경로·손상된 객체 거부.
- `src/project/RecoveryCenter.{h,cpp}`: 목록, 변경 트리, 비교, 복원, 체크포인트, 손상 검사. 작업은 백그라운드 스레드.
- 남은 것: AI 변경 기록(0.21.0)과 스냅샷 타임라인 통합, 원격 백업.

## 다음 단계

| 단계 | 내용 | 메모 |
|---|---|---|
| Phase 4 | ~~Studio 전환 틀~~ **완료**: 상단 Code/Dev/Designer, Studio별 마지막 탭 기억(상태 유지), `.ryui` → Dev 자동 선택, Dev Studio UI 디자이너, Designer Studio Pixel Studio (`src/studio/`, 테스트 `tst_assets`) | 남은 것: Studio별 독립 창·분할, 파일 형식별 자동 선택 확대, 사용자 단축키 기본값 |
| Phase 5 | ~~Studio별 AI 채팅~~ **완료** (위 참고) | |
| Phase 6 | Visual UI Designer **대부분 완료** (위 참고) | 남은 것: 중첩 레이아웃 컨테이너, 웹 프레임워크 내보내기, 여러 화면 |
| Phase 7 | Pixel Studio **대부분 완료** (위 참고) | 남은 것: 부드러운 브러시·사진 보정, 자유 변형, 올가미·마법봉 |
| Phase 8 | Dev Studio 런타임 — **시작 안 함** | 노코딩·블록·노드의 공통 중간 표현(그래프 IR), 실행기, 디버거 연결. 설계부터 필요하며 UI만 있는 가짜 화면은 만들지 않습니다 |
| Phase 9 | ~~스냅샷·Recovery Center~~ **완료** (위 참고) | |
| Phase 10 | 3D, CAD, 문서(HWP·DOCX), 시트, 프레젠테이션, 영상, 오디오 — **시작 안 함** | 형식마다 지원 수준(미리보기 → 읽기 → 편집 → 원본 저장 → 내보내기 → 서식 보존)을 표로 공개하고, 외부 라이브러리 라이선스를 먼저 검토합니다. 지금 있는 것은 기존 뷰어뿐(이미지·PDF·글꼴·오디오·영상 재생) |
| 별도 | Android SDK·ADB·Logcat | 지금은 없으므로 새 모듈로 만듭니다 |
