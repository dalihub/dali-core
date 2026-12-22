# ABI 안전 타입 설계 검사: 스크립트가 확인하는 것

이 문서는 `scripts/check-abi-safe-type-design.py`의 각 검사가 무엇을 보고하고
무엇을 보고하지 않는지 설명합니다. 규칙 자체는
[abi-safe-type-design.ko.md](abi-safe-type-design.ko.md)에 있고, 실행 방법은
[running-abi-safe-type-design-check.ko.md](running-abi-safe-type-design-check.ko.md)에
있습니다.

스크립트는 소스만 보고 판정할 수 있는 부분만 확인합니다. 검사를 통과했다고 해서
규칙을 모두 지킨 것은 아닙니다. 각 검사의 "보고하지 않는 것"은 리뷰에서 사람이
확인해야 합니다.

## 한눈에 보기

| 검사 | 규칙 | 보고하는 것 |
| --- | --- | --- |
| `owner-copy` | 리소스를 소유한 클래스는 복사 연산을 선언한다 | 소멸자와 raw 포인터 멤버가 있는데 복사를 컴파일러에 맡긴 클래스 |
| `special-members` | 특수 멤버 함수는 클래스 종류에 맞춰 작성한다 | 클래스 종류에 맞지 않거나 짝이 맞지 않는 특수 멤버 함수 |
| `move-noexcept` | 특수 멤버 함수는 클래스 종류에 맞춰 작성한다 | `noexcept`가 아닌 이동 연산 |
| `enum-sentinel` | public enum에 개수 또는 마지막 값 표식을 두지 않는다 | 열거자가 추가되면 값이 바뀌는 마지막 열거자, 유효 범위 표식 |
| `all-flag` | `ALL` 플래그는 닫힌 플래그 집합에만 정의한다 | 이름 있는 플래그의 OR이 아닌 `ALL`, 빠진 플래그가 있는 `ALL` |
| `extension-slot` | 가상 함수가 있는 모든 클래스에 확장 슬롯을 둔다 | 슬롯이 없는 클래스, 슬롯 뒤의 가상 함수, 배너 누락, 중첩 `Extension` |
| `std-type` | public 헤더에서는 표준 라이브러리 중 컴파일 타임에 끝나는 부분만 사용한다 | 표준 라이브러리 타입을 쓰는 멤버, 함수, 변수, 기반 클래스 |
| `std-include` | 위와 같음 | 허용 목록에 없는 표준 헤더의 include |
| `inline-change` (비교) | 바뀔 수 있는 로직과 값을 public 헤더에 두지 않는다 | 이전 커밋과 내용이 달라지거나 사라진 인라인 함수 정의, 값, 기본 멤버 초기화, 매크로. 본문이나 값 없이 선언되어 있던 함수와 변수에 새로 생긴 본문과 값 |
| `default-arg-change` (비교) | 기본 인자 값은 영구적이다 | 이전 커밋과 값이 달라지거나 사라진 기본 인자 |
| `function-change` (비교) | 규칙이 아니라 검사 실행 문서의 "이전 커밋과의 비교" 절 | 헤더에 본문 없이 선언되어 있다가 사라지거나 시그니처가 달라진 함수. `= default`, `= delete`가 되었거나, export되지 않게 되었거나, `noexcept`가 빠진 함수 |
| `enum-value-change` (비교) | 규칙이 아니라 검사 실행 문서의 "이전 커밋과의 비교" 절 | 이전 커밋과 값이 달라지거나 사라진 열거자. 속성 인덱스는 `property-index-change`가 봅니다 |
| `member-change` (비교) | 커질 수 있는 타입의 데이터 멤버를 노출하지 않는다 | 이전 커밋과 기반 클래스, 데이터 멤버, 정렬이 달라진 클래스, 사라진 클래스 |
| `property-index-change` (비교) | 등록된 속성은 인덱스, 타입, 허용 값을 유지한다 | 이전 커밋과 값이 달라지거나 사라진 속성 인덱스 |
| `property-reg-change` (비교) | 위와 같음 | 이전 커밋과 달라지거나 사라진 소스 파일의 속성 등록 |
| `enum-string-change` (비교) | 위와 같음 | 소스 파일의 enum 문자열 테이블에서 사라지거나 다른 값을 가리키게 된 문자열 |
| `signal-name-change` (비교) | 규칙이 아니라 검사 실행 문서의 "이전 커밋과의 비교" 절 | 소스 파일에 등록되어 있다가 사라지거나 이름이 바뀐 시그널 |
| `action-name-change` (비교) | 규칙이 아니라 검사 실행 문서의 "이전 커밋과의 비교" 절 | 소스 파일에 등록되어 있다가 사라지거나 이름이 바뀐 액션 |

"(비교)"로 표시한 열 검사는 성격이 다릅니다. 나머지는 헤더의 상태를 보지만,
이 열은 작업 트리를 이전 커밋과 비교하므로 git 체크아웃에서만 동작합니다.
보고한 것은 나머지 검사와 같이 검사를 실패시킵니다. 의도한 변경은 그 변경과 같이
넣은 baseline 줄로 사람이 인정하고, `--fail-on`으로 일부 검사를 경고로 낮출 수
있습니다. "결과와 baseline"에 설명했습니다.

열 가운데 `property-reg-change`, `enum-string-change`, `signal-name-change`,
`action-name-change` 넷은 소스 파일을 텍스트로 읽으므로 clang-query가
필요하지 않습니다. 소스 파일은 `.cpp` 파일과 그 옆의 헤더입니다. enum 문자열
테이블은 헤더에도 있을 수 있어서 헤더도 읽습니다. `--source-checks only`는 이
넷만 실행하고, `--source-checks skip`은 이 넷을 뺀 나머지를 실행합니다. 빌드는 이
넷을 별도 단계로 실행합니다.

검사 하나만 실행하려면 `--check`를 씁니다. `--list-checks`는 위 목록을
출력합니다.

```sh
scripts/check-abi-safe-type-design.py --check owner-copy
```

## 검사하지 않는 규칙

다음 규칙은 스크립트가 확인하지 않습니다. 리뷰에서 확인해야 합니다.

| 규칙 | 확인하지 않는 이유 |
| --- | --- |
| 커질 수 있는 타입의 데이터 멤버를 노출하지 않는다 | 새 타입이 나중에 커질지는 소스에서 알 수 없습니다. 이미 있는 클래스의 멤버가 바뀌었다는 사실만 `member-change`로 보고합니다 |
| 바뀔 수 있는 로직과 값을 public 헤더에 두지 않는다 | 어떤 inline 코드가 바뀔 수 있는지, 바뀐 본문이 옛 사본과 어긋나는지는 소스에서 알 수 없습니다. 바뀌었다는 사실만 `inline-change`로 보고합니다 |
| 기본 인자 값은 영구적이다 | 새 기본값이 바뀌지 않을 값인지, 보고된 함수가 이미 릴리스된 것인지는 소스에서 알 수 없습니다. 값이 바뀌었다는 사실만 `default-arg-change`로 보고합니다 |
| 등록된 속성은 인덱스, 타입, 허용 값을 유지한다 | setter가 받아들이는 형태, 컴포넌트의 순서와 단위와 의미는 소스의 형태로 알 수 없습니다. 인덱스 값, 등록 줄, enum 문자열이 바뀌었다는 사실만 `property-index-change`, `property-reg-change`, `enum-string-change`로 보고합니다 |

비교 검사를 빼면 스크립트는 트리 하나만 읽습니다. 이전 릴리스와 비교해야 알 수
있는 그 밖의 것은 어느 규칙에서도 확인하지 않습니다. 릴리스된 클래스에 가상
함수를 추가한 경우, enum의 바탕 타입을 바꾼 경우, 문자열로 된 약속(enum 값을
문자열로 받는 표, 시그널과 액션의 이름)을 바꾼 경우가 그 예입니다.

## 검사 대상

- 저장소 루트 바로 아래 디렉터리의 `public-api`와 `extension-api`에 있는 모든
  `.h` 파일을 읽습니다. `integration-api`와 `internal`은 읽지 않습니다. 첫 두
  규칙은 그 디렉터리에도 적용되지만 거기서는 리뷰로 확인합니다.
- 모든 헤더를 include하는 소스 하나를 만들어 clang-query로 한 번에 읽습니다.
  C++17로 컴파일하며, 헤더 하나라도 컴파일되지 않으면 통과가 아니라 오류(종료
  코드 2)입니다.
- 선언이 위 디렉터리의 파일에 있는 것만 봅니다. 다른 패키지의 헤더에 있는
  선언은 include되어도 보고하지 않습니다.
- 클래스, 구조체, 공용체의 정의를 봅니다. 클래스 템플릿은 작성된 그대로 한 번
  보고, 인스턴스화된 것은 따로 보지 않습니다.
- 빌드 호스트에서 활성화되지 않는 `#if` 분기 안의 코드는 보이지 않습니다.

## 검사별 설명

### owner-copy

리소스를 직접 해제하는 클래스가 복사 연산을 선언하지 않아, 컴파일러가 만든
복사가 같은 객체를 두 번 해제하게 되는 경우를 찾습니다.

보고하는 경우:

- 클래스에 직접 작성한 소멸자(`= default`가 아닌 것)와 raw 포인터 타입의 데이터
  멤버가 있고, 복사 생성자나 복사 대입 연산자 중 선언하지 않은 것이 있는 경우.

  ```
  X has a destructor and a raw pointer member, but leaves the copy constructor and the copy assignment operator to the compiler; the generated copy releases the same object twice
  ```

- 같은 클래스가 복사 연산을 `= default`로 선언한 경우.

  ```
  X has a destructor and a raw pointer member, but defaults its copy operations
  ```

보고하지 않는 경우:

- 이동 연산을 선언한 클래스. 이 경우 컴파일러가 선언하지 않은 복사를
  삭제하므로 복사가 만들어지지 않습니다.
- 복사 생성자가 삭제되었거나 private인 기반 클래스에서 파생한 클래스.
- 포인터가 아닌 형태로 리소스를 가진 클래스. 파일 디스크립터 같은 정수
  핸들이 그 예입니다. 이런 클래스는 `special-members`가 "소멸자는 선언했지만
  복사를 컴파일러에 맡김"으로 보고합니다.

스크립트는 포인터가 소유한 것인지 알 수 없습니다. 소유하지 않는 포인터만 가진
클래스도 보고됩니다. 이때도 복사 연산을 명시적으로 선언하면 됩니다.

고치는 방법: 복사 생성자와 복사 대입 연산자를 둘 다 선언합니다. 삭제하거나,
깊은 복사를 구현합니다.

### special-members

특수 멤버 함수의 구성이 클래스 종류와 맞는지 확인합니다. 클래스 하나에 대해
아래 순서로 처음 해당하는 항목 하나만 보고합니다. `owner-copy`로 보고된
클래스는 여기서 다시 보고하지 않습니다.

1. 핸들(`Dali::BaseHandle`에서 파생한 클래스)이 복사 생성자, 복사 대입 연산자,
   이동 생성자, 이동 대입 연산자, 소멸자 중 선언하지 않은 것이 있는 경우.

   ```
   handle class X does not declare the move constructor and the destructor
   ```

   핸들이 소멸자를 헤더에서 정의한 경우도 보고합니다. `= default`를 클래스 안에
   적은 것도 포함합니다.

   ```
   handle class X defines its destructor in the header; define it in the .cpp file
   ```

2. 가상 함수를 선언했거나 `Dali::RefObject`에서 파생한 클래스가 복사 생성자를
   삭제하지 않은 경우. 복사 생성자가 삭제되었거나 private인 기반 클래스에서
   파생했으면 보고하지 않습니다. `Dali::BaseObject`에서 파생한 클래스가
   그렇습니다.

   ```
   X has virtual functions but can be copied; delete its copy constructor and copy assignment operator
   X is a RefObject but can be copied; delete its copy constructor and copy assignment operator
   ```

