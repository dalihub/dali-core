# DALi public 헤더 ABI 검사: 빌드 워크플로우

- 대상: dali-core, dali-adaptor, dali-ui를 빌드하는 개발자
- 대상 저장소: dali-core, dali-adaptor, dali-ui
- 작성일: 2026-12-18

## 1. 요약

세 저장소의 cmake 빌드에는 public 헤더 검사가 들어 있습니다. `make`를 하면
함께 실행되며, 따로 부를 명령은 없습니다. 검사가 하는 일은 두 가지입니다.

- `*/public-api`와 `*/extension-api` 아래의 헤더가 "ABI 안전 타입 설계 규칙"을
  어기면 `make`가 실패합니다.
- git 체크아웃에서는 이미 빌드된 앱이 의존하는 것이 이전 커밋과 달라졌는지도
  비교합니다. 달라진 것이 있으면 `make`가 실패합니다. 의도한 변경은 확인을 거쳐
  baseline 줄로 인정하면 통과합니다.

세 저장소는 같은 스크립트와 같은 cmake 훅을 씁니다. 그래서 흐름은 하나이고,
저장소마다 다른 것은 스크립트를 가져오는 곳, 읽는 헤더, 예외 목록(baseline)
뿐입니다.

```
dali-core     configure → make (검사) → install ─┐  스크립트와 dali-core 헤더를 설치
                                                 ▼
dali-adaptor  configure → make (검사) → install ─┐  dali-adaptor 헤더를 설치
                                                 ▼
dali-ui       configure → make (검사)
```

| | dali-core | dali-adaptor | dali-ui |
|---|---|---|---|
| 스크립트 | 자기 `scripts/`의 것 | 설치된 dali-core의 것 | 설치된 dali-core의 것 |
| 먼저 install되어 있어야 하는 것 | 없음 | dali-core | dali-core, dali-adaptor |
| 검사하는 헤더 디렉터리 | `dali/public-api` | `dali/public-api`, `dali/extension-api` | `dali-ui-foundation/public-api`, `dali-ui-foundation/extension-api`, `dali-ui-components/public-api`, `dali-ui-scene3d/public-api` |
| 헤더 수 | 123 | 43 | 252 |
| baseline 항목 수 (위반이지만 인정되어 보고하지 않는 것) | 22 | 12 | 69 |
| 헤더 검사 시간 | 약 1초 | 약 0.6초 | 약 2초 |
| public 헤더가 이전 커밋과 다를 때의 헤더 검사 시간 | 약 3.5초 | 약 2.5초 | 약 9초 |
| 검사와 관련해 install하는 것 | 스크립트, `dali3-core.pc`의 스크립트 경로 | 없음 | 없음 |
| GBS spec이 주는 값 | `ON` | `AUTO` | `AUTO` |

## 2. 준비

- clang-query 14 이상, python3, pkg-config가 필요합니다. clang-query는
  `clang-query`, 그다음 `clang-query-22`부터 `clang-query-14`까지의 순서로 찾고,
  그중 실행되고 14 이상인 첫 번째 것을 씁니다. `clang-query`가 더 오래된
  버전이거나, 공유 라이브러리가 없어 실행되지 않는 것처럼 `--version` 명령이
  실패해도, `clang-query-18`이 함께 설치되어 있으면 그것으로 검사합니다.
- clang-query는 Ubuntu의 `clang-tools` 패키지에 있습니다. `dali_env`로 환경을
  새로 만들면 함께 설치됩니다. 이미 환경이 있는 PC에서는
  `sudo apt install clang-tools`를 실행합니다.
- 빌드 순서는 dali-core, dali-adaptor, dali-ui이고, 앞의 두 저장소는
  install까지 해야 합니다. 원래의 빌드 순서와 같습니다.
- 아래 저장소를 install한 prefix를 `PKG_CONFIG_PATH` 없이 `CMAKE_PREFIX_PATH`로만
  지정해도 됩니다. 빌드의 검사는 CMake가 찾은 `.pc` 파일의 디렉터리를 함께
  받습니다. 순서는 CMake와 같아서, 같은 패키지가 `PKG_CONFIG_PATH`에도 있으면
  그쪽을 먼저 씁니다. 이런 빌드에서 스크립트를 직접 실행할 때는 그 prefix의
  `lib/pkgconfig`를 `PKG_CONFIG_PATH`에 넣습니다.
- 도구나 스크립트가 없어도 빌드는 됩니다. 기본 설정에서는 검사만 빠지고,
  configure 출력에 그 사실이 한 줄로 나옵니다.

## 3. configure

각 저장소의 `build/tizen/CMakeLists.txt`가 `build/tizen/abi-type-design-check.cmake`를
불러 검사 타깃을 만듭니다. 옵션을 주지 않아도 됩니다.

| cmake 변수 | 기본값 | 뜻 |
|---|---|---|
| `ENABLE_ABI_TYPE_DESIGN_CHECK` | `AUTO` | `AUTO`: clang-query, python3, 스크립트가 있으면 실행하고 없으면 건너뜁니다. 크로스 빌드와 Linux가 아닌 호스트에서는 실행하지 않습니다. `ON`: 없으면 configure 오류입니다. `OFF`: 끕니다 |
| `ABI_TYPE_DESIGN_CHECK_SCRIPT` | 빈 값 | 스크립트 경로를 직접 지정합니다 |
| `ABI_TYPE_DESIGN_CHECK_BASE` | 빈 값 | 비교할 커밋을 지정합니다. 5장 참고 |
| `ABI_TYPE_DESIGN_CHECK_FAIL_ON` | 빈 값 | 실패로 처리할 비교 검사의 목록입니다. 빈 값이면 열 비교 검사 전부이고, 목록에 없는 검사는 경고가 됩니다. 5장 참고 |

스크립트는 다음 순서로 찾습니다.

1. `ABI_TYPE_DESIGN_CHECK_SCRIPT`로 지정한 경로
2. 저장소 자신의 `scripts/check-abi-safe-type-design.py` (dali-core)
3. 설치된 dali-core의 `dali3-core.pc`에 적힌 경로 (dali-adaptor, dali-ui는 보통
   이것)
4. 옆이나 안에 체크아웃된 dali-core 소스 트리의 `scripts/`

검사가 켜졌는지는 configure 출력으로 확인합니다.

| configure 출력 | 뜻 |
|---|---|
| `ABI type design check: <스크립트> with <clang-query>` | 켜짐 |
| 위 줄 끝에 `; a difference from an earlier commit fails the build for: <목록>` | 켜짐. `ABI_TYPE_DESIGN_CHECK_FAIL_ON`에 준 목록의 비교 검사만 실패로 처리 |
| `ABI type design check: skipped (not found: ...)` | 도구나 스크립트가 없어 빠짐 |
| `ABI type design check: skipped (cross build)` | 크로스 빌드(cmake에 다른 대상의 툴체인을 지정한 빌드)라 빠짐. GBS 빌드는 해당하지 않음 |
| `ABI type design check: off` | `OFF`로 끔 |

configure는 세 가지를 더 정합니다.

- 저장소에 `.git`이 있으면 이전 커밋과의 비교가 켜지고, 소스 파일(`.cpp` 파일과
  그 옆의 헤더)을 텍스트로 읽는 검사(속성 등록, enum 문자열, 시그널과 액션의
  이름)를 실행하는 단계가 추가됩니다. 어느 검사가 그런지는 스크립트가 정하고, 훅은
  `--source-checks only`와 `--source-checks skip`으로 두 단계를 나눕니다. 이
  옵션이 없는 이전 dali-core의 스크립트에는 `property-reg-change` 하나만
  이름으로 넘깁니다.
- configure할 때의 `PKG_CONFIG_PATH`가 검사 명령에 기록됩니다. 나중에 다른
  셸에서 `make`를 해도 같은 하위 패키지를 찾습니다.
- 하위 패키지의 pkg-config 이름(`dali3-core`, `dali3-adaptor`)이 검사 명령에
  기록됩니다. 이름의 숫자는 `CMakeLists.txt`의 `DALI_API_MAJOR`에서 옵니다.

## 4. make

검사는 기본 타깃에 들어 있습니다. 라이브러리 컴파일과 독립된 타깃이어서 병렬
빌드에서는 컴파일과 나란히 실행됩니다. 단계는 둘입니다.

| 단계 | 로그의 줄 | 다시 실행되는 조건 | 시간 |
|---|---|---|---|
| 헤더 검사 | `Checking the public headers against the ABI-safe type design rules` | 검사 대상 헤더, baseline, 스크립트, 검사 옵션이 바뀜 | 1장 표 참고 |
| 소스 파일 비교 | `Comparing the registrations and the enum strings of the source files with an earlier commit` | 모듈 디렉터리의 `.cpp`와 헤더, baseline, 스크립트, 검사 옵션이 바뀜. git 체크아웃에서만 있음 | 약 0.2초 |

- 바뀐 것이 없으면 두 단계 모두 실행되지 않습니다.
- 파일이 추가되거나 삭제되어 검사 대상 헤더나 소스 파일의 목록이 달라진 경우에도
  해당 단계가 다시 실행됩니다. `public-api`, `extension-api` 디렉터리가 새로
  생긴 경우와 baseline 파일이 추가되거나 삭제된 경우도 같습니다.
- public 헤더가 포함하는 헤더가 바뀐 경우에도 두 단계가 다시 실행됩니다. 이
  저장소의 public이 아닌 헤더와, 설치된 하위 패키지의 헤더가 모두 해당합니다.
  헤더 검사는 자신이 읽은 헤더의 목록을 스탬프 파일에 남기고, 빌드는 그중 바뀐
  것이 있는지 매번 확인합니다(로그의 `Built target ...abi_type_design_check_base`
  줄). 설치된 dali-core의 스크립트가 이 동작보다 오래된 것이면 확인하지
  않습니다.
- 하위 패키지의 pkg-config 파일이 바뀌어 `pkg-config`가 주는 컴파일 플래그가
  달라진 경우에도 두 단계가 다시 실행됩니다. include 디렉터리가 다른 곳으로
  바뀌면 이전 디렉터리의 헤더가 그대로 남아 있어도 검사가 읽는 헤더가 달라지기
  때문입니다. 헤더 검사는 그때의 플래그도 스탬프 파일에 남기고, 빌드는 매번
  지금의 플래그와 비교합니다.
- 실패한 단계는 통과할 때까지 `make`마다 다시 실행됩니다.
- 이전 커밋과 비교하지 못했거나 일부만 비교한 단계도 `make`마다 다시 실행되고,
  그때마다 이유를 한 줄로 알립니다. 통과했더라도 비교가 빠진 것을 잊지 않게
  하기 위해서입니다. 설치된 dali-core의 스크립트가 이 동작보다 오래된 것이면
  그 줄은 한 번만 나옵니다.
- git 체크아웃에서는 빌드마다 비교 기준 커밋이 무엇인지도 다시 읽고, 직전 빌드
  때와 다른 커밋이면 두 단계를 다시 실행합니다. fetch, rebase, 커밋 뒤나
  `ABI_TYPE_DESIGN_CHECK_BASE`로 지정한 브랜치가 이동한 경우입니다. 설치된
  dali-core의 스크립트가 이 동작보다 오래된 것이면 다시 읽지 않습니다.
- 라이브러리를 컴파일하지 않고 검사만 실행하려면 configure 뒤에
  `make abi_type_design_check`를 부릅니다.

두 단계가 실행하는 검사는 다음과 같습니다. 정확한 보고 조건은
[abi-safe-type-design-checks.ko.md](abi-safe-type-design-checks.ko.md)에
있습니다.

| 검사 | 보고하는 것 | 결과 |
|---|---|---|
| `owner-copy` | 소멸자와 raw 포인터 멤버가 있는데 복사를 컴파일러에 맡긴 클래스 | 실패 |
| `special-members` | 클래스 종류에 맞지 않거나 짝이 맞지 않는 특수 멤버 함수 | 실패 |
| `move-noexcept` | `noexcept`가 아닌 이동 연산 | 실패 |
| `enum-sentinel` | 열거자가 추가되면 값이 바뀌는 마지막 열거자, 유효 범위 표식 | 실패 |
| `all-flag` | 이름 있는 플래그의 OR이 아닌 `ALL`, 빠진 플래그가 있는 `ALL` | 실패 |
| `extension-slot` | 슬롯이 없는 클래스, 슬롯 뒤의 가상 함수, 배너 누락, 중첩 `Extension` | 실패 |
| `std-type` | 표준 라이브러리 타입을 쓰는 멤버, 함수, 변수, 기반 클래스 | 실패 |
| `std-include` | 허용 목록에 없는 표준 헤더의 include | 실패 |
| `inline-change` | 이전 커밋과 내용이 달라지거나 사라진 인라인 함수 정의, 값, 기본 멤버 초기화, 매크로. 본문이나 값 없이 선언되어 있던 함수와 변수에 새로 생긴 본문과 값 | 실패 (비교) |
| `default-arg-change` | 이전 커밋과 값이 달라지거나 사라진 기본 인자 | 실패 (비교) |
| `function-change` | 헤더에 본문 없이 선언되어 있다가 사라지거나 시그니처가 달라진 함수. `= default`, `= delete`가 되었거나, export되지 않게 되었거나, `noexcept`가 빠진 함수 | 실패 (비교) |
| `enum-value-change` | 이전 커밋과 값이 달라지거나 사라진 열거자 | 실패 (비교) |
| `member-change` | 이전 커밋과 기반 클래스, 데이터 멤버, 정렬이 달라진 클래스, 사라진 클래스 | 실패 (비교) |
| `property-index-change` | 이전 커밋과 값이 달라지거나 사라진 속성 인덱스 | 실패 (비교) |
| `property-reg-change` | 이전 커밋과 달라지거나 사라진 소스 파일의 속성 등록. 소스 파일 비교 단계가 실행 | 실패 (비교) |
| `enum-string-change` | 소스 파일(`.cpp`와 헤더)의 enum 문자열 테이블에서 사라지거나 다른 값을 가리키게 된 문자열. 소스 파일 비교 단계가 실행 | 실패 (비교) |
| `signal-name-change` | 소스 파일에 등록되어 있다가 사라지거나 이름이 바뀐 시그널. 소스 파일 비교 단계가 실행 | 실패 (비교) |
| `action-name-change` | 소스 파일에 등록되어 있다가 사라지거나 이름이 바뀐 액션. 소스 파일 비교 단계가 실행 | 실패 (비교) |

## 5. 결과와 대응

검사가 통과하면 결과 줄 하나만 나옵니다.

```
dali-ui: 252 header(s) checked: 0 finding(s), 69 accepted by the baseline, 0 stale baseline entries.
```

그 밖의 출력과 할 일은 다음과 같습니다.

