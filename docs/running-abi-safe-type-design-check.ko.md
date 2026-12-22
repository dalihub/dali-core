# ABI 안전 타입 설계 검사 실행

> 이 문서는 [running-abi-safe-type-design-check.md](../rules/running-abi-safe-type-design-check.md)의 한글 번역본입니다.

public 타입 설계 규칙은 [abi-safe-type-design.ko.md](abi-safe-type-design.ko.md)에
있습니다. 이 문서는 그 규칙 중 헤더만 보고 판정할 수 있는 부분을 검사하는
스크립트를 설명합니다. 직접 실행하는 방법과 빌드에서 실행되는 방식, 이전
커밋과의 비교가 보고하는 것, baseline, 스크립트의 테스트를 다룹니다. 검사를
실행하거나, 결과를 처리하거나, 스크립트나 빌드 훅을 바꿀 때 읽습니다. 규칙은
여기에 반복하지 않습니다.

`scripts/check-abi-safe-type-design.py`는 한 저장소의 `public-api`와
`extension-api` 헤더를 clang-query로 읽습니다. dali-core가 이 스크립트를
`dali3-check-abi-safe-type-design`이라는 이름으로 설치하므로, dali-core 위에
빌드되는 저장소는 dali-core 소스 없이도 실행할 수 있습니다. 검사할 저장소의
루트에서 실행합니다.

```sh
scripts/check-abi-safe-type-design.py   # dali-core에서
dali3-check-abi-safe-type-design        # dali-core 위에 빌드되는 저장소에서
```

`--repo`로 다른 루트를 지정할 수 있습니다. 결과 줄의 첫 단어는 검사한
디렉터리의 이름입니다. 종료 코드는 보고할 것이 없으면 0, 규칙 위반이 있으면 1,
헤더를 읽지 못하면 2입니다. 컴파일되지 않는 헤더는 통과가 아니라 오류입니다.
`--list-checks`는 검사 목록과 각 검사가 속한 규칙을 출력합니다.
결과의 마지막에는 보고된 것이 속한 규칙이 나오고, `function-change`처럼 규칙이
없는 검사가 보고되었으면 그것이 속한 이 문서의 절도 나옵니다. 각 검사가
무엇을 보고하고 무엇을 리뷰에 남기는지는
[abi-safe-type-design-checks.ko.md](abi-safe-type-design-checks.ko.md)에 있습니다.
지금은 한글 문서만 있습니다. dali-core, dali-adaptor, dali-ui의 빌드에서 검사가
실행되는 흐름과 결과별로 할 일은
[abi-safe-type-design-build-workflow.ko.md](abi-safe-type-design-build-workflow.ko.md)에
있습니다.

스크립트에는 Python 3와 clang-query 14 이상이 필요합니다. `clang-query-18` 같은
버전이 붙은 이름도 찾으며, `clang-query`가 더 오래된 버전이거나 그 `--version`
명령이 실패하면 건너뛰고 버전이 붙은 것을 씁니다. 빌드도 clang-query를 같은
방법으로 찾습니다. 검사하는 저장소보다
아래에 있는 DALi 패키지의 설치된 헤더도 필요하며, `pkg-config`로 찾습니다.
dali-core에서는 CMake가 생성하는
`dali/public-api/common/dali-namespace.h`도 필요하므로, 처음 실행하기 전에
빌드를 한 번 configure해야 합니다. 그 밖의 include 경로는 `--extra-arg`로
전달합니다. 검사에는 git 체크아웃이 필요하지 않습니다. 아래에서 설명하는 이전
커밋과의 비교에만 필요합니다.

## 빌드에서 실행

`build/tizen/abi-type-design-check.cmake`가 각 저장소의 기본 빌드 타깃에 검사를
추가하므로, public 헤더가 규칙을 어기면 `make`가 실패합니다. 검사는 자신이 읽는
것이 바뀌었을 때만 다시 실행됩니다. public 헤더, public 헤더가 포함하는 헤더,
baseline, 스크립트, `pkg-config`가 주는 컴파일 플래그, 그리고 아래에서 설명하는
비교의 이전 커밋이 그것입니다.
CMake 옵션 `ENABLE_ABI_TYPE_DESIGN_CHECK`로 실행 여부를 정합니다.