3. 소멸자를 선언했는데 복사 연산 중 선언하지 않은 것이 있는 경우. 이동 연산을
   선언해서 컴파일러가 복사를 삭제하는 클래스도 보고합니다. 삭제를 명시적으로
   적으라는 뜻입니다.

   ```
   X declares a destructor but leaves the copy constructor and the copy assignment operator to the compiler
   ```

4. 소멸자와 두 복사 연산을 선언했는데(복사가 삭제된 경우는 제외) 이동 연산 중
   선언하지 않은 것이 있는 경우.

   ```
   X declares a destructor and copy operations but leaves the move constructor to the compiler
   ```

5. 복사 연산 두 개 중 하나만, 또는 이동 연산 두 개 중 하나만 선언한 경우.

   ```
   X declares only one copy operation; the copy assignment operator is left to the compiler
   X declares only one move operation; the move assignment operator is left to the compiler
   ```

보고하지 않는 경우:

- 소멸자, 복사, 이동을 하나도 선언하지 않은 클래스. 값 타입이 여기에
  해당합니다.
- 선언한 연산이 클래스 종류에 맞는 형태인지. 예를 들어 값 타입의 복사가
  `= default`인지, 구현 클래스의 생성자와 소멸자가 protected인지, 생성자가
  `explicit`인지는 확인하지 않습니다.
- 값으로 전달되는 타입에 소멸자를 추가해 호출 규약이 바뀌는 경우. 이전
  버전과 비교해야 알 수 있습니다.

### move-noexcept

이동 생성자와 이동 대입 연산자가 `noexcept`인지 확인합니다.

보고하는 경우:

- 직접 작성한 이동 연산에 `noexcept`가 없는 경우.
- 클래스 템플릿에서 `= default`로 선언한 이동 연산에 `noexcept`가 없는 경우.
  템플릿에서는 컴파일러가 예외 명세를 미리 정하지 않습니다.

  ```
  the move constructor of X is not declared noexcept
  the move assignment operator of X is not declared noexcept
  ```

보고하지 않는 경우:

- 삭제된 이동 연산.
- 템플릿이 아닌 클래스에서 `= default`로 선언했고 컴파일러가 `noexcept`로
  정한 이동 연산.

고치는 방법: 두 이동 연산에 `noexcept`를 적습니다. 릴리스된 이동 연산에
`noexcept`를 추가하는 것은 심볼 이름과 레이아웃을 바꾸지 않습니다.

### enum-sentinel

열거자를 추가하면 값이 바뀌는 표식을 찾습니다.

보고하는 경우:

- enum의 마지막 열거자이고, 이름이 `COUNT`, `LAST`, `MAX`이거나 `_COUNT`,
  `_LAST`, `_MAX`로 끝나거나 `NUM_OF_`, `NUMBER_OF_`로 시작하며, 값이 바로 앞
  열거자를 따라가는 경우. 값을 적지 않았거나, 값에서 바로 앞 열거자를 참조하면
  따라가는 것으로 봅니다.

  ```
  Kind::MAX is the last enumerator and its value follows the one before it, so it changes when an enumerator is added
  ```

- 이름이 `FIRST_VALID`, `LAST_VALID`이거나 그 뒤에 `_`와 접미사가 붙은
  열거자. 위치와 값에 상관없이 보고합니다.

  ```
  Kind::LAST_VALID marks the range of valid values of the enum
  ```

보고하지 않는 경우:

- 고정된 리터럴 값을 가진 표식. 예: `MAX = 100`.
- 마지막이 아닌 위치의 `COUNT`류 열거자.
- 위 이름 규칙에 맞지 않는 표식. 예: `END`, `SIZE`, `TOTAL`.
- enum 밖에 정의한 개수 상수.

### all-flag

`ALL`, `ALL_FLAGS`, `ALL_BITS`, `ALL_MASK`라는 이름의 열거자를 확인합니다.
형태만 확인합니다.

보고하는 경우:

- 값을 적지 않았거나, 값에 정수 리터럴이나 `~` 연산자가 들어 있는 경우.

  ```
  Flags::ALL_FLAGS is not defined as the OR of named flags only; a literal or ~ can set a bit that no named flag owns
  ```

- 같은 enum의 열거자 중 `ALL`의 값에 들어 있지 않은 것이 있는 경우. 다른
  합성 플래그를 거쳐 포함된 것은 포함된 것으로 봅니다. 값을 `= 0`으로 적은
  열거자는 제외합니다.

  ```
  Flags::ALL_BITS does not include T; record the decision if the set grew after ALL_BITS was released
  ```

보고하지 않는 경우:

- 그 플래그 집합이 의미상 닫혀 있는지. 이 규칙의 핵심 조건이지만 소스에서 알
  수 없습니다. 열린 집합에 `ALL`을 새로 정의한 경우는 리뷰에서 확인해야 합니다.
- 다른 이름의 합성 플래그. 예: `EVERYTHING`, `MASK`.

### extension-slot

새 가상 함수를 선언한 클래스를 확인합니다. override만 하는 클래스와 가상
소멸자만 있는 클래스는 대상이 아닙니다.

보고하는 경우:

- 새 가상 함수 중에 이름이 `Get...Extension` 형태인 것이 없는 경우.

  ```
  X adds virtual functions but has no extension slot (virtual <Type>* Get...Extension())
  ```

- 확장 함수 뒤에 선언한 새 가상 함수가 있는 경우.

  ```
  virtual function Run is declared after the extension function GetExtension of X
  ```

- 클래스의 시작부터 첫 새 가상 함수까지의 줄에 `ABI-frozen virtual API.`라는
  문구가 없는 경우.

  ```
  X has no 'ABI-frozen virtual API.' banner before its first virtual function
  ```

- `extension-api` 헤더에서 클래스 안에 `Extension`이라는 이름의 클래스를 선언한
  경우.

  ```
  nested class Extension of X hides the Extension namespace in every derived class; name it after the class
  ```

보고하지 않는 경우:

- 확장 함수의 반환 타입과 기본 구현이 규칙에 맞는지.
- 배너의 나머지 줄이 정해진 형식인지. 문구 한 줄만 찾습니다.
- 릴리스된 클래스에 가상 함수를 추가하거나 순서를 바꾼 경우. 이전 버전과
  비교해야 알 수 있습니다.

### std-type

표준 라이브러리의 클래스 타입을 쓰는 선언을 찾습니다. 값, 참조, 포인터로 쓴
경우를 모두 포함하고, 별칭을 거쳐 쓴 경우도 찾습니다. `std::initializer_list`는
제외합니다.

보고하는 경우:

- 데이터 멤버의 타입.
- 함수의 반환 타입과 매개변수 타입.
- 변수의 타입. inline 함수 본문 안의 지역 변수도 포함합니다.
- 직접 기반 클래스.

  ```
  function SetText has a standard library type in its signature (void (const std::string &))
  data member mNames has a standard library type (std::vector<int>)
  X derives from a standard library type
  ```

보고하지 않는 경우:

- `std` 안의 중첩 네임스페이스에 있는 타입. 예: `std::chrono::milliseconds`.
- 다른 타입의 템플릿 인자로만 나타나는 표준 타입. 예:
  `Dali::Vector<std::string>`.
- 함수 포인터 타입 안의 표준 타입. 예: `void (*)(std::string)`.
- 템플릿 매개변수에 의존하는 표준 타입. 예: 함수 템플릿의
  `const std::vector<T>&`.
- inline 함수 본문에서 변수 선언 없이 쓰는 표준 라이브러리 함수와 임시 객체.
- 클래스가 아닌 것. 예: `std::size_t`, `std::nullptr_t`.

위 경우의 대부분은 해당 헤더를 include해야 쓸 수 있으므로 `std-include`가
보고합니다.

### std-include

검사 대상 헤더에 적힌 `#include <이름>` 줄을 텍스트로 확인합니다. 이름에 `/`나
`.`이 없으면 표준 헤더로 보고, 아래 목록에 없으면 보고합니다.

- C++ 라이브러리 중 컴파일 타임에 끝나는 부분: `cstddef`, `cstdint`,
  `initializer_list`, `limits`, `new`, `type_traits`, `utility`
- C 라이브러리: `cassert`, `cctype`, `cerrno`, `cfloat`, `cinttypes`, `climits`,
  `cmath`, `cstdarg`, `cstdio`, `cstdlib`, `cstring`, `ctime`

```
<string> is not part of the compile-time standard library or the C library
```

보고하지 않는 경우:

- 검사 대상이 아닌 헤더를 거쳐 간접적으로 include되는 표준 헤더.
- 허용된 헤더에서 온 것을 규칙에 맞게 쓰는지.

`#if` 분기 안의 include도 텍스트로 찾으므로 보고합니다.

### inline-change (비교)

public 헤더가 정의하는 코드와 값은 앱에 컴파일되어 들어가므로, 바뀌면 이미
빌드된 앱은 옛 사본을 계속 씁니다. 이 검사는 이전 커밋과 비교해 바뀐 것을
보고합니다. 바뀐 것이 안전한지는 판정하지 않습니다.

동작 조건:

- 저장소 루트가 git 체크아웃일 때만 비교합니다. GBS 빌드처럼 git 체크아웃이
  아닌 곳에서는 아무 출력 없이 건너뜁니다.
- 비교 기준은 현재 브랜치가 upstream 브랜치에서 갈라진 커밋입니다. 브랜치가
  upstream과 같은 커밋이면 비교할 것이 없습니다.
- `--base`로 다른 커밋을 지정하면 그 커밋 자체와 비교합니다. 다른 브랜치의
  커밋이어도 `HEAD`와의 공통 조상으로 바꾸지 않습니다. 그래서 릴리스 브랜치에는
  있고 현재 브랜치에는 없는 함수가 사라진 것으로 보고됩니다. 지정한 커밋이 현재
  브랜치의 이력에 없으면, 갈라진 뒤 그쪽에서 바뀐 것도 이 트리에서 되돌린 것처럼
  보고되므로 다음 줄로 알립니다. 그쪽의 변경을 빼려면 `git merge-base`가 알려
  주는 커밋을 지정합니다.

  ```
  dali-ui: tizen (1f2e3d4c) is not in the history of the current branch, so what changed on its side since the two parted is reported too, as undone here: 'git merge-base HEAD tizen' names the commit where they parted.
  ```

- 브랜치에 upstream이 없으면(detached `HEAD`, upstream을 지정하지 않은 fork의
  브랜치) 바로 앞 커밋 `HEAD^`입니다. 브랜치의 그 앞 커밋들은 비교되지 않으므로
  다음 줄로 알립니다. `git branch --set-upstream-to`로 upstream을 주거나
  `--base`로 커밋을 지정하면 브랜치 전체가 비교됩니다.

  ```
  dali-ui: compared with the previous commit only, because the branch has no upstream branch: --base names another commit.
  ```

- upstream은 있는데 갈라진 커밋이 체크아웃에 없으면(shallow clone) 비교하지
  않고 한 줄로 알립니다. upstream 브랜치의 끝과 비교하지는 않습니다. 그렇게 하면
  갈라진 뒤에 upstream에 들어간 변경이 이 트리에서 되돌린 것처럼 보고되기
  때문입니다.
- 비교 대상은 커밋이 아니라 작업 트리입니다. 커밋하지 않은 변경도 비교됩니다.
- 기준 커밋과 작업 트리 사이에 저장소의 헤더 파일(`.h`, `.hpp`, `.inl`)이 하나도
  바뀌지 않았으면 비교를 건너뜁니다. public 헤더가 아닌 헤더만 바뀌어도
  비교합니다. public 헤더가 포함하는 헤더에서 타입 별칭을 `int`에서 `float`로
  바꾸면 public 함수의 시그니처가 달라지기 때문입니다.
- 기준 커밋에만 있는 `public-api`, `extension-api` 디렉터리도 비교합니다.
  디렉터리나 모듈을 통째로 지우면 그 안에 선언되어 있던 것이 사라진 것으로
  보고됩니다. `--header-dir`로 디렉터리를 지정한 실행은 지정한 디렉터리만
  비교합니다.
- 기준 커밋의 헤더는 임시 디렉터리에 꺼내어 같은 방법으로 읽습니다. 기준 커밋에
  없는 파일(빌드가 생성하는 헤더)은 작업 트리의 것을 씁니다.
- 기준 커밋의 헤더는 지금 설치된 하위 패키지(dali-core, dali-adaptor)를 상대로
  컴파일합니다. 하위 저장소의 API를 바꾸고 이 저장소의 public 헤더를 거기에
  맞춘 변경이면 기준 커밋의 헤더가 컴파일되지 않습니다. 이때는 컴파일러가 읽는
  데까지 비교하고, 첫 컴파일 오류와 함께 다음 줄로 알립니다.

  ```
  dali-ui: the headers of origin/devel (a2a1e3f4) do not compile with the packages that are installed now: dali-ui-foundation/public-api/view.h:120:8: error: no type named 'Foo' in namespace 'Dali'. They were compared as far as they could be read, without the 2 declaration(s) that an error is in, so the comparison is incomplete.
  ```

  오류가 걸린 기준 커밋의 선언은 비교에서 뺍니다. 컴파일러가 오류 난 선언을
  어떤 모양으로 남기는지는 clang 버전마다 달라서(값을 `<recovery-expr>`로
  남기기도 하고 버리기도 합니다), 그것을 비교하면 바뀌지 않은 선언이 보고되기
  때문입니다. 줄의 숫자는 뺀 선언의 수입니다.

  - 오류가 난 줄에 걸쳐 있는 함수, 변수, 기본 인자의 선언. clang이 진단 없이
    `invalid`나 `contains-errors`로 표시한 선언도 뺍니다(오류 난 값을 쓰는 다른
    값이 그렇습니다).
  - 기반 클래스나 데이터 멤버에 오류가 있는 클래스의 멤버 레이아웃. 오류가 멤버
    함수 안에만 있으면 그 함수만 빼고 레이아웃은 비교합니다.
  - 열거자 하나에 오류가 있는 enum의 열거자 전부. 뒤 열거자의 값이 그 값에
    달려 있기 때문입니다.

  뺀 선언은 작업 트리에서 실제로 바뀌었더라도 보고되지 않습니다. 그래서 이 줄이
  나온 비교는 불완전한 비교이고, 스탬프 파일을 쓰지 않습니다.
- 기준 커밋의 헤더가 찾지 못하는 `#include`는 빈 파일로 바꿔 다시 읽습니다.
  clang은 `file not found` 뒤로는 다른 오류를 말하지 않고 계속 읽으므로, 그대로
  두면 그 헤더에 기대던 선언이 오류 표시 없이 다른 모양으로 읽힙니다(기반
  클래스가 빠진 클래스, 값이 없는 변수). 빈 파일로 바꾸면 그 선언들에 오류가
  나서 위와 같이 빠집니다. 알림 줄의 첫 오류는 여전히 `file not found`입니다.
  헤더 하나마다 한 번씩 다시 읽으므로 8개까지만 합니다. 그보다 많거나 빈 파일로
  바꿀 수 없는 경로(절대 경로)이면 비교하지 않고 다음 줄로 알립니다.

  ```
  dali-ui: the working tree was not compared with another commit: the headers of origin/devel (a2a1e3f4) do not compile with the packages that are installed now, and the compiler stops at an error: dali-ui-foundation/public-api/view.h:20:10: fatal error: '/opt/include/view-types.h' file not found
  ```

보고하는 경우. 두 커밋에 모두 있는 선언은 clang이 선언을 다시 출력한 텍스트가
다르면 보고합니다. 이전 커밋에만 있는 선언은 사라졌다고 보고합니다.

- 본문이 있는 함수의 정의: 멤버 함수, 생성자(멤버 초기화 목록 포함), 클래스 밖에
  정의한 inline 멤버 함수, 자유 함수, 클래스 안에 정의한 friend 함수, 함수
  템플릿, 클래스 템플릿의 멤버 함수. 본문 안의 람다도 본문의 일부입니다.

  ```
  the inline definition of Vector2::Dot [float (const Dali::Vector2 &) const] differs from origin/devel/master (60882a99)
  ```

  대괄호 안은 함수의 시그니처입니다. 헤더에 적힌 표기가 아니라 컴파일러가 아는
  형태로 적습니다. 네임스페이스를 붙이고, 별칭은 풀고(`uint32_t`는 `unsigned
  int`), 템플릿 매개변수는 `type-parameter-0-0`처럼 위치로 적으며, `noexcept`와
  값으로 받는 매개변수의 `const`는 뺍니다. 같은 함수는 헤더에 어떻게 적혀 있든
  같은 글자로 나오고, clang-query 14, 17, 18, 19, 20에서 같은 것을 테스트로
  확인합니다.
  `default-arg-change`와 `function-change`의 줄도 같습니다. baseline 줄은 이
  이름과 시그니처로 함수 하나를 가리킵니다("결과와 baseline").

- 초기화 값이 있는 변수와 static 데이터 멤버: `constexpr`, `static const`,
  `inline` 변수.

  ```
  the value of Vector2::EPSILON differs from origin/devel/master (60882a99)
  ```

- 기본 멤버 초기화.

  ```
  the default member initializer of Vector2::y differs from origin/devel/master (60882a99)
  ```

- 검사 대상 헤더에 적힌 `#define`. 주석을 지우고 공백을 하나로 줄인 텍스트로
  비교합니다. 그 매크로를 쓰는 인라인 본문은 매크로를 펼친 텍스트로 비교하므로
  함께 보고합니다.

  ```
  the definition of macro LIMIT differs from origin/devel/master (60882a99)
  ```

- 이전 커밋에 있던 정의, 값, 매크로가 작업 트리에 없는 경우. 제거했거나, 이름을
  바꿨거나, 함수의 시그니처를 바꾼 경우입니다. 함수를 `= delete`로 바꾼 경우도
  같습니다. 줄 앞의 파일과 줄 번호는 이전 커밋의 것입니다. 메시지 끝의 말이
  이유를 알려 줍니다.
- 직접 쓴 본문을 `= default`로 바꾼 경우. 컴파일러가 만드는 본문도 헤더의
  코드여서 앱에 컴파일됩니다. 복사 생성자, 이동 생성자, 소멸자라면 클래스가
  trivial해져 값으로 넘기는 방식(호출 규약)이 달라질 수 있습니다.

  ```
  the inline definition of Vector2::~Vector2 [void ()] of origin/devel/master (60882a99) is gone: the function is '= default' now
  ```

  ```
  the inline definition of Lerp [float (float, float, float)] of origin/devel/master (60882a99) is gone: removed, renamed or given another signature
  the value of Vector2::EPSILON of origin/devel/master (60882a99) is gone: removed or renamed
  the definition of macro LIMIT of origin/devel/master (60882a99) is gone: removed or renamed
  ```

- 본문을 헤더에서 `.cpp`로 옮긴 경우와, 변수의 값을 `.cpp`로 옮긴 경우. 같은
  이름과 시그니처의 선언이 헤더에 본문 없이 남아 있을 때입니다. 라이브러리에
  심볼이 생길 뿐이라 그 자체로는 ABI를 깨지 않습니다. 다만 이미 빌드된 앱은 옛
  본문을 계속 쓰고, 옮겨 간 본문이 달라졌는지는 스크립트가 읽지 않습니다.

  ```
  the inline definition of Range [float (float, float)] of origin/devel/master (60882a99) is gone: the body is not in the header any more, and applications that are already built keep the old one
  the value of Vector2::EPSILON of origin/devel/master (60882a99) is gone: the value is not in the header any more, and applications that are already built keep the old one
  ```

- 본문을 `.cpp`에서 헤더로 옮긴 경우. 이전 커밋이 본문 없이 선언한 함수에 본문이
  새로 생겼을 때입니다. 규칙이 금지하는 변경이며, 라이브러리가 그 함수를 더
  이상 export하지 않을 수 있습니다. 줄 앞의 파일과 줄 번호는 작업 트리의
  것입니다. `= default`였던 함수에 본문을 직접 쓴 경우에도 나옵니다.

  ```
  the inline definition of Matrix::SetIdentity [void ()] is new: origin/devel/master (60882a99) declares the function without a body, and the library may not export it any more
  the inline definition of Vector2::~Vector2 [void ()] is new: origin/devel/master (60882a99) has the function as '= default'
  ```

- 변수의 값을 `.cpp`에서 헤더로 옮긴 경우. 이전 커밋이 값 없이 선언한 변수나
  static 데이터 멤버에 값이 새로 생겼을 때입니다(`extern const float EPSILON;` →
  `constexpr float EPSILON = 0.01f;`).

  ```
  the value of Vector2::EPSILON is new: origin/devel/master (60882a99) declares the variable without a value, and the library may not export it any more
  ```

- 멤버는 그대로 두고 기본 멤버 초기화만 없앤 경우.

  ```
  the default member initializer of Vector2::y of origin/devel/master (60882a99) is gone: the member is declared without one
  ```

- 다른 파일로 옮기면서 내용도 바꾼 선언. 작업 트리에만 있는 선언 가운데 이름과
  시그니처가 같은 것을 찾아 비교합니다. 줄 앞의 파일은 옮겨 간 파일이고, 메시지에
  이전 파일이 붙습니다.

  ```
  the inline definition of Lerp [float (float, float, float)] differs from origin/devel/master (60882a99), where it is in dali/public-api/math/math-utils.h
  ```

인라인 정의, 값, 기본 멤버 초기화는 두 단계로 비교합니다. 먼저 clang이 선언을
다시 출력한 텍스트를 비교합니다. 텍스트가 다르면, 쓰는 방식에 해당하는 것을 뺀
다음 두 가지를 비교하고 하나라도 다르면 보고합니다.

- 선언의 AST. 식이 어떤 순서로 묶이는지, 어느 매개변수를 가리키는지를 봅니다.
- 출력한 텍스트의 토큰. 무엇을 어떤 범위와 템플릿 인자로 적었는지를 봅니다.
  AST 출력에는 이것이 다 나오지 않습니다. `Of<int>()`를 `Of<long>()`로 바꾼
  호출이나 `Run()`을 `Base::Run()`으로 바꾼 호출은 토큰으로 구분합니다.

두 번째 단계에서 빼는 것은 다음과 같습니다.

- 노드의 주소와 소스 위치, 문서 주석.
- 매개변수의 이름. 매개변수는 선언된 순서로 구분합니다.
- 식을 감싼 괄호. 무엇을 묶는지는 트리의 구조에 남아 있습니다.
- 경고만 요청하는 속성: `[[nodiscard]]`, `[[deprecated]]`, `[[maybe_unused]]`.
- 함수 자신의 기본 인자. `default-arg-change`가 따로 봅니다.

텍스트가 같으면 AST는 보지 않습니다. 그래서 본문이 쓰는 다른 선언이 바뀌어 AST만
달라진 경우는 보고되지 않습니다.

의미가 같아도 보고하는 경우:

- `constexpr` 같은 지정자를 붙이거나 뗀 경우.
- 시그니처를 다르게 적기만 한 경우: 매개변수 자체의 `const`를 붙이거나 뗀
  경우(`Run(const int)` → `Run(int)`), 같은 타입을 다른 이름으로 적은
  경우(`Vector2` → `Dali::Vector2`, 별칭). 함수는 컴파일러가 별칭을 모두 푼
  타입으로 찾으므로 같은 함수로 보고 비교합니다.
- `noexcept`를 붙이거나 뗀 경우. 심볼이 같으므로 같은 함수로 보고 비교합니다.
  뗀 경우는 의미가 같은 변경이 아닙니다. `function-change` 절에 설명했습니다.