| 출력 | 뜻 | `make` | 할 일 |
|---|---|---|---|
| `파일:줄: [검사 이름] 메시지` | 규칙 위반 | 실패 | 헤더를 고칩니다. 새 타입을 통과시키려고 baseline에 줄을 추가하지 않습니다 |
| `...: stale baseline entry, remove it: ...` | 위반이 고쳐져 더는 맞지 않는 baseline 줄 | 실패 | 그 줄을 같은 변경에서 지웁니다 |
| `파일:줄: [...-change] 메시지`와 `N of them fail the check` | 이전 커밋과 달라지거나(`differs from`) 사라진(`is gone`) 것, 헤더에 새로 생긴 본문과 값(`is new`) | 실패 | 결과에 나온 규칙에 비춰 판단합니다. 이미 릴리스된 것이면 되돌립니다. 의도한 변경이면 아래 "달라진 것을 확인하고 인정하기"를 따릅니다 |
| `파일:줄: warning: [...-change] 메시지` | 위와 같으나 `ABI_TYPE_DESIGN_CHECK_FAIL_ON`에서 뺀 검사가 보고한 것 | 성공 | 위와 같이 판단합니다 |
| `N difference(s) from <기준 커밋> accepted by the baseline` | baseline 줄로 인정된 변경의 수 | 성공 | 없음 |
| `...: baseline entry without a reason accepts nothing, give the reason: ...` | 이유가 없거나 이유가 아직 `TODO`인 baseline 줄. 그 줄이 가리키는 위반이나 변경은 그대로 보고됩니다 | 실패 | 확인을 거친 뒤 이유를 적습니다 |
| `<저장소>: compared with the previous commit only, because the branch has no upstream branch: ...` | 브랜치에 upstream이 없어 바로 앞 커밋과만 비교함. 브랜치의 그 앞 커밋들은 비교되지 않음 | 성공 | 아래 "이전 커밋과의 비교"대로 upstream을 주거나 기준 커밋을 지정합니다 |
| `<저장소>: <기준 커밋> is not in the history of the current branch, ...` | 지정한 기준 커밋이 현재 브랜치의 이력에 없음. 갈라진 뒤 그쪽에서 바뀐 것도 이 트리에서 되돌린 것처럼 보고됩니다 | 보고된 것이 있으면 실패 | 릴리스 브랜치와의 비교처럼 의도한 것이면 그대로 둡니다. 아니면 아래 "이전 커밋과의 비교"대로 갈라진 커밋을 지정합니다 |
| `<저장소>: the headers of <기준 커밋> do not compile with the packages that are installed now: <오류>. They were compared as far as ...` | 기준 커밋의 헤더가 지금 설치된 하위 패키지로는 컴파일되지 않아, 읽는 데까지만 비교함. 오류가 걸린 선언은 비교에서 빠지고 줄에 그 수가 나옵니다 | 보고된 것이 있으면 실패 | 아래 "하위 저장소와 함께 바꾼 변경"을 봅니다 |
| `<저장소>: the working tree was not compared with another commit: <이유>` | 이전 커밋과 비교하지 못함. `make`마다 다시 나옵니다 | 성공 | 비교가 필요하면 기준 커밋을 지정합니다 |
| `check-abi-safe-type-design: ...` | 검사를 실행하지 못함 | 실패 | 9장을 봅니다 |

결과의 마지막에는 해당 규칙의 이름과 규칙 문서의 경로가 나옵니다.
`function-change`나 `enum-value-change`가 있으면 그 뒤에 검사 실행 문서의 절
이름과 그 문서의 경로가 나옵니다. 규칙은
[abi-safe-type-design.md](../rules/abi-safe-type-design.md)에 있고, 한글
번역은 [abi-safe-type-design.ko.md](abi-safe-type-design.ko.md)입니다. 검사
실행 방법은
[running-abi-safe-type-design-check.md](../rules/running-abi-safe-type-design-check.md)에
있고, 한글 번역은
[running-abi-safe-type-design-check.ko.md](running-abi-safe-type-design-check.ko.md)입니다.

### baseline

각 저장소의 `scripts/abi-safe-type-design-baseline.txt`에 있는 위반은 보고하지
않습니다. 한 줄은 `검사 경로 심볼  # 이유` 형식입니다. baseline 줄은 기록된
결정이거나 규칙보다 먼저 릴리스된 타입입니다. 이전 커밋과 달라진 것을 인정하는
줄은 동작이 달라서 아래에 따로 적었습니다.

새 위반을 예외로 인정하기로 했으면 그 저장소의 baseline 파일에 한 줄을
추가합니다.

1. 인정할지는 리뷰에서 결정합니다. 새 타입을 통과시키려고 줄을 추가하지
   않습니다. 타입을 고칠 수 없거나 규칙이 그 타입에 맞지 않는 이유가 있어야
   합니다.
2. 저장소 루트에서 `--update-baseline`으로 줄을 만듭니다. 지금 있는 위반 전부로
   파일을 다시 씁니다. 이미 있던 줄은 이유까지 그대로 두고, 새 줄에는
   `# TODO: give the reason`을 붙이며, 고쳐져서 더는 맞지 않는 줄은 뺍니다.

   ```sh
   scripts/check-abi-safe-type-design.py --update-baseline   # dali-core의 루트에서
   dali3-check-abi-safe-type-design --update-baseline        # dali-adaptor, dali-ui의 루트에서
   ```

   줄을 직접 적어도 됩니다. 심볼을 적는 방법은 검사마다 다르며,
   [abi-safe-type-design-checks.ko.md](abi-safe-type-design-checks.ko.md)의 "결과와
   baseline"에 표가 있습니다.
