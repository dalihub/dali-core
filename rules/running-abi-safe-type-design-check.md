# Running the ABI-Safe Type Design Check

The rules for designing a public type are in
[abi-safe-type-design.md](abi-safe-type-design.md). This document describes
the script that checks the parts of them that can be decided from the headers:
how to run it by hand and in the build, what its comparison with an earlier
commit reports, its baseline and its tests. Read it to run the check, to act on
its result, or to change the script or the build hook. The rules are not
repeated here.

`scripts/check-abi-safe-type-design.py` reads the `public-api` and
`extension-api` headers of one repository with clang-query. dali-core installs
it as `dali3-check-abi-safe-type-design`, so a repository built on dali-core
runs it without the dali-core sources. Run it from the root of the repository
to check:

```sh
scripts/check-abi-safe-type-design.py   # in dali-core
dali3-check-abi-safe-type-design        # in a repository built on dali-core
```

`--repo` names another root. The first word of the result line is the name of
the directory that was checked. The exit status is 0 when there is nothing to
report, 1 for findings and 2 when the headers could not be read. A header that
does not compile is an error, not a pass. `--list-checks` prints the checks and
the rule each belongs to. The result ends with the rules that its findings
belong to, and with the section of this document that a report of a check
without a rule belongs to, such as `function-change`. What each check reports,
and what it leaves to review, is described in
[docs/abi-safe-type-design-checks.ko.md](../docs/abi-safe-type-design-checks.ko.md),
in Korean for now. The check as a step of the build of dali-core, dali-adaptor
and dali-ui, with what to do for each result, is described in
[docs/abi-safe-type-design-build-workflow.ko.md](../docs/abi-safe-type-design-build-workflow.ko.md),
in Korean as well.

The script needs Python 3 and clang-query 14 or newer; a versioned name such
as `clang-query-18` is found too, and a `clang-query` that is older, or whose
`--version` command fails, is passed over for it. The build looks for
clang-query in the same way. The script also
needs the installed headers of the DALi packages below the checked repository,
which it finds with `pkg-config`. In dali-core it also needs
`dali/public-api/common/dali-namespace.h`, which CMake generates: configure
the build once before the first run. Pass other include paths with
`--extra-arg`. The checks do not need a git checkout; only the comparison with
an earlier commit, described below, does.

## In the Build

`build/tizen/abi-type-design-check.cmake` adds the check to the default target
of each repository, so `make` fails when a public header breaks a rule. The
check runs again only when something that it reads has changed: a public
header, a header that one of them includes, the baseline or the script, the
compiler flags that `pkg-config` gives, or the earlier commit of the
comparison described below. The CMake option `ENABLE_ABI_TYPE_DESIGN_CHECK`
selects when it runs:

- `AUTO`, the default, runs it when clang-query, Python and the script are
  found, and says so in the configuration output when they are not. It does
  not run it for a cross build or on a host other than Linux. A cross build is
  one that gives CMake the toolchain of another target; a GBS build is not
  one.
- `ON` makes a missing tool or script a configuration error. Use it where the
  check must not be skipped.
- `OFF` turns it off.

```sh
cmake -DENABLE_ABI_TYPE_DESIGN_CHECK=ON ...
```

A GBS build for Tizen 9 or later runs the check by default: the spec file adds
`clang`, the package that has clang-query, to the build dependencies. The
script comes from the dali-core package that the build installs, so
dali-adaptor and dali-ui skip the check when that package is older than the
script. The clang of Tizen 8 is too old for the check, so the default there is
off. To build without the check and without clang, define
`enable_abi_type_design_check` as 0:

```sh
gbs build ... --define "enable_abi_type_design_check 0"
```

`ABI_TYPE_DESIGN_CHECK_SCRIPT` names the script when it is neither installed
with dali-core nor in a dali-core source tree beside the repository.

