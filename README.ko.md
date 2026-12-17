<p align="center"><img src="resources/app/ryte.png" width="128" alt="RYTE"></p>

<h1 align="center">RYTE</h1>
<p align="center">OLED 스타일, 둥근 UI와 부드러운 움직임을 갖춘 네이티브 C++ 코드 편집기 — <b>korscripterdev</b>.</p>
<p align="center"><a href="README.md">English</a> · <b>한국어</b> · <a href="README.ja.md">日本語</a></p>

---

RYTE는 **C++20 + Qt 6**로 개발하며 **Windows, macOS, Debian / Ubuntu**에서 **CMake + Ninja**로 빌드합니다. 터미널판 `ryte`는 **Rust**로 작성했습니다(`cli/`). 언어 지원, 빌드 도구, Git 등 주요 기능을 기본으로 제공하며 별도 프로세스에서 실행되는 확장도 지원합니다.

RYTE 자체는 데스크톱 앱입니다. **Android·iOS용 앱은 제공하지 않습니다.** Android 관련 기능은 PC에서 기기·에뮬레이터와 APK를 다루는 개발 도구입니다.

## 기능

| 분야 | 제공 기능 |
| --- | --- |
| 편집기 | 구문 강조, 다중 커서, 코드 접기, 미니맵, Git 변경 표시, 퍼지 검색 기반 IntelliSense, 자동 가져오기, 오프라인 자동완성과 인라인 제안. 스니펫, 들여쓰기 가이드, 자동 괄호·따옴표, 정규식 찾기·바꾸기, 분할 편집, Emmet, EditorConfig, 다양한 문자 인코딩, Markdown 미리보기와 SVG 코드·이미지 보기. UI에는 Pretendard, 한글 코드에는 D2Coding을 사용합니다. [자동완성 설명](docs/COMPLETION.md). |
| 언어 서버 | LSP 자동완성·서명·진단·정의·참조·이름 변경·빠른 수정·서식·개요. clangd, basedpyright, csharp-ls, JDT LS, Kotlin, TypeScript, HTML/CSS/JSON, Bash, YAML, PHP, Dockerfile, Go, Rust, Lua, Swift, Dart, Zig 서버를 PATH에서 찾거나 첫 사용 시 자동으로 내려받습니다. |
| 빌드·실행 | CMake, Gradle, Maven, .NET, Python 프로젝트 감지. 실행(F5), 빌드(Ctrl+Shift+B), 테스트, 정리, Gradle 작업 목록, `tasks.json`, 현재 파일 실행. |
| 미디어 | 오디오·비디오 재생, 탐색, 반복, 속도·음량, 전체 화면. 이미지 확대·축소, 픽셀 격자·색상 확인과 Space+드래그 이동. |
| 웹 | Qt WebEngine의 Chromium 기반 HTML 실시간 미리보기, 연결된 CSS·JS·이미지 갱신과 DevTools. 별도 내장 브라우저는 Windows의 Edge WebView2, macOS의 WKWebView를 사용합니다. |
| 파일 연결 | 파일 형식을 RYTE에 연결하고 선택적으로 탐색기에 «RYTE로 열기»를 추가합니다. 파일은 실행 중인 창으로 전달됩니다. |
| 문서 보기 | PDF 썸네일·페이지 이동·맞춤·검색·어두운 페이지, GIF/WebP/APNG 애니메이션 재생·일시 중지·프레임 이동. |
| 도움말 | F1로 여는 10개 UI 언어 도움말과 실행 중인 프로그램에서 생성하는 명령·단축키·설정 안내. |
| 글꼴 보기 | TTF, OTF, TTC, WOFF, WOFF2 미리보기. 직접 입력하는 테스트, 크기 조절, 크기별 예시, 글리프 격자와 이름 테이블 정보. |
| Git | 변경 표시, 스테이징·커밋·폐기, 브랜치, push/pull/fetch, 원격 저장소, 나란히 비교, blame, stash, 충돌 처리, 타임라인, 초기화·복제와 GitHub PR·이슈 관리. |
| 보안 | 비밀 키·토큰·암호 탐지와 화면 가림, 커밋 전 검사, `.env` 이동, 작업공간·Git 기록 검색. 위험 코드 규칙·Semgrep와 OSV.dev 기반 의존성 취약점 검사. |
| 테마 스튜디오 | UI·편집기·언어별 구문 색, 사용자 문구, 모서리·테두리·간격, 투명도·배경 이미지, 아이콘·글꼴·애니메이션을 실시간 편집하고 JSON으로 저장·가져오기·내보내기. |
| 움직임 | 활동 표시, 사이드바·패널·탭·팝업·알림·커서·스크롤 애니메이션. 강도를 조절하거나 끌 수 있습니다. |
| 작업 환경 | 명령 팔레트, 빠른 파일·심볼 열기, 전체 파일 검색·치환, 분할 터미널, 단축키 편집기, 220개 이상의 도구, 파일 비교·로컬 기록·클립보드 기록. 세션·미저장 변경 복원, 임시 탭, 드래그로 화면 분할, 한글 초성 검색과 단축키 입력 시 영문 전환. |
| 확장 | `.rytex`·`.vsix`·폴더·다운로드 링크로 설치·활성화·제거합니다. 기본 설치 확장은 없습니다. 템플릿·실시간 다시 불러오기·패키징, 별도 QuickJS 프로세스의 `ryte`/`vscode` API로 명령·설정·테마·문법·언어 서버·뷰·진단 등을 지원합니다. [확장 안내](docs/EXTENSIONS.md). |
| 설정 | `resources/settings/schema.json`에 정의한 35개 범주·694개 설정. `settings.json`, 언어별 재정의, `.vscode/settings.json`, 검색·변경 표시·초기화와 JSON 직접 편집. |
| Python | venv·conda·pyenv·PATH 등에서 인터프리터를 선택해 실행·디버그·언어 서버·터미널에 적용합니다. Shift+Enter REPL, `.venv` 생성. |
| 디버깅 | DAP 조건부 중단점·적중 횟수·로그포인트, 인라인 값, `launch.json`·`preLaunchTask`, 단계 실행·호출 스택·변수·감시·콘솔. lldb-dap/GDB, debugpy, netcoredbg, Java·Kotlin 어댑터. |
| 프로파일링 | 내장 샘플러로 Python 파일을 분석하고 macOS의 `sample`, Linux의 `perf`로 네이티브 프로그램을 분석합니다. 플레임 그래프, 함수별 시간·검색·소스 이동. |
| 코드 커버리지 | LCOV, Cobertura XML, Go 커버리지 보고서와 변경 시 갱신. 내장 줄 추적기로 Python·pytest를 실행하고 파일별 비율·실행된 줄을 표시합니다. |
| 언어 | KSyntaxHighlighting 기반 350개 이상 언어 구문 강조. UI는 영어·한국어·일본어·중국어 간체/번체·스페인어·프랑스어·독일어·러시아어·브라질 포르투갈어를 지원합니다. |
| Jupyter 노트북 | `.ipynb` 코드·Markdown·원시 셀, 셀 실행·전체 실행·중단·재시작. 내장 Python 커널이 변수를 유지하며 Jupyter 별도 설치 없이 텍스트·오류·표·이미지·matplotlib 출력을 저장합니다. |
| 데이터 보기 | CSV/TSV 표 정렬·필터·편집, JSON 트리·경로·검색·값 편집, 헥스 검색·오프셋·값 검사, SQLite 표·필터·행 편집·SQL 콘솔. |
| 데이터베이스 클라이언트 | `psql`·`mysql`을 통한 PostgreSQL·MySQL/MariaDB 연결. 시스템 키체인 암호, 스키마·표·열, SQL 실행·CSV 내보내기, 기본 키가 있는 표의 트랜잭션 단위 행 수정. |
| 포트·환경·로그 | 리스닝 포트·프로세스 확인·종료, `.env.dev`/`.env.staging`/`.env.prod`, 읽기 전용 로그 필터, 클립보드 고정과 커밋 전 TODO·디버그 흔적 검사. 운영 환경 전환은 확인을 받습니다. |
| Docker | Compose 프로젝트별 컨테이너 시작·중지·재시작·제거, 로그·셸·이미지 관리, Compose up/down. Docker CLI를 사용해 Desktop·OrbStack·Colima·원격 호스트와 연결합니다. |
| 개발 컨테이너 | `devcontainer.json` 기반 컨테이너 빌드·실행·재사용과 폴더 마운트. 컨테이너 안의 언어 서버·작업·터미널, 재빌드와 로컬로 다시 열기. |
| 바이너리 검사 | ELF·PE·Mach-O·Universal 파일의 형식·아키텍처·진입점·SHA-256, 섹션·엔트로피·심볼·가져오기·내보내기·연결 라이브러리·문자열. 필터·정렬·복사와 헥스 위치 이동. |
| 시작·런처 | 새 창·프로젝트, 단일 파일 모드, 언어·테마·글꼴·키맵 초기 설정과 설정·테마·명령·편집기·웹을 찾는 ⚡ 런처. |
| 에셋·셰이더 | 큰 이미지·오디오와 2의 거듭제곱이 아닌 텍스처 검사·압축, 구·큐브·스프라이트의 GLSL/HLSL/Unity ShaderLab 미리보기. |
| 리버싱 | CPU별 디스어셈블리, 함수 목록·제어 흐름 그래프·Ghidra C 디컴파일(F5), 상호 참조·이름·주석·함수 원형·C 타입과 `.ryteidb` 저장. x86-64/ARM64 에뮬레이션, Java 설치 시 Vineflower/CFR로 JAR·class 디컴파일. |
| 메모리 스캐너 | 디버깅 대상의 값을 검색·재검색하고 수정·고정합니다. Int32/Int64/Float/Double, 같음·증가·감소·변경 여부 필터. 메모리 접근을 지원하는 DAP 어댑터와 일시 중지된 리틀 엔디언 대상이 필요합니다. |
| 터미널판 | Rust 기반 `ryte`: 키보드로 탐색·검색·Git·탭·분할·터미널·구문 색을 사용하고 설정·10개 언어를 공유합니다. 설정·헥스·JSON·CSV·검색·diff·해시·계산 등의 CLI 도구와 `ryte --gui`. |
| AI | Claude, OpenAI, Gemini, OpenRouter, NVIDIA NIM, Grok, Ollama와 OpenAI 호환 서버. 키체인 암호, 모델 선택, 파일·명령 도구, 스킬·MCP, 권한 선택, 변경 비교·되돌리기, Markdown/JSON 대화 내보내기와 AI 전체 끄기. |
| 압축 파일 | ZIP·7z·RAR·TAR·ISO·CAB·DEB·RPM 등의 파일 목록·부분 추출·열기·압축. AES-256/ZipCrypto ZIP 암호와 선택한 폴더 밖으로 추출하지 않는 경로 검사. |
| 패키징 | 빌드 결과를 macOS `.app`/`.dmg`, Debian `.deb`, Arch `.pkg.tar.zst`, Windows NSIS `.exe`로 만듭니다. DEB·Arch 패키지는 dpkg·pacman 없이 생성합니다. |
| 벡터 편집 | SVG 경로·노드·곡선 핸들, 펜, 합치기·빼기·교차, 정렬·채우기·선·실행 취소. 그룹·그라디언트·텍스트를 보존합니다. |
| APK 도구 | apktool로 APK를 풀고 재빌드합니다. Android SDK build-tools가 있으면 정렬·디버그 키 서명을 지원합니다. |
| 번호·코드 이미지 | 목록 번호 재정렬·형식 전환·역순, 코드의 주석·문자열 안 번호만 변경. 코드 화면 모자이크와 펜·강조·도형·화살표·문자를 추가하는 코드 스크린샷. |
| 미디어 변환 | 여러 오디오·비디오를 다양한 형식으로 일괄 변환합니다. 3단계 품질·무손실 재포장, 설치된 ffmpeg 또는 내장 오디오 코덱을 사용합니다. |
| 프로그램 실행 | 탐색기에서 앱·설치 프로그램·스크립트·Wine 실행을 확인 후 시작하고 다른 프로그램으로 열 수 있습니다. 실행 가능 여부는 운영체제에 따라 다릅니다. |
| AI 작업공간 | Claude Code·Gemini CLI·Codex에 역할·작업·모델을 지정하고 순차 실행·결과 전달·중지·대화 기록을 관리합니다. 공식 CLI의 로컬 계정을 사용하며 작업 전 스냅샷과 변경 비교·되돌리기를 제공합니다. [안내](docs/AI-WORKSPACE.md). |
| AI 코딩 CLI | Claude Code, Codex, Gemini CLI, OpenCode, Aider, Cursor, Copilot 등의 터미널을 각각의 Git worktree·브랜치에서 실행하고 변경을 검토·병합·폐기합니다. |
| OS 개발 | QEMU에서 커널·디스크 이미지·ISO 실행과 직렬 터미널, GDB stub 디버깅, Multiboot 1/2 헤더·GDT·IDT 검사와 커널 템플릿. |
| SSH·SFTP·FTP | OpenSSH 설정·키·에이전트, 공유 로그인과 원격 파일 탐색·전송·이름 변경·삭제·편집. curl 기반 FTP/FTPS, 키체인 암호와 SSH 키 생성·복사. |
| 원격 폴더 | SSH 폴더의 로컬 사본을 작업공간으로 열고 rsync로 양방향 동기화합니다. 로컬 변경·삭제는 수 초 내 전송하고 원격은 15초마다 확인하며 미전송 파일은 덮어쓰지 않습니다. |
| 공동 편집 | 폴더에서 세션을 열거나 주소·코드로 참가합니다. 호스트 승인, OT 동시 편집, 참여자별 커서·선택 색과 게스트 저장을 지원합니다. |
| 패킷 캡처 | PCAP/PCAPNG 목록, Ethernet·IPv4/IPv6·TCP·UDP·DNS·HTTP·TLS 등 계층 분석, Wireshark 스타일 필터와 TCP 스트림 보기. |
| HTTP 클라이언트 | `.http`/`.rest` 요청, 변수·`.env`·본문 파일, Ctrl+Alt+Enter 전송, 응답 서식, curl 가져오기·내보내기. |
| API 작업대 | OpenAPI/Swagger, GraphQL introspection, `grpcurl` 기반 gRPC와 WebSocket. 명세 기반 요청 양식과 예제를 반환하는 로컬 모킹 서버. |
| 코드 맵 | 상속·호출자·피호출자·3D 호출 그래프, include/import 의존성, 복잡도와 미사용 함수 추정. 텍스트 분석 결과에는 한계가 있습니다. |
| 실험실 | 수식 그래프·슬라이더·시간 애니메이션, Python 실행 줄·지역 변수 기록과 `.trace`에서 앞뒤 이동·변수 최종 변경 위치 탐색. |
| 부하 테스트 | 동시 사용자 1~200명, 최대 10분. 처리량·응답 시간·오류·백분위·상태 코드를 표시하고 로컬 네트워크 밖 대상은 확인을 받습니다. |
| 번역 편집 | JSON·ARB·PO·Qt TS를 언어별 표로 표시하고 누락·AI 채우기를 지원합니다. 변경하지 않은 파일의 바이트는 유지합니다. |
| 예약 작업 | cron 표현식을 설명하고 다음 실행 시각을 표시합니다. 로컬·SSH 호스트의 crontab 표 편집과 systemd 타이머. |
| 의존성 | npm·pip·Cargo·Go·vcpkg·CMake 패키지 확인, 요청 시 라이선스·최신 버전·OSV 취약점 조회, CycloneDX 1.5 SBOM 내보내기. |
| 화면 녹화 | ffmpeg로 RYTE 창·편집기 영역을 최대 2분 GIF/MP4로 녹화합니다. |
| Git 그래프·리베이스 | 브랜치·태그·커밋 그래프, 체크아웃·cherry-pick·revert·reset, 대화형 리베이스 순서 변경·squash·fixup·drop. |
| 스크립트·테스트 | npm·pnpm·yarn·bun·make·just·task·composer·deno·cargo·go 작업과 pytest·Go·Rust·Jest/Vitest·CTest 실행·실패 재실행·출력. |
| 세션 | 열린 탭·레이아웃을 이름으로 저장하고 Git 브랜치 전환에 맞춰 탭을 복원합니다. |
| 작업공간·Studio | `.ryproj`와 Code·Dev·Designer·Hackable 작업공간. Dev UI Designer의 `.ryui`, 정렬·반응형 레이아웃·화면 연결·HTML/QML/React 내보내기. Pixel Studio의 브러시·선택·변형·레이어·애니메이션·스프라이트 시트·GIF·`.rypix`. Studio별 AI 대화와 승인 후 UI 변경. |
| 플로 | `.ryflow` 노드를 연결해 Python 표현식·실행·단계 실행·중단점·변수를 다루고 중첩 블록과 같은 동작의 Python 스크립트로 내보냅니다. |
| 셰이더 노드 | `.ryshader`의 uv·time·float·color·수학·output 노드를 GLSL로 변환하고 실시간 미리보기·복사·`.frag` 내보내기를 지원합니다. |
| 게임 | `.ryscene` 객체·컴포넌트·비헤이비어·이벤트·JavaScript, 타일맵·Animator·키프레임·2D 조명·패럴랙스·A* 경로 찾기. 편집기 플레이·일시 중지·프레임·중단점·감시와 HTML5·PWA·itch.io ZIP·데스크톱 내보내기. |
| 복구·공유 | `.ryte/snapshots`의 자동·수동 스냅샷, 현재 상태를 보존하는 파일·프로젝트 복원과 손상 검사. 비밀 정보를 제외하고 경로·크기·SHA-256을 확인하는 `.rypack` 가져오기·내보내기. |
| Office·3D·CAD·오디오 | DOCX·HWPX·HWP 5·XLSX·PPTX 읽기 및 Markdown/HTML/CSV 내보내기, OBJ/STL/PLY, DXF 레이어·SVG/PNG 내보내기, 오디오 파형·자르기·오디오/영상 편집. 일부 미디어 작업에는 설치된 FFmpeg·ffprobe가 필요합니다. |
| Android 개발 | adb 기기·에뮬레이터, 실시간 logcat 필터, APK 설치와 스크린샷. RYTE의 Android 앱을 뜻하지 않습니다. |
| 레이아웃 | 기본·보조 사이드바와 패널 토글. 사이드바는 좌우, 패널은 아래·좌우에 배치할 수 있습니다. |