3. `TODO`를 이유로 바꿉니다. 무엇을 언제 결정했는지 알 수 있게 적습니다. 이유가
   없거나 `TODO`로 남은 줄은 아무것도 인정하지 않으므로, 2번의 명령만으로는
   검사가 통과하지 않습니다.

   ```
   enum-sentinel dali/public-api/object/property.h AccessMode::ACCESS_MODE_COUNT  # decision 2026-12-15: kept, no access mode will be added
   ```

4. `git diff`로 인정하려던 줄만 추가되었는지 확인합니다. `--update-baseline`은
   지금 있는 위반을 모두 넣기 때문입니다.
5. 헤더 변경과 같은 커밋에 넣습니다. baseline이 바뀌면 다음 빌드가 검사를 다시
   실행합니다.

### 이전 커밋과의 비교

- 비교 기준은 현재 브랜치가 upstream 브랜치에서 갈라진 커밋입니다. 로컬 커밋
  전체와 커밋하지 않은 변경이 모두 비교됩니다.
- 브랜치에 upstream이 없으면 바로 앞 커밋 `HEAD^`와만 비교합니다. detached
  `HEAD`와, fork에서 만들어 upstream을 지정하지 않은 브랜치가 그렇습니다. 커밋이
  여럿인 브랜치라면 마지막 커밋만 비교되므로 검사가 그 사실을 한 줄로 알립니다.
  브랜치가 갈라져 나온 원격 브랜치를 upstream으로 주면 브랜치 전체가 비교됩니다.

  ```sh
  git branch --set-upstream-to=<원격>/<브랜치>   # 예: upstream/devel
  ```

- 다른 커밋과 비교하려면 `-DABI_TYPE_DESIGN_CHECK_BASE=<커밋>`을 줍니다. 지난
  릴리스의 태그를 주면 그 릴리스 이후의 변경 전체가 비교됩니다.
- 지정한 커밋은 다른 브랜치에 있더라도 그 커밋 그대로 비교합니다. 릴리스
  브랜치를 주면 그 브랜치에만 있는 것이 이 트리에서 사라진 것으로 보고되고,
  검사가 그 커밋이 현재 브랜치의 이력에 없다는 것을 한 줄로 알립니다. 갈라진 뒤
  그쪽에서 바뀐 것을 빼려면 두 브랜치가 갈라진 커밋을 줍니다.

  ```sh
  cmake -DABI_TYPE_DESIGN_CHECK_BASE=$(git merge-base HEAD <원격>/<브랜치>) ...
  ```
- shallow clone이어서 upstream에서 갈라진 커밋이 체크아웃에 없으면 비교하지
  않고 한 줄로 알립니다. `git fetch --unshallow`로 이력을 받거나 기준 커밋을
  지정합니다.
- 달라진 것이 있으면 `make`가 실패합니다. 되돌리거나 인정할 때까지 빌드마다
  다시 실행됩니다. 스크립트를 직접 실행해도 같은 결과가 나옵니다.

  ```sh
  scripts/check-abi-safe-type-design.py   # dali-core의 루트에서
  dali3-check-abi-safe-type-design        # dali-adaptor, dali-ui의 루트에서
  ```

- 새로 추가한 것은 보고하지 않습니다. 이전 커밋에 있다가 사라진 것은 `is gone`
  줄로 알리며, 그 줄의 파일과 줄 번호는 이전 커밋의 것입니다. 다른 파일로 옮긴
  선언은 이름과 시그니처로 찾아 비교합니다.
- 본문을 헤더와 `.cpp` 사이에서 옮긴 것도 보고합니다. 헤더에서 `.cpp`로 옮기면
  `is gone` 줄이, `.cpp`에서 헤더로 옮기면 `is new` 줄이 나옵니다.
- 스크립트는 변경이 앱을 깨뜨리는지 판단하지 못합니다. 결과가 같도록 본문만
  다르게 적은 경우와 아직 릴리스되지 않은 API를 고친 경우도 실패합니다. 그래서
  사람이 확인하고 인정하는 절차가 있습니다.

### 하위 저장소와 함께 바꾼 변경

기준 커밋의 헤더는 지금 설치된 하위 패키지를 상대로 컴파일합니다. dali-core의
API를 바꾸고 dali-adaptor나 dali-ui의 public 헤더를 거기에 맞추는 변경이면, 새
dali-core를 install한 뒤에는 기준 커밋의 헤더가 컴파일되지 않습니다. dali-core는
하위 저장소가 없어 해당하지 않습니다.

- 검사는 컴파일러가 읽는 데까지 비교하고, 첫 컴파일 오류와 함께 `the headers of
  <기준 커밋> do not compile with the packages that are installed now` 줄로
  알립니다. 이 줄은 `make`마다 다시 나옵니다.
- 오류가 없는 선언은 평소와 같이 비교됩니다. 오류가 걸린 기준 커밋의 선언은
  비교에서 빠지고, 줄에 그 수가 나옵니다(`without the N declaration(s) that an
  error is in`). 그 선언을 실제로 바꿨더라도 보고되지 않으므로, 이 줄이 나온
  변경은 리뷰에서 직접 확인합니다.