- 기본값 `AUTO`는 clang-query, Python, 스크립트를 찾으면 실행하고, 찾지 못하면
  configure 출력에 그 사실을 적습니다. 크로스 빌드와 Linux가 아닌 호스트에서는
  실행하지 않습니다. 크로스 빌드는 CMake에 다른 대상의 툴체인을 지정한
  빌드이며, GBS 빌드는 해당하지 않습니다.
- `ON`은 도구나 스크립트가 없으면 configure 오류로 처리합니다. 검사를 건너뛰면
  안 되는 곳에 씁니다.
- `OFF`는 검사를 끕니다.

```sh
cmake -DENABLE_ABI_TYPE_DESIGN_CHECK=ON ...
```

Tizen 9 이상의 GBS 빌드는 기본으로 검사를 실행합니다. spec 파일이 clang-query가
들어 있는 `clang` 패키지를 빌드 의존성에 추가합니다. 스크립트는 빌드가 설치하는
dali-core 패키지에서 오므로, 그 패키지가 스크립트보다 오래된 버전이면
dali-adaptor와 dali-ui는 검사를 건너뜁니다. Tizen 8의 clang은 검사에 쓰기에는
오래되어, 거기서는 기본값이 꺼짐입니다. 검사와 clang 없이 빌드하려면
`enable_abi_type_design_check`를 0으로 정의합니다.

```sh
gbs build ... --define "enable_abi_type_design_check 0"
```

`ABI_TYPE_DESIGN_CHECK_SCRIPT`는 스크립트가 dali-core와 함께 설치되어 있지도
않고 저장소 옆의 dali-core 소스 트리에도 없을 때 그 위치를 지정합니다.

빌드는 저장소보다 아래에 있는 패키지를 CMake가 찾은 곳에서 스크립트에
전달합니다. `CMAKE_PREFIX_PATH`로만 지정한 prefix에 있어서 `pkg-config`가
스스로는 찾지 못하는 패키지도 마찬가지입니다. 그런 빌드에서 스크립트를 직접
실행하려면 그 prefix의 `lib/pkgconfig` 디렉터리를 `PKG_CONFIG_PATH`에
추가합니다.

## 이전 커밋과의 비교

git 체크아웃에서는 스크립트가 작업 트리를 이전 커밋과도 비교합니다. 다음 가운데
내용이 달라진 것과, 이전 커밋에는 있는데 작업 트리에는 없는 것을 보고합니다.
보고된 것은 종료 코드 1로 검사를 실패시키고, 빌드도 실패시킵니다. 각 검사에는
그 검사가 속한 [abi-safe-type-design.ko.md](abi-safe-type-design.ko.md)의 규칙을
함께 적습니다.

- `inline-change`, "바뀔 수 있는 로직과 값을 public 헤더에 두지 않는다" 규칙:
  함수, 멤버 함수, 함수 템플릿의 정의, 변수나 static 데이터 멤버의 값, 기본 멤버
  초기화, 매크로의 정의.
- `default-arg-change`, "기본 인자 값은 영구적이다" 규칙: 기본 인자의 값.
- `function-change`, 규칙이 아니라 규칙 문서의 도입부가 전제로 삼는 것,
  곧 릴리스된 타입의 시그니처는 바뀌지 않는다는 점에 대한 검사: 헤더가 본문
  없이 선언한 함수. 라이브러리가 export하는 함수이며, 앱은 이름과 시그니처로
  이 함수를 호출합니다.
- `enum-value-change`, 역시 규칙이 아니라 같은 이유에 대한 검사:
  열거자의 값. 이미 빌드된 앱은 그 값을 자기 코드 안에 가지고 있습니다. 다른
  열거자 앞에 새 열거자를 넣으면 뒤의 값들이 바뀌고, 그 값들이 보고됩니다.