## 주요 작업 흐름

- **AI 에이전트:** 작업공간에서 공식 CLI 계정·모델·권한을 선택하고 작업을 전달합니다. 빌드 에이전트는 정해진 횟수 안에서 빌드·수정을 반복합니다. AI 화면은 별도 RYTE를 조작하며, macOS·Windows의 앱 플레이는 허용된 에이전트가 만든 앱을 별도 화면에서 테스트합니다. 일부 GPU 화면은 캡처되지 않을 수 있습니다.
- **암호화 공동 편집:** WebRTC 초대·응답 토큰을 교환하고 호스트가 참가를 승인합니다. Qt WebEngine이 필요하며 STUN/TURN을 설정할 수 있지만 기본 시그널링·릴레이 서버는 없습니다. 원래의 TCP 연결은 LAN·SSH·VPN용으로 유지됩니다. [연결과 제한](docs/COLLABORATION.md).
- **엔진 프로젝트:** 통합 설정 창에서 일반 코드·Unity·Unreal Engine·Godot를 선택합니다. 프로젝트 파일 동기화·충돌 선택·복구·예약을 제공하며 엔진 설치나 에디터의 씬 오브젝트 조작을 복제하지 않습니다. [설정 안내](docs/COLLABORATION-SETTINGS.md).
- **게임·디자인:** 비헤이비어 플러그인 템플릿과 인스펙터 필드, 편집기·내보내기 콜백을 사용합니다. UI의 스타일 복사·붙여넣기는 색·테두리·모서리·글꼴·그림자를 한 번에 옮깁니다. [게임 엔진](docs/GAME-ENGINE.md).