- 변수의 타입을 바꾼 경우. 이름이 같으면 같은 변수로 보고 비교합니다.
- 식의 순서를 바꾼 것처럼 결과가 같은 다시 쓰기.
- 지역 변수나 템플릿 매개변수의 이름만 바꾼 경우.
- 위에 적지 않은 속성을 붙이거나 뗀 경우(`noinline` 등).
- 매크로 정의 안의 공백을 바꾼 경우(`Run( x )` → `Run(x)`). 매크로 정의는
  텍스트로만 비교합니다.

보고하지 않는 경우:

- 주석, 줄 바꿈, 들여쓰기만 바뀐 경우.
- 매개변수의 이름만 바꾼 경우. 본문 안의 람다 매개변수도 같고, 문서 주석의
  `@param` 이름을 함께 바꿔도 같습니다. 두 매개변수의 이름을 서로 바꾸면 본문이
  가리키는 매개변수가 달라지므로 보고합니다.
- 식을 감싼 괄호를 더하거나 뺀 경우(`return mValue;` → `return (mValue);`).
  연산 순서가 달라지는 괄호(`a - b - c` → `a - (b - c)`)는 보고합니다.
  `decltype(auto)`가 들어 있는 정의는 예외로, 텍스트가 달라지면 매개변수 이름만
  바꿔도 보고합니다. `return t.x;`를 `return (t.x);`로 바꾸면 반환 타입이 값에서
  참조로 달라지는데, 템플릿에서는 타입이 정해지지 않아 AST에도 그 차이가 나오지
  않기 때문입니다.
- 호출의 템플릿 인자 안에서 타입의 괄호만 달라진 경우(`Of<int*()>()` →
  `Of<int(*)()>()`). 함수 타입과 함수 포인터 타입으로 서로 다른 타입이지만, AST
  출력에는 호출의 템플릿 인자가 나오지 않고 토큰 비교는 괄호를 빼므로 구분하지
  못합니다. 알려진 한계이며 리뷰에서 확인합니다.
- `[[nodiscard]]`, `[[deprecated]]`, `[[maybe_unused]]`를 붙이거나 뗀 경우.
- 인라인 함수의 기본 인자 값만 바꾼 경우. `default-arg-change`가 알립니다.
  본문도 함께 바꿨으면 두 검사가 모두 보고합니다. 기본 인자의 템플릿 인자에
  쉼표가 있으면(`= Of<A, B>()`) 본문을 바꾸지 않아도 두 검사가 모두 보고합니다.
- 새로 추가된 함수의 정의와 새로 추가된 변수의 값. 이름이나 시그니처를 바꾼
  정의에서 새 쪽도 새 함수로 봅니다. 사라진 이전 쪽이 보고됩니다.
- 내용을 바꾸지 않고 다른 파일로 옮긴 선언. 이름이 같은 선언이 여러 파일에서
  한꺼번에 옮겨졌으면 내용이 같은 것, 파일 이름이 같은 것 순서로 짝을 짓습니다.
  내용도 다르고 짝도 정할 수 없으면 비교하지 못합니다. 이때 매크로는 사라졌다고
  보고하지만, 함수와 변수는 같은 이름의 선언이 남아 있으므로 보고하지 않습니다.
- 사라진 클래스 안에 있던 정의, 값, 기본 멤버 초기화. `member-change`가 클래스
  하나로 알립니다.
- 값이 없는 매크로(`#define NAME`)가 사라진 경우. include guard가 그렇습니다.
- 헤더에 선언만 있고 본문이 없던 함수가 사라지거나 시그니처가 달라진 경우.
  `function-change`가 알립니다.
- 본문의 글자는 같고 의미만 바뀐 경우: 본문이 쓰는 타입 별칭이 바뀐 경우, 본문이
  호출하는 다른 디렉터리의 inline 함수가 바뀐 경우.
- `public-api`, `extension-api` 밖의 파일만 바뀐 경우.
- 본문이 없는 선언의 기본 인자 값. `default-arg-change`가 알립니다.
- 열거자의 값. 속성 인덱스는 `property-index-change`가 알립니다.
- 클래스의 데이터 멤버 목록. `member-change`가 알립니다. 기본 멤버 초기화의 값은
  이 검사가 봅니다.
- 본문 안에 있는 람다의 기본 인자.
- `= default`, `= delete`인 함수와 컴파일러가 만든 함수. 본문 없이 선언되어 있던
  함수가 `= default`가 되거나 그 반대인 경우는 `function-change`가 알립니다.
- 빌드 호스트에서 활성화되지 않는 `#if` 분기 안의 코드. 매크로 정의는 텍스트로
  찾으므로 분기 안에 있어도 비교합니다.

비교하지 못한 경우는 결과 줄 다음에 한 줄로 알리고, 종료 코드는 바꾸지
않습니다. 비교할 커밋을 읽지 못한 경우(커밋 하나만 받은 얕은 클론에서 upstream
없이 `HEAD^`를 찾을 때), git이 체크아웃을 읽지 못한 경우, 기준 커밋의 헤더가
컴파일되지 않는 경우입니다.

```
dali-core: the working tree was not compared with another commit: no commit to compare with: HEAD^ cannot be read; name one with --base
```

보고되었을 때:

- 바뀐 코드가 무엇을 읽는지, 옛 사본과 새 라이브러리가 함께 실행되어도 같은
  결과를 내는지 규칙 문서의 해당 규칙에 비추어 확인합니다.
- 안전하지 않으면 변경을 되돌리거나, 동작을 `.cpp`의 export 함수로 옮깁니다.
- 안전하다고 판단한 변경은 같은 커밋에 baseline 줄을 넣어 인정합니다. "결과와
  baseline"에 설명했습니다.

### default-arg-change (비교)

기본 인자의 값은 함수가 아니라 호출하는 쪽에 컴파일됩니다. 헤더에서 값을 바꾸면
그 뒤에 빌드된 앱만 새 값을 쓰고, 심볼은 그대로라 ABI 비교에는 보이지 않습니다.
이 검사는 이전 커밋과 비교해 값이 달라진 기본 인자를 보고합니다.

동작 조건은 `inline-change`와 같습니다. 같은 기준 커밋을 쓰고, git 체크아웃이
아니면 건너뜁니다.

보고하는 경우:

- 두 커밋에 모두 있는 함수의 같은 자리 매개변수에 기본 인자가 있고, clang이 그
  식을 다시 출력한 텍스트가 다른 경우. 함수는 파일, 이름, 시그니처로 찾고,
  매개변수는 뒤에서부터 센 자리로 찾습니다. 멤버 함수, 생성자, 자유 함수, 함수
  템플릿, 클래스 템플릿의 멤버 함수, 클래스 안에 정의한 friend 함수가 대상입니다.

  ```
  the default argument of PixelData::New [Dali::PixelData (unsigned char *, unsigned int, unsigned int, unsigned int, unsigned int, Dali::Pixel::Format, Dali::PixelData::ReleaseFunction, bool)] for parameter preMultiplied differs from origin/devel/master (60882a99)
  ```

  이름 없는 매개변수는 `for an unnamed parameter`로 나옵니다.

- 기본 인자가 매크로이고 그 매크로의 정의가 바뀐 경우. 펼친 값으로 비교합니다.
  매크로가 검사 대상 헤더에 있으면 `inline-change`도 함께 보고됩니다.

- 함수는 그대로 있는데 기본 인자만 없앤 경우. 줄 앞의 파일과 줄 번호는 이전
  커밋의 것입니다.

  ```
  the default argument of PixelData::New [Dali::PixelData (unsigned char *, unsigned int, unsigned int, unsigned int, unsigned int, Dali::Pixel::Format, Dali::PixelData::ReleaseFunction, bool)] for parameter preMultiplied of origin/devel/master (60882a99) is gone: the function is declared without it
  ```

- 함수를 다른 파일로 옮기면서 기본 인자 값도 바꾼 경우. 메시지에
  `where it is in <이전 파일>`이 붙습니다.

값이 같아도 보고하는 경우. 식의 텍스트를 비교하기 때문입니다.

- 같은 값을 다른 식으로 쓴 경우: `1u << 4` → `16u`, `float` 매개변수의 `0` →
  `0.0f`, `{}` → `Size()`.

보고하지 않는 경우:

- 주석, 줄 배치, 매개변수 이름만 바뀐 경우. 리터럴의 표기만 바뀐 경우(`0.5f` →
  `0.50F`)도 clang이 같은 텍스트로 출력하므로 보고하지 않습니다.
- 새 함수의 기본 인자, 기본 인자가 없던 매개변수에 새로 붙인 기본 인자.
- 사라졌거나 시그니처가 바뀐 함수의 기본 인자. 함수가 보고됩니다. 본문이
  없는 함수는 `function-change`, 본문이 있는 함수는 `inline-change`입니다. 릴리스된
  함수에 기본 인자가 있는 매개변수를 추가한 경우도 시그니처가 바뀐 것이므로
  여기에 해당합니다. `noexcept`, 매개변수 자체의 `const`, 같은 타입의 다른 이름은
  시그니처로 치지 않습니다.
- 이름이 바뀐 함수, 값을 바꾸지 않고 다른 파일로 옮긴 함수.
- 식의 글자는 같고 값만 바뀐 경우: 기본 인자로 쓴 열거자의 값이 바뀐 경우, `.cpp`에
  정의된 상수의 값이 바뀐 경우. 헤더에 값이 있는 상수(`constexpr`)가 바뀌면
  `inline-change`가 그 상수를 알립니다.
- 템플릿 매개변수의 기본 인자(`template<typename T = int>`).
- 본문 안에 있는 람다의 기본 인자.
- 템플릿에서 인스턴스화된 함수. 템플릿은 작성된 그대로 한 번 봅니다.

보고되었을 때:

- 이미 릴리스된 함수라면 값을 되돌립니다. 규칙이 금지하는 변경입니다.
- 아직 릴리스되지 않은 함수라면 바꿔도 됩니다. 스크립트는 릴리스 여부를 알 수
  없어 이때도 실패하므로, 같은 커밋에 baseline 줄을 넣어 인정합니다. "결과와
  baseline"에 설명했습니다. `--base`에 지난 릴리스의 태그를 주면 릴리스된 값과
  직접 비교할 수 있습니다.

### function-change (비교)

헤더가 본문 없이 선언한 함수는 라이브러리가 export하고, 앱은 그 이름과
시그니처로 만든 심볼을 호출합니다. 함수가 사라지거나 시그니처가 달라지면 이미
빌드된 앱은 그 심볼을 찾지 못합니다. 이 검사는 이전 커밋에 있던 그런 함수가
작업 트리에 없으면 보고합니다.

규칙 문서의 열 가지 규칙에 속하지 않습니다. 문서의 도입부가 전제로 삼는 것, 곧
릴리스된 타입의 시그니처는 바뀌지 않는다는 점을 확인합니다. 그래서
`--list-checks`에는 규칙 이름 대신 검사 실행 문서의 절 이름인 "Comparison With
an Earlier Commit"이 나오고, 결과에서는 규칙 목록 뒤에 그 문서의 절 목록으로
나옵니다.

동작 조건은 `inline-change`와 같습니다.

대상은 검사 대상 헤더에 본문 없이 선언된 함수입니다. 멤버 함수, 생성자, 소멸자,
연산자, 자유 함수, 함수 템플릿, 클래스 템플릿의 멤버 함수가 해당하고, private
멤버 함수와 `= default`인 함수도 포함합니다. 함수는 이름과 시그니처로 찾습니다.
시그니처는 컴파일러가 별칭을 모두 푼 타입으로 비교하므로, 적는 방법만 다른
선언은 같은 함수입니다.

보고하는 경우:

- 함수를 제거했거나, 이름을 바꿨거나, 시그니처를 바꾼 경우. 매개변수의 개수와
  타입, 반환 타입, 멤버 함수의 `const`와 참조 한정자가 시그니처입니다. 기본
  인자가 있는 매개변수를 추가한 경우도 시그니처가 바뀐 것입니다. 줄 앞의 파일과
  줄 번호는 이전 커밋의 것입니다.

  ```
  the function FrameBuffer::AttachColorTexture [void (Dali::Texture)] of origin/devel/master (60882a99) is gone: removed, renamed or given another signature
  ```

- 선언은 그대로인데 별칭이 가리키는 타입이 바뀐 경우(`using Count = unsigned int`
  → `unsigned long`). 선언의 글자는 같아도 심볼이 달라집니다.
- 함수를 `= delete`로 바꾼 경우.

  ```
  the function Matrix::Matrix [void (const Dali::Matrix &)] of origin/devel/master (60882a99) is gone: the function is '= delete' now
  ```

- 함수에 hidden visibility를 붙인 경우(`DALI_INTERNAL`).

  ```
  the function Actor::Raise [void ()] of origin/devel/master (60882a99) is gone: the library does not export it any more
  ```

- 본문 없이 선언되어 있던 함수를 헤더에서 `= default`로 바꾼 경우와 그 반대.
  헤더에서 `= default`인 함수는 인라인이어서 라이브러리가 export하지 않을 수
  있습니다. 복사 생성자, 이동 생성자, 소멸자라면 클래스가 trivial한지가 달라져
  객체를 값으로 넘기고 돌려받는 방식(호출 규약)도 달라질 수 있습니다. 함수가
  그대로 있으므로 줄 앞의 파일과 줄 번호는 작업 트리의 것입니다.

  ```
  the function Matrix::Matrix [void (const Dali::Matrix &)] differs from origin/devel/master (60882a99): it is '= default' now, and the library may not export it any more
  the function TimePeriod::~TimePeriod [void ()] differs from origin/devel/master (60882a99): it is not '= default' any more
  ```

- `noexcept`를 뗀 경우. `noexcept(false)`로 바꾼 경우도 같습니다. 심볼은 그대로여서
  이미 빌드된 앱도 링크되고 호출됩니다. 그러나 그 앱의 호출부는 예외가 나오지
  않는다고 보고 컴파일되어 있어서, 새 라이브러리가 그 함수에서 예외를 내보내면
  앱이 `std::terminate`로 끝나거나 호출한 쪽의 정리 코드(지역 객체의 소멸자)가
  실행되지 않습니다. 소멸자는 적지 않아도 `noexcept`이므로 `noexcept(false)`를
  붙인 경우가 해당합니다. 줄 앞의 파일과 줄 번호는 작업 트리의 것입니다.

  ```
  the function Matrix::Matrix [void (Dali::Matrix &&)] differs from origin/devel/master (60882a99): it is not 'noexcept' any more, and applications that are already built take it not to throw
  ```

보고하지 않는 경우:

- 새로 추가된 함수. 릴리스된 클래스에 가상 함수를 추가한 경우도 이 검사는
  알리지 않습니다.
- 시그니처를 다르게 적기만 한 경우: 같은 타입의 다른 이름(별칭, 네임스페이스를
  붙인 이름), 매개변수 이름, 템플릿 매개변수 이름, 값으로 받는 매개변수의
  `const`.
- `noexcept`를 붙인 경우. 심볼이 같고 이미 빌드된 앱은 그대로 동작합니다.
  `move-noexcept` 검사가 요구하는 수정도 이 변경입니다. 다만 앱이 재정의하는
  가상 함수에 붙이면 `noexcept` 없는 재정의가 컴파일되지 않습니다. 소스
  호환성은 리뷰에서 확인합니다.
- `= default`인 함수의 `noexcept`와 템플릿의 조건부 `noexcept(식)`이 달라진 경우.
  `= default`인 함수가 예외를 내보낼 수 있는지는 적혀 있지 않고 멤버에 따라
  정해집니다.
- 선언을 다른 파일로 옮긴 경우. 이름과 시그니처가 같은 선언이 검사 대상 헤더
  어디에든 있으면 사라진 것으로 보지 않습니다.
- 이전 커밋에서 hidden visibility였거나 `= delete`였던 함수. 앱이 호출할 수 없던
  함수입니다.
- 헤더에 본문이 있던 함수. `inline-change`가 알립니다. 본문 없이 선언되어 있던
  함수에 본문이 생긴 경우도 `inline-change`가 알립니다.
- 사라진 클래스의 멤버 함수. `member-change`가 클래스 하나로 알립니다.
- `virtual`, `static`, `explicit`, `constexpr` 같은 지정자만 바뀐 경우.
- 네임스페이스만 바뀐 경우. 이름은 가장 가까운 클래스까지만 봅니다.
- 클래스에 붙은 export 매크로를 뗀 경우. 함수에 직접 붙은 visibility만 봅니다.
- 헤더의 선언은 그대로 두고 `.cpp`의 정의만 없앤 경우. 스크립트는 `.cpp`의 함수
  정의를 읽지 않습니다.
- 템플릿에서 인스턴스화된 함수와 컴파일러가 만든 함수.
- 빌드 호스트에서 활성화되지 않는 `#if` 분기 안의 선언.

보고되었을 때:

- 이미 릴리스된 함수라면 변경을 되돌립니다. 새 시그니처가 필요하면 옛 함수를
  남겨 두고 새 함수를 추가합니다.
- 아직 릴리스되지 않은 함수라면 바꿔도 됩니다. 스크립트는 릴리스 여부를 알 수
  없어 이때도 실패하므로, 같은 커밋에 baseline 줄을 넣어 인정합니다. "결과와
  baseline"에 설명했습니다. `--base`에 지난 릴리스의 태그를 주면 릴리스된 함수와
  직접 비교할 수 있습니다.

### enum-value-change (비교)

열거자의 값은 앱에 숫자로 컴파일되어 들어갑니다. 열거자를 목록 중간에 넣으면 그
뒤의 값이 모두 밀리고, 이미 빌드된 앱은 옛 숫자를 라이브러리에 넘깁니다. 이
검사는 이전 커밋과 비교해 값이 달라지거나 사라진 열거자를 보고합니다. 규칙
문서의 규칙이 아니라 검사 실행 문서의 "이전 커밋과의 비교" 절에 속합니다.

속성 값으로만 전달되는 enum(`Property::Value`에 정수로 들어가는 enum)은 어떤
함수의 시그니처에도 나타나지 않으므로, 라이브러리 바이너리를 비교하는 도구가
기본 설정으로는 보지 못합니다. 이 검사는 헤더를 읽으므로 그런 enum도 봅니다.

동작 조건은 `inline-change`와 같습니다.

대상:

- 검사 대상 헤더에 있는 모든 enum의 열거자입니다. 이름 없는 enum(`enum { LIMIT =
  7 };`), `enum class`, 클래스 안의 enum, 클래스 템플릿 안의 enum을 포함합니다.
- 클래스 안 `Property` struct의 열거자는 `property-index-change`가 보므로 여기서는
  빼고, 함수 본문 안에 적은 enum은 그 본문의 일부이므로 `inline-change`가 봅니다.
- 이름은 `클래스::enum::열거자`입니다. 클래스 밖의 enum은 `enum::열거자`, 이름
  없는 enum은 enum 이름 없이 적습니다. 네임스페이스는 적지 않습니다.
- 값은 clang이 계산한 값입니다. 값을 적지 않은 열거자는 앞 열거자의 값에 1을
  더합니다. 클래스 템플릿 안에서는 clang이 값을 계산하지 않으므로, 적힌 식의
  텍스트로 비교합니다(`sizeof(T) + 1`).

보고하는 경우:

- 두 커밋에 모두 있는 열거자의 값이 다른 경우. 앞에 열거자를 넣거나, 앞의
  열거자를 제거하거나, 순서를 바꾸거나, 적어 둔 값을 바꾼 경우입니다.

  ```
  the value of enumerator Animation::EndAction::DISCARD differs from origin/devel/master (60882a99): 1 became 2
  ```

- 이전 커밋에 있던 열거자가 없는 경우. 제거했거나 이름을 바꾼 경우입니다. 줄 앞의
  파일과 줄 번호는 이전 커밋의 것입니다. enum이 들어 있던 클래스가 사라졌으면
  `member-change`가 클래스 하나로 알리고 열거자는 보고하지 않습니다.

  ```
  the value of enumerator Animation::EndAction::DISCARD of origin/devel/master (60882a99) is gone: removed or renamed
  ```

- 다른 열거자에서 계산되는 값이 따라 바뀐 경우. 플래그를 추가해 `ALL`의 값이
  바뀌거나, 열거자를 추가해 `COUNT` 같은 마지막 값 표식이 바뀐 경우입니다.

보고하지 않는 경우:

- 목록 끝에 열거자를 추가한 경우, 새로 추가된 enum.
- 열거자의 값을 바꾸지 않고 enum을 다른 파일로 옮긴 경우.
- enum의 바탕 타입을 바꾼 경우(`enum class Mode : uint8_t`를 `uint32_t`로). 값은
  같지만 크기가 달라집니다. 그 enum이 클래스의 멤버 타입이어도 멤버의 타입 이름은
  같으므로 `member-change`도 보고하지 않습니다. 리뷰에서 확인합니다.
- 제거한 열거자의 값을 새 열거자가 다시 쓰는 경우. 제거한 쪽이 사라졌다고
  보고됩니다.
- `public-api`, `extension-api` 밖의 헤더에 있는 enum.

보고되었을 때:

- 이미 릴리스된 열거자라면 값을 되돌립니다. 새 열거자는 목록 끝에 추가하고,
  값을 적어 둔 enum에서는 쓰지 않은 값을 줍니다.
- 아직 릴리스되지 않은 enum이라면 바꿔도 됩니다. 이때도 실패하므로, 같은 커밋에
  baseline 줄을 넣어 인정합니다. "결과와 baseline"에 설명했습니다.

### member-change (비교)

public 헤더에 데이터 멤버를 적은 클래스는 크기와 멤버 배치가 앱에 컴파일되어
들어갑니다. 앱이 객체를 직접 만들고 복사하고 멤버를 읽기 때문입니다. 이 검사는
이전 커밋과 비교해 레이아웃이 달라진 클래스를 보고합니다. 레이아웃은 기반
클래스, 데이터 멤버, 요구한 정렬입니다.

동작 조건은 `inline-change`와 같습니다.

비교하는 것. 클래스, 구조체, 공용체마다 기반 클래스, 클래스 전체에 요구한 정렬,
static이 아닌 데이터 멤버를 적힌 순서대로 나열하고, 그 목록이 다르면 보고합니다.

- 기반 클래스 하나는 별칭을 벗긴 타입 이름이고, 가상 상속이면 `virtual`이
  붙습니다(`base Dali::BaseHandle`, `virtual base Other`). 접근 지정(`public`,
  `private`)은 배치를 바꾸지 않으므로 보지 않습니다.
- 정렬은 클래스나 멤버에 적은 `alignas`와 `__attribute__((aligned))`,
  `__attribute__((packed))`, 클래스를 감싼 `#pragma pack`, 멤버의
  `[[no_unique_address]]`입니다(`alignas(16)`, `packed`, `pack(1)`).
- 멤버 하나는 타입과 이름, 비트필드라면 폭으로 이루어집니다.
- 타입은 별칭을 벗긴 타입입니다. `using Index = int`를 `long`으로 바꾸면 `Index`
  타입의 멤버가 있는 클래스를 보고합니다.
- 익명 union과 익명 struct의 멤버는 그것을 감싼 클래스의 멤버로 봅니다. 익명
  union 자체도 목록의 한 자리를 차지하므로, 멤버를 한 union에서 다른 union으로
  옮기면 보고합니다.
- private 멤버도 포함합니다. 클래스 템플릿은 작성된 그대로 한 번 봅니다.

보고하는 경우:

- 멤버를 추가하거나, 제거하거나, 순서를 바꾸거나, 타입이나 비트필드 폭을 바꾼
  경우. 무엇이 달라졌는지 메시지 끝에 붙습니다.

  ```
  the member layout of Handle differs from origin/devel/master (60882a99): added: int mExtra
  the member layout of Options differs from origin/devel/master (60882a99): added: unsigned int mMode : 4; removed: unsigned int mMode : 3
  the member layout of Handle differs from origin/devel/master (60882a99): the order changed
  ```

- 기반 클래스를 추가하거나, 제거하거나, 다른 클래스로 바꾸거나, 순서를 바꾸거나,
  가상 상속으로 바꾼 경우.

  ```
  the member layout of Value differs from origin/devel/master (60882a99): added: base Other; removed: base Base
  the member layout of Value differs from origin/devel/master (60882a99): added: virtual base Base; removed: base Base
  ```

- 클래스나 멤버의 정렬을 추가하거나, 제거하거나, 값을 바꾼 경우.

  ```
  the member layout of Plain differs from origin/devel/master (60882a99): added: alignas(16)
  the member layout of Plain differs from origin/devel/master (60882a99): added: alignas(16) double mNumber; removed: double mNumber
  the member layout of Plain differs from origin/devel/master (60882a99): added: packed
  ```

- 멤버가 없던 클래스에 첫 멤버를 추가한 경우와, 멤버를 모두 없앤 경우.
- 멤버의 이름만 바꾼 경우. 배치는 같지만 이름도 비교하므로 보고합니다. 타입이
  같은 두 멤버의 자리를 바꾼 것을 놓치지 않기 위해서입니다.
- 이전 커밋에 있던 클래스의 정의가 검사 대상 헤더에 없는 경우. 제거했거나, 이름을
  바꿨거나, 별칭(`using`)으로 바꿨거나, 검사 대상이 아닌 디렉터리로 옮긴
  경우입니다. 클래스가 한 번만 보고되고, 그 안에 있던 중첩 클래스, 인라인
  정의, 기본 인자, 속성 인덱스에는 나오지 않습니다. 줄 앞의 파일과 줄 번호는 이전
  커밋의 것입니다.

  ```
  the definition of class Int32Pair of origin/devel/master (60882a99) is gone: removed or renamed
  ```

- 클래스를 다른 파일로 옮기면서 멤버도 바꾼 경우. 메시지에
  `where it is in <이전 파일>`이 붙습니다.

보고하지 않는 경우:

- 주석, 줄 배치만 바뀐 경우.
- 새로 추가된 클래스, 멤버를 바꾸지 않고 다른 파일로 옮긴 클래스.
- static 데이터 멤버, 멤버 함수, 기본 멤버 초기화의 값. 기본 멤버 초기화의 값은
  `inline-change`가 알립니다.
- 가상 함수를 추가한 경우. 가상 함수가 없던 클래스라면 vtable 포인터가 생겨
  배치가 바뀌지만, 이 검사는 가상 함수를 보지 않습니다.
- 기반 클래스의 접근 지정만 바꾼 경우.
- 멤버의 타입이나 기반 클래스인 다른 클래스의 크기가 바뀐 경우. 그 클래스가 검사
  대상 헤더에 있으면 그 클래스가 보고됩니다.
- 컴파일러 옵션으로 바뀌는 정렬(`-fpack-struct`)과, 64비트 호스트가 아닌 타깃에서만
  달라지는 배치. 헤더는 빌드 호스트의 설정으로 한 번만 읽습니다.
- 구현 클래스(`Impl`)의 멤버. 정의가 public 헤더에 없으므로 대상이 아닙니다.
- 빌드 호스트에서 활성화되지 않는 `#if` 분기 안의 멤버.

보고되었을 때:

- 이미 릴리스된 클래스라면 멤버, 기반 클래스, 정렬을 되돌립니다. 새 상태가
  필요하면 구현 포인터 뒤에 두고 접근 함수를 추가합니다.
- 아직 릴리스되지 않은 클래스라면 바꿔도 됩니다. 이때도 실패하므로, 같은 커밋에
  baseline 줄을 넣어 인정합니다. "결과와 baseline"에 설명했습니다.

### property-index-change (비교)

속성 인덱스는 public 헤더의 열거자이고 앱에 값으로 컴파일됩니다. 열거자를
목록 중간에 넣으면 그 뒤의 인덱스가 모두 밀립니다. 이 검사는 이전 커밋과 비교해
값이 달라진 속성 인덱스를 보고합니다.

동작 조건은 `inline-change`와 같습니다.

속성 인덱스로 보는 것:

- 클래스 안에 있는 `Property`라는 이름의 struct에 바로 들어 있는 enum의
  열거자입니다. `Actor::Property::SIZE`가 그 예입니다.

  ```cpp
  class Actor
  {
  public:
    struct Property
    {
      enum
      {
        PARENT_ORIGIN = DEFAULT_ACTOR_PROPERTY_START_INDEX,
        SIZE,
      };
    };
  };
  ```

- 값은 clang이 계산한 값입니다. 값을 적지 않은 열거자는 앞 열거자의 값에 1을
  더합니다.

보고하는 경우:

- 두 커밋에 모두 있는 속성 인덱스의 값이 다른 경우. 앞에 열거자를 넣거나, 앞의
  열거자를 제거하거나, 적어 둔 값이나 시작 인덱스를 바꾼 경우입니다.

  ```
  the property index Actor::Property::COLOR differs from origin/devel/master (60882a99): 10002 became 10003
  ```

- 이전 커밋에 있던 속성 인덱스가 없는 경우. 제거했거나 이름을 바꾼 경우입니다.
  클래스가 사라졌으면 `member-change`가 클래스 하나로 알리고 인덱스는 보고하지
  않습니다. 줄 앞의 파일과 줄 번호는 이전 커밋의 것입니다.

  ```
  the property index Actor::Property::COLOR of origin/devel/master (60882a99) is gone: removed or renamed
  ```

보고하지 않는 경우:

- 목록 끝에 열거자를 추가한 경우.
- 새로 추가된 인덱스. 제거한 인덱스의 값을 새 인덱스가 다시 쓰는지는 따로 보지
  않습니다. 제거한 쪽이 사라졌다고 보고됩니다.
- `Property` struct 밖의 enum. 최상위 `Dali::Property`의 `Type`처럼 클래스 안에
  있지 않은 `Property`의 열거자도 대상이 아닙니다. 이런 열거자는
  `enum-value-change`가 봅니다.
- `public-api`, `extension-api` 밖의 헤더에 있는 인덱스.

### property-reg-change (비교)

속성의 이름과 타입은 소스 파일의 등록 코드에 있고, 어떤 C++ 시그니처에도
나타나지 않습니다. 이 검사는 이전 커밋과 비교해 달라지거나 사라진 속성 등록을
보고합니다. 파일을 텍스트로 읽으므로 clang-query가 필요하지 않습니다.

동작 조건:

- 기준 커밋은 `inline-change`와 같고, git 체크아웃이 아니면 건너뜁니다.
- `public-api`, `extension-api` 디렉터리가 있는 디렉터리(dali-core의 `dali/`,
  dali-ui의 `dali-ui-foundation/` 등) 아래에서, 기준 커밋과 달라진 소스 파일만
  읽습니다. 소스 파일은 `.cpp` 파일과 헤더(`.h`, `.hpp`, `.inl`)입니다. git이
  아직 추적하지 않는 새 파일도 읽습니다. 테스트와 샘플 디렉터리는 읽지 않습니다.

속성 등록으로 보는 것. 주석과 전처리 줄(`#define` 포함)을 지운 뒤, 인자에 문자열
리터럴이 있는 다음 호출을 찾습니다.

- `DALI_PROPERTY(...)`
- 이름에 `PROPERTY`와 `REGISTRATION`이 들어간 매크로:
  `DALI_PROPERTY_REGISTRATION(...)`, `DALI_ANIMATABLE_PROPERTY_REGISTRATION(...)`,
  `DALI_UI_PROPERTY_REGISTRATION(...)` 등
- 타입 이름이 `PropertyRegistration`으로 끝나는 객체:
  `PropertyRegistration`, `AnimatablePropertyRegistration`,
  `ChildPropertyRegistration` 등

등록 하나는 호출 이름과 인자 목록입니다. 인자 안의 공백은 하나로 줄여 비교하고,
첫 문자열 리터럴 인자를 속성 이름으로 봅니다.

보고하는 경우:

- 같은 파일에 같은 이름의 등록이 있고 인자가 다른 경우. 달라진 인자가 메시지
  끝에 붙습니다. 줄 번호는 작업 트리의 줄입니다.

  ```
  the registration of property "size" differs from origin/devel/master (60882a99): VECTOR3 became VECTOR2
  ```

  매크로가 바뀌었거나 인자 개수가 달라졌으면 `the form of the registration
  changed`로 나옵니다.

- 기준 커밋에 있던 등록이 없어진 경우. 제거했거나 문자열 이름을 바꾼
  경우입니다. 이때 줄 번호는 기준 커밋에서의 줄입니다.

  ```
  the registration of property "color" of origin/devel/master (60882a99) is gone: removed, or registered under another name
  ```

보고하지 않는 경우:

- 줄 바꿈, 정렬, 주석만 바뀐 경우.
- 등록을 다른 줄이나 다른 소스 파일로 그대로 옮긴 경우.
- 새로 추가된 등록.
- 등록 객체의 변수 이름만 바뀐 경우(`PROPERTY_1` → `PROPERTY_7`).
- 등록 매크로의 정의(`#define`)가 바뀐 경우.
- setter와 getter 함수의 내용이 바뀐 경우. 받아들이는 형태, 컴포넌트의 순서와
  단위는 리뷰에서 확인합니다.
- 위 형태가 아닌 방법으로 등록한 속성.

public 인덱스의 등록인지 devel 인덱스의 등록인지는 구분하지 않습니다. 등록 줄이
바뀌면 모두 보고합니다.

보고되었을 때:

- 이미 릴리스된 속성이라면 등록된 타입과 문자열 이름을 되돌립니다. 다른 표현을
  지원하려면 setter가 그것도 받아들이게 합니다.
- 아직 릴리스되지 않은 속성이라면 바꿔도 됩니다. 이때도 실패하므로, 같은 커밋에
  baseline 줄을 넣어 인정합니다. "결과와 baseline"에 설명했습니다.

### enum-string-change (비교)

열거자의 이름을 문자열로 받는 속성은 소스 파일의 테이블에서 그 문자열을
찾습니다. 테이블의 문자열은 어떤 C++ 시그니처에도 나타나지 않으므로, 지우거나
이름을 바꿔도 앱은 컴파일되고 실행 중에 값이 무시됩니다. 이 검사는 이전 커밋과
비교해 사라지거나 다른 값을 가리키게 된 문자열을 보고합니다. 파일을 텍스트로
읽으므로 clang-query가 필요하지 않습니다.

동작 조건은 `property-reg-change`와 같습니다. 기준 커밋과 달라진 소스 파일만
읽고, 헤더에 있는 테이블도 읽습니다(dali-ui의 글꼴 굵기 테이블이 내부 헤더에
있습니다).

테이블로 보는 것. 주석과 전처리 줄을 지운 뒤 다음을 찾습니다.

- `DALI_ENUM_TO_STRING_TABLE_BEGIN(이름)`(또는 `..._BEGIN_WITH_TYPE(타입, 이름)`)
  부터 `DALI_ENUM_TO_STRING_TABLE_END`까지. 테이블 이름은 매크로의 마지막
  인자입니다.
- `StringEnum 이름[] = { ... }` 배열. 테이블 이름은 배열의 이름입니다.

테이블 안에서 문자열로 보는 것:

- `DALI_ENUM_TO_STRING(s)`: 문자열은 `s`, 값도 `s`입니다.
- `DALI_ENUM_TO_STRING_WITH_SCOPE(범위, 이름)`과
  `DALI_ENUM_CLASS_TO_STRING_WITH_SCOPE(범위, 이름)`처럼 이름 뒤에 다른 말이 붙은
  매크로: 문자열은 마지막 인자이고, 값은 인자를 `::`로 이은 것입니다.
  `enum-helper.h`가 정의하는 항목 매크로를 모두 읽고, 그 헤더에 매크로가
  추가되었는데 스크립트가 읽지 못하면 스크립트의 테스트가 실패합니다.
- `{"문자열", 값}` 쌍.
- `{상수, 값}` 쌍. 같은 파일에서 문자열을 받는 상수일 때 그 문자열로 읽습니다.
  상수를 읽는 방법은 `signal-name-change`에 적은 것과 같습니다. 그래서 테이블은
  그대로 두고 상수의 문자열만 바꿔도 보고됩니다.

보고하는 경우:

- 같은 이름의 테이블에 문자열이 없어진 경우. 지웠거나 이름을 바꾼 경우입니다.
  줄 번호는 기준 커밋의 줄입니다.

  ```
  the enum string "OVERLAY_2D" of table DRAW_MODE of origin/devel/master (60882a99) is gone: removed or renamed
  ```

- 문자열은 그대로인데 가리키는 값이 달라진 경우. 줄 번호는 작업 트리의 줄입니다.

  ```
  the enum string "NONE" of table HintsTable differs from origin/devel/master (60882a99): Shader::Hint::NONE became Shader::Hint::MODIFIES_GEOMETRY
  ```

  값은 적힌 텍스트로 비교하므로, 같은 열거자를 다르게 적기만 해도
  보고합니다(`DrawMode::NORMAL` → `Dali::DrawMode::NORMAL`).

- 테이블이 없어진 경우. 문자열마다가 아니라 테이블 하나로 보고합니다.

  ```
  the enum string table DRAW_MODE of origin/devel/master (60882a99) is gone: removed or renamed
  ```

보고하지 않는 경우:

- 새로 추가된 문자열과 새 테이블.
- 문자열의 순서만 바뀐 경우.
- 테이블을 다른 소스 파일로 옮긴 경우. `.cpp` 파일에서 헤더로 옮긴 경우도
  같습니다.
- 테이블의 이름만 바뀐 경우. 짝이 없는 이전 테이블과 문자열과 값이 모두 같은,
  짝이 없는 새 테이블이 있을 때입니다.
- 문자열이 다른 파일(헤더)의 상수에서 오는 `{상수, 값}` 항목. 읽지 못하므로
  비교하지 않습니다. 같은 파일에 있던 상수를 다른 파일로 옮긴 경우도 같습니다.
  항목이 같은 상수를 계속 쓰고 있으면 사라졌다고 보고하지 않습니다.
- 위 형태가 아닌 방법으로 만든 테이블, 문자열을 `if`로 직접 비교하는 코드.
- 테이블을 어느 속성이 쓰는지. public 속성의 테이블인지 devel 속성의 테이블인지
  구분하지 않습니다.

테이블의 짝. 이전 커밋의 테이블 하나는 작업 트리의 테이블 하나와 비교하고, 한
테이블이 두 테이블의 짝이 되지 않습니다.

1. 파일과 이름이 모두 같은 테이블끼리 짝짓습니다. 한 파일에 같은 이름의 테이블이
   둘 이상이면(네임스페이스가 다른 경우) 같은 문자열이 많은 것끼리 짝짓습니다.
2. 남은 테이블 가운데 이름이 같고 파일이 다른 것끼리 짝짓습니다. 옮긴
   테이블입니다.
3. 그래도 남은 이전 테이블은, 남은 새 테이블 가운데 문자열과 값이 모두 같은 것이
   있으면 이름이 바뀐 것으로 봅니다. 없으면 테이블이 사라졌다고 보고합니다.

그래서 다음과 같이 됩니다.

- 같은 이름의 테이블이 여러 파일에 있을 때(dali-ui의 `WRAP_MODE`, `LOAD_POLICY`
  등) 한 파일의 테이블을 지우면, 다른 파일의 테이블이 함께 달라졌어도 지운
  테이블이 보고됩니다. 다른 파일의 테이블은 자기 자신의 짝입니다.
- 내용이 같은 두 테이블을 하나로 합치면 테이블 하나가 사라졌다고 보고합니다.
  합친 것이 맞으면 baseline 줄로 인정합니다.

보고되었을 때:

- 이미 릴리스된 속성이 받는 문자열이라면 되돌립니다. 새 이름을 받게 하려면
  이전 문자열을 둔 채로 새 문자열을 추가합니다.
- 아직 릴리스되지 않았거나 public 속성이 쓰지 않는 테이블이라면 바꿔도 됩니다.
  이때도 실패하므로, 같은 커밋에 baseline 줄을 넣어 인정합니다.

### signal-name-change, action-name-change (비교)

앱은 시그널에 이름 문자열로 연결하고(`ConnectSignal`), 액션을 이름 문자열로
실행합니다(`DoAction`). 이름은 소스 파일의 등록 코드에만 있으므로, 지우거나
바꿔도 앱은 컴파일되고 실행 중에 연결이나 실행이 실패합니다. 두 검사는 이전
커밋에 등록되어 있다가 사라진 이름을 보고합니다. 규칙 문서의 열 가지 규칙에
속하지 않고, `function-change`와 같은 이유로 검사 실행 문서의 "이전 커밋과의
비교" 절에 속합니다. 파일을 텍스트로 읽으므로 clang-query가 필요하지 않습니다.

동작 조건은 `property-reg-change`와 같습니다. 기준 커밋과 달라진 소스 파일만
읽습니다.

등록으로 보는 것. 주석과 전처리 줄을 지운 뒤 다음을 찾습니다.

- `SignalConnectorType 변수(타입 등록, 이름, 함수)`와
  `TypeAction 변수(타입 등록, 이름, 함수)`. 이름은 두 번째 인자입니다.
- 이름에 `SIGNAL_REGISTRATION`이나 `ACTION_REGISTRATION`이 들어간 매크로:
  `DALI_SIGNAL_REGISTRATION(...)`, `DALI_ACTION_REGISTRATION_FULL(...)` 등. 이름은
  첫 문자열 리터럴 인자입니다.

객체로 등록할 때 이름 인자는 문자열 리터럴이거나, 같은 파일에서 문자열을 받는
상수여야 합니다. `SIGNAL_TOUCHED.data()`나 `std::string(SIGNAL_TOUCHED)`처럼
상수를 감싼 식도 읽습니다. 그래서 등록 줄은 그대로 두고 상수의 문자열만 바꿔도
보고됩니다. 상수는 문자열을 바로 받거나(`= "touched"`, `("touched")`,
`{"touched"}`), 문자열로 만든 타입을 거쳐 받는(`= Dali::String("touched")`,
`(std::string{"touched"})`) 형태를 읽습니다. 식 안에서 호출되는
이름(`Dali::String(SIGNAL_TOUCHED)`의 `String`)과 범위 이름(`Dali`)은 상수로 보지
않습니다. 같은 파일에 `Dali::String("hello")` 같은 호출이 있어도 그 문자열을
이름으로 읽지 않습니다.

한 파일이 같은 이름의 상수에 서로 다른 문자열을 주는 경우(네임스페이스 `A`와
`B`에 각각 `NAME`이 있는 경우)에는 어느 상수인지를 다음과 같이 정합니다.

- 등록이 상수 앞에 네임스페이스를 적었으면(`A::NAME`) 그 네임스페이스의
  상수입니다. `::NAME`은 네임스페이스 밖의 상수입니다.
- 적지 않았으면 등록이 들어 있는 네임스페이스나 블록 가운데 가장 안쪽 것의
  상수입니다. 이름 없는 네임스페이스 안의 상수는 그 바깥 네임스페이스의 상수로
  보고, 다시 연 네임스페이스는 같은 네임스페이스로 봅니다.
- 이렇게 해도 정해지지 않으면 이름을 읽지 않고, 그 등록은 비교하지 않습니다.
  `#if`와 `#else`에 같은 상수를 다른 문자열로 정의한 경우와, 클래스 안의 상수를
  `클래스::NAME`으로 쓰는데 다른 클래스에도 같은 이름의 상수가 있는 경우입니다.

같은 이름의 상수가 모두 같은 문자열이면 어느 것이든 그 문자열입니다.

보고하는 경우:

- 이전 커밋에 등록되어 있던 이름이 없어진 경우. 줄 번호는 기준 커밋의 줄입니다.

  ```
  the signal "touched" of origin/devel/master (60882a99) is gone: removed, or registered under another name
  the action "show" of origin/devel/master (60882a99) is gone: removed, or registered under another name
  ```

보고하지 않는 경우:

- 새로 추가된 시그널과 액션.
- 등록을 다른 줄이나 다른 소스 파일로 옮긴 경우.
- 같은 이름을 다른 방법으로 등록한 경우: 객체를 매크로로 바꾸거나, 리터럴을
  상수로 바꾸거나, 변수 이름이나 연결 함수를 바꾼 경우.
- 이름이 다른 파일(헤더)의 상수에서 오는 등록. 읽지 못하므로 비교하지 않습니다.
  같은 파일에 있던 상수를 다른 파일로 옮긴 경우도 같습니다. 등록이 같은 상수를
  계속 쓰고 있으면 사라졌다고 보고하지 않고, 옮기면서 문자열을 바꿔도 알 수
  없습니다. 등록이 다른 상수를 쓰게 바뀌었으면 이전 이름이 사라졌다고 보고합니다.
- 어느 타입의 시그널인지. 달라진 파일들에서 같은 이름이 같은 횟수로 등록되어
  있으면 같다고 봅니다.
- 연결 함수(`DoConnectSignal`)와 액션 함수의 내용.

보고되었을 때:

- 이미 릴리스된 시그널이나 액션이라면 이름을 되돌립니다. 새 이름을 쓰려면 이전
  이름의 등록을 둔 채로 새 이름을 추가합니다.
- 아직 릴리스되지 않았다면 바꿔도 됩니다. 이때도 실패하므로, 같은 커밋에
  baseline 줄을 넣어 인정합니다.

## 결과와 baseline

규칙 위반은 한 줄에 하나씩 `파일:줄: [검사 이름] 메시지` 형태로 출력합니다.
결과 줄의 `finding(s)`가 그 개수입니다. 종료 코드는 보고할 것이 없으면 0,
위반이나 남은 baseline 줄이 있으면 1, 검사를 실행하지 못하면 2입니다.

"(비교)"로 표시한 열 검사가 보고한 것도 같은 형태로 출력하고 종료 코드를 1로
만듭니다. 결과 줄의 `finding(s)` 개수에는 들어가지 않고, 요약 줄 다음에 `N of
them fail the check` 줄이 나옵니다.

`--fail-on 검사[,검사...]`는 실패로 처리할 비교 검사를 지정합니다. 주지 않으면
열 검사 전부(`all`)입니다. 빌드에서는 CMake 변수
`ABI_TYPE_DESIGN_CHECK_FAIL_ON`에 같은 목록을 줍니다.

- 이름을 주지 않은 비교 검사는 경고가 됩니다. 줄에 `warning:`이 붙고(`파일:줄:
  warning: [검사 이름] 메시지`) 종료 코드를 바꾸지 않습니다. `none`은 열 검사
  전부를 경고로 만듭니다.
- 이름을 준 검사가 실행 대상이 아니면(`--check`, `--skip-check`) 아무 영향이
  없습니다.
- 검사 이름을 주면 비교하지 못했거나 일부만 비교한 경우가 종료 코드 2입니다. git
  체크아웃이 아닌 경우, 기준 커밋을 읽지 못한 경우, 기준 커밋의 헤더가
  컴파일되지 않는 경우가 해당합니다. `--fail-on`이 없거나 `none`이면 이 경우들은
  한 줄 안내(또는 무출력)이고 종료 코드를 바꾸지 않습니다. 기준 커밋의 헤더가
  컴파일되지 않는 경우에는 읽는 데까지 비교한 결과가 종료 코드를 정합니다.
