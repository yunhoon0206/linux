# Linux System Tools Project

이 저장소는 리눅스 환경에서 유용하게 사용할 수 있는 두 가지 C 언어 기반 시스템 유틸리티 도구를 포함하고 있습니다.

## 1. System Monitor (`System_Monitor`)

`System_Monitor`는 `ncurses` 라이브러리를 활용하여 터미널 환경에서 시스템 리소스 및 프로세스 상태를 실시간으로 모니터링할 수 있는 도구입니다. 리눅스의 `top` 또는 `htop`과 유사한 기능을 제공합니다.

### 주요 기능
- **시스템 리소스 모니터링**: CPU 사용량과 메모리(RAM) 사용량을 직관적인 바 차트(Bar Chart) 형태로 실시간 제공합니다.
- **프로세스 목록 조회**: 현재 실행 중인 프로세스 목록(PID, 이름, 상태, 메모리, CPU 사용량)을 출력합니다.
- **정렬 기능**: 
  - `[n]` PID 기준 정렬
  - `[m]` 메모리 사용량 기준 정렬
  - `[t]` CPU 사용량 기준 정렬
- **프로세스 제어**:
  - `[p]` (Pin): 특정 프로세스를 상단에 고정하여 집중 모니터링할 수 있습니다.
  - `[k]` (Signal): 선택한 프로세스에 시그널(TERM, KILL, INT, STOP, CONT)을 전송하여 종료하거나 중지할 수 있습니다.
- **방향키 지원**: 위/아래 방향키 및 탭(Tab) 키를 통해 프로세스 목록을 쉽게 탐색할 수 있습니다.

### 빌드 및 실행 방법
`ncurses` 라이브러리가 시스템에 설치되어 있어야 합니다. (예: `sudo apt-get install libncursesw5-dev`)

```bash
cd System_Monitor
make
./monitor
```

---

## 2. Workspace Manager (`Workspace_Manager`)

`Workspace_Manager`는 터미널 환경에서 작업 중인 세션(실행 중인 `vim` 또는 `less` 등)을 저장하고, 나중에 동일한 상태로 복구해주는 작업 공간 관리 도구(`swr.c`)입니다.

### 주요 기능
- **작업 상태 저장 (`save`)**: 현재 실행 중인 타겟 프로세스의 실행 명령어와 작업 디렉토리 경로를 파악하여 파일(기본 `.swr_session`)에 저장합니다. `-add` 옵션으로 기존 목록에 추가할 수 있습니다.
- **작업 상태 복구 (`load`)**: 저장된 세션 파일을 읽어, `gnome-terminal`을 통해 새 창에서 이전에 작업하던 프로세스들을 일괄 복구하여 실행합니다.
- **작업 목록 확인 (`-ls`)**: 저장되어 있는 작업 세션 명령어 목록을 터미널에 출력합니다.
- **작업 삭제 (`-del`)**: 저장된 세션 목록 중 불필요해진 항목을 선택하여 부분적으로 삭제할 수 있습니다.

### 컴파일 및 사용법

```bash
# 컴파일
cd Workspace_Manager
gcc -o swr swr.c

# 현재 작업 상태 저장
./swr save

# 작업 상태 복구
./swr load

# 저장된 목록 확인
./swr -ls

# 저장된 작업 삭제
./swr -del

# 특정 이름으로 세션 관리
./swr save [name]
./swr load [name]
```

---

## 시스템 요구 사항
- 리눅스 기반 운영체제 (`/proc` 파일 시스템 사용)
- GCC 컴파일러
- `ncursesw` 라이브러리 (System Monitor)
- `gnome-terminal` (Workspace Manager 복구 기능)