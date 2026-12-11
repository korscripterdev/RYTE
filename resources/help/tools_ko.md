# 개발 도구 사용 안내

왼쪽 목차에서 도구를 고르면 준비 사항과 사용 순서를 볼 수 있습니다. **명령 링크를 클릭하면 도구가 열립니다.**

| 하고 싶은 작업 | 사용할 도구 | 시작 방법 |
|---|---|---|
| 셀 단위로 Python 실험 | Jupyter 노트북 | `.ipynb` 파일 열기 |
| 느린 함수 찾기 | 프로파일러 | `Profile Current Python File` 명령 |
| 테스트가 빠뜨린 줄 찾기 | 코드 커버리지 | [pytest 커버리지 실행](ryte-command:Coverage%3A%20Run%20Python%20Tests%20%28pytest%29) |
| SQL 조회·테이블 수정 | DB 클라이언트 | [DB 클라이언트 열기](ryte-command:Database%3A%20Open%20Database%20Client) |
| 컨테이너·이미지 관리 | Docker | [Docker 관리 열기](ryte-command:Docker%3A%20Open%20Containers%20and%20Images) |
| 서버 파일 편집·동기화 | SSH 원격 폴더 | [원격 폴더 열기](ryte-command:Remote%3A%20Open%20Remote%20Folder%20over%20SSH%E2%80%A6) |
| 다른 사람과 함께 편집 | 공동 편집 | [세션 호스팅](ryte-command:Collaborate%3A%20Host%20a%20Session%E2%80%A6) |
| 기계어의 동작 따라가기 | 리버싱 에뮬레이터 | [리버싱으로 열기](ryte-command:Reverse%3A%20Open%20for%20Reversing%E2%80%A6) |
| 저장된 네트워크 통신 분석 | 패킷 분석기 | `.pcap` / `.pcapng` 파일 열기 |

## Jupyter 노트북

**준비:** Python 환경. [Python 인터프리터 선택](ryte-command:Python%3A%20Select%20Interpreter)으로 사용할 환경을 고릅니다. Jupyter는 별도로 설치하지 않아도 됩니다. pandas·matplotlib 같은 패키지는 선택한 환경에 있어야 합니다.

1. [파일 열기](ryte-command:Open%20File%E2%80%A6)로 `.ipynb` 파일을 엽니다.
2. `Code` 또는 `Markdown`으로 셀을 추가하고 내용을 작성합니다.
3. `Shift+Enter`로 실행하고 다음 셀로 이동합니다. `Ctrl+Enter`는 현재 셀 실행, `Alt+Enter`는 실행 후 새 셀 추가입니다.
4. 표·그림·오류를 셀 아래에서 확인하고 파일을 저장합니다. 출력도 함께 저장됩니다.

`Run All`은 위에서부터 전체 실행, `Interrupt`는 실행 중단, `Restart`는 모든 변수를 지우고 다시 시작합니다. 현재 Python 노트북만 실행하며 다른 언어의 셀은 편집·저장할 수 있습니다.

## 프로파일러

**준비:** Python 파일과 인터프리터, 또는 실행 가능한 프로그램. 네이티브 프로그램은 macOS의 `sample`, Linux의 `perf`가 필요합니다.

1. `.py` 파일을 연 뒤 `현재 Python 파일 프로파일링`을 실행합니다. 다른 프로그램은 [프로그램 프로파일링](ryte-command:Profile%20Program%E2%80%A6)에서 실행 파일과 인자를 지정합니다.
2. 종료될 때까지 기다리거나 `Stop`으로 기록을 끝냅니다.
3. `Flame Graph`에서 넓은 구간을 확인합니다. 클릭은 확대, 더블클릭은 소스 위치 이동입니다.
4. `Functions`에서 함수별 `Self`(함수 자체)와 `Total`(하위 호출 포함)을 비교합니다. `Output`에는 실행 출력이 표시됩니다.

결과는 스택 샘플링 기반입니다. 너무 빨리 끝나는 프로그램은 샘플이 없을 수 있습니다. 네이티브 소스 이동에는 디버그 정보가 있는 빌드가 도움이 됩니다.

## 코드 커버리지

