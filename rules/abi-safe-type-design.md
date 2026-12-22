# ABI-Safe Type Design Rules

These rules cover decisions that must be right when a public type is first
written.

The layout, the virtual functions and the signatures of a released type must
not change, because applications are built against them. A tool can check that,
because an ABI comparison looks at two builds of the library and reports what
differs. The mistakes described here are different: they are in the design of
the type, so the first build already contains them and a comparison has nothing
to report. After the API freeze a public type can be extended but not
corrected. Check these rules before a new class, a new owning member or a new
enumerator is merged.

These rules apply to the `public-api` and `extension-api` headers of dali-core,
dali-adaptor and dali-ui. In this document, "public" in phrases such as public
type, public enum and public header covers both.

`scripts/check-abi-safe-type-design.py` checks the parts of these rules that
can be decided from the headers. The build of each repository runs it, and it
can be run by hand;
[running-abi-safe-type-design-check.md](running-abi-safe-type-design-check.md)
describes both. The Validation section of each rule names its checks and says
what is left to review by hand.

## Rule: A Class That Owns a Resource Declares Its Copy Operations

- Status: required
- Scope: public-api, extension-api, integration-api, internal
- Applies To: Classes whose destructor releases a member, such as a raw `mImpl` pointer

### Intent

C++ generates a copy constructor and a copy assignment operator for every class
that does not declare them, including a class with a user-written destructor.
The generated copy duplicates the pointer, not the object it points to. Both
copies then release the same object: a double free, or a use-after-free in the
copy that is still alive.

Nothing reports this when the class is written. The header compiles without a
warning under `-Wall -Wextra`, and an object whose pointer is still null copies
without harm, so tests pass. Copy behaviour is not part of the binary
interface, so an ABI comparison does not see it either.

### Required

- In the change that adds a releasing destructor, declare the copy constructor
  and the copy assignment operator as well. Delete them unless the class has a
  documented reason to be copied.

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

- If the class must be copyable, write both operations as a deep copy, as
  `Dali::Property::Value` does, and make copy assignment correct for
  self-assignment.
- Decide in the same change whether the class can be moved. Deleting the copy
  operations also removes the implicit move operations, so the class is neither
  copyable nor movable until move operations are declared.
- When the type of an owning member changes, for example from a smart pointer
  to a raw pointer, re-check all five special member functions. The old member
  type was supplying the copy and move behaviour.
- Start with the most restrictive set. Copy or move support can be added to a
  released class without breaking applications. Removing it breaks every
  application that used it.

### Prohibited

- A destructor that deletes, frees or unreferences a member in a class with no
  declared copy operations.
- `= default` copy operations in a class with an owning raw pointer.
- Leaving the copy operations undeclared because no current code copies the
  class. The generated operations are public; an application, or a container
  that grows, can use them.

### Exceptions

- A class derived from a base that already deletes its copy operations, such as
  `Dali::BaseObject` or `Dali::ConnectionTracker`, is noncopyable and needs no
  declarations of its own. `Dali::RefObject` is not such a base: its copy
  operations are protected, not deleted, so a class derived from it declares
  its own as deleted.
- A member that manages its own lifetime, such as a handle or an
  `IntrusivePtr`, is not a raw owned resource. A class that has only such
  members needs no destructor and no copy declarations.
- For a class that is already released, the fix must keep the ABI. Delete the
  copy operations only when the conditions in the exceptions of the rule Write
  the Special Member Functions by Kind of Class hold; otherwise write them as
  a deep copy.

### Validation

Run the `owner-copy` check. It reports a class that has a destructor and a raw
pointer member and leaves a copy operation to the compiler, or defaults it:

```sh
scripts/check-abi-safe-type-design.py --check owner-copy
```

The script reads the `public-api` and `extension-api` headers. It cannot see
what a destructor releases, so a class that releases something other than a
pointer member is not reported here; the `special-members` check of the rule
Write the Special Member Functions by Kind of Class reports it as a class that
declares a destructor without copy operations.
Review `integration-api` and internal classes by hand.

The compiler does not help: `-Wall -Wextra` is silent, and
`-Wdeprecated-copy-dtor` warns only where a copy is actually written.

To find out whether existing code copies or moves a class before its copy
operations are deleted, declare them deleted and compile the code that uses the
class. Every use is a compile error at the exact line.

## Rule: Write the Special Member Functions by Kind of Class

- Status: required
- Scope: public-api, extension-api, integration-api
- Applies To: Constructors, destructors, copy and move operations of new classes and structs

### Intent

What a class allows, that is construction, copying, moving and destruction, is
part of its public contract even when the header does not mention it, because
the compiler supplies every special member function that is not declared.
After the freeze this contract can only widen. Whether a type passed by value
has a trivial destructor and trivial copy operations also decides how it is
passed to a function, in registers or by address, so that property is ABI and
cannot change either.

The set of special member functions is therefore chosen once, by what kind of
class it is, and written out so that a reader sees a decision, not an
omission.

### Required

Decide which kind the class is and use that row.

| Kind of class | Constructors | Destructor | Copy | Move | Example |
| --- | --- | --- | --- | --- | --- |
| Value type: plain data passed by value | `constexpr` where possible | not declared | `= default` | `= default`, `noexcept` | `Dali::Insets`, `Dali::Vector2` |
| Handle: derived from `Dali::BaseHandle` | default constructor makes an empty handle; `New()` creates the object | declared, defined in the `.cpp` file | declared, default behaviour | declared `noexcept`, default behaviour | `Dali::Actor` |
| Implementation: derived from `Dali::RefObject` | protected | protected | deleted | not available | `Dali::CustomActorImpl` |
| Owner: holds a raw pointer it releases | as needed | defined in the `.cpp` file | deleted, or a deep copy | not available, or a `noexcept` transfer | `Dali::Signal<>`, `Dali::Property::Value` |
| Interface or base class that applications subclass | protected | `virtual` | deleted | not available | `Dali::FrameCallbackInterface` |

Constructors:

- Mark a constructor that can be called with one argument `explicit`, unless
  implicit conversion is the purpose of the type, as it is for
  `Dali::Property::Value`. Adding or removing `explicit` later changes which
  application code compiles.
- Mark constructors that applications must not call `DALI_INTERNAL`.
- Give an interface or abstract base class a protected constructor.

Destructor:

- A value type passed by value declares no destructor. Adding one later changes
  how every function passes and returns the type while the symbol names stay
  the same, so old applications and the new library disagree silently.
- A base class with virtual functions has a virtual destructor. Make it
  protected when objects must not be deleted through the base class, as in
  `Dali::FrameCallbackInterface`. Decide this for the first release: adding
  `virtual` later changes the virtual table.
- Define the destructor of an exported class in the `.cpp` file when it
  releases an implementation object, so that the implementation type is
  complete there and its cleanup can change without rebuilding applications.

Copy:

- Declare the copy constructor and the copy assignment operator together, both
  defaulted, both deleted, or both written.
- Delete both in a class with virtual functions. Copying through a base class
  reference would copy only the base part.
- A written copy assignment returns `*this`, works for self-assignment and
  releases what the object held before.

Move:

- Declare both move operations `noexcept`. A container moves its elements only
  when the move cannot throw; otherwise it copies them.
- Leave the moved-from object valid: it can be destroyed and assigned to. An
  owner sets its pointer to null, and its other functions accept the null
  pointer.
- A class with deleted copy operations has no move operations unless they are
  declared. Declare both when moving is supported. Deleting them explicitly as
  well, as `Dali::ConnectionTrackerInterface` does, is optional and has the
  same effect.

Documentation:

- When a deleted operation is added to a class that is already released,
  document it with the release tag, as `Dali::NativeImageInterface` does. It
  records when the contract changed.

### Prohibited

- Leaving any of the five functions to the compiler in a class that declares a
  destructor.
- Adding a destructor, or a written copy or move operation, to an existing
  value type that is passed by value.
- Move operations without `noexcept`.
- A converting constructor that is implicit only because `explicit` was
  forgotten.
- Making a class copyable or movable for convenience when nothing needs it.
  The operation cannot be withdrawn later.

### Exceptions

- An already released class keeps its special member functions. Do not add or
  remove them only to match the table. Removing an operation that applications
  can use correctly is an API removal. A defect fix must keep the ABI as
  well. An operation that could only corrupt memory, as in the rule A Class
  That Owns a Resource Declares Its Copy Operations, may be deleted only when
  the deletion leaves the ABI unchanged: the class already has a non-trivial
  destructor, so the way it is passed does not change, and the operation is
  not an exported symbol. Otherwise keep the declaration and correct its
  behaviour, for example with a deep copy.
- A class template instantiated in application code follows the same table,
  but its inline special member functions are compiled into applications, so
  their behaviour cannot change after release either.

### Validation

Run the `special-members` and `move-noexcept` checks:

```sh
scripts/check-abi-safe-type-design.py --check special-members --check move-noexcept
```

They compare a class with its row where the base class decides the row: a
handle, an implementation, and a class with virtual functions. For any other
class they report a destructor declared without the copy or move operations, a
copy or move operation declared without its pair, and a move operation without
`noexcept`. Whether a class is a value type is not something the script
decides: for each new class or struct, identify its row in the table and
compare the declared special member functions with that row.

Classes that were released before this rule are listed in the baseline and
keep their special member functions.

For a value type, confirm that the type stays trivially copyable and trivially
destructible before and after the change:

```cpp
static_assert(std::is_trivially_copyable<Dali::Insets>::value);
static_assert(std::is_trivially_destructible<Dali::Insets>::value);
```

## Rule: Do Not Put a Count or Last-Value Sentinel in a Public Enum

- Status: required
- Scope: public-api, extension-api
- Applies To: Enumerators such as `MAX_COUNT`, `COUNT`, `LAST` or `LAST_VALID_*`, and public constants defined from them

### Intent

The value of an enumerator is compiled into every application that names it. A
sentinel that means "one past the last value" gets a new value whenever an
enumerator is appended. Appending is the one change a frozen enum is supposed
to allow, and with a sentinel it changes a public constant.

An application built earlier keeps the old number, which now names the new
enumerator. Its loops stop one short, its range checks reject the new value and
its arrays are one element too small. An ABI comparison reports the changed
value only when someone appends an enumerator, and by then the choice is
between breaking applications and never extending the enum.

### Required

- A public enum lists real values only.
- Keep the count in an internal header and define it from the last real
  enumerator:

  ```cpp
  // dali-ui: dali-ui-foundation/internal/views/view/view-data-impl.h
  inline constexpr uint32_t ACCESSIBILITY_STATE_COUNT = static_cast<uint32_t>(Accessibility::State::EXPANDED) + 1u;
  ```

- When appending an enumerator, update the internal constant in the same
  change. Otherwise the library's validation rejects the new value.
- Validate enum arguments inside the library, in `.cpp` files, so that the
  range is not compiled into applications.

### Prohibited

- `MAX_COUNT`, `COUNT`, `LAST`, `FIRST_VALID_*` or `LAST_VALID_*` enumerators in
  a public enum.
- A public `constexpr` or `static const` value defined from the last
  enumerator. It has the same problem in another place.
- A public array, bit-field or template argument sized by such a count.
- Keeping a sentinel because the set of values looks closed, without a recorded
  decision.

### Exceptions

- Markers with a fixed value that does not depend on the number of
  enumerators, such as property index range bounds and reserved values like
  `RESERVED = 99`.
- In dali-ui, `Accessibility::Role::MAX_COUNT` stays because applications may
  use it. It is deprecated and pinned to `ROLE_START_INDEX + 1000`, so new
  roles are added before it without moving it; the library uses the internal
  `ACCESSIBILITY_ROLE_END`. Use the same shape for any sentinel that cannot be
  removed before the freeze: pin it to a fixed value with room to grow, and
  keep the real end internal.
- `Property::AccessMode::ACCESS_MODE_COUNT` is kept by
  decision because no access mode will be added, and
  `AlphaFunction::BuiltinFunction::COUNT` is deprecated.
- Any other sentinel needs an explicit decision for that enum.

### Validation

Run the `enum-sentinel` check:

```sh
scripts/check-abi-safe-type-design.py --check enum-sentinel
```

It reports a `FIRST_VALID_*` or `LAST_VALID_*` enumerator, and a last
enumerator named `COUNT`, `LAST`, `MAX`, `*_COUNT`, `*_LAST`, `*_MAX` or
`NUM_OF_*` whose value follows the enumerator before it. A marker pinned to a
fixed value is not reported. A property name such as `LOOP_COUNT` is reported
when it is the last enumerator; record it in the baseline.

The script does not find a sentinel with another name, or a public constant
defined from the last enumerator. Review a new public enum and the constants
next to it for those.

## Rule: Define an `ALL` Flag Only for a Closed Flag Set

- Status: required
- Scope: public-api, extension-api
- Applies To: `ALL`-style composite enumerators in bit-flag enums

### Intent

An application that writes `ALL` means "every flag". The value compiled into
it is "every flag that existed when it was built". The two agree only while no
flag is added, and neither way of defining `ALL` for a growing set works:

- All bits set, such as `~0`, turns on bits that have no meaning yet. When a
  later release gives one of them a meaning, every existing application gets
  the new behaviour from a library update alone, without a rebuild and without
  its author choosing it. The value of `ALL` never changes, so an ABI
  comparison reports nothing.
- An OR of the named flags that is widened when a flag is added changes the
  value of a released enumerator, which the freeze forbids. Applications built
  earlier keep the old value anyway, so `ALL` would mean different things in
  different binaries.

`ALL` therefore means "all flags as of its definition" for good. That is an
honest name only when the set cannot grow.

### Required

- For a closed set, define `ALL` as the OR of the named flags. The four axes of
  a 2D box are a closed set, as in `Dali::Ui::AbsoluteLayoutFlags`:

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

- For an open set, define no `ALL`. Callers combine the flags they need.
  `Dali::GestureType::Value` is an open set and has none.
- If the library needs a mask of every valid flag for validation, keep it in
  an internal header, like the count in the rule Do Not Put a Count or
  Last-Value Sentinel in a Public Enum.
- If a set that was treated as closed grows after all, add a new named
  composite for the wider set and leave `ALL` unchanged.

### Prohibited

- `ALL = ~0`, `0xFFFFFFFF`, or any value containing a bit that no named flag
  owns.
- `ALL` in a flag enum that could plausibly get another flag.
- Changing the value of an existing `ALL`.

### Validation

Run the `all-flag` check:

```sh
scripts/check-abi-safe-type-design.py --check all-flag
```

It reports an `ALL` that is defined with a literal or `~`, and an `ALL` that
leaves out a named flag of its enum. It cannot decide whether a flag set is
closed: check that for every new `ALL`. dali-core and dali-adaptor define no
`ALL`. dali-ui defines `ProportionFlags::ALL` and `AbsoluteLayoutFlags::ALL`,
and both pass.

## Rule: Give Every Class With Virtual Functions an Extension Slot

- Status: required
- Scope: public-api, extension-api
- Applies To: New classes that declare virtual functions

### Intent

The set of virtual functions of a released class is final. None can be added,
removed or reordered, because a class derived in an application or in another
library has its virtual table laid out in that binary. A class therefore gets every hook it
will ever have in its first release, unless it reserves a way to add more.

A missing reservation is not a difference between two builds, so no tool
reports it. It is found when a new hook is needed and cannot be added.

Whether a class will need another hook cannot be judged reliably when it is
written. The slot is therefore the default, and leaving it out is the decision
that needs a reason.

### Required

- Declare a nested `class Extension;` and a virtual function that returns it,
  as the last virtual function of the class. `Dali::NativeImageInterface` is
  the model.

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

- Put the banner shown above at the head of the virtual section.
- Decide the complete set of virtual functions, and their order, before the
  first release.
- Add a hook that is needed after release to the nested class, not to the
  class itself.
- Give the function its own name when the class is a mix-in interface, or
  derives from a class that already has `GetExtension()`, as
  `Dali::Ui::ViewImpl` does with `GetViewExtension()`. The same name in two
  base classes makes every call ambiguous, and a function with the same name
  and another return type cannot override the inherited one.
- In an extension-api header, name the nested class after its class, and the
  function after the nested class, as `Dali::Ui::Extension::UiConfigImpl` does
  with `UiConfigExtension` and `GetUiConfigExtension()`. A nested class named
  `Extension` hides the `Dali::Ui::Extension` namespace in every derived
  class, where `Extension::UiConfigImpl` then no longer compiles.

### Prohibited

- A new class with virtual functions and no extension slot, without a recorded
  decision that its set of virtual functions is closed.
- A virtual function declared after the extension function.
- A virtual function added to a released class.
- A nested class named `Extension` in an extension-api header.

### Exceptions

- A class whose set of virtual functions is closed by a recorded decision needs
  no slot. `Dali::RefObject` and `Dali::CallbackBase` are such classes.
- A class that only overrides the virtual functions of its base class and adds
  none of its own uses the slot of the base class.

### Validation

Run the `extension-slot` check:

```sh
scripts/check-abi-safe-type-design.py --check extension-slot
```

It reports a class that adds virtual functions and has no extension function,
a virtual function declared after the extension function, a missing banner,
and a nested class named `Extension` in an `extension-api` header. A class
whose set of virtual functions is closed by a recorded decision is an entry in
the baseline.

A virtual function added to a released class is not a finding of this script;
an ABI comparison reports it.

## Rule: Do Not Expose Data Members of a Type That Can Grow

- Status: required
- Scope: public-api, extension-api
- Applies To: New classes and structs whose data members are declared in a public header

### Intent

The size and the member layout of a released type are fixed, and applications
compile them in: they allocate the object, copy it and read its members
directly. A type that lists its fields in the header can therefore never get
another field.

That is right for a value whose fields follow from what it is, like a 2D
vector. It is a dead end for a set of options, a description or an event
payload, where the next feature usually means one more field. A tool reports
the size change when the field is added, not when the dead end is designed.

### Required

- For data that can grow, use a handle, or a class that keeps its state behind
  an implementation pointer and offers accessor functions. A new field is then
  a new function.
- Use a struct or a class with data members only for a closed value type, such
  as `Dali::Vector2` or `Dali::Insets`.
- When the optional inputs of a function are expected to grow, pass an object
  of the first kind, not a struct of fields.

### Prohibited

- A struct of options, settings or event data with public fields.
- Data members other than one implementation pointer in a class that may gain
  state later.

### Exceptions

- A struct that must stay an aggregate, such as an entry of a static table, may
  expose its fields. Make its padding explicit as reserved members and pin its
  size with a `static_assert` for both 32-bit and 64-bit builds, as
  `Dali::Extension::KeyLookupEntry` does.
- A class whose inline functions must read its members, such as a container,
  keeps them in the header. Its layout is frozen; see the rule Keep Changeable
  Logic and Values Out of Public Headers.

### Validation