- `member-change`, "커질 수 있는 타입의 데이터 멤버를 노출하지 않는다" 규칙:
  클래스의 레이아웃. 기반 클래스와 데이터 멤버, 그 순서, 타입, 비트필드의 폭,
  그리고 `alignas`, `packed`, `#pragma pack`으로 요구한 정렬입니다.
- `property-index-change`, "등록된 속성은 인덱스, 타입, 허용 값을 유지한다" 규칙:
  속성 인덱스의 값. 속성 인덱스는 클래스의 `Property` 구조체에 있는
  열거자입니다.
- `property-reg-change`, 같은 규칙: 소스 파일의 속성 등록.
- `enum-string-change`, 같은 규칙: 소스 파일의 테이블이 enum 값에 붙이는
  문자열. 열거자의 이름을 문자열로 받는 속성은 이런 테이블에서 문자열을
  찾습니다. `DALI_ENUM_TO_STRING_TABLE_BEGIN`으로 시작하는 테이블과
  `Scripting::StringEnum` 배열이 대상입니다.
- `signal-name-change`, 규칙이 아니라 `function-change`와 같은 이유에 대한 검사:
  소스 파일이 시그널을 등록할 때 쓰는 이름. 앱은 이 문자열로 시그널에
  연결합니다.
- `action-name-change`, 역시 규칙이 아닌 검사: 소스 파일이 액션을 등록할 때
  쓰는 이름.

마지막 네 검사는 소스 파일을 텍스트로 읽습니다. 소스 파일은 `public-api`와
`extension-api` 디렉터리가 들어 있는 디렉터리(예: `dali/`)의 `.cpp` 파일과
헤더입니다. enum 문자열 테이블은 헤더에도 있을 수 있기 때문입니다.

```
dali/public-api/math/math-utils.h:149: [inline-change] the inline definition of IsPowerOfTwo [bool (unsigned int)] differs from origin/devel/master (60882a99)
dali/public-api/images/pixel-data.h:110: [default-arg-change] the default argument of PixelData::New [Dali::PixelData (unsigned char *, unsigned int, unsigned int, unsigned int, unsigned int, Dali::Pixel::Format, Dali::PixelData::ReleaseFunction, bool)] for parameter preMultiplied differs from origin/devel/master (60882a99)
dali/public-api/math/vector2.h:45: [member-change] the member layout of Vector2 differs from origin/devel/master (60882a99): added: float z
dali/public-api/actors/actor.h:375: [property-index-change] the property index Actor::Property::SIZE_WIDTH differs from origin/devel/master (60882a99): 10 became 11
dali/internal/event/actors/actor-impl.cpp:92: [property-reg-change] the registration of property "size" differs from origin/devel/master (60882a99): VECTOR3 became VECTOR2
dali/internal/event/actors/actor-impl.cpp:118: [enum-string-change] the enum string "OVERLAY_2D" of table DRAW_MODE of origin/devel/master (60882a99) is gone: removed or renamed
dali/internal/event/actors/actor-impl.cpp:317: [signal-name-change] the signal "touched" of origin/devel/master (60882a99) is gone: removed, or registered under another name
dali/public-api/math/math-utils.h:207: [inline-change] the inline definition of Lerp [float (float, float, float)] of origin/devel/master (60882a99) is gone: removed, renamed or given another signature
dali/public-api/rendering/frame-buffer.h:169: [function-change] the function FrameBuffer::AttachColorTexture [void (Dali::Texture)] of origin/devel/master (60882a99) is gone: removed, renamed or given another signature
dali/public-api/animation/animation.h:147: [enum-value-change] the value of enumerator Animation::EndAction::DISCARD differs from origin/devel/master (60882a99): 1 became 2
dali/public-api/math/random.h:50: [inline-change] the inline definition of Range [float (float, float)] of origin/devel/master (60882a99) is gone: the body is not in the header any more, and applications that are already built keep the old one
dali/public-api/math/matrix.h:154: [inline-change] the inline definition of Matrix::SetIdentity [void ()] is new: origin/devel/master (60882a99) declares the function without a body, and the library may not export it any more
```

보고 줄은 함수를 이름과 대괄호 안의 시그니처로 가리킵니다. 시그니처의 타입은
헤더에 적힌 표기가 아니라 컴파일러가 아는 형태로 적습니다. 네임스페이스를 붙이고,
별칭은 풀고, 템플릿 매개변수는 `type-parameter-0-0`처럼 위치로 적습니다.
`noexcept`와 값으로 받는 매개변수의 `const`는 뺍니다. 그래서 같은 함수는 헤더에
어떻게 적혀 있든 시그니처가 같습니다.

주석과 소스 텍스트의 줄 배치는 비교하지 않습니다. 인라인 정의, 값, 기본 멤버
초기화는 컴파일된 결과가 같은지를 비교하므로 다음도 보고되지 않습니다. 매개변수의
이름만 바꾼 것, 연산자 우선순위가 이미 그렇게 묶는 식에 괄호를 더하거나 뺀 것,
`[[nodiscard]]`, `[[deprecated]]`, `[[maybe_unused]]` 속성입니다. `decltype(auto)`가
들어 있는 정의는 예외로, 텍스트가 달라지면 모두 보고됩니다. 반환하는 식에 괄호를
두르면 `decltype(auto)`가 가리키는 타입이 달라지기 때문입니다. 인라인 함수의
기본 인자는 `default-arg-change`로만 보고됩니다. 이전 커밋에 없는 것은 보고되지
않습니다. 새로 추가된 함수, 값, 기본 인자, 열거자, 클래스, 속성 인덱스, 등록, enum
문자열, 시그널, 액션이 그렇습니다.

public 헤더는 양쪽 것을 모두 읽습니다. 이전 커밋에만 있는 `public-api`,
`extension-api` 디렉터리도 비교하므로, 그 안에 선언되어 있던 것은 사라진 것으로
보고됩니다. 저장소의 헤더가 하나라도 이전 커밋과 다르면 public 헤더가 아니어도
헤더를 비교합니다. public 헤더가 포함하는 헤더가 바뀌면 public 헤더가 선언한
것의 타입이 달라질 수 있기 때문입니다.

`is gone`으로 끝나는 줄은 이전 커밋에는 있는데 작업 트리에는 없는 것에
나옵니다. 그 뒤의 말이 이유를 알려 줍니다.

- 제거되었거나, 이름이 바뀌었거나, 함수의 시그니처가 바뀌었습니다.
- 함수의 본문이나 변수의 값이 헤더에서 빠졌습니다. `.cpp` 파일로 옮겨진
  경우입니다. 이미 빌드된 앱은 옛것을 그대로 쓰며, 새것은 스크립트가 읽지
  않습니다.
- 함수가 `= default`나 `= delete`가 되었거나, 라이브러리가 그 함수를 더 이상
  export하지 않습니다.

이 줄의 파일과 줄 번호는 이전 커밋의 것입니다. 사라진 클래스는 한 번만
보고되고, 그 안에 있던 것은 보고되지 않습니다. 다음은 이렇게 보고되지 않습니다.

- 다른 파일로 옮겨진 선언. 이름과 시그니처로 옮겨진 곳을 찾아 비교합니다.
- 시그니처를 다르게 적었을 뿐인 함수. 같은 타입을 다른 이름으로 적은 경우와
  값으로 받는 매개변수에 `const`를 붙인 경우입니다. 심볼은 같습니다.
- `noexcept`가 새로 붙은 함수. 심볼이 같고, 이미 빌드된 앱은 전과 같이
  호출합니다.
- 이전 커밋이 앱에 제공하지 않던 함수. `DALI_INTERNAL`처럼 hidden visibility인
  함수와 `= delete`인 함수입니다.
