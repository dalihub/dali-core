# ABI 안전 타입 설계 규칙

> 이 문서는 [abi-safe-type-design.md](../rules/abi-safe-type-design.md)의 한글 번역본입니다.

이 규칙들은 public 타입을 처음 작성할 때 올바르게 결정해야 하는 사항을
다룹니다.

릴리스된 타입의 레이아웃, 가상 함수, 시그니처는 바꿀 수 없습니다. 앱이 그것을
기준으로 빌드되기 때문입니다. 이것은 도구로 검사할 수 있습니다. ABI
비교는 라이브러리의 두 빌드를 놓고 달라진 점을 보고하기 때문입니다. 여기서
다루는 실수는 성격이 다릅니다. 타입의 설계 자체에 들어 있어서 첫 빌드부터
이미 포함되어 있고, 비교할 차이가 없으므로 도구가 보고할 것이 없습니다. API
프리즈 이후에는 public 타입을 확장할 수는 있어도 고칠 수는 없습니다. 새
클래스, 새 소유 멤버, 새 enum 값을 머지하기 전에 이 규칙들을 확인합니다.

이 규칙들은 dali-core, dali-adaptor, dali-ui의 public-api와 extension-api 헤더에
적용됩니다. 이 문서에서 public 타입, public enum, public 헤더라고 할 때의
public은 이 둘을 모두 가리킵니다.

`scripts/check-abi-safe-type-design.py`는 이 규칙들 중 헤더만 보고 판정할 수
있는 부분을 검사합니다. 각 저장소의 빌드가 이 스크립트를 실행하며, 직접 실행할
수도 있습니다. 두 방법 모두
[running-abi-safe-type-design-check.ko.md](running-abi-safe-type-design-check.ko.md)에
있습니다. 각 규칙의 검증 절은 해당 검사의 이름과, 사람이 직접 검토해야 하는
나머지를 적습니다.

## 규칙: 리소스를 소유한 클래스는 복사 연산을 선언한다

- 상태: required
- 범위: public-api, extension-api, integration-api, internal
- 적용 대상: 소멸자에서 멤버를 해제하는 클래스. 예: raw `mImpl` 포인터

### 의도

C++는 복사 생성자와 복사 대입 연산자를 선언하지 않은 모든 클래스에 이를
자동으로 생성합니다. 소멸자를 직접 작성한 클래스도 마찬가지입니다. 생성된
복사는 포인터가 가리키는 객체가 아니라 포인터 값만 복제합니다. 그러면 두
객체가 같은 대상을 해제하게 되어, 이중 해제가 나거나 아직 살아 있는 쪽에서
해제된 메모리를 사용하게 됩니다.

클래스를 작성하는 시점에는 아무것도 이를 알려 주지 않습니다. 헤더는
`-Wall -Wextra`에서 경고 없이 컴파일되고, 포인터가 아직 null인 객체는
복사해도 문제가 없어서 테스트도 통과합니다. 복사 동작은 바이너리
인터페이스의 일부가 아니므로 ABI 비교에도 보이지 않습니다.

### 필수

- 해제하는 소멸자를 추가하는 변경에서 복사 생성자와 복사 대입 연산자도 함께
  선언해야 합니다. 복사되어야 할 이유가 문서화되어 있지 않다면 둘 다 삭제해야
  합니다.

  ```cpp
  class DALI_CORE_API FrameCallbackInterface
  {
  protected:
    FrameCallbackInterface();
    virtual ~FrameCallbackInterface(); // deletes mImpl

  private:
    FrameCallbackInterface(const FrameCallbackInterface&)            = delete;
    FrameCallbackInterface& operator=(const FrameCallbackInterface&) = delete;

  private:
    Impl* mImpl;
  };
  ```

- 복사가 가능해야 하는 클래스라면 `Dali::Property::Value`처럼 두 연산을 모두
  깊은 복사로 작성하고, 복사 대입이 자기 대입에서도 올바르게 동작하게 해야
  합니다.
- 같은 변경에서 이동 가능 여부도 결정해야 합니다. 복사 연산을 삭제하면 암시적
  이동 연산도 사라지므로, 이동 연산을 선언하기 전까지 그 클래스는 복사도
  이동도 할 수 없습니다.
- 소유 멤버의 타입이 바뀔 때, 예를 들어 스마트 포인터에서 raw 포인터로 바뀔
  때는 다섯 개의 특수 멤버 함수를 모두 다시 확인해야 합니다. 복사와 이동 동작은
  이전 멤버 타입이 제공하고 있었습니다.
- 가장 제한적인 형태로 시작해야 합니다. 복사나 이동 지원은 릴리스된 클래스에
  나중에 추가해도 앱이 깨지지 않습니다. 제거하면 그것을 쓰던 모든 앱이
  깨집니다.

### 금지

- 복사 연산을 선언하지 않은 클래스에서 소멸자가 멤버를 delete, free,
  unreference하는 것.
- 소유하는 raw 포인터가 있는 클래스의 `= default` 복사 연산.
- 지금 복사하는 코드가 없다는 이유로 복사 연산을 선언하지 않고 두는 것.
  생성된 연산은 public이라서, 앱이나 크기가 늘어나는 컨테이너가 사용할 수
  있습니다.

### 예외

- `Dali::BaseObject`나 `Dali::ConnectionTracker`처럼 복사 연산을 이미 삭제한
  기반 클래스에서 파생된 클래스는 복사할 수 없으므로 별도 선언이 필요
  없습니다. `Dali::RefObject`는 그런 기반 클래스가 아닙니다. 복사 연산이
  삭제된 것이 아니라 protected이므로, 파생 클래스가 자기 복사 연산을 삭제로
  선언해야 합니다.
- 핸들이나 `IntrusivePtr`처럼 자기 수명을 스스로 관리하는 멤버는 raw 소유
  리소스가 아닙니다. 그런 멤버만 가진 클래스는 소멸자도 복사 선언도 필요
  없습니다.