- `--stamp 파일`은 보고할 것이 없고(종료 코드 0) 비교도 빠짐없이 했을 때만 그
  파일을 씁니다. 비교하지 못했거나 일부만 비교했으면 쓰지 않습니다. git
  체크아웃이 아니어서 비교할 것이 없는 경우에는 씁니다. 빌드가 이 옵션으로
  스탬프 파일을 만들므로, 비교하지 못한 검사는 빌드마다 다시 실행되어 안내 줄이
  계속 보입니다. 스탬프 파일의 첫 줄에는 그 실행의 컴파일 플래그(`--extra-arg`로
  준 것과 `pkg-config`가 준 것)가 적히고, 그 아래에 컴파일러가 읽은 헤더가 한 줄에
  하나씩, 수정 시각과 크기와 함께 적힙니다. public 헤더가 포함하는 이 저장소의
  헤더와 설치된 패키지의 헤더, 시스템 헤더가 모두 들어갑니다. 실행 도중에
  바뀐 헤더는 바뀐 것으로 치도록 시각을 0으로 적습니다. 헤더를 읽지 않는 실행
  (소스 파일 비교만 하는 실행)의 스탬프 파일은 비어 있습니다.
- `--base-file 파일`은 비교 기준 커밋의 해시를 그 파일에 쓰고, 검사는 하지
  않습니다. 파일에 이미 같은 커밋이 적혀 있으면 파일을 건드리지 않습니다. git
  체크아웃이 아니면 `no git checkout`을, 기준 커밋을 정하지 못하면
  `no commit: 이유`를 씁니다. 빌드가 매번 이 옵션으로 스크립트를 부르고 그
  파일을 검사의 의존 파일로 삼으므로, 기준 커밋이 달라진 빌드에서 검사가 다시
  실행됩니다. 지정한 브랜치의 이름은 같고 커밋만 이동한 경우도 그렇습니다.
  `--stamp 파일`을 함께 주면, 그 스탬프 파일에 적힌 헤더 중 수정 시각이나 크기가
  달라졌거나 없어진 것이 있을 때도 파일을 다시 씁니다. 그래서 public 헤더가
  포함하는 헤더만 바뀐 빌드에서도 검사가 다시 실행됩니다. 지금의 컴파일 플래그가
  스탬프 파일에 적힌 것과 다를 때도 다시 씁니다. 그래서 하위 패키지의 pkg-config
  파일이 다른 include 디렉터리를 가리키게 된 빌드에서도 검사가 다시 실행됩니다.
  빌드는 이 호출에 검사와 같은 `--pkg-config-module`을 줍니다.
- `pkg-config`가 출력한 플래그는 셸의 규칙으로 나눕니다. 경로에 공백이 있으면
  `pkg-config`가 그 앞에 백슬래시를 붙여 출력하는데, 그 공백에서 플래그를 나누지
  않습니다.
- 나머지 여덟 검사의 이름은 받지 않습니다. 그 검사들은 항상 실패입니다.

각 저장소의 `scripts/abi-safe-type-design-baseline.txt`에 있는 위반은 보고하지
않습니다. 한 줄의 형식은 `검사 경로 심볼  # 이유`입니다.

- 줄 번호는 키에 들어가지 않습니다. 선언이 파일 안에서 움직여도 baseline 줄은
  그대로 맞습니다.
- 심볼은 검사마다 다릅니다.

  | 검사 | 심볼 | 예 |
  | --- | --- | --- |
  | `owner-copy`, `special-members` | 클래스 이름. 헤더의 핸들 소멸자는 `클래스::~클래스` | `TimePeriod` |
  | `move-noexcept` | `클래스::함수 이름` | `Example::operator=` |
  | `enum-sentinel`, `all-flag` | `enum::열거자` | `AccessMode::ACCESS_MODE_COUNT` |
  | `extension-slot` | 클래스 이름, `클래스::함수`, `클래스::banner`, `클래스::Extension` | `RefObject`, `PropertyInput::banner` |
  | `std-type` | 선언의 이름 | `SetText` |
  | `std-include` | `<헤더>` | `<sstream>` |
  | 비교 검사 열 | 선언의 이름. 클래스 멤버는 `클래스::이름`, 클래스 밖의 선언은 `네임스페이스::이름`(가장 바깥 네임스페이스는 적지 않음), 열거자는 그 뒤에 `enum::열거자`, `property-reg-change`는 속성 이름, `enum-string-change`는 `테이블::문자열`(테이블이 사라졌으면 테이블 이름), `signal-name-change`와 `action-name-change`는 등록된 이름. 함수는 이름 뒤에 보고 줄의 `[시그니처]`를 붙이고, 공백은 모두 `_`로 적음 | `Layer::Raise_[void_()]`, `Vector2`, `Animation::EndAction::DISCARD`, `DepthFunction::Type::ALWAYS`, `size` |

- 위반이 없어진 baseline 줄은 남은 줄(stale)로 보고하며, 같은 변경에서 지워야
  합니다.
- 이유가 없는 줄과 이유가 아직 `TODO`로 시작하는 줄은 아무것도 인정하지
  않습니다. 위반은 그대로 보고되고, 그 줄에 대해 다음 줄이 함께 나옵니다. 비교
  검사의 줄도 같습니다.

  ```
  abi-safe-type-design-baseline.txt: baseline entry without a reason accepts nothing, give the reason: special-members dali/public-api/a.h Second
  ```

- 스크립트가 모르는 검사 이름이 있는 줄은 오류(종료 코드 2)입니다. 오타이거나,
  설치된 dali-core의 스크립트가 baseline보다 오래된 경우입니다.
- `--update-baseline`은 지금 있는 위반 전부로 파일을 다시 씁니다. 이미 있던 줄은
  이유까지 그대로 두고, 새 줄에는 `# TODO: give the reason`을 붙이며, 남은 줄은
  뺍니다. 새 줄은 `TODO`를 실제 이유로 바꾸기 전까지 아무것도 인정하지 않으므로,
  이 명령만으로는 검사가 통과하지 않습니다. 예외를 추가하는 절차는
  [abi-safe-type-design-build-workflow.ko.md](abi-safe-type-design-build-workflow.ko.md)의
  "baseline"에 있습니다.
- baseline 줄은 기록된 결정이거나 규칙보다 먼저 릴리스된 타입입니다. 새 타입을
  통과시키려고 줄을 추가하면 안 됩니다.

비교 검사의 줄은 헤더의 상태가 아니라 변경 하나를 인정하므로 다르게 동작합니다.

- 그 변경을 넣는 커밋에 같이 넣습니다. 기준 커밋의 baseline 파일에 없는 줄만
  유효합니다. 이유까지 포함한 줄 전체로 비교합니다.
- 변경이 기준 커밋에 들어가면 줄도 함께 들어가 있으므로, 그때부터 그 줄은
  아무것도 인정하지 않습니다. 같은 선언을 또 바꾸면 다시 실패하고, 이유가 다른
  새 줄을 추가해야 인정됩니다.
- 기준 커밋에 이미 있는 줄은 stale이 아닙니다. 그대로 두어도 되고 언제든 지워도
  됩니다. `--update-baseline`은 이런 줄을 뺍니다.
- 기준 커밋에 없는 줄인데 인정하는 변경이 없으면 stale이고 실패입니다.
- 줄 하나는 그 파일의 선언 하나에 대해 그 검사가 보고한 것을 인정합니다. 함수를
  가리키는 줄(`inline-change`의 함수 본문, `default-arg-change`,
  `function-change`)은 이름과 시그니처로 함수 하나를 가리키므로, 오버로드가
  여럿 바뀌면 줄도 그만큼 필요합니다. 한 함수의 기본 인자가 여럿 바뀐 경우는 그
  함수의 줄 하나로 인정됩니다. `is gone` 줄의 경로는 이전 커밋의 경로입니다.
- 심볼은 보고 줄의 `이름 [시그니처]`에서 공백을 모두 `_`로 바꾼 것입니다. 보고
  줄이 `the function Layer::Raise [void (int)] of ...`이면 심볼은
  `Layer::Raise_[void_(int)]`입니다. 템플릿은 길어지므로 `--update-baseline`이
  만든 줄을 쓰는 편이 안전합니다.
- 이름은 한 헤더 안의 선언을 서로 구별하도록 적습니다. 그래야 보고 줄이 바뀐
  선언의 줄을 가리키고, baseline 줄 하나가 선언 하나만 인정합니다.
  - 클래스 밖의 선언은 감싸는 네임스페이스를 붙이되 가장 바깥 네임스페이스는
    적지 않습니다. `Dali::DepthFunction::Type`과 `Dali::StencilFunction::Type`의
    `ALWAYS`는 `DepthFunction::Type::ALWAYS`와 `StencilFunction::Type::ALWAYS`이고,
    `Dali::ParentOrigin::TOP_LEFT`는 `ParentOrigin::TOP_LEFT`입니다. `Dali` 바로
    아래의 선언은 이름만 적습니다(`IsPowerOfTwo`).
  - 클래스 멤버는 `클래스::이름`이고 네임스페이스는 붙이지 않습니다. 클래스
    템플릿의 특수화는 인자까지 적습니다. `Log<1, base>::value`가 그렇고, 심볼은
    `Log<1,_base>::value`입니다.
  - 함수 템플릿의 명시적 특수화도 인자까지 적습니다(`PropertyTypes::Get<bool>`).
  - 템플릿 매개변수 목록만 다른 오버로드(`std::enable_if`로 나눈 함수 템플릿)는
    이름과 시그니처가 같아 구별하지 못합니다. 하나가 바뀌면 첫 선언의 줄로
    보고되고, baseline 줄 하나가 그 전부를 인정합니다. 세 저장소에서 이런 경우는
    dali-core의 `Property::Value::Get<T>()` 하나입니다.
- 함수의 이름만 적은 줄은 아무것도 인정하지 않고, 적어야 할 심볼과 함께 다음
  줄이 나옵니다.

  ```
  abi-safe-type-design-baseline.txt: baseline entry that names a function without its signature accepts nothing: function-change dali/public-api/actors/layer.h Layer::Raise: write Layer::Raise_[void_()] or Layer::Raise_[void_(int)]
  ```

- 시그니처는 검사를 실행한 컴퓨터의 타입으로 적힙니다. `size_t`는 64비트
  PC에서 `unsigned long`입니다. 비교는 git 체크아웃이 있는 개발 PC에서만
  일어나므로 평소에는 드러나지 않습니다.
- 인정된 개수는 `N difference(s) from 기준 커밋 accepted by the baseline` 줄로
  나옵니다.
- 비교하지 않는 실행에서는 이 줄들이 아무 영향도 주지 않습니다. GBS 빌드가
  그렇습니다.
- `--update-baseline`은 실패하는 비교 검사가 보고한 것마다 `# TODO: give the
  reason` 줄을 추가합니다. 경고로 낮춘 검사가 보고한 것에는 추가하지 않습니다.
  이 줄도 `TODO`를 이유로 바꾸기 전까지는 변경을 인정하지 않습니다.
- `--no-baseline`을 주면 이 줄들도 읽지 않습니다.

## 검사를 바꿀 때

검사를 추가하거나 조건을 바꾸면 다음을 함께 바꿉니다.

- `scripts/tests/test_check_abi_safe_type_design.py`의 테스트. 조건마다
  보고되는 예와 보고되지 않는 예가 있어야 합니다. matcher가 아무것도 찾지 못해
  조용히 통과하는 경우를 테스트가 막습니다.
- 이 문서의 해당 절.
- 규칙 문서의 해당 규칙에 있는 "검증" 절(영문과 한글 모두).
- 비교 검사라면 검사 실행 문서의 "이전 커밋과의 비교" 절(영문과 한글 모두).