The build gives the script the packages below the repository where CMake
found them. That is also so for a package in a prefix that only
`CMAKE_PREFIX_PATH` names, where `pkg-config` does not look by itself. To run
the script by hand for such a build, add the `lib/pkgconfig` directory of that
prefix to `PKG_CONFIG_PATH`.

## Comparison With an Earlier Commit

In a git checkout the script also compares the working tree with an earlier
commit. It reports each of these that differs, and each that the earlier
commit has and the working tree has not. A report fails the check, with exit
status 1, and fails the build. Each check is named here with the rule of
[abi-safe-type-design.md](abi-safe-type-design.md) that it belongs to:

- `inline-change`, for the rule Keep Changeable Logic and Values Out of Public
  Headers: the definition of a function, a member function or a function
  template, the value of a variable or a static data member, a default member
  initializer, and the definition of a macro.
- `default-arg-change`, for the rule A Default Argument Value Is Permanent: the
  value of a default argument.
- `function-change`, for no rule but for what the introduction of the rule
  document takes as given, that the signatures of a released type do not
  change: a function that the headers declare without a body. The library
  exports it, and an application calls it by its name and signature.
- `enum-value-change`, for no rule either, but for the same reason: the value
  of an enumerator. An application that is already built has the value in its
  own code. An enumerator that is put before others changes their values, and
  those are reported.
- `member-change`, for the rule Do Not Expose Data Members of a Type That Can
  Grow: the layout of a class. That is its base classes and its data members,
  with their order, their types and the widths of bit-fields, and the
  alignment that is asked for with `alignas`, `packed` or `#pragma pack`.
- `property-index-change`, for the rule A Registered Property Keeps Its Index,
  Type and Accepted Values: the value of a property index, which is an
  enumerator of the `Property` struct of a class.
- `property-reg-change`, for the same rule: a property registration in a
  source file.
- `enum-string-change`, for the same rule: a string that a table in a source
  file gives to a value of an enum. A property that takes the name of an
  enumerator as a string looks the string up in such a table. The tables are
  those that `DALI_ENUM_TO_STRING_TABLE_BEGIN` begins, and the arrays of
  `Scripting::StringEnum`.
- `signal-name-change`, for no rule but for the same reason as
  `function-change`: the name that a source file registers a signal with. An
  application connects to the signal by that string.
- `action-name-change`, for no rule either: the name that a source file
  registers an action with.

The last four checks read the source files as text. The source files are the
`.cpp` files and the headers of the directories that the `public-api` and
`extension-api` directories are in, such as `dali/`: a table of enum strings
can be in a header as well.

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

A report names a function with its signature, in brackets. The types in it
are written as the compiler knows them, not as the header spells them: with
their namespace, without an alias, and with a template parameter named by its
place, as `type-parameter-0-0`. `noexcept` and the `const` of a parameter that
is passed by value are left out. The same function has the same signature
however the header writes it.

Comments and the layout of the source text are not compared. An inline
definition, a value and a default member initializer are compared as the code
they compile to, so these are not reported either: another name for a
parameter, brackets around what the order of the operators groups in the same
way, and the attributes `[[nodiscard]]`, `[[deprecated]]` and
`[[maybe_unused]]`. A definition that has `decltype(auto)` in it is the
exception: every change to its text is reported, because brackets around what
it returns change the type that `decltype(auto)` stands for. A default
argument of an inline function is reported as a `default-arg-change` alone.
What the earlier commit does not have is not reported: a new function, value,
default argument, enumerator, class, property index, registration, enum
string, signal or action.

The public headers of both are read. A `public-api` or `extension-api`
directory that only the earlier commit has is compared too, so what it
declared is reported as gone. The headers are compared when any header of the
repository differs from the earlier commit, a public one or not: a header that
a public header includes can give another type to what the public header
declares.

A report that ends in `is gone` is for one that the earlier commit has and
the working tree has not. The words after it say why:

- It was removed or renamed, or its function was given another signature.
- The body of the function, or the value of the variable, is not in the header
  any more: it moved to a `.cpp` file. Applications that are already built
  keep the old one, and the script does not read the new one.