- 이미 릴리스된 클래스에서는 수정도 ABI를 유지해야 합니다. 복사 연산의 삭제는
  "특수 멤버 함수는 클래스 종류에 맞춰 작성한다" 규칙의 예외에 적힌 조건을
  만족할 때에만 가능하며, 그렇지 않으면
  깊은 복사로 작성합니다.

### 검증

`owner-copy` 검사를 실행합니다. 소멸자와 raw 포인터 멤버가 있는데 복사 연산을
컴파일러에 맡기거나 `= default`로 둔 클래스를 보고합니다.

```sh
scripts/check-abi-safe-type-design.py --check owner-copy
```

스크립트는 `public-api`와 `extension-api` 헤더를 읽습니다. 소멸자가 무엇을
해제하는지는 볼 수 없으므로, 포인터 멤버가 아닌 것을 해제하는 클래스는 여기서
보고되지 않습니다. 그런 클래스는 "특수 멤버 함수는 클래스 종류에 맞춰
작성한다" 규칙의 `special-members` 검사가 복사 연산 없이 소멸자를 선언한
클래스로 보고합니다. `integration-api`와 internal
클래스는 직접 검토합니다.

컴파일러는 도움이 되지 않습니다. `-Wall -Wextra`는 조용하고,
`-Wdeprecated-copy-dtor`는 실제로 복사하는 코드가 있는 곳에서만 경고합니다.

복사 연산을 삭제하기 전에 기존 코드가 그 클래스를 복사하거나 이동하는지
알아보려면, 삭제로 선언한 뒤 그 클래스를 사용하는 코드를 컴파일합니다. 모든
사용처가 정확한 줄에서 컴파일 에러로 나옵니다.

## 규칙: 특수 멤버 함수는 클래스 종류에 맞춰 작성한다

- 상태: required
- 범위: public-api, extension-api, integration-api
- 적용 대상: 새 클래스와 구조체의 생성자, 소멸자, 복사 및 이동 연산

### 의도

클래스가 무엇을 허용하는지, 즉 생성, 복사, 이동, 소멸은 헤더에 적혀 있지
않아도 public 계약의 일부입니다. 선언하지 않은 특수 멤버 함수는 컴파일러가
모두 제공하기 때문입니다. 프리즈 이후에 이 계약은 넓어질 수만 있습니다.
또한 값으로 전달되는 타입의 소멸자와 복사 연산이 trivial한지 여부는 그
타입이 함수에 레지스터로 전달되는지 주소로 전달되는지를 결정하므로, 이
속성도 ABI이며 역시 바꿀 수 없습니다.

따라서 특수 멤버 함수의 구성은 클래스가 어떤 종류인지에 따라 한 번 정하고,
읽는 사람이 누락이 아니라 결정으로 볼 수 있도록 명시적으로 적습니다.

### 필수

클래스가 어떤 종류인지 정하고 해당 행을 따라야 합니다.

| 클래스 종류 | 생성자 | 소멸자 | 복사 | 이동 | 예 |
| --- | --- | --- | --- | --- | --- |
| 값 타입: 값으로 전달되는 단순 데이터 | 가능하면 `constexpr` | 선언하지 않음 | `= default` | `= default`, `noexcept` | `Dali::Insets`, `Dali::Vector2` |
| 핸들: `Dali::BaseHandle`에서 파생 | 기본 생성자는 빈 핸들을 만들고, 객체는 `New()`가 생성 | 선언하고 `.cpp` 파일에서 정의 | 선언, 기본 동작 | `noexcept`로 선언, 기본 동작 | `Dali::Actor` |
| 구현 클래스: `Dali::RefObject`에서 파생 | protected | protected | 삭제 | 지원 안 함 | `Dali::CustomActorImpl` |
| 소유 클래스: 직접 해제하는 raw 포인터 보유 | 필요에 따라 | `.cpp` 파일에서 정의 | 삭제 또는 깊은 복사 | 지원 안 함 또는 `noexcept` 소유권 이전 | `Dali::Signal<>`, `Dali::Property::Value` |
| 앱이 상속하는 인터페이스 또는 기반 클래스 | protected | `virtual` | 삭제 | 지원 안 함 | `Dali::FrameCallbackInterface` |

생성자:

- 인자 하나로 호출할 수 있는 생성자는 `explicit`으로 표시해야 합니다. 단,
  `Dali::Property::Value`처럼 암시적 변환이 그 타입의 목적인 경우는
  예외입니다. 나중에 `explicit`을 추가하거나 제거하면 컴파일되는 앱 코드가
  달라집니다.
- 앱이 호출하면 안 되는 생성자는 `DALI_INTERNAL`로 표시해야 합니다.
- 인터페이스나 추상 기반 클래스의 생성자는 protected로 두어야 합니다.

소멸자:

- 값으로 전달되는 값 타입은 소멸자를 선언하지 않아야 합니다. 나중에 추가하면
  심볼 이름은 그대로인 채로 모든 함수가 그 타입을 전달하고 반환하는 방식이
  바뀌므로, 기존 앱과 새 라이브러리가 조용히 어긋납니다.
- 가상 함수가 있는 기반 클래스는 가상 소멸자를 가져야 합니다.
  `Dali::FrameCallbackInterface`처럼 기반 클래스를 통해 객체를 delete하면 안
  되는 경우에는 protected로 두어야 합니다. 이는 첫 릴리스에서 결정해야 합니다. 나중에
  `virtual`을 추가하면 가상 함수 테이블이 바뀝니다.
- export되는 클래스의 소멸자가 구현 객체를 해제한다면 `.cpp` 파일에서
  정의해야 합니다. 그곳에서는 구현 타입이 완전한 타입이고, 앱을 다시 빌드하지
  않고도 정리 코드를 바꿀 수 있습니다.

복사:

- 복사 생성자와 복사 대입 연산자는 함께 선언해야 합니다. 둘 다 default, 둘 다
  delete, 또는 둘 다 직접 작성한 형태여야 합니다.
- 가상 함수가 있는 클래스에서는 둘 다 삭제해야 합니다. 기반 클래스 참조를 통해
  복사하면 기반 부분만 복사됩니다.
