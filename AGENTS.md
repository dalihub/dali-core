# dali-core

This file is for coding agents that create or change files in this repository.

When the task is a review, or the task itself names the rules to apply, follow
the task. The rest of this file is for writing code.

## Before the First Edit

The headers under `dali/public-api/` are the binary interface that
applications are built against. The rules for designing a type in them are in
[rules/abi-safe-type-design.md](rules/abi-safe-type-design.md) and are
binding. How to run their check is in
[rules/running-abi-safe-type-design-check.md](rules/running-abi-safe-type-design-check.md).
dali-adaptor and dali-ui follow the same documents.

| The change | Read |
|---|---|
| Adds or changes a header under `dali/public-api/` | The whole of `rules/abi-safe-type-design.md` |
| Adds or changes a header under `dali/integration-api/` | The rules A Class That Owns a Resource Declares Its Copy Operations and Write the Special Member Functions by Kind of Class of `rules/abi-safe-type-design.md` |
| Adds a class whose destructor releases a member, in any directory | The rule A Class That Owns a Resource Declares Its Copy Operations of `rules/abi-safe-type-design.md` |
| Changes `scripts/check-abi-safe-type-design.py` or `build/tizen/abi-type-design-check.cmake`, or runs the check otherwise than this file says | The whole of `rules/running-abi-safe-type-design-check.md` |

Before the first edit, read what each row that matches the change names; a
change can match several rows. Before each later edit, find the rows that the
edit matches, and read what a row names when it was not read yet.

<!-- abi-rules: begin. Kept identical in the AGENTS.md of dali-core,
dali-adaptor and dali-ui: change the three together. -->
The rules of `abi-safe-type-design.md`, by title:

- A Class That Owns a Resource Declares Its Copy Operations
- Write the Special Member Functions by Kind of Class
- Do Not Put a Count or Last-Value Sentinel in a Public Enum
- Define an `ALL` Flag Only for a Closed Flag Set
- Give Every Class With Virtual Functions an Extension Slot
- Do Not Expose Data Members of a Type That Can Grow
- Keep Changeable Logic and Values Out of Public Headers
- A Default Argument Value Is Permanent
- Use Only the Compile-Time Part of the Standard Library in Public Headers
- A Registered Property Keeps Its Index, Type and Accepted Values

Besides these, the layout, the virtual functions and the signatures of a
released type do not change, and neither do the values of its enumerators:
applications that are already built depend on them. A title says what its
rule requires, not where it applies or what it allows. Read the rules as the
table above says before writing the code.
<!-- abi-rules: end -->

`docs/abi-safe-type-design.ko.md` and
`docs/running-abi-safe-type-design-check.ko.md` are translations of the two
documents for human readers, not rule documents. When a document changes,
change its translation too. When a rule title changes, change the list above
in the AGENTS.md of dali-core, dali-adaptor and dali-ui.

`docs/abi-safe-type-design-checks.ko.md` says what each check of the script
reports and what it leaves to review. When a check changes, change that
document too.

`docs/abi-safe-type-design-build-workflow.ko.md` describes the check as a
step of the build of dali-core, dali-adaptor and dali-ui, for human readers.
When the build hook, its options or what a spec file passes to it change,
change that document too.

`build/tizen/abi-type-design-check.cmake` is kept identical in dali-core,
dali-adaptor and dali-ui. When it changes here, change the other two copies.

## Before the Change Is Reported as Done

- When a header under `dali/public-api/` was added or changed, or a `.cpp`
  file or a header in which a property, a signal or an action is registered
  or a table of enum strings is written, run this from the root of this
  repository:

      scripts/check-abi-safe-type-design.py

  It needs clang-query 14 or newer; a versioned name such as `clang-query-18`
  is found too. The build runs the same check, so `make` fails on a finding as
  well. Act on its result as the next section says.
- When the script, a document under `rules/` or this file was changed, run
  the tests in `scripts/tests`: `python3 -m unittest discover -s scripts/tests`. They
  also check that the list of rule titles above is that of the rules, and
  that the two marked blocks of this file are those of dali-adaptor and
  dali-ui when they are checked out beside this repository.
- In the report, say whether the rule document was read and whether the check
  was run, with its result. Report a check that could not be run as not run,
  with the reason.

## The Result of the Type Design Check

<!-- abi-check: begin. Kept identical in the AGENTS.md of dali-core,
dali-adaptor and dali-ui: change the three together. -->
The change is done when the check exits with status 0 and prints no line with
`warning:`, or when each line that is left is a `-change` line that waits for
the person who owns the API. A result with findings ends with the rules, and
the sections of `running-abi-safe-type-design-check.md`, that its lines belong
to. Act on each line as follows:

- A line of a design check, such as `[owner-copy]` or `[std-type]`: read its
  rule if it was not read, and fix the header as the rule requires.
- A line whose name ends in `-change`, such as `[inline-change]`: the working
  tree differs from an earlier commit in something that applications already
  built depend on. Read its rule or section if it was not read. Undo the
  change when it is to something already released, or when an application
  built earlier would disagree with the new library. A build that sets
  `ABI_TYPE_DESIGN_CHECK_FAIL_ON` prints some of these lines with `warning:`
  and does not fail on them: treat them as lines that fail all the same.
- A `-change` line whose change is not undone: leave the check failing. In the
  report, name the line, why the change is needed and why it is safe. The
  person who owns the API decides.
- A `-change` line whose change that person has confirmed: add a line for it
  to `scripts/abi-safe-type-design-baseline.txt`, with the reason that person
  gave. The header of that file says how the line is written: its symbol is
  the name in the reported line, and for a function the signature in brackets
  as well.
- A line that says a baseline line is stale: remove that baseline line in the
  same change.
- A line that says the working tree was not compared with another commit, was
  compared with the previous commit only, or was compared incompletely because
  the headers of the earlier commit do not compile: repeat it in the report.

Do not:

- add a baseline line to make a new type pass a design check;
- add a baseline line for a `-change` line before the person who owns the API
  has confirmed the change, or without a reason: a line without a reason
  accepts nothing;
- pass `--fail-on` or set `ABI_TYPE_DESIGN_CHECK_FAIL_ON` to make the check
  pass.

What each `-change` name covers, and what `is gone` and `is new` at the end of
a line mean, is in the section Comparison With an Earlier Commit of
`running-abi-safe-type-design-check.md`. Read that document for a line that
this list does not cover.
<!-- abi-check: end -->