- The function is `= default` or `= delete` now, or the library does not
  export it any more.

The file and the line of such a report are those of the earlier commit. A
class that is gone has one report, and what is in it has none. There is no
such report for these:

- A declaration that moved to another file. It is found there by its name and
  signature, and compared.
- A function whose signature is written in another way: with another name for
  the same type, or with `const` on a parameter that is passed by value. Its
  symbol is the same.
- A function that is `noexcept` now. Its symbol is the same, and applications
  that are already built call it as before.
- A function that the earlier commit does not give to applications: one with
  hidden visibility, such as `DALI_INTERNAL`, and one that is `= delete`.
- A default argument of a function that is gone. The report is for the
  function.
- A macro without a value, such as an include guard.
- A property registration, a table of enum strings, a signal or an action
  that moved to another source file, and a table under another name that has
  the same strings with the same values.

Each table of the earlier commit is compared with one table of the working
tree, and no two of them with the same one: the table of the same name in the
same file first, then one of that name in another file. So a table that is
removed is reported although another file has a table of its name, and two
tables that become one are reported as one table that is gone.

The name of a signal or an action is read when it is a string in the
registration, or a constant that the same file gives a string to. The string
of a table entry that is written as a pair, `{NAME, value}`, is read in the
same way. A name or a string that comes from another file is not compared.
That is also so when its constant moved to another file, such as a header: the
registration or the entry is not reported as gone, and another string for that
constant is not seen. When a file gives several strings to constants of one
name, the constant is the one of the namespace that is written in front of it,
or else the one of the innermost namespace or block that the registration or
the entry is in. When that does not tell which constant it is, the name or the
string is not compared.

Three changes to a function are reported although the function is still
there:

- A body that is new in a function the earlier commit declares without one.
  The report is an `inline-change` that ends in `is new`. The body moved from
  a `.cpp` file into the header, which the rule prohibits, and the library may
  not export the function any more. A body that replaces `= default` has the
  same report, and so has a value that is new in a variable the earlier
  commit declares without one.
- A function without a body that is `= default` now, or the reverse. The
  report is a `function-change`. The library may not export a function that is
  `= default` in the header. For a copy constructor, a move constructor or a
  destructor, the change can also change how an object of the class is passed
  to a function and returned from it.
- A function without a body that is not `noexcept` any more. The report is a
  `function-change`. Its symbol is the same, but applications that are already
  built were compiled to call a function that does not throw: an exception
  that leaves the function terminates them, or skips the cleanup of the
  caller.