- 직접 작성한 복사 대입은 `*this`를 반환하고, 자기 대입에서도 동작하며,
  객체가 이전에 가지고 있던 것을 해제해야 합니다.

이동:

- 두 이동 연산 모두 `noexcept`로 선언해야 합니다. 컨테이너는 이동이 예외를 던지지
  않을 때만 원소를 이동하고, 그렇지 않으면 복사합니다.
- 이동된 뒤의 객체를 유효한 상태로 두어야 합니다. 즉 소멸시킬 수 있고 대입할 수
  있어야 합니다. 소유 클래스는 포인터를 null로 만들고, 다른 함수들은 null
  포인터를 허용해야 합니다.
- 복사 연산이 삭제된 클래스는 이동 연산을 선언하지 않으면 이동할 수
  없습니다. 이동을 지원한다면 둘 다 선언해야 합니다. `Dali::ConnectionTrackerInterface`처럼
  이동 연산까지 명시적으로 삭제하는 것은 선택 사항이며 효과는 같습니다.

문서화:

- 이미 릴리스된 클래스에 삭제된 연산을 추가할 때는
  `Dali::NativeImageInterface`처럼 릴리스 태그와 함께 문서화해야 합니다. 계약이
  언제 바뀌었는지를 기록합니다.

### 금지

- 소멸자를 선언한 클래스에서 다섯 함수 중 어느 하나라도 컴파일러에 맡기는
  것.
- 값으로 전달되는 기존 값 타입에 소멸자나 직접 작성한 복사·이동 연산을
  추가하는 것.
- `noexcept`가 없는 이동 연산.
- `explicit`을 빠뜨려서 암시적이 된 변환 생성자.
- 필요한 곳이 없는데 편의상 클래스를 복사 또는 이동 가능하게 만드는 것. 그
  연산은 나중에 철회할 수 없습니다.

### 예외

- 이미 릴리스된 클래스는 기존 특수 멤버 함수를 유지합니다. 표에 맞추기 위한
  목적만으로 추가하거나 제거하지 않습니다. 앱이 올바르게 사용할 수 있는
  연산을 제거하는 것은 API 제거입니다. 결함 수정도 ABI를 유지해야 합니다.
  "리소스를 소유한 클래스는 복사 연산을 선언한다" 규칙처럼 메모리를
  망가뜨릴 수밖에 없는 연산은 삭제해도 ABI가 바뀌지 않을 때에만 삭제할 수
  있습니다. 즉 클래스에 이미 trivial하지 않은 소멸자가 있어서 전달 방식이
  달라지지 않고, 그 연산이 export된 심볼이 아니어야 합니다. 그렇지 않으면
  선언은 그대로 두고 동작을 바로잡습니다. 예를 들어 깊은 복사로 구현합니다.
- 앱 코드에서 인스턴스화되는 클래스 템플릿도 같은 표를 따릅니다. 다만 인라인
  특수 멤버 함수가 앱에 컴파일되므로 그 동작 역시 릴리스 후에는 바꿀 수
  없습니다.

### 검증

`special-members`와 `move-noexcept` 검사를 실행합니다.

```sh
scripts/check-abi-safe-type-design.py --check special-members --check move-noexcept
```

기반 클래스로 행이 정해지는 경우, 즉 핸들, 구현 클래스, 가상 함수가 있는
클래스는 해당 행과 비교합니다. 그 밖의 클래스는 복사나 이동 연산 없이 선언한
소멸자, 짝 없이 하나만 선언한 복사 또는 이동 연산, `noexcept`가 없는 이동
연산을 보고합니다. 클래스가 값 타입인지는 스크립트가 판정하지 않습니다. 새
클래스 또는 구조체마다 표에서 해당하는 행을 찾고, 선언된 특수 멤버 함수를 그
행과 비교합니다.

이 규칙 이전에 릴리스된 클래스는 baseline에 올라 있으며 특수 멤버 함수를
그대로 유지합니다.

값 타입은 변경 전후로 trivially copyable이고 trivially destructible인지
확인합니다.

```cpp
static_assert(std::is_trivially_copyable<Dali::Insets>::value);
static_assert(std::is_trivially_destructible<Dali::Insets>::value);
```

## 규칙: public enum에 개수 또는 마지막 값 표식을 두지 않는다

- 상태: required
- 범위: public-api, extension-api
- 적용 대상: `MAX_COUNT`, `COUNT`, `LAST`, `LAST_VALID_*` 같은 enum 값과, 이들로부터 정의한 public 상수

### 의도

enum 값은 그 이름을 쓰는 모든 앱에 컴파일되어 들어갑니다. "마지막 값의
다음"을 뜻하는 표식은 enum 값이 추가될 때마다 새 값을 갖게 됩니다. 값 추가는
프리즈된 enum에 허용되어야 하는 유일한 변경인데, 표식이 있으면 그 변경이
public 상수를 바꿉니다.

이전에 빌드된 앱은 예전 숫자를 그대로 가지고 있고, 그 숫자는 이제 새로
추가된 값을 가리킵니다. 반복문은 하나 덜 돌고, 범위 검사는 새 값을 거부하며,
배열은 원소 하나만큼 작습니다. ABI 비교는 누군가 값을 추가하는 시점에야 값이
바뀌었다고 보고하는데, 그때는 앱을 깨뜨리거나 enum을 영영 확장하지 않는 것
사이에서 골라야 합니다.

### 필수

- public enum에는 실제 값만 나열해야 합니다.
- 개수는 내부 헤더에 두고 마지막 실제 값으로부터 정의해야 합니다.

  ```cpp
  // dali-ui: dali-ui-foundation/internal/views/view/view-data-impl.h
  inline constexpr uint32_t ACCESSIBILITY_STATE_COUNT = static_cast<uint32_t>(Accessibility::State::EXPANDED) + 1u;
  ```

- enum 값을 추가할 때는 같은 변경에서 내부 상수도 갱신해야 합니다. 그렇지 않으면
  라이브러리의 검증이 새 값을 거부합니다.
- enum 인자의 검증은 라이브러리 내부의 `.cpp` 파일에서 해야 합니다. 그래야 범위가
  앱에 컴파일되지 않습니다.