- 기준 커밋의 헤더가 찾지 못하는 `#include`가 9개 이상이면 비교하지 않고 `the
  working tree was not compared with another commit: the headers of <기준 커밋>
  do not compile ..., and the compiler stops at an error` 줄로 알립니다.
- 오류가 있는 선언과 그것을 쓰는 선언은 비교에서 빠지거나, 같은데도 달라졌다고
  보고될 수 있습니다. 그 줄에 나온 오류의 선언은 이번 변경에서 직접 고친
  선언이므로, 헤더의 diff로 직접 확인합니다.
- `ABI_TYPE_DESIGN_CHECK_FAIL_ON`에 검사 이름을 준 빌드에서는 이 경우가 오류로
  실패합니다.

### 달라진 것을 확인하고 인정하기

이전 커밋과 달라져서 실패한 변경은 확인을 거쳐 baseline 줄로 인정하면
통과합니다.

1. 보고된 줄마다 판단합니다. 이미 릴리스된 것을 바꿨거나, 이미 빌드된 앱이 새
   라이브러리와 어긋나게 되는 변경이면 되돌립니다. 인정할 수 있는 것은 그 밖의
   변경입니다. 아직 릴리스되지 않은 API의 변경, 결과가 같은 본문 수정, ABI를
   깨도 된다고 결정된 변경이 그렇습니다.
2. 저장소 루트에서 `--update-baseline`으로 줄을 만듭니다. 실패한 것마다 한 줄이
   `# TODO: give the reason`과 함께 추가됩니다. 줄을 직접 적어도 됩니다. 이
   줄은 3번에서 이유를 적기 전까지 아무것도 인정하지 않습니다.

   ```sh
   scripts/check-abi-safe-type-design.py --update-baseline   # dali-core의 루트에서
   dali3-check-abi-safe-type-design --update-baseline        # dali-adaptor, dali-ui의 루트에서
   ```

3. `TODO`를 이유로 바꿉니다. 무엇을 확인했고 누가 언제 결정했는지 알 수 있게
   적습니다.

   ```
   inline-change dali/public-api/math/math-utils.h IsPowerOfTwo_[bool_(unsigned_int)]  # 2026-12-21: same result, only the parameter was renamed
   member-change dali/public-api/math/vector2.h Vector2  # decision 2026-12-21: ABI break accepted for 3.1.0
   ```

4. `git diff`로 인정하려던 줄만 추가되었는지 확인합니다.
5. 헤더 변경과 같은 커밋에 넣습니다. 리뷰어는 헤더 변경과 baseline 줄을 함께
   보고 확인합니다. baseline이 바뀌면 다음 빌드가 검사를 다시 실행합니다.

이 줄은 다른 baseline 줄과 다르게 동작합니다.

- 비교 기준 커밋의 baseline에 없는 줄만 유효합니다. 커밋이 upstream에 들어가면
  그 줄은 더는 아무것도 인정하지 않습니다. 같은 선언을 나중에 또 바꾸면 다시
  실패하므로, 그때 다시 확인하고 이유가 다른 새 줄을 추가합니다.
- 함수를 가리키는 줄은 위 예의 `IsPowerOfTwo_[bool_(unsigned_int)]`처럼 이름과
  시그니처로 함수 하나만 인정합니다. 오버로드가 여럿 바뀌면 줄도 하나씩
  필요하고, 리뷰어는 줄마다 어느 함수인지 볼 수 있습니다. 시그니처는 보고 줄의
  대괄호 안에 나온 것입니다.
- upstream에 들어간 뒤의 줄은 실패가 아니므로 지우지 않아도 됩니다. 다음에
  `--update-baseline`을 실행하면 빠집니다.
- 새로 넣은 줄인데 인정할 변경이 없으면 `stale baseline entry`로 실패합니다.
  미리 넣어 둘 수 없고, 변경을 되돌렸으면 줄도 지웁니다.
- 변경과 줄을 서로 다른 커밋에 나누지 않습니다. upstream이 없는 체크아웃에서는
  바로 앞 커밋과 비교하므로 줄과 변경이 어긋납니다.
- 줄 하나는 그 파일의 그 이름을 가진 선언에 대해 그 검사가 보고한 것을 모두
  인정합니다. 이름을 적는 방법은
  [abi-safe-type-design-checks.ko.md](abi-safe-type-design-checks.ko.md)의 "결과와
  baseline"에 있습니다.

### 일부 검사를 경고로 낮추기

기본은 열 비교 검사 모두 실패입니다. `ABI_TYPE_DESIGN_CHECK_FAIL_ON`에 실패로
둘 검사만 적으면 나머지는 경고가 됩니다.

```sh
cmake -DABI_TYPE_DESIGN_CHECK_FAIL_ON=member-change,property-index-change ...   # 이 둘만 실패, 나머지는 경고
cmake -DABI_TYPE_DESIGN_CHECK_FAIL_ON=none ...                                  # 열 검사 전부 경고
```