The script cannot tell a change that breaks applications from one that does
not, such as a body that is written in another way with the same result, or a
change to a class that no release has. So every report fails, and a person
decides. Undo the change when it is to something already released, or when an
application built earlier would disagree with the new library. Any other
change stays a failure until the person who owns the API accepts it with an
entry of the baseline; see [Baseline](#baseline).

`--fail-on` names the comparison checks that fail, for a run in which the
others give warnings only. A line of a check that is left out has `warning:`
in it and does not change the exit status. It takes the names above in a list
separated by commas, `all` for every one of them, which is the default, or
`none`:

```sh
dali3-check-abi-safe-type-design --fail-on member-change                        # one check fails, the others warn
dali3-check-abi-safe-type-design --fail-on member-change,property-index-change  # several checks fail
dali3-check-abi-safe-type-design --fail-on none                                 # every comparison check warns
```

In the build, the CMake variable `ABI_TYPE_DESIGN_CHECK_FAIL_ON` takes the
same list. When it is empty, every comparison check fails the build:

```sh
cmake -DABI_TYPE_DESIGN_CHECK_FAIL_ON=member-change,property-index-change ...
cmake -DABI_TYPE_DESIGN_CHECK_FAIL_ON=none ...
```

The earlier commit is the one where the current branch left its upstream
branch, so every local commit and every uncommitted change is compared. When
the branch has no upstream, as on a detached `HEAD` or on a branch of a fork
that follows no branch, it is the previous commit: the earlier commits of the
branch are not compared, and the script says so in one line. Give the branch
its upstream with `git branch --set-upstream-to`, or name the commit: `--base`
names another commit, such as the tag of the last release; in the build, the
CMake variable `ABI_TYPE_DESIGN_CHECK_BASE` does. A commit that is named is
compared with as it is, also when it is on another branch: what a release
branch has and the current branch has not is reported as gone. When that
commit is not in the history of the current branch, the script says so in one
line. To leave out what changed on the other branch, name the commit where the
two parted, which `git merge-base HEAD <branch>` gives.

Nothing is compared where there is no git checkout, as in a GBS build. When a
git checkout has no commit to compare with, the script says so in one line and
the result is the one of the checks alone. That is also so when the commit
where the branch left its upstream is not in the checkout, as in a shallow
clone: the tip of the upstream branch is not compared with in its place.

The headers of the earlier commit are compiled against the packages that are
installed now. When they do not compile, as after a change that spans this
repository and one below it, they are compared as far as the compiler reads
them, and the script says so in one line with the first error. A declaration
of the earlier commit that an error is in is left out of the comparison, so a
change to it is not reported.

When `--fail-on` names a check, a comparison that cannot be made, or that is
incomplete because those headers do not compile, is an error with exit status
2, so that a check that was asked for does not pass without having compared.
The build passes the list to the script in a git checkout only, so
`ABI_TYPE_DESIGN_CHECK_FAIL_ON` has no effect on a GBS build.

The build runs the check again only when a public header, the baseline or the
script has changed, and it runs the checks that read the source files again
when a source file or the baseline has changed. Those checks need no
clang-query: `--source-checks only` runs them alone, and `--source-checks
skip` runs every check but them. A check that failed runs again in
every build until it passes, and so does one that could not compare with the
earlier commit, or not with all of it. A warning, of a check that `--fail-on`
leaves out, is printed in the build that follows the change and not in the
builds after it: run the script to see it again. A build that is configured
with another `ABI_TYPE_DESIGN_CHECK_BASE` or `ABI_TYPE_DESIGN_CHECK_FAIL_ON`
runs the check again. So does a build for which the earlier commit is another
one than for the build before it, as after a fetch, a rebase or a commit, or
when a branch that `ABI_TYPE_DESIGN_CHECK_BASE` names has moved: in a git
checkout every build reads again which commit it is. A public header, a
directory of public headers, a source file or the baseline that was added or
deleted makes its check run again as well, and so does a header that a public
header includes, of this repository or of an installed package: the check
lists the headers that it read, and every build asks the script whether one of
them has changed since. Every build also asks whether `pkg-config` gives other
compiler flags than the check had, as when the pkg-config file of a package
names another include directory.

## Baseline

Accepted findings are listed with their reason in
`scripts/abi-safe-type-design-baseline.txt` of each repository. An entry is a
recorded decision, or a type that was released before the rule. Do not add an
entry to make a new type pass. An entry that gives no reason, or whose reason
still starts with `TODO`, accepts nothing. An entry whose finding is gone is
reported as stale and must be removed in the same change.

An entry of a comparison check accepts one change, not a state of the headers.
It names one declaration: a function by its name and its signature, as the
report has them, so an entry accepts one function and not every function of
that name. It is added in the change that it accepts, and it counts only while
the earlier commit does not have it. Once that commit has the entry, the entry
accepts nothing, and the next change to the same declaration is reported
again. Such an entry is not stale and can be removed at any time. An entry
that the earlier commit does not have and that accepts nothing is stale. The
entry records the decision of the person who owns the API: do not add one to
make a change pass.

## Tests of the Script

When a check is changed, run the tests of the script in dali-core:

```sh
python3 -m unittest discover -s scripts/tests -v
```