### 금지

- public enum의 `MAX_COUNT`, `COUNT`, `LAST`, `FIRST_VALID_*`, `LAST_VALID_*`
  값.
- 마지막 enum 값으로부터 정의한 public `constexpr` 또는 `static const` 값.
  위치만 다를 뿐 같은 문제입니다.
- 그런 개수로 크기를 정한 public 배열, 비트 필드, 템플릿 인자.
- 기록된 결정 없이, 값 집합이 닫혀 보인다는 이유로 표식을 유지하는 것.

### 예외

- enum 값의 개수에 좌우되지 않는 고정값 표식. 속성 인덱스 범위의 경계나
  `RESERVED = 99` 같은 예약 값이 해당합니다.
- dali-ui의 `Accessibility::Role::MAX_COUNT`는 앱이 사용할 수 있어서 남겨 두었습니다.
  deprecated 처리되었고 `ROLE_START_INDEX + 1000`으로 고정되어 있어서, 새
  role은 이 값을 옮기지 않고 그 앞에 추가됩니다. 라이브러리는 내부의
  `ACCESSIBILITY_ROLE_END`를 사용합니다. 프리즈 전에 제거할 수 없는 표식에는
  같은 형태를 씁니다. 여유를 둔 고정값으로 묶어 두고 실제 끝은 내부에
  둡니다.
- `Property::AccessMode::ACCESS_MODE_COUNT`는 access mode가
  추가될 일이 없으므로 결정에 따라 유지하고,
  `AlphaFunction::BuiltinFunction::COUNT`는 deprecated입니다.
- 그 밖의 표식은 해당 enum에 대한 명시적인 결정이 필요합니다.

### 검증

`enum-sentinel` 검사를 실행합니다.

```sh
scripts/check-abi-safe-type-design.py --check enum-sentinel
```

`FIRST_VALID_*`, `LAST_VALID_*` 열거자와, 이름이 `COUNT`, `LAST`, `MAX`,
`*_COUNT`, `*_LAST`, `*_MAX`, `NUM_OF_*`인 마지막 열거자 중 값이 바로 앞
열거자를 따라가는 것을 보고합니다. 고정 값에 묶어 둔 표식은 보고하지 않습니다.
`LOOP_COUNT` 같은 속성 이름도 마지막 열거자이면 보고되므로 baseline에
기록합니다.

다른 이름의 표식과, 마지막 열거자로 정의한 public 상수는 스크립트가 찾지
못합니다. 새 public enum과 그 옆의 상수는 이 점을 직접 검토합니다.

## 규칙: `ALL` 플래그는 닫힌 플래그 집합에만 정의한다

- 상태: required
- 범위: public-api, extension-api
- 적용 대상: 비트 플래그 enum의 `ALL` 형태 조합 값

### 의도

`ALL`을 쓰는 앱은 "모든 플래그"를 뜻합니다. 그 앱에 컴파일되는 값은 "빌드
당시에 존재하던 모든 플래그"입니다. 이 둘은 플래그가 추가되지 않는 동안에만
일치하며, 늘어나는 집합에서는 `ALL`을 어떤 방식으로 정의해도 맞지 않습니다.

- `~0`처럼 모든 비트를 켜면 아직 의미가 없는 비트까지 켜집니다. 이후
  릴리스가 그중 하나에 의미를 부여하면, 기존의 모든 앱은 다시 빌드하지 않고
  작성자가 선택하지도 않았는데 라이브러리 업데이트만으로 새 동작을 얻게
  됩니다. `ALL`의 값은 변하지 않으므로 ABI 비교는 아무것도 보고하지
  않습니다.
- 이름 있는 플래그들의 OR로 정의하고 플래그가 추가될 때 넓히면 릴리스된 enum
  값이 바뀌는데, 프리즈는 이를 금지합니다. 게다가 이전에 빌드된 앱은 예전
  값을 그대로 가지므로 `ALL`이 바이너리마다 다른 뜻이 됩니다.

따라서 `ALL`은 영구히 "정의 시점의 모든 플래그"를 뜻합니다. 집합이 늘어날 수
없을 때에만 이 이름이 정직합니다.

### 필수

- 닫힌 집합에서는 `ALL`을 이름 있는 플래그들의 OR로 정의해야 합니다. 2D 박스의 네
  축은 닫힌 집합이며, `Dali::Ui::AbsoluteLayoutFlags`가 그 예입니다.

  ```cpp
  enum class AbsoluteLayoutFlags : uint8_t
  {
    NONE                  = 0x0,
    X_PROPORTIONAL        = 1 << 0,
    Y_PROPORTIONAL        = 1 << 1,
    WIDTH_PROPORTIONAL    = 1 << 2,
    HEIGHT_PROPORTIONAL   = 1 << 3,
    POSITION_PROPORTIONAL = X_PROPORTIONAL | Y_PROPORTIONAL,
    SIZE_PROPORTIONAL     = WIDTH_PROPORTIONAL | HEIGHT_PROPORTIONAL,
    ALL                   = POSITION_PROPORTIONAL | SIZE_PROPORTIONAL
  };
  ```

- 열린 집합에는 `ALL`을 정의하지 않아야 합니다. 호출하는 쪽이 필요한 플래그를
  조합합니다. `Dali::GestureType::Value`는 열린 집합이고 `ALL`이 없습니다.
- 라이브러리가 검증을 위해 모든 유효 플래그의 마스크가 필요하다면, "public
  enum에 개수 또는 마지막 값 표식을 두지 않는다" 규칙의 개수처럼 내부 헤더에
  두어야 합니다.
- 닫힌 것으로 취급하던 집합이 결국 늘어나게 되면, 넓어진 집합을 위한 새
  이름의 조합 값을 추가하고 `ALL`은 그대로 두어야 합니다.

### 금지

- `ALL = ~0`, `0xFFFFFFFF`, 또는 이름 있는 플래그가 소유하지 않는 비트를
  포함한 값.