- 사라진 함수의 기본 인자. 함수가 보고됩니다.
- 값이 없는 매크로. include guard가 그렇습니다.
- 다른 소스 파일로 옮긴 속성 등록, enum 문자열 테이블, 시그널, 액션. 이름만
  바뀌고 문자열과 값이 모두 같은 테이블도 보고되지 않습니다.

이전 커밋의 테이블 하나는 작업 트리의 테이블 하나와 비교하고, 두 테이블을 같은
테이블과 비교하지 않습니다. 같은 파일의 같은 이름 테이블을 먼저 짝짓고, 그다음에
다른 파일의 같은 이름 테이블을 짝짓습니다. 그래서 다른 파일에 같은 이름의
테이블이 있어도 지운 테이블은 보고되고, 두 테이블을 하나로 합치면 테이블 하나가
사라진 것으로 보고됩니다.

시그널과 액션의 이름은 등록에 문자열로 적혀 있거나, 같은 파일에서 문자열을 받는
상수일 때 읽습니다. 쌍으로 적은 테이블 항목(`{NAME, 값}`)의 문자열도 같은
방법으로 읽습니다. 다른 파일에서 오는 이름과 문자열은 비교하지 않습니다. 그
상수를 헤더 같은 다른 파일로 옮긴 경우도 그렇습니다. 그 등록이나 항목은 사라진
것으로 보고되지 않고, 그 상수의 문자열이 달라져도 알 수 없습니다. 한 파일이 같은
이름의 상수에 여러 문자열을 주면, 상수 앞에 적힌 네임스페이스의 상수로 읽고, 앞에
적힌 것이 없으면 등록이나 항목이 들어 있는 가장 안쪽 네임스페이스나 블록의
상수로 읽습니다. 그것으로 어느 상수인지 정해지지 않으면 그 이름이나 문자열은
비교하지 않습니다.

함수는 그대로 있는데 다음 세 가지가 바뀐 경우에도 보고됩니다.

- 이전 커밋이 본문 없이 선언한 함수에 새로 생긴 본문. `is new`로 끝나는
  `inline-change`로 보고됩니다. 본문이 `.cpp` 파일에서 헤더로 옮겨진 것으로,
  규칙이 금지하는 변경이며, 라이브러리가 그 함수를 더 이상 export하지 않을 수
  있습니다. `= default`를 대신한 본문도, 이전 커밋이 값 없이 선언한 변수에
  새로 생긴 값도 같게 보고됩니다.
- 본문 없이 선언되어 있다가 `= default`가 된 함수와 그 반대의 경우.
  `function-change`로 보고됩니다. 헤더에서 `= default`인 함수는 라이브러리가
  export하지 않을 수 있습니다. 복사 생성자, 이동 생성자, 소멸자라면 그 클래스의
  객체를 함수에 넘기고 돌려받는 방식도 달라질 수 있습니다.
- 본문 없이 선언된 함수에서 `noexcept`가 빠진 경우. `function-change`로
  보고됩니다. 심볼은 같지만, 이미 빌드된 앱은 예외를 내보내지 않는 함수를
  호출하도록 컴파일되어 있습니다. 그 함수에서 예외가 나오면 앱이 종료되거나
  호출한 쪽의 정리 코드가 실행되지 않습니다.