- 경고는 `파일:줄: warning: [검사 이름] 메시지` 형태이고 `make`는 성공합니다.
  해당 파일을 바꾼 직후의 빌드에 한 번만 나옵니다. 다시 보려면 스크립트를 직접
  실행합니다.
- 검사 이름을 주면 비교하지 못했거나 일부만 비교한 경우도 실패입니다. 요청한
  검사가 비교 없이 통과하는 것을 막기 위해서입니다. 빈 값과 `none`에서는 한
  줄로 알리고, 비교한 데까지의 결과로 판정합니다.
- 리팩터링 도중처럼 인정을 받기 전에 install과 테스트를 계속해야 하면, 자기
  빌드 디렉터리에서만 `none`으로 낮춥니다. 달라진 것은 경고로 계속 보입니다.
  변경을 올리기 전에는 빈 값으로 되돌려 확인합니다.
- 목록이나 비교 기준을 바꿔 다시 configure하면 다음 `make`에서 검사가 다시
  실행됩니다.

## 6. make install

- dali-core는 스크립트를 `dali3-check-abi-safe-type-design`으로 설치하고, 그
  경로를 `dali3-core.pc`의 `abi_type_design_check` 변수에 적습니다.
  dali-adaptor와 dali-ui의 빌드는 이 설치본으로 검사합니다.
- dali-adaptor와 dali-ui는 검사와 관련해 설치하는 것이 없습니다.
- 스크립트를 고쳤으면 dali-core를 다시 install해야 나머지 두 저장소의 빌드에
  반영됩니다. 설치본이 바뀌면 두 저장소의 다음 `make`가 검사를 다시 실행합니다.

## 7. GBS 빌드

- Tizen 9 이상에서는 기본으로 켜집니다. spec이 clang-query가 들어 있는
  `clang` 패키지를 빌드 의존성에 넣습니다.
- dali-core의 spec은 `ON`을 줍니다. dali-adaptor와 dali-ui의 spec은 `AUTO`를
  줍니다. 두 저장소의 스크립트는 빌드 루트의 `dali3-devel` rpm에서 오는데, 그
  rpm이 스크립트보다 오래됐으면 검사를 건너뛰고 빌드를 계속하기 위해서입니다.
  검사가 실제로 실행됐는지는 로그의 `ABI type design check:` 줄로 확인합니다.
- 빌드 루트의 소스는 git 체크아웃이 아니므로 이전 커밋과의 비교는 하지
  않습니다. 비교 검사는 아무것도 보고하지 않고, `ABI_TYPE_DESIGN_CHECK_FAIL_ON`과
  baseline의 비교 검사 줄도 영향이 없습니다. 이전 커밋과 달라진 것은 git
  체크아웃에서 하는 빌드에서만 잡힙니다.
- armv7l 에뮬레이션에서는 검사에 수십 초가 걸립니다.
- Tizen 8은 clang이 오래되어 꺼져 있습니다.
- 검사와 clang 없이 빌드하려면 다음과 같이 줍니다.

  ```sh
  gbs build ... --define "enable_abi_type_design_check 0"
  ```

## 8. 여러 저장소를 함께 바꿀 때

- dali-core, dali-adaptor, dali-ui 순서로 빌드하고 install합니다. 스크립트나
  규칙을 바꾼 경우에도 이 순서여야 아래 저장소가 새 스크립트로 검사됩니다.
- `build/tizen/abi-type-design-check.cmake`는 세 저장소에 같은 사본이 있습니다.
  dali-core에서 고치고 나머지 둘에 복사합니다.
- 스크립트를 고쳤으면 dali-core에서 스크립트의 테스트를 실행합니다.

  ```sh
  python3 -m unittest discover -s scripts/tests
  ```

- 검사를 바꿨으면
  [abi-safe-type-design-checks.ko.md](abi-safe-type-design-checks.ko.md)도
  함께 바꿉니다.
- baseline은 저장소마다 따로 있습니다. 한 저장소의 줄을 다른 저장소로 옮기지
  않습니다.

변경을 올리기 전에는 public 헤더나 속성 등록을 바꾼 저장소의 루트에서
스크립트를 한 번 직접 실행해 통과하는지 확인합니다.

## 9. 문제가 생겼을 때