In a git checkout, the check script compares the public headers with an
earlier commit. It reports a `member-change` for each class whose base classes,
data members or alignment differ, and for each class that is gone; see
[Comparison With an Earlier Commit](running-abi-safe-type-design-check.md#comparison-with-an-earlier-commit). The
report fails the check. For a released class, restore the members. The script
cannot tell whether the class was released, so a change to a class that no
release has fails as well, until a person accepts it as that section says.

A class that is new is not reported. List the data members declared in public
headers:

```sh
clang-query all-headers.cpp \
  -c 'set traversal IgnoreUnlessSpelledInSource' \
  -c 'match fieldDecl(isExpansionInFileMatching("/(public-api|extension-api)/"))' \
  -- -std=c++17 -I<include paths>
```

For each class that has members other than one implementation pointer, confirm
that it is a closed value type or one of the exceptions.

## Rule: Keep Changeable Logic and Values Out of Public Headers

- Status: required
- Scope: public-api, extension-api
- Applies To: Inline function bodies, templates, `constexpr` and `static const` values, and default member initializers in public headers

### Intent

Whatever a public header defines is compiled into every application: the body
of an inline function, the code of a template, the value of a constant. The
library cannot replace it later. An application built earlier keeps running
its old copy next to a newer library, and the two must still agree. No
exported symbol is involved, so an ABI comparison shows no difference when
such code or such a value changes.

Two kinds of header content cause trouble:

- Code that shares a contract with the library. It reads or writes the members
  of an object, or follows a protocol that library code also implements, such
  as how a container grows or how an identifier is hashed. Both sides must
  compute the same thing for good.
- Code or values that encode a policy, such as a tolerance, a threshold, a
  default duration or an algorithm. A later change applies only to
  applications built afterwards.

### Required

- Implement behaviour in exported functions defined in `.cpp` files, so that a
  fix or a change reaches every application without a rebuild.
- Keep inline only what has to be inline: accessors over a layout that is
  already frozen, and templates that cannot be compiled inside the library.
- Treat every inline function that reads members or shares an algorithm with
  library code as frozen, and pin what it depends on: the size of the class
  with a `static_assert` for both 32-bit and 64-bit builds, and the result of a
  shared computation with known-answer `static_assert`s, as `type-info-id.h`
  does for its hash.
- Put a value in a header only when it is part of the interface and will never
  change, such as `Dali::Property::INVALID_INDEX`. A value that may be tuned stays
  in the library: the header offers a symbolic choice and the library decides
  which number it means.

### Prohibited

- An inline function that implements behaviour likely to be corrected or
  tuned.
- Moving the body of an exported function into a header.
- A `constexpr`, `static const` or macro value in a public header for a
  quantity that may change.
- Changing a released inline function so that old and new copies disagree about
  the same object.

### Exceptions

- Code that must be visible to the compiler, such as class templates and
  `constexpr` functions used in constant expressions, stays in the header. It
  is frozen like any other inline code.

### Validation

In a git checkout, the check script compares the public headers with an
earlier commit. It reports an `inline-change` for each function definition,
value, default member initializer and macro that differs or is gone, and for
each body or value that is new in a function or variable the earlier commit
declares without one; see
[Comparison With an Earlier Commit](running-abi-safe-type-design-check.md#comparison-with-an-earlier-commit). The
report fails the check: whether a change is safe is decided by a person, who
accepts it as that section says. For each report, ask what the code reads and
what would break if an old copy ran next to a new library.

The definition of a function that is new is not reported. List the function
definitions in public headers, and ask the same of each new one:

```sh
clang-query all-headers.cpp \
  -c 'set traversal IgnoreUnlessSpelledInSource' \
  -c 'match functionDecl(isDefinition(), unless(isDefaulted()), unless(isDeleted()), isExpansionInFileMatching("/(public-api|extension-api)/"))' \
  -- -std=c++17 -I<include paths>
```

## Rule: A Default Argument Value Is Permanent

- Status: required
- Scope: public-api, extension-api
- Applies To: Default arguments of functions declared in public headers

### Intent

A default argument is not part of the function. The compiler inserts its value
at every call that omits the argument, inside the application. Changing the
default in the header changes the behaviour of applications built afterwards
and leaves earlier ones as they were. The symbol of the function is the same,
so an ABI comparison reports nothing.

### Required

- Choose a default that can stay for the life of the API: a neutral value such
  as `false`, `0`, `nullptr` or an empty object.
- When the natural default is a policy that the library may want to change,
  such as a duration or a quality level, make the default a value that means
  "the library decides" and resolve it in the `.cpp` file.

### Prohibited

- A default argument that encodes a value that may be tuned.
- Changing the default argument of a released function.
- Adding a parameter with a default to a released function. Existing calls
  still compile, but the symbol changes, so it breaks the ABI like any other
  signature change.

### Validation

In a git checkout, the check script compares the public headers with an
earlier commit. It reports a `default-arg-change` for each default argument
whose value differs or that is gone; see
[Comparison With an Earlier Commit](running-abi-safe-type-design-check.md#comparison-with-an-earlier-commit). The
report fails the check. For a released function, restore the value. The script
cannot tell whether the function was released, so a change to a function that
no release has fails as well, until a person accepts it as that section says.

A default argument that is new is not reported. List the parameters that have a
default argument:

```sh
clang-query all-headers.cpp \
  -c 'set traversal IgnoreUnlessSpelledInSource' \
  -c 'match parmVarDecl(hasDefaultArgument(), isExpansionInFileMatching("/(public-api|extension-api)/"))' \
  -- -std=c++17 -I<include paths>
```

For each new default, check that the value is neutral or means "the library
decides".

## Rule: Use Only the Compile-Time Part of the Standard Library in Public Headers

- Status: required
- Scope: public-api, extension-api
- Applies To: Standard library names anywhere in a public header: signatures, data members, inline function bodies, templates and includes

### Intent

The layout and the out-of-line code of a standard library type belong to the
standard library that each binary was built with, and an application can be
built with another version or another implementation than DALi was. An object
of such a type that is created on one side and used on the other can then be
read wrongly without any symbol or DALi type changing. `std::type_info` has a
further problem: its identity is not reliable across shared libraries, and it
requires RTTI at the call site.

This rule covers the whole header, not only signatures and exposed members:
private members, inline function bodies and templates count as well.

The safe part of the standard library is the part that is finished at compile
time and leaves nothing in the binary that depends on the layout or the code
of the library.

### Required

- Use only compile-time facilities in a public header: type traits,
  `std::move`, `std::forward`, `std::declval`, `std::numeric_limits`,
  `std::size_t` and the fixed-width integer types.
- Use the DALi types for everything else: `Dali::String` and
  `Dali::StringView` for text, `Dali::Vector` for sequences, `Dali::Callback`
  for callables, and `Dali::UniquePtr`, `Dali::SharedPtr` and
  `Dali::IntrusivePtr` for ownership.
- Identify a type with `Dali::TypeInfoId`, created by `DALI_TYPE_ID(Type)`.
- Include in a new public header only the standard headers it needs.
  Applications come to rely on what a header brings in, so an include cannot
  be removed later.

### Prohibited

- `std::string`, `std::string_view`, containers, `std::function`, smart
  pointers, streams, `std::regex` and threading types in a public header,
  including private members and inline function bodies.
- `std::type_info` in a signature or stored in an object, and comparing
  `typeid` results across the library boundary.

### Exceptions

- `std::initializer_list` may appear in signatures. The compiler creates it,
  so its layout is fixed by the compiler and not by the library version.
- C library functions such as `strcmp` and `memcpy`. The C ABI is stable.
- Placement new from `<new>`.
- `typeid(T).name()` may be used to obtain the name of a type as text, as
  `any.h` does. The `std::type_info` object does not cross the boundary.

### Validation

Run the `std-type` and `std-include` checks:

```sh
scripts/check-abi-safe-type-design.py --check std-type --check std-include
```

They report a standard library type in a data member, a signature, a base
class or a variable, and an include of a standard header outside the
compile-time set and the C library. They do not look at expressions inside
inline function bodies. Search for the remaining names:

```sh
rg -n -g '*/public-api/**/*.h' -g '*/extension-api/**/*.h' \
  'std::(string|string_view|vector|map|set|list|deque|array|function|shared_ptr|unique_ptr|optional|variant|tuple|type_info|regex|ostream|cout)\b|#include <(string|string_view|vector|map|set|list|functional|memory|sstream|iostream|regex)>' .
```

Hits inside comments are not violations. Every other hit is.

## Rule: A Registered Property Keeps Its Index, Type and Accepted Values

- Status: required
- Scope: public-api, extension-api
- Applies To: Properties registered for public property index enumerators, such as `Actor::Property::SIZE`

### Intent

A property is used through an index and a `Dali::Property::Value`. The index
is an enumerator compiled into applications. The type of the value and the
forms the setter accepts are checked only at run time, and no C++ signature
mentions them.

Changing the registered type, the order of the components or the unit
therefore compiles in every application and shows no ABI difference.
Afterwards a set is silently ignored, or a get returns nothing.

### Required

- Choose the final type when the property is first registered. Prefer the type
  that names the value, such as `Property::INSETS` for spacing, over a generic
  type with an implied order of components.
- Document the name, the type, and the order and unit of the components in the
  doc comment of the index enumerator, as `Dali::Ui::View::Property::MARGIN`
  does.
- To support another representation later, make the setter accept it in
  addition. The registered type, and what the getter returns, stay.

### Prohibited

- Changing the registered type of a released property.
- Changing the order, the unit or the meaning of the components of a released
  property.
- Reusing the index of a removed property.
- Renaming the string key of a released property.
- Removing or renaming a string that a released property accepts as the name
  of an enum value.

### Validation

In a git checkout, the check script compares the working tree with an earlier
commit. It reports a `property-index-change` for each property index whose
value differs or that is gone, a `property-reg-change` for each property
registration that differs or is gone, and an `enum-string-change` for each
string of an enum string table that is gone or stands for another value; see
[Comparison With an Earlier Commit](running-abi-safe-type-design-check.md#comparison-with-an-earlier-commit). The
report fails the check. For a released property it is a violation: restore the
index, the registration or the string. The script cannot tell whether the
property was released, so a change to a property that no release has fails as
well, until a person accepts it as that section says.

Of what a setter accepts, the script sees the enum strings only. It does not
see the order, the unit and the meaning of the components. List the property
registrations touched by a change, and read the setter and the getter of each:

```sh
git diff -U0 <base> -- '*.cpp' | rg '^[-+].*(DALI_PROPERTY\(|PROPERTY_REGISTRATION|PropertyRegistration)'
```