- 플래그가 더 추가될 가능성이 있는 플래그 enum의 `ALL`.
- 기존 `ALL`의 값을 바꾸는 것.

### 검증

`all-flag` 검사를 실행합니다.

```sh
scripts/check-abi-safe-type-design.py --check all-flag
```

리터럴이나 `~`로 정의한 `ALL`과, enum의 이름 있는 플래그를 빠뜨린 `ALL`을
보고합니다. 플래그 집합이 닫혀 있는지는 판정하지 못하므로, 새 `ALL`마다 직접
확인합니다. dali-core와 dali-adaptor에는 `ALL`이 없습니다. dali-ui에는
`ProportionFlags::ALL`과 `AbsoluteLayoutFlags::ALL`이 있으며 둘 다 통과합니다.

## 규칙: 가상 함수가 있는 모든 클래스에 확장 슬롯을 둔다

- 상태: required
- 범위: public-api, extension-api
- 적용 대상: 가상 함수를 선언하는 새 클래스

### 의도

릴리스된 클래스의 가상 함수 집합은 최종입니다. 가상 함수는 추가하거나
제거하거나 순서를 바꿀 수 없습니다. 앱이나 다른 라이브러리에서 파생된 클래스는 가상 함수 테이블이
그쪽 바이너리에 배치되기 때문입니다. 따라서 클래스는 더 추가할 방법을 미리
마련해 두지 않는 한, 앞으로 가질 모든 훅을 첫 릴리스에서 갖게 됩니다.

마련해 두지 않은 것은 두 빌드 사이의 차이가 아니므로 어떤 도구도 보고하지
않습니다. 새 훅이 필요한데 추가할 수 없을 때에야 드러납니다.

클래스에 훅이 더 필요해질지는 작성 시점에 믿을 만하게 판단할 수 없습니다.
그래서 슬롯을 두는 것이 기본이고, 두지 않는 쪽이 이유가 필요한 결정입니다.

### 필수

- 중첩 `class Extension;`과 이를 반환하는 가상 함수를 선언하되, 그 함수를
  클래스의 마지막 가상 함수로 두어야 합니다. `Dali::NativeImageInterface`가
  기준 예입니다.

  ```cpp
  class DALI_CORE_API Example
  {
  public:
    class Extension; ///< Forward declare future extension interface

    // ============================================================
    // ABI-frozen virtual API.
    // WARNING: Do NOT add, reorder, remove, or change signatures.
    // ============================================================

    virtual ~Example();

    virtual void OnSomething() = 0;

    virtual Extension* GetExtension() // the last virtual function
    {
      return nullptr;
    }
  };
  ```

- 위에 보인 배너를 가상 함수 구역의 맨 앞에 두어야 합니다.
- 가상 함수의 전체 집합과 순서를 첫 릴리스 전에 확정해야 합니다.
- 릴리스 후에 필요해진 훅은 클래스 자체가 아니라 중첩 클래스에 추가해야
  합니다.
- 클래스가 mix-in 인터페이스이거나 이미 `GetExtension()`이 있는 클래스에서
  파생된다면, `Dali::Ui::ViewImpl`의 `GetViewExtension()`처럼 함수에 고유한
  이름을 주어야 합니다. 두 기반 클래스에 같은 이름이 있으면 모든 호출이
  모호해지고, 이름이 같고 반환 타입이 다른 함수는 상속받은 함수를 override할
  수 없습니다.
- extension-api 헤더에서는 중첩 클래스 이름을 그 클래스 이름에서 따고, 함수
  이름을 중첩 클래스 이름에서 따야 합니다. `Dali::Ui::Extension::UiConfigImpl`의
  `UiConfigExtension`과 `GetUiConfigExtension()`이 그 예입니다. 이름이
  `Extension`인 중첩 클래스는 모든 파생 클래스 안에서 `Dali::Ui::Extension`
  네임스페이스를 가리고, 그 안에서는 `Extension::UiConfigImpl`이 더 이상
  컴파일되지 않습니다.

### 금지

- 가상 함수 집합이 닫혀 있다는 기록된 결정 없이, 확장 슬롯이 없는 새 가상
  함수 클래스.
- 확장 함수 뒤에 선언된 가상 함수.
- 릴리스된 클래스에 추가하는 가상 함수.
- extension-api 헤더에서 이름이 `Extension`인 중첩 클래스.

### 예외

- 가상 함수 집합이 닫혀 있다고 결정해 기록한 클래스는 슬롯이 필요 없습니다.
  `Dali::RefObject`와 `Dali::CallbackBase`가 그런 클래스입니다.
- 기반 클래스의 가상 함수를 override만 하고 자기 가상 함수를 추가하지 않는
  클래스는 기반 클래스의 슬롯을 사용합니다.

### 검증

`extension-slot` 검사를 실행합니다.

```sh
scripts/check-abi-safe-type-design.py --check extension-slot
```

가상 함수를 추가하면서 확장 함수가 없는 클래스, 확장 함수 뒤에 선언된 가상
함수, 빠진 배너, `extension-api` 헤더에서 이름이 `Extension`인 중첩 클래스를
보고합니다. 가상 함수 집합이 닫혀 있다고 결정해 기록한 클래스는 baseline에
올립니다.

릴리스된 클래스에 추가한 가상 함수는 이 스크립트가 보고하지 않습니다. ABI
비교가 보고합니다.

## 규칙: 커질 수 있는 타입의 데이터 멤버를 노출하지 않는다

- 상태: required
- 범위: public-api, extension-api
- 적용 대상: public 헤더에 데이터 멤버가 선언되는 새 클래스와 구조체

### 의도

릴리스된 타입의 크기와 멤버 레이아웃은 고정되며, 앱은 이를 컴파일해
넣습니다. 객체를 할당하고, 복사하고, 멤버를 직접 읽습니다. 따라서 헤더에
필드를 나열한 타입에는 필드를 더 추가할 수 없습니다.

2D 벡터처럼 필드가 그 값의 정의에서 정해지는 경우에는 이것이 맞습니다. 옵션
묶음, 설명 정보, 이벤트 데이터처럼 다음 기능이 대개 필드 하나의 추가를 뜻하는
경우에는 막다른 길입니다. 도구는 필드가 추가될 때 크기 변화를 보고할 뿐,
막다른 길을 설계한 시점에는 보고하지 않습니다.

