# Ex Anima Combat Sandbox

행동 모방학습을 검증하는 C++ 2D 탑뷰 전투 환경이다. 원거리 공격, 근거리 공격, 패링과 회피를 제공하는 전투에서 시연자와 학습 모델의 판단을 비교한다.

- 안정형 시연은 거리 유지, 회피와 원거리 공격을 중심으로 한다.
- 적극형 시연은 접근, 근거리 공격과 패링을 중심으로 한다.
- 같은 상대와 초기 조건에서 두 방식이 모두 유효하도록 설계한다.

현재 구현은 플레이어 조작, 두 시연 성향의 규칙 기반 정책, 고정 시드와 에피소드 기록·재생을 제공한다. Core 모델 연결은 공개 인터페이스가 준비된 뒤 추가한다.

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

상대의 노란 범위와 게이지는 공격 준비를 나타낸다. 게이지가 차기 전에 범위를 벗어나거나, 공격이 들어올 때 패링·회피한다.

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

시뮬레이션은 60 Hz 고정 틱으로 동작한다. 기록에는 시드, 틱별 관측, 요청한 행동, 적용한 행동과 결과가 들어간다. `--replay`는 저장한 입력으로 시뮬레이션을 실행해 기록과 일치하는지 검사한다.

[에피소드 TSV 규격](https://github.com/ex-anima/docs/blob/62e896ad79fefa8ccd592a98fc8fe2a6c334f854/SANDBOX_EPISODE_LOG.md) · [통합 프로젝트 기획서 v0.2](https://github.com/ex-anima/docs/blob/62e896ad79fefa8ccd592a98fc8fe2a6c334f854/PROJECT_PLAN.md)