고급 도구에는 실행 가능한 게임 로직 그래프, Clang 영향 분석, 벡터·Bézier 그래프, 읽기 전용 SQL, 스키마 모킹, 터미널 그룹, 의존성 갱신, GPU 보고서, rr 기록과 LLDB 함수 교체가 있습니다. 플랫폼·도구·대상 조건과 검증 범위는 [고급 도구 문서](docs/ADVANCED-TOOLS.md)를 확인하세요.

## 설치

배포 파일은 [GitHub Releases](https://github.com/korscripterdev/RYTE/releases)에서 운영체제와 CPU에 맞게 선택합니다.

- **Windows:** `RYTE-Setup-<version>-x64.exe`. 사용자별 설치이며 바로가기·탐색기·PATH 옵션과 포터블 ZIP을 제공합니다.
- **macOS:** `RYTE-<version>-macOS.dmg`를 열고 **RYTE를 Applications 폴더로 드래그**합니다. DMG는 macOS 전용입니다. ARM64 전용 빌드는 Apple Silicon용이며 Universal 빌드는 Apple Silicon·Intel용입니다. 도움말의 셸 명령 설치로 터미널판 `ryte`를 PATH에 추가합니다.
- **Debian 12+ / Ubuntu 22.04+:** `sudo apt install ./ryte_<version>_amd64.deb`. 이후 `ryte`는 터미널판, `ryte-gui`는 데스크톱판을 엽니다. 포터블 `RYTE-linux-x64.tar.gz`도 제공합니다.
- **전체 묶음:** `RYTE-<version>-all-platforms.zip`에 운영체제별 설치 파일·포터블판·CLI가 들어 있습니다. 자신의 운영체제 폴더에서 실행하세요.

**도움말 › 업데이트 확인**으로 새 버전을 찾습니다. 하루 한 번 자동 확인하며 설정에서 끌 수 있습니다.

직접 패키징하려면 Windows는 `.\scripts\package-windows.ps1`, Linux는 `scripts/package-linux.sh <build dir> <Qt prefix>`, macOS는 `scripts/package-macos.sh`를 사용합니다. macOS는 `RYTE_SIGN_IDENTITY`로 Developer ID 서명, `RYTE_NOTARY_PROFILE`로 공증을 설정하며 미설정 시 임시 서명을 사용합니다. macOS 패키징은 개발용 앱을 보존하고 `dist/macos-package/RYTE.app` 복사본에 Qt를 포함합니다.

## 빌드

CMake 3.21 이상, Ninja, **Qt 6.7 이상**(CI는 6.8.3), C++20 컴파일러(MSVC 2022·Xcode clang·GCC 11 이상)가 필요합니다. Rust의 `cargo`가 있으면 터미널판도 빌드하며 `-DRYTE_CLI=OFF`로 제외합니다.

Qt Multimedia·MultimediaWidgets는 필수입니다. Image Formats, PDF, WebEngine·WebChannel·Positioning은 선택 모듈이며 없는 모듈의 기능은 빌드에서 제외됩니다. 첫 구성에서 brotli·woff2, Capstone, ghidra-native, CFR·Vineflower를 내려받습니다. 각각 `RYTE_WOFF2`, `RYTE_DISASM`, `RYTE_DECOMPILER`, `RYTE_JAVA_DECOMPILERS`를 `OFF`로 설정해 제외할 수 있습니다. Ghidra 패치에는 Python 3이 필요합니다.

빌드 메뉴는 `build-tools/windows-build.cmd`, `build-tools/macos-build.command`, `build-tools/debian-build.sh`로 엽니다. **1**은 빌드, 다른 항목은 Qt 경로·모듈·테스트·패키징·서명 설정입니다. 필요한 도구 설치 전에는 확인을 받습니다.

**Windows:**

```powershell
.\scripts\build.ps1 -Config Release -QtDir C:\Qt\6.8.3\msvc2022_64
```

**macOS — 현재 Mac용 빌드:**

Homebrew Qt를 설치했다면 다음 명령을 사용합니다. Apple Silicon에서는 ARM64, Intel Mac에서는 x86_64로 빌드합니다.

```bash
./scripts/build.sh release
```

Qt 경로를 직접 지정하려면 실제 설치된 경로를 사용합니다.

```bash
./scripts/build.sh release /opt/homebrew/opt/qt
```

**Universal 빌드가 필요한 경우에만:** ARM64와 x86_64가 모두 포함된 Qt SDK를 설치한 뒤 실행합니다. Homebrew의 ARM64 전용 Qt로는 Universal 빌드를 만들 수 없습니다. 아래 경로는 설치 위치에 맞게 바꾸세요.

```bash
./scripts/build.sh macos-universal /actual/path/to/universal/Qt/macos
```

**프리셋으로 빌드·테스트:**

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure
cargo test --manifest-path cli/Cargo.toml
```

Qt가 기본 검색 경로에 없으면 CMake 구성에 `-DCMAKE_PREFIX_PATH=<Qt 경로>`를 지정합니다. Qt FFmpeg 플러그인이 없는 환경에서 일부 미디어 내보내기·프레임 읽기에는 FFmpeg·ffprobe가 필요합니다.

## CI·출시

- `tests.yml`: macOS·Windows 앱과 전체 테스트, Linux·macOS·Windows CLI 테스트.
- `macbuild.yml`: ARM64+x86_64 Universal 앱, 테스트, Qt 포함 DMG·포터블 ZIP. 서명·공증 비밀 설정이 있으면 사용합니다.
- `windowsbuild.yml`: x64 앱·CLI·설치 프로그램·포터블 ZIP.
- `debianbuild.yml`: Debian 12·Ubuntu 22.04 이상에서 사용하는 DEB·포터블 TAR.GZ.
- `crossbuild.yml`: 플랫폼별 결과를 전체 묶음으로 만들고 `v*` 태그에서 GitHub Release에 게시합니다.

워크플로는 [.github/workflows](.github/workflows)에 있습니다. 로컬 테스트 통과와 다른 운영체제에서의 실행 검증은 구분합니다.

## 문서·로드맵

[문서 색인](docs/README.md) · [한국어 도움말](resources/help/ko.md) · [변경 기록](changelogs.md) · [로드맵](ROADMAP.md)

## 테마

테마는 `ryte-theme/1` JSON입니다. 기본 테마는 RYTE OLED, Midnight, Glass, Daylight입니다.

사용자 테마 경로:

- Windows: `%APPDATA%\korscripterdev\RYTE\themes`
- macOS: `~/Library/Application Support/korscripterdev/RYTE/themes`