### 필수

- 커질 수 있는 데이터에는 핸들을 쓰거나, 상태를 구현 포인터 뒤에 두고 접근
  함수를 제공하는 클래스를 써야 합니다. 그러면 새 필드는 새 함수가 됩니다.
- 데이터 멤버를 가진 구조체나 클래스는 `Dali::Vector2`나 `Dali::Insets` 같은
  닫힌 값 타입에만 써야 합니다.
- 함수의 선택적 입력이 늘어날 것으로 예상되면, 필드를 가진 구조체가 아니라
  첫 번째 종류의 객체를 전달해야 합니다.

### 금지

- public 필드를 가진 옵션, 설정, 이벤트 데이터 구조체.
- 나중에 상태가 늘어날 수 있는 클래스에서 구현 포인터 하나 외의 데이터 멤버.

### 예외

- 정적 테이블의 항목처럼 aggregate로 남아야 하는 구조체는 필드를 노출할 수
  있습니다. `Dali::Extension::KeyLookupEntry`처럼 패딩을 예약 멤버로 명시하고,
  32비트와 64비트 빌드 모두에 대한 `static_assert`로 크기를 고정합니다.
- 컨테이너처럼 인라인 함수가 멤버를 읽어야 하는 클래스는 멤버를 헤더에
  둡니다. 그 레이아웃은 고정됩니다. "바뀔 수 있는 로직과 값을 public 헤더에
  두지 않는다" 규칙을 참고합니다.

### 검증