**준비:** Python 프로젝트와 선택한 인터프리터. 테스트 실행에는 해당 환경의 pytest가 필요합니다.

1. 프로젝트 폴더를 열고 [Python 테스트 커버리지 실행](ryte-command:Coverage%3A%20Run%20Python%20Tests%20%28pytest%29)을 선택합니다. 파일 하나는 `현재 Python 파일 커버리지 실행`을 사용합니다.
2. `Files`에서 파일별 비율과 실행된 줄 수를 확인합니다. 오류는 `Output`에서 확인합니다.
3. `Show in editors`를 켜면 실행된 줄은 초록색, 빠진 줄은 빨간색 배경으로 표시됩니다. 파일 항목을 더블클릭해 소스로 이동합니다.

다른 언어는 외부 도구로 만든 **LCOV, Cobertura XML, Go coverage profile**을 [커버리지 보고서 불러오기](ryte-command:Coverage%3A%20Load%20Report%E2%80%A6)로 엽니다. llvm-cov·gcov 결과는 지원 형식으로 내보내세요. 보고서의 소스 경로가 현재 프로젝트와 맞아야 줄 표시를 볼 수 있습니다.

## DB 클라이언트

**준비:** PostgreSQL 또는 MySQL/MariaDB 서버의 접속 정보와 로컬 `psql` 또는 `mysql` 명령.

1. [DB 클라이언트 열기](ryte-command:Database%3A%20Open%20Database%20Client) → `New Connection…`을 선택합니다.
2. DB 종류, 호스트, 포트, 사용자, 비밀번호, DB 이름을 입력합니다. 비밀번호는 OS 보안 저장소(macOS 키체인)에 보관됩니다.
3. 스키마 트리의 테이블을 더블클릭해 행을 봅니다. SQL은 `Run` 버튼이나 화면에 표시된 `Ctrl+Enter`로 실행합니다. 선택한 SQL 또는 커서 위치의 문장을 실행합니다.
4. 기본 키가 있는 테이블의 셀을 더블클릭해 수정하고 `Save Changes`로 반영합니다. `Revert`는 수정 취소, `Export CSV…`는 결과 내보내기입니다.

행 편집은 스키마 트리에서 연 기본 키가 있는 테이블에서 지원합니다. 임의 SQL 결과는 읽기 전용입니다. 테이블을 열면 처음 1,000행을 조회합니다.

## Docker 관리

**준비:** Docker CLI와 실행 중인 Docker 엔진. Compose 작업에는 프로젝트 폴더의 Compose 파일이 필요합니다.

1. [컨테이너와 이미지 열기](ryte-command:Docker%3A%20Open%20Containers%20and%20Images)를 실행합니다.
2. `Containers`에서 컨테이너를 선택하고 `Start`, `Stop`, `Restart`로 상태를 바꿉니다.
3. `Logs`로 실시간 로그를 보고, `Shell`로 컨테이너 내부 터미널을 엽니다.
4. `Images`에서 이미지를 확인합니다. `Compose Up`과 `Compose Down`으로 프로젝트 서비스를 시작·종료합니다. `Refresh`는 목록을 갱신합니다.

`Remove`는 선택한 컨테이너나 이미지를 삭제합니다. 컨테이너를 삭제하면 볼륨 밖의 데이터가 사라집니다.

## SSH 원격 폴더

**준비:** SSH 접속 가능한 호스트와 양쪽의 `rsync`. 비밀번호 입력이 필요하면 호스트 관리의 터미널에서 먼저 로그인하거나 SSH 키를 설정합니다.

1. [SSH 호스트 관리](ryte-command:Remote%3A%20SSH%2C%20SFTP%20and%20FTP%20Hosts%E2%80%A6)에서 호스트를 등록합니다.
2. [SSH 원격 폴더 열기](ryte-command:Remote%3A%20Open%20Remote%20Folder%20over%20SSH%E2%80%A6)로 서버와 경로를 선택합니다.
3. 내려받은 로컬 복사본을 편집합니다. 변경 사항은 자동으로 양방향 동기화됩니다. [지금 동기화](ryte-command:Remote%3A%20Sync%20Remote%20Folder%20Now)도 사용할 수 있습니다.
4. 서버의 빌드·실행·Git 작업은 [원격 폴더 터미널 열기](ryte-command:Remote%3A%20Open%20Terminal%20in%20Remote%20Folder)에서 수행합니다.

