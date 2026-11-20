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

### `.rypack` 설계 (미구현)

- **ZIP 하나에 담는 것**: `.ryproj`와 `paths`가 가리키는 파일, 그리고 `rypack.json`(형식 버전, 파일 목록, SHA-256, 총 크기).
- **가져올 때 지킬 것**
  - 압축 해제 경로 검증: 절대 경로, `..`, 심볼릭 링크 항목 거부.
  - 항목·전체 크기와 개수 제한, 압축률 폭탄 검사.
  - 해시 검증, 대상 폴더가 비어 있지 않으면 덮어쓰기 확인.
  - 실행 권한 비트 제거.
- `.ryte/`와 비밀 파일(`.env` 등)은 기본으로 빼고, 내보내기 전에 목록을 보여 줍니다.

## 다음 단계 (미구현)

| 단계 | 내용 | 메모 |
|---|---|---|
| Phase 4 | ~~Studio 전환 틀~~ **완료**: 상단 Code/Dev/Designer, Studio별 마지막 탭 기억(상태 유지), `.ryui` → Dev 자동 선택, Dev Studio UI 디자이너, Designer Studio Pixel Studio (`src/studio/`, 테스트 `tst_assets`) | 남은 것: Studio별 독립 창·분할, 파일 형식별 자동 선택 확대, 사용자 단축키 기본값 |
| Phase 5 | Studio별 AI 채팅 | `AiChatPanel`을 컨텍스트 어댑터와 채팅 저장 위치(Studio별)로 나눕니다 |
| Phase 6 | Visual UI Designer | 새 모듈(`src/design/`), 캔버스 + 속성 편집 + 실행 취소 |
| Phase 7 | Image·Pixel·Paint Studio 기초 | 이미지 뷰어 재사용, `QTabletEvent` 입력 추상화 |
| Phase 8 | Dev Studio 런타임 | 노코딩·블록·노드의 공통 중간 표현 |
| Phase 9 | 스냅샷·Recovery Center | AI 변경 기록(0.21.0)과 파일 백업을 프로젝트 단위 스냅샷으로 확장, 콘텐츠 주소 저장 |
| Phase 10 | 3D, CAD, 문서(HWP·DOCX), 시트, 프레젠테이션, 영상, 오디오 | 형식마다 지원 수준(미리보기 → 읽기 → 편집 → 원본 저장 → 내보내기 → 서식 보존)을 표로 공개하고, 외부 라이브러리 라이선스를 먼저 검토합니다 |
| 별도 | Android SDK·ADB·Logcat | 지금은 없으므로 새 모듈로 만듭니다 |