스크립트는 앱을 깨뜨리는 변경과 그렇지 않은 변경을 구별하지 못합니다. 결과가
같도록 본문을 다르게 적은 경우나, 아직 릴리스되지 않은 클래스를 바꾼 경우가
그렇습니다. 그래서 보고된 것은 모두 실패이고, 사람이 판단합니다. 이미 릴리스된
것을 바꿨거나, 전에 빌드된 앱이 새 라이브러리와 어긋나게 되는 변경이면
되돌립니다. 그 밖의 변경은 API를 책임지는 사람이 baseline 항목으로 인정할
때까지 실패로 남습니다. [Baseline](#baseline)을 참고하세요.

`--fail-on`은 실패로 처리할 비교 검사를 지정합니다. 나머지 검사는 경고만 내게
하려는 실행에 씁니다. 빠진 검사의 줄에는 `warning:`이 붙고 종료 코드를 바꾸지
않습니다. 위의 이름을 쉼표로 나눈 목록으로 주거나, 전부를 뜻하는 `all`(기본값)
또는 `none`을 줍니다.

```sh
dali3-check-abi-safe-type-design --fail-on member-change                        # 검사 하나만 실패, 나머지는 경고
dali3-check-abi-safe-type-design --fail-on member-change,property-index-change  # 여러 검사가 실패
dali3-check-abi-safe-type-design --fail-on none                                 # 비교 검사 전부 경고
```

빌드에서는 CMake 변수 `ABI_TYPE_DESIGN_CHECK_FAIL_ON`에 같은 목록을 줍니다.
비어 있으면 모든 비교 검사가 빌드를 실패시킵니다.

```sh
cmake -DABI_TYPE_DESIGN_CHECK_FAIL_ON=member-change,property-index-change ...
cmake -DABI_TYPE_DESIGN_CHECK_FAIL_ON=none ...
```

이전 커밋은 현재 브랜치가 upstream 브랜치에서 갈라진 커밋이므로, 로컬 커밋
전체와 커밋하지 않은 변경이 모두 비교됩니다. detached `HEAD`이거나 fork의
브랜치가 어떤 브랜치도 따라가지 않을 때처럼 브랜치에 upstream이 없으면 바로 앞
커밋입니다. 이때 브랜치의 그 앞 커밋들은 비교되지 않으며, 스크립트가 그 사실을
한 줄로 알립니다. `git branch --set-upstream-to`로 브랜치에 upstream을 주거나
커밋을 지정합니다. `--base`로 지난 릴리스의 태그 같은 다른 커밋을 지정할 수
있고, 빌드에서는 CMake 변수 `ABI_TYPE_DESIGN_CHECK_BASE`로 지정합니다. 지정한
커밋은 다른 브랜치에 있더라도 그 커밋 그대로 비교합니다. 그래서 릴리스
브랜치에는 있고 현재 브랜치에는 없는 것이 사라진 것으로 보고됩니다. 그 커밋이
현재 브랜치의 이력에 없으면 스크립트가 그 사실을 한 줄로 알립니다. 다른 브랜치
쪽에서 바뀐 것을 빼려면 두 브랜치가 갈라진 커밋을 지정합니다. 그 커밋은
`git merge-base HEAD <브랜치>`가 알려 줍니다.

GBS 빌드처럼 git 체크아웃이 아닌 곳에서는 아무것도 비교하지 않습니다. git
체크아웃인데 비교할 커밋이 없으면, 스크립트는 그 사실을 한 줄로 알리고 결과는
검사만의 결과가 됩니다. shallow clone처럼 브랜치가 upstream에서 갈라진 커밋이
체크아웃에 없을 때도 그렇습니다. 그 커밋 대신 upstream 브랜치의 끝과 비교하지는
않습니다.

이전 커밋의 헤더는 지금 설치된 패키지를 상대로 컴파일됩니다. 이 저장소와 그
아래 저장소에 걸친 변경 뒤처럼 그 헤더가 컴파일되지 않으면, 컴파일러가 읽는
데까지 비교하고, 스크립트가 그 사실을 첫 오류와 함께 한 줄로 알립니다. 오류가
걸린 이전 커밋의 선언은 비교에서 빠지므로, 그 선언의 변경은 보고되지 않습니다.

`--fail-on`에 검사 이름을 주면, 비교하지 못한 경우와 그 헤더가 컴파일되지 않아
비교가 불완전한 경우는 종료 코드 2의 오류입니다. 요청한 검사가 비교 없이
통과하지 않게 하기 위해서입니다. 빌드는 git 체크아웃에서만 이 목록을 스크립트에
넘기므로, `ABI_TYPE_DESIGN_CHECK_FAIL_ON`은 GBS 빌드에 영향을 주지 않습니다.

빌드는 public 헤더, baseline, 스크립트가 바뀌었을 때만 검사를 다시 실행하고,
소스 파일을 읽는 검사는 소스 파일이나 baseline이 바뀌었을 때 다시 실행합니다.
이 검사들은 clang-query가 필요하지 않습니다. `--source-checks only`는 이 검사들만
실행하고, `--source-checks skip`은 이 검사들을 뺀 나머지를 실행합니다. 실패한
검사는 통과할 때까지 빌드마다 다시 실행되고, 이전 커밋과 비교하지 못했거나
일부만 비교한 검사도 그렇습니다. `--fail-on`에서 빠진 검사의
경고는 변경한 직후의 빌드에 출력되고 그다음 빌드에는 출력되지 않으므로, 다시
보려면 스크립트를 실행합니다. `ABI_TYPE_DESIGN_CHECK_BASE`나
`ABI_TYPE_DESIGN_CHECK_FAIL_ON`을 바꿔 다시 configure한 빌드도 검사를 다시
실행합니다. 이전 커밋이 직전 빌드 때와 달라진 빌드도 그렇습니다. fetch, rebase,
커밋 뒤나 `ABI_TYPE_DESIGN_CHECK_BASE`로 지정한 브랜치가 이동한 경우입니다. git
체크아웃에서는 빌드마다 그 커밋이 무엇인지 다시 읽기 때문입니다. public 헤더,
public 헤더의 디렉터리, 소스 파일, baseline이 추가되거나 삭제된 경우에도 해당
검사가 다시 실행됩니다. public 헤더가 포함하는 헤더가 바뀐 경우도 그렇고, 이
저장소의 헤더와 설치된 패키지의
헤더가 모두 해당합니다. 검사는 자신이 읽은 헤더의 목록을 남기고, 빌드는 그중
바뀐 것이 있는지 매번 스크립트에 묻습니다. `pkg-config`가 주는 컴파일 플래그가
검사 때와 달라졌는지도 매번 묻습니다. 패키지의 pkg-config 파일이 다른 include
디렉터리를 가리키게 된 경우가 그렇습니다.

## Baseline

인정된 위반은 각 저장소의 `scripts/abi-safe-type-design-baseline.txt`에 사유와
함께 적습니다. 항목은 기록된 결정이거나, 규칙이 생기기 전에 릴리스된
타입입니다. 새 타입을 통과시키려고 항목을 추가하지 않습니다. 사유가 없거나
사유가 아직 `TODO`로 시작하는 항목은 아무것도 인정하지 않습니다. 위반이 사라진
항목은 stale로 보고되며, 같은 변경에서 지워야 합니다.

비교 검사의 항목은 헤더의 상태가 아니라 변경 하나를 인정합니다. 항목은 선언
하나를 가리킵니다. 함수는 보고 줄에 나온 이름과 시그니처로 가리키므로, 항목
하나는 그 이름의 모든 함수가 아니라 함수 하나를 인정합니다. 인정할 변경과
같은 변경에서 추가하며, 이전 커밋에 그 항목이 없는 동안에만 유효합니다. 이전
커밋에 그 항목이 들어간 뒤에는 아무것도 인정하지 않으므로, 같은 선언을 다시
바꾸면 다시 보고됩니다. 이런 항목은 stale이 아니며 언제든 지울 수 있습니다.
이전 커밋에 없는 항목인데 인정하는 변경이 없으면 stale입니다. 이 항목은 API를
책임지는 사람의 결정을 기록한 것입니다. 변경을 통과시키려고 추가하지 않습니다.

## 스크립트 테스트

검사를 바꾸면 dali-core에서 스크립트 테스트를 실행합니다.

```sh
python3 -m unittest discover -s scripts/tests -v
```