현재는 **로컬 편집 + rsync 동기화** 방식입니다. 언어 서버와 모든 실행이 원격으로 옮겨지는 방식은 아닙니다. `.git`, `node_modules`, 가상환경은 서버에 남습니다. Windows 네이티브 환경의 원격 폴더는 지원하지 않으며 WSL이나 호스트 관리의 파일 탐색기를 이용합니다.

## 실시간 공동 편집

**준비:** 서로 접속 가능한 네트워크와 각자의 RYTE. 호스트는 공유할 프로젝트 폴더를 엽니다.

1. 호스트가 [세션 호스팅](ryte-command:Collaborate%3A%20Host%20a%20Session%E2%80%A6) → `Start Hosting`을 선택합니다.
2. `Copy Invitation`으로 주소·포트·참여 코드를 전달합니다.
3. 참가자가 [세션 참여](ryte-command:Collaborate%3A%20Join%20a%20Session%E2%80%A6)에 정보를 입력하고 호스트가 승인합니다.
4. [공유 파일 열기](ryte-command:Collaborate%3A%20Open%20a%20Shared%20File%E2%80%A6)로 파일을 골라 함께 편집합니다. 상대 커서가 표시되며, 참가자의 저장 요청은 호스트 파일에 반영됩니다.
5. 끝나면 [세션 나가기](ryte-command:Collaborate%3A%20Leave%20Session)를 선택합니다.

현재 주소와 코드로 참여하며 터미널 공유는 지원하지 않습니다. 참가자는 공유 폴더의 파일을 열고 편집할 수 있습니다. 연결은 암호화되지 않으므로 인터넷에서는 SSH 터널이나 VPN을 사용하세요.

## 리버싱 에뮬레이터

**준비:** x86-64 또는 ARM64 바이너리. 실행 중인 디버깅 세션은 먼저 종료합니다.

1. [리버싱으로 열기](ryte-command:Reverse%3A%20Open%20for%20Reversing%E2%80%A6)로 바이너리를 엽니다.
2. 분석할 함수의 시작 명령어에 커서를 놓고 `여기서 에뮬레이션`을 실행합니다.
3. 레지스터를 더블클릭해 인자를 설정합니다. ARM64는 `x0, x1, x2…`, x86-64는 화면에 안내되는 인자 레지스터를 사용합니다.
4. `F7`로 한 명령씩, `F8`로 호출을 넘겨 진행합니다. `F9`는 중단점이나 함수 반환까지 진행하며 레지스터·스택·실행 출력을 확인합니다. `Ctrl+F2`로 종료합니다.

실제 프로세스를 실행하지 않는 제한된 CPU 에뮬레이터입니다. 시스템 호출과 라이브러리를 실행하지 않으며 외부 함수 호출은 건너뛰고 0을 반환합니다. 미지원 명령어나 잘못된 메모리 접근에서는 멈춥니다.

## 패킷 분석기

**준비:** 저장된 `.pcap` 또는 `.pcapng` 파일.

1. [파일 열기](ryte-command:Open%20File%E2%80%A6)로 캡처 파일을 엽니다.
2. 목록의 패킷을 선택하고 프로토콜 트리를 펼칩니다. 필드를 선택하면 해당 바이트가 강조됩니다.
3. 필터에 `dns`, `tcp.port==443`, `ip.addr==10.0.0.1`, `!arp` 등을 입력합니다. 공백으로 조건을 함께 사용할 수 있습니다.
4. TCP 패킷을 선택하고 `Follow TCP Stream`으로 대화 데이터를 확인합니다. `Show Only This Stream`은 목록을 해당 스트림으로 좁힙니다.

Ethernet, IP, TCP, UDP, DNS, HTTP 등 지원 프로토콜을 해석합니다. 실시간 캡처나 HTTPS 본문 복호화 기능은 아니며, Wireshark의 모든 필터 문법을 지원하는 것은 아닙니다. 1GB를 넘는 파일은 열지 않습니다.