git 체크아웃에서는 검사 스크립트가 public 헤더를 이전 커밋과 비교합니다. 기반
클래스, 데이터 멤버, 정렬이 달라진 클래스와 사라진 클래스마다 `member-change`를
보고합니다.
[이전 커밋과의 비교](running-abi-safe-type-design-check.ko.md#이전-커밋과의-비교)를 참고하세요. 보고된 것은 검사를
실패시킵니다. 릴리스된 클래스라면 멤버를 되돌려야 합니다. 스크립트는 그 클래스가
릴리스되었는지 알 수 없으므로, 아직 릴리스되지 않은 클래스의 변경도 그 절에
적힌 대로 사람이 인정하기 전까지는 실패합니다.

새로 추가된 클래스는 보고되지 않습니다. public 헤더에 선언된 데이터 멤버를
나열합니다.

```sh
clang-query all-headers.cpp \
  -c 'set traversal IgnoreUnlessSpelledInSource' \
  -c 'match fieldDecl(isExpansionInFileMatching("/(public-api|extension-api)/"))' \
  -- -std=c++17 -I<include paths>
```

구현 포인터 하나 외의 멤버를 가진 클래스마다, 닫힌 값 타입이거나 예외 중
하나인지 확인합니다.

## 규칙: 바뀔 수 있는 로직과 값을 public 헤더에 두지 않는다

- 상태: required
- 범위: public-api, extension-api
- 적용 대상: public 헤더의 인라인 함수 본문, 템플릿, `constexpr` 및 `static const` 값, 기본 멤버 초기화

### 의도

public 헤더가 정의하는 것은 무엇이든 모든 앱에 컴파일되어 들어갑니다. 인라인
함수의 본문, 템플릿의 코드, 상수의 값이 그렇습니다. 라이브러리는 나중에 이를
교체할 수 없습니다. 이전에 빌드된 앱은 더 새로운 라이브러리 옆에서 자기의 옛
사본을 계속 실행하고, 둘은 여전히 서로 맞아야 합니다. export된 심볼이
관여하지 않으므로, 그런 코드나 값이 바뀌어도 ABI 비교는 차이를 보여 주지
않습니다.

문제가 되는 헤더 내용은 두 종류입니다.

- 라이브러리와 계약을 공유하는 코드. 객체의 멤버를 읽거나 쓰고, 컨테이너가
  커지는 방식이나 식별자를 해시하는 방식처럼 라이브러리 코드도 구현하는
  규약을 따릅니다. 양쪽은 영구히 같은 결과를 계산해야 합니다.
- 허용 오차, 임계값, 기본 지속 시간, 알고리즘 같은 정책을 담은 코드나 값.
  나중의 변경은 그 이후에 빌드된 앱에만 적용됩니다.

### 필수

- 동작은 `.cpp` 파일에 정의된 export 함수로 구현해야 합니다. 그래야 수정이나
  변경이 다시 빌드하지 않아도 모든 앱에 적용됩니다.
- 인라인이어야만 하는 것만 인라인으로 두어야 합니다. 이미 고정된 레이아웃에
  대한 접근자와, 라이브러리 안에서 컴파일할 수 없는 템플릿이 해당합니다.
- 멤버를 읽거나 라이브러리 코드와 알고리즘을 공유하는 인라인 함수는 모두
  고정된 것으로 취급하고, 그것이 의존하는 것을 고정해 두어야 합니다. 클래스의
  크기는 32비트와 64비트 빌드 모두에 대한 `static_assert`로, 공유하는 계산의
  결과는 `type-info-id.h`가 해시에 대해 하듯이 정답을 아는 값에 대한
  `static_assert`로 고정합니다.
- 값은 인터페이스의 일부이고 결코 바뀌지 않을 때에만 헤더에 두어야 합니다.
  `Dali::Property::INVALID_INDEX`가 그 예입니다. 조정될 수 있는 값은 라이브러리에
  둡니다. 헤더는 기호로 된 선택지를 제공하고, 그것이 어떤 숫자인지는
  라이브러리가 정합니다.

### 금지

- 수정되거나 조정될 가능성이 있는 동작을 구현한 인라인 함수.
- export된 함수의 본문을 헤더로 옮기는 것.
- 바뀔 수 있는 수량을 public 헤더의 `constexpr`, `static const`, 매크로 값으로
  두는 것.
- 릴리스된 인라인 함수를, 옛 사본과 새 사본이 같은 객체에 대해 서로
  어긋나도록 바꾸는 것.

### 예외

- 클래스 템플릿이나 상수 표현식에 쓰이는 `constexpr` 함수처럼 컴파일러에
  보여야 하는 코드는 헤더에 남습니다. 다른 인라인 코드와 마찬가지로
  고정됩니다.

### 검증

git 체크아웃에서는 검사 스크립트가 public 헤더를 이전 커밋과 비교합니다. 함수
정의, 값, 기본 멤버 초기화, 매크로 가운데 달라지거나 사라진 것마다, 그리고 이전
커밋이 본문이나 값 없이 선언한 함수와 변수에 새로 생긴 본문과 값마다
`inline-change`를 보고합니다. [이전 커밋과의 비교](running-abi-safe-type-design-check.ko.md#이전-커밋과의-비교)를 참고하세요. 보고된
것은 검사를 실패시킵니다. 변경이 안전한지는 사람이 판단하고, 그 절에 적힌 대로
인정합니다. 보고된 것마다 그 코드가 무엇을 읽는지, 옛 사본이 새 라이브러리
옆에서 실행되면 무엇이 깨지는지 확인합니다.

새로 추가된 함수의 정의는 보고되지 않습니다. public 헤더의 함수 정의를
나열하고, 새 정의마다 같은 것을 확인합니다.

```sh
clang-query all-headers.cpp \
  -c 'set traversal IgnoreUnlessSpelledInSource' \
  -c 'match functionDecl(isDefinition(), unless(isDefaulted()), unless(isDeleted()), isExpansionInFileMatching("/(public-api|extension-api)/"))' \
  -- -std=c++17 -I<include paths>
```

## 규칙: 기본 인자 값은 영구적이다

- 상태: required
- 범위: public-api, extension-api
- 적용 대상: public 헤더에 선언된 함수의 기본 인자

### 의도

기본 인자는 함수의 일부가 아닙니다. 컴파일러는 인자를 생략한 모든 호출
지점에, 즉 앱 안에 그 값을 넣습니다. 헤더에서 기본값을 바꾸면 이후에 빌드된
앱의 동작은 바뀌고 이전 앱은 그대로 남습니다. 함수의 심볼은 같으므로 ABI
비교는 아무것도 보고하지 않습니다.

### 필수

- API가 유지되는 동안 그대로 둘 수 있는 기본값을 골라야 합니다. `false`, `0`,
  `nullptr`, 빈 객체 같은 중립적인 값이 해당합니다.
- 자연스러운 기본값이 지속 시간이나 품질 수준처럼 라이브러리가 바꾸고
  싶어질 수 있는 정책이라면, 기본값을 "라이브러리가 정한다"는 뜻의 값으로
  하고 `.cpp` 파일에서 해석해야 합니다.

### 금지

- 조정될 수 있는 값을 담은 기본 인자.
- 릴리스된 함수의 기본 인자를 바꾸는 것.
- 릴리스된 함수에 기본값이 있는 매개변수를 추가하는 것. 기존 호출은 그대로
  컴파일되지만 심볼이 바뀌므로, 다른 시그니처 변경과 마찬가지로 ABI가
  깨집니다.

### 검증

git 체크아웃에서는 검사 스크립트가 public 헤더를 이전 커밋과 비교합니다. 값이
달라지거나 사라진 기본 인자마다 `default-arg-change`를 보고합니다.
[이전 커밋과의 비교](running-abi-safe-type-design-check.ko.md#이전-커밋과의-비교)를 참고하세요. 보고된 것은 검사를
실패시킵니다. 릴리스된 함수라면 값을 되돌려야 합니다. 스크립트는 그 함수가
릴리스되었는지 알 수 없으므로, 아직 릴리스되지 않은 함수의 변경도 그 절에 적힌
대로 사람이 인정하기 전까지는 실패합니다.

새로 추가된 기본 인자는 보고되지 않습니다. 기본 인자가 있는 매개변수를
나열합니다.

```sh
clang-query all-headers.cpp \
  -c 'set traversal IgnoreUnlessSpelledInSource' \
  -c 'match parmVarDecl(hasDefaultArgument(), isExpansionInFileMatching("/(public-api|extension-api)/"))' \
  -- -std=c++17 -I<include paths>
```

새 기본값마다 그 값이 중립적이거나 "라이브러리가 정한다"는 뜻인지
확인합니다.

## 규칙: public 헤더에서는 표준 라이브러리 중 컴파일 타임에 끝나는 부분만 사용한다

- 상태: required
- 범위: public-api, extension-api
- 적용 대상: public 헤더의 모든 위치에 있는 표준 라이브러리 이름. 시그니처, 데이터 멤버, 인라인 함수 본문, 템플릿, include

### 의도

표준 라이브러리 타입의 레이아웃과 헤더 밖에 있는 코드는 각 바이너리가 빌드될
때 쓰인 표준 라이브러리에 속하며, 앱은 DALi와 다른 버전이나 다른 구현으로
빌드될 수 있습니다. 그러면 한쪽에서 만들고 다른 쪽에서 사용하는 그런 타입의
객체는, 어떤 심볼이나 DALi 타입도 바뀌지 않았는데 잘못 읽힐 수 있습니다.
`std::type_info`에는 문제가 하나 더 있습니다. 공유 라이브러리 사이에서
동일성을 신뢰할 수 없고, 호출 지점에 RTTI가 필요합니다.

이 규칙은 시그니처와 노출된 멤버만이 아니라 헤더 전체를 다룹니다. private
멤버, 인라인 함수 본문, 템플릿도 포함됩니다.

표준 라이브러리에서 안전한 부분은 컴파일 타임에 끝나서, 라이브러리의
레이아웃이나 코드에 의존하는 것을 바이너리에 남기지 않는 부분입니다.

### 필수

- public 헤더에서는 컴파일 타임 기능만 사용해야 합니다. type traits,
  `std::move`, `std::forward`, `std::declval`, `std::numeric_limits`,
  `std::size_t`, 고정 폭 정수 타입이 해당합니다.
- 그 밖의 모든 것에는 DALi 타입을 사용해야 합니다. 문자열에는 `Dali::String`과
  `Dali::StringView`, 순차 컨테이너에는 `Dali::Vector`, 호출 가능 객체에는
  `Dali::Callback`, 소유권에는 `Dali::UniquePtr`, `Dali::SharedPtr`,
  `Dali::IntrusivePtr`를 씁니다.
- 타입 식별에는 `DALI_TYPE_ID(Type)`으로 만드는 `Dali::TypeInfoId`를 사용해야
  합니다.
- 새 public 헤더에는 그 헤더에 필요한 표준 헤더만 include해야 합니다. 앱은
  헤더가 함께 가져오는 것에 의존하게 되므로, include는 나중에 제거할 수
  없습니다.

### 금지

- public 헤더의 `std::string`, `std::string_view`, 컨테이너, `std::function`,
  스마트 포인터, 스트림, `std::regex`, 스레딩 타입. private 멤버와 인라인 함수
  본문도 포함합니다.
- 시그니처에 쓰이거나 객체에 저장되는 `std::type_info`, 그리고 라이브러리
  경계를 넘어 `typeid` 결과를 비교하는 것.

### 예외

- `std::initializer_list`는 시그니처에 쓸 수 있습니다. 컴파일러가 만들기
  때문에 레이아웃이 라이브러리 버전이 아니라 컴파일러에 의해 정해집니다.
- `strcmp`, `memcpy` 같은 C 라이브러리 함수. C ABI는 안정적입니다.
- `<new>`의 placement new.
- `any.h`처럼 타입의 이름을 문자열로 얻기 위해 `typeid(T).name()`을 쓸 수
  있습니다. `std::type_info` 객체는 경계를 넘지 않습니다.

### 검증

`std-type`과 `std-include` 검사를 실행합니다.

```sh
scripts/check-abi-safe-type-design.py --check std-type --check std-include
```

데이터 멤버, 시그니처, 기반 클래스, 변수에 쓰인 표준 라이브러리 타입과,
컴파일 타임 부분이나 C 라이브러리에 속하지 않는 표준 헤더의 include를
보고합니다. 인라인 함수 본문 안의 표현식은 보지 않습니다. 나머지 이름은
검색합니다.

```sh
rg -n -g '*/public-api/**/*.h' -g '*/extension-api/**/*.h' \
  'std::(string|string_view|vector|map|set|list|deque|array|function|shared_ptr|unique_ptr|optional|variant|tuple|type_info|regex|ostream|cout)\b|#include <(string|string_view|vector|map|set|list|functional|memory|sstream|iostream|regex)>' .
```

주석 안의 결과는 위반이 아닙니다. 그 밖의 결과는 모두 위반입니다.

## 규칙: 등록된 속성은 인덱스, 타입, 허용 값을 유지한다

- 상태: required
- 범위: public-api, extension-api
- 적용 대상: `Actor::Property::SIZE` 같은 public 속성 인덱스 enum 값에 등록되는 속성

### 의도

속성은 인덱스와 `Dali::Property::Value`를 통해 사용됩니다. 인덱스는 앱에
컴파일되는 enum 값입니다. 값의 타입과 setter가 받아들이는 형태는 런타임에만
검사되며, 어떤 C++ 시그니처에도 나타나지 않습니다.

따라서 등록된 타입, 구성 요소의 순서, 단위를 바꾸어도 모든 앱이 그대로
컴파일되고 ABI 차이도 나타나지 않습니다. 그 뒤에는 set이 조용히 무시되거나
get이 아무것도 돌려주지 않습니다.

### 필수

- 속성을 처음 등록할 때 최종 타입을 골라야 합니다. 구성 요소의 순서가 암묵적인
  범용 타입보다, 간격에 대한 `Property::INSETS`처럼 그 값을 가리키는 타입을
  우선합니다.
- `Dali::Ui::View::Property::MARGIN`처럼 인덱스 enum 값의 문서 주석에 이름, 타입, 구성
  요소의 순서와 단위를 적어야 합니다.
- 나중에 다른 표현을 지원하려면 setter가 그것을 추가로 받아들이게 해야
  합니다. 등록된 타입과 getter가 반환하는 것은 그대로 둡니다.

### 금지

- 릴리스된 속성의 등록 타입을 바꾸는 것.
- 릴리스된 속성의 구성 요소 순서, 단위, 의미를 바꾸는 것.
- 제거된 속성의 인덱스를 다시 쓰는 것.
- 릴리스된 속성의 문자열 키 이름을 바꾸는 것.
- 릴리스된 속성이 enum 값의 이름으로 받아들이는 문자열을 제거하거나 이름을
  바꾸는 것.

### 검증

git 체크아웃에서는 검사 스크립트가 작업 트리를 이전 커밋과 비교합니다. 값이
달라지거나 사라진 속성 인덱스마다 `property-index-change`를, 달라지거나
사라진 속성 등록마다 `property-reg-change`를, enum 문자열 테이블에서 사라지거나
다른 값을 가리키게 된 문자열마다 `enum-string-change`를 보고합니다.
[이전 커밋과의 비교](running-abi-safe-type-design-check.ko.md#이전-커밋과의-비교)를 참고하세요. 보고된 것은 검사를
실패시킵니다. 릴리스된 속성이라면 위반이므로 인덱스, 등록, 문자열을 되돌려야 합니다.
스크립트는 그 속성이 릴리스되었는지 알 수 없으므로, 아직 릴리스되지 않은 속성의
변경도 그 절에 적힌 대로 사람이 인정하기 전까지는 실패합니다.

setter가 받아들이는 것 중에서 스크립트가 보는 것은 enum 문자열뿐입니다.
컴포넌트의 순서와 단위와 의미는 보지 못합니다. 변경이 건드린 속성 등록을
나열하고, 각 속성의 setter와 getter를 읽어 확인합니다.

```sh
git diff -U0 <base> -- '*.cpp' | rg '^[-+].*(DALI_PROPERTY\(|PROPERTY_REGISTRATION|PropertyRegistration)'
```
