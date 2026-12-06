# Ex Anima Combat Sandbox

행동 모방학습을 검증하는 C++ 2D 탑뷰 전투 환경이다. 원거리 공격, 근거리 공격, 패링과 회피를 제공하는 전투에서 시연자와 학습 모델의 판단을 비교한다.

- 안정형은 상대의 공격 범위 밖에서 거리를 유지하며 원거리 공격을 사용한다.
- 적극형은 공격 범위 밖으로 물러난 뒤, 상대가 회복하는 동안 접근해 근거리 공격을 사용한다.
- 같은 상대와 초기 조건에서 두 방식이 모두 유효하도록 설계한다.

현재 구현은 플레이어 조작, 두 시연 성향의 규칙 기반 정책, 고정 시드와 에피소드 기록·재생을 제공한다. Core 모델 연결은 Experiment Suite의 후보 실행기를 통해 실행한다.

## Windows에서 플레이

CMake 3.20 이상과 C++17 컴파일러가 필요하다. Windows 플레이 창은 Win32/GDI를 사용한다. 무렌더링 모드와 기록 검증은 C++ 표준 라이브러리를 사용한다.

```powershell
cmake -S . -B build
cmake --build build --config Release
.\build\Release\exanima-sandbox.exe
```

| 키 | 동작 |
| --- | --- |
| Enter | 전투 시작 |
| W/A/S/D | 이동 |
| J | 근거리 공격 |
| K | 상대 위치를 향해 투사체 발사 |
| L | 패링 |
| Space | 이동 방향으로 회피. 방향 입력이 없으면 상대 반대 방향으로 이동 |
| R | 같은 시드의 초기 상태로 돌아가기 |
| Esc | 종료 |

노란 원은 상대의 공격 범위이고, 노란 게이지가 차면 공격이 들어온다. 이동으로 원 밖에 나가면 피할 수 있다. 회복 중에는 청록색 게이지가 줄어들며, 이때 접근하면 근거리 공격의 피해가 커진다. 패링·회피는 공격 범위 안에 남았을 때 사용할 수 있다.

## Windows에서 기록 관전

Sandbox 창에서 `Ctrl+O`로 에피소드 TSV를 열거나 시작할 때 경로를 전달한다.

```powershell
.\build\Release\exanima-sandbox.exe --watch .\build\cautious-42\episode-1.tsv
```

| 키 | 동작 |
| --- | --- |
| Ctrl+O | 에피소드 파일 열기 |
| Space | 재생 또는 일시정지 |
| → | 일시정지하고 한 틱 앞으로 이동 |
| Home | 일시정지하고 첫 틱으로 돌아가기 |
| Esc | 창 닫기 |

관전은 TSV에 저장된 상태를 초당 60틱으로 표시한다. 모델 추론과 전투 재시뮬레이션은 수행하지 않는다. 기록은 첫 틱에서 일시정지 상태로 열리고, 마지막 틱에 도달하면 멈추면서 종료 사유를 표시한다. 마지막 화면에는 마지막 행의 `next_*` 좌표·체력과 결과를 사용한다. 마지막 입력을 적용한 직후의 투사체와 공격 준비·회복 상태는 TSV에 저장되지 않는다.

LF 줄바꿈, 지정된 열 순서, 한 행 이상의 연속된 틱과 `# end` 종료 행을 갖춘 v1·v2 및 v3 `layout=inset` 에피소드 TSV를 지원한다. 저장 중인 `.partial`, 틱이 없거나 종료 행이 누락된 파일, 다른 버전·레이아웃, CRLF로 바꾼 TSV와 CSV·JSON 형식은 지원하지 않는다.

## 기록과 무렌더링 실행

`--record`에는 아직 생성되지 않은 디렉터리를 지정한다. 예시의 부모 디렉터리 `build`는 빌드 과정에서 생성된다.

```powershell
$sandbox = ".\build\Release\exanima-sandbox.exe"
& $sandbox --seed 42 --record build/human-42
& $sandbox --headless --policy cautious --seed 42 --ticks 3600 --record build/cautious-42
& $sandbox --headless --policy aggressive --seed 42 --ticks 3600 --record build/aggressive-42
& $sandbox --replay build/human-42/episode-1.tsv
ctest --test-dir build -C Release --output-on-failure
```

시뮬레이션은 60 Hz 고정 틱으로 동작한다. 기본 배치의 v2 TSV는 시드, 틱별 관측, 요청·적용 행동과 결과를 기록한다. 변경 배치 `--layout inset`의 외부 정책 실행은 v3 TSV를 사용한다. `--replay`는 v1·v2·v3의 기록에 맞는 규칙과 배치로 결과를 검사한다.

`--policy-stdio`로 외부 정책을 연결하면 매 틱의 관측을 표준 출력으로 받고 이동과 행동을 표준 입력으로 보낼 수 있다. [외부 정책 인터페이스](https://github.com/ex-anima/docs/blob/main/SANDBOX_DECISIONS.md#외부-정책-실행)

## 배포 모델 평가

v0.1.2 Windows x64 패키지에 안정형·공격형 모델과 후보 실행기가 들어 있다. 실행기는 같은 시드를 두 모델에 적용하고 Sandbox 재생을 검사한다. 기본 배치의 48개 평가 시드에서 두 성향을 모두 재현했고, 생성한 재생 96개가 기존 검증과 일치했다. [릴리스](https://github.com/ex-anima/docs/releases/tag/v0.1.2) · [실행 명령과 검증 결과](https://github.com/ex-anima/docs/blob/main/DEVELOPMENT_STATUS.md#전투-기준선과-재현-조건)

[에피소드 TSV 규격](https://github.com/ex-anima/docs/blob/main/SANDBOX_EPISODE_LOG.md) · [통합 프로젝트 기획서 v0.2](https://github.com/ex-anima/docs/blob/main/PROJECT_PLAN.md)