| 증상 | 원인 | 조치 |
|---|---|---|
| configure에 `skipped (not found: clang-query)` | clang-query가 없음 | clang-query 14 이상을 설치하고 다시 configure합니다 |
| configure에 `skipped (not found: the check script of dali-core ...)` | dali-core가 install되지 않았거나, 설치본이 스크립트보다 오래됨 | dali-core를 빌드하고 install합니다 |
| `the headers do not compile ... file not found` | 하위 패키지가 install되지 않았거나 `PKG_CONFIG_PATH`에서 보이지 않음 | dali-adaptor는 dali-core를, dali-ui는 dali-core와 dali-adaptor를 install합니다 |
| 빌드의 검사는 통과하는데 직접 실행하면 `file not found` | 하위 패키지를 `CMAKE_PREFIX_PATH`로만 지정한 빌드. 빌드는 CMake가 찾은 `.pc` 디렉터리를 검사에 넘기지만 셸에는 그 경로가 없음 | 그 prefix의 `lib/pkgconfig`를 `PKG_CONFIG_PATH`에 넣고 실행합니다 |
| `the headers do not compile`과 그 밖의 컴파일 오류 | 헤더가 단독으로 컴파일되지 않는 변경 | 헤더를 고칩니다 |
| configure에 `skipped (not found: clang-query 14 or newer (... is version N))` | 찾은 clang-query가 모두 14보다 오래됨 | 14 이상을 설치하고 다시 configure합니다 |
| configure에 `skipped (not found: clang-query 14 or newer (... --version failed with ...))` | 찾은 clang-query가 실행되지 않음. 뒤에 종료 상태나 시작하지 못한 이유가 나옵니다 | 그 clang-query를 다시 설치하거나 지우고, 14 이상이 실행되는지 확인한 뒤 다시 configure합니다 |
| `clang-query 14 or newer is needed` | 스크립트를 직접 실행했는데 clang-query가 모두 오래된 버전이거나 실행되지 않음 | 14 이상을 설치합니다 |
| 헤더를 바꿨는데 비교 검사가 아무것도 보고하지 않음 | 비교 기준 커밋에 이미 그 변경이 있음, 또는 git 체크아웃이 아님 | 스크립트를 직접 실행합니다. 필요하면 `--base`로 기준 커밋을 줍니다 |
| `the working tree was not compared with another commit: ... HEAD^ cannot be read` | upstream이 없고 커밋이 하나뿐인 체크아웃 | `-DABI_TYPE_DESIGN_CHECK_BASE=<커밋>`을 주거나 그대로 둡니다 |
| `the working tree was not compared with another commit: ... the commit where the branch left <upstream> is not in this checkout` | shallow clone이어서 upstream에서 갈라진 커밋이 없음 | `git fetch --unshallow`를 하거나 `-DABI_TYPE_DESIGN_CHECK_BASE=<커밋>`을 줍니다 |
| `compared with the previous commit only, because the branch has no upstream branch` | 브랜치에 upstream이 없음. fork의 브랜치에서 흔함 | `git branch --set-upstream-to=<원격>/<브랜치>`를 하거나 `-DABI_TYPE_DESIGN_CHECK_BASE=<커밋>`을 줍니다 |
| `the headers of <기준 커밋> do not compile with the packages that are installed now` | 하위 저장소의 API 변경에 맞춰 이 저장소의 public 헤더를 바꿈 | 5장의 "하위 저장소와 함께 바꾼 변경"을 봅니다 |
| 통과했는데도 검사가 `make`마다 다시 실행됨 | 이전 커밋과 비교하지 못했거나 일부만 비교함 | 출력의 안내 줄에 나온 원인을 없앱니다 |
| `make`가 `[...-change]` 줄로 계속 실패 | 이전 커밋과 달라진 것이 있고 인정되지 않음 | 변경을 되돌리거나, 5장의 "달라진 것을 확인하고 인정하기"를 따릅니다 |
| baseline 줄을 넣었는데도 `[...-change]` 줄로 실패 | 경로나 이름이 보고된 것과 다름, 또는 이유까지 같은 줄이 비교 기준 커밋에 이미 있음 | `--update-baseline`으로 줄을 다시 만들거나, 이유를 새로 적은 줄을 추가합니다 |
| `baseline entry without a reason accepts nothing` | baseline 줄에 이유가 없거나 `TODO`로 남아 있음 | 확인을 거친 뒤 `TODO`를 이유로 바꿉니다 |
| `baseline entry that names a function without its signature accepts nothing` | 함수를 가리키는 baseline 줄에 이름만 있음. 줄 하나는 함수 하나만 인정함 | 그 줄 끝의 `write ...`에 나온 심볼로 바꿉니다. 오버로드가 여럿 바뀌었으면 줄을 하나씩 둡니다 |
| `'<이름>' is not a check of this script` | baseline 줄의 검사 이름이 틀렸거나, 설치된 dali-core의 스크립트가 그 검사보다 오래됨 | 이름을 고치거나, dali-core를 빌드하고 install합니다 |
| `stale baseline entry, remove it: <...-change> ...` | 새로 넣은 baseline 줄이 인정할 변경이 없음 | 그 줄을 지웁니다 |
| configure 오류 `... is of an older dali-core and cannot fail on a comparison check` | 설치된 스크립트에 `--fail-on`이 없음 | dali-core를 빌드하고 install합니다 |
| dali-core에서 스크립트를 직접 실행하면 `dali-namespace.h`를 찾지 못함 | cmake가 만드는 헤더가 아직 없음 | 빌드를 한 번 configure합니다 |

## 관련 문서

- 규칙: [abi-safe-type-design.md](../rules/abi-safe-type-design.md),
  한글 번역 [abi-safe-type-design.ko.md](abi-safe-type-design.ko.md)
- 검사 실행:
  [running-abi-safe-type-design-check.md](../rules/running-abi-safe-type-design-check.md),
  한글 번역
  [running-abi-safe-type-design-check.ko.md](running-abi-safe-type-design-check.ko.md)
- 검사별 보고 조건:
  [abi-safe-type-design-checks.ko.md](abi-safe-type-design-checks.ko.md)
