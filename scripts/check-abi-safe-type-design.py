#!/usr/bin/env python3
"""Check the design-time ABI rules of public types (the ABI-safe type design rules).

Those rules are about how a public type is first written, so a comparison of
two builds of the library has nothing to report. This script parses every
public-api and extension-api header with clang-query and reports the cases
that can be decided from the source alone.

A finding that is a recorded decision, or that was already released when the
rule was written, is listed in the baseline file and is not reported again.

The rules apply to dali-core, dali-adaptor and dali-ui, and this script checks
each of them: run it from the root of the repository to check, or name the root
with --repo.
Each repository keeps its own baseline file, at the same path. dali-core
installs this script as dali<major>-check-abi-safe-type-design, so that the
repositories above it do not need the dali-core sources.

Nothing above needs a git checkout: the script reads the header files, and needs
clang-query and, for the packages below the checked repository, pkg-config.

In a git checkout the script also compares the working tree with the commit
the work started from: the inline code, the values, the default arguments, the
functions without a body, the values of the enumerators, the layout of the
classes and the property indices of the public headers, and the property
registrations, the enum strings and the names of the signals and the actions
of the source files. It reports each one that differs or is gone, and a body
or a value that is new in the header. Inline code and values are compared as
the code they compile to, not as they are written. Applications that are
already built depend on them, so each one fails the check until a person
accepts it: with a line of the baseline file that is added together with the
change and gives the reason. Such a line accepts the change only while the
commit to compare with does not have the line, and it names one declaration: a
function by its name and its signature. --fail-on names the comparison checks
that fail, when the others are to give warnings only.
"""

import argparse
import hashlib
import json
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from collections import defaultdict, namedtuple
from pathlib import Path

RULES_DOCUMENT = "rules/abi-safe-type-design.md"
# How to run the check. A check that belongs to no rule belongs to a section of it.
CHECK_DOCUMENT = "rules/running-abi-safe-type-design-check.md"
DEFAULT_BASELINE = "scripts/abi-safe-type-design-baseline.txt"
DEFAULT_PKG_CONFIG_MODULES = ("dali3-core", "dali3-adaptor")
# The matchers below need clang-query 14: an older one rejects them.
MINIMUM_CLANG_QUERY_VERSION = 14
CLANG_QUERY_NAMES = ("clang-query",) + tuple(
    "clang-query-%d" % version for version in range(22, MINIMUM_CLANG_QUERY_VERSION - 1, -1)
)
CLANG_QUERY_VERSION = re.compile(r"\bversion (\d+)")
API_DIRECTORY_NAMES = ("public-api", "extension-api")

EXIT_OK = 0
EXIT_FINDINGS = 1
EXIT_ERROR = 2

# Check id -> name of the rule in RULES_DOCUMENT.
CHECKS = {
    "owner-copy": "A Class That Owns a Resource Declares Its Copy Operations",
    "special-members": "Write the Special Member Functions by Kind of Class",
    "move-noexcept": "Write the Special Member Functions by Kind of Class",
    "enum-sentinel": "Do Not Put a Count or Last-Value Sentinel in a Public Enum",
    "all-flag": "Define an `ALL` Flag Only for a Closed Flag Set",
    "extension-slot": "Give Every Class With Virtual Functions an Extension Slot",
    "std-type": "Use Only the Compile-Time Part of the Standard Library in Public Headers",
    "std-include": "Use Only the Compile-Time Part of the Standard Library in Public Headers",
}

# Checks that compare the working tree with another commit, so they run in a
# git checkout only. What they report fails, or is a warning when --fail-on
# leaves the check out. A line of the baseline accepts it for one change.
COMPARISON_CHECKS = {
    "inline-change": "Keep Changeable Logic and Values Out of Public Headers",
    "default-arg-change": "A Default Argument Value Is Permanent",
    # Not rules of RULES_DOCUMENT: what its introduction takes as given, described in a section of CHECK_DOCUMENT.
    "function-change": "Comparison With an Earlier Commit",
    "enum-value-change": "Comparison With an Earlier Commit",
    "member-change": "Do Not Expose Data Members of a Type That Can Grow",
    "property-index-change": "A Registered Property Keeps Its Index, Type and Accepted Values",
    "property-reg-change": "A Registered Property Keeps Its Index, Type and Accepted Values",
    "enum-string-change": "A Registered Property Keeps Its Index, Type and Accepted Values",
    "signal-name-change": "Comparison With an Earlier Commit",
    "action-name-change": "Comparison With an Earlier Commit",
}
# Names in COMPARISON_CHECKS that are sections of CHECK_DOCUMENT, not rules of RULES_DOCUMENT.
CHECK_DOCUMENT_SECTIONS = frozenset({"Comparison With an Earlier Commit"})
# The comparison checks that read the source files as text, the .cpp files and
# the headers beside them: they need no clang-query.
SOURCE_CHECKS = frozenset({"property-reg-change", "enum-string-change", "signal-name-change", "action-name-change"})

# Standard headers a public header may include: the compile-time part of the
# C++ library, and the C library, whose ABI is stable.
ALLOWED_STANDARD_HEADERS = frozenset(
    """
    cstddef cstdint initializer_list limits new type_traits utility
    cassert cctype cerrno cfloat cinttypes climits cmath cstdarg cstdio cstdlib cstring ctime
    """.split()
)

SENTINEL_NAME = re.compile(r"^(?:(?:[A-Z0-9]+_)*(?:COUNT|LAST|MAX)|NUM(?:BER)?_OF_[A-Z0-9_]+)$")
VALID_RANGE_NAME = re.compile(r"^(?:FIRST|LAST)_VALID(?:_[A-Z0-9_]+)?$")
ALL_FLAG_NAME = re.compile(r"^ALL(?:_(?:FLAGS|BITS|MASK))?$")
EXTENSION_GETTER_NAME = re.compile(r"^Get[A-Za-z0-9]*Extension$")
BANNER_TEXT = "ABI-frozen virtual API."

Node = namedtuple("Node", "kind path line column name type_name")
# named says that --header-dir gave the directories. read is the set of the
# headers that clang read, which each run of clang-query adds to.
Sources = namedtuple("Sources", "repo directories headers compile_flags named read")
Finding = namedtuple("Finding", "check path line symbol message")
# A bound node of a run with the dump and the print output: its dump lines start with the header.
Bound = namedtuple("Bound", "node text dump")


class CheckError(Exception):
    """The check could not be run; this is not a finding."""


class CompileError(CheckError):
    """The headers do not compile. errors has the lines of the compiler that say why."""

    def __init__(self, errors):
        super().__init__(
            "the headers do not compile, so the result would be incomplete:\n  %s\n"
            "Pass the missing include paths or definitions with --extra-arg." % "\n  ".join(errors[:15])
        )
        self.errors = errors


# ---------------------------------------------------------------------------
# clang-query
# ---------------------------------------------------------------------------

DUMP_HEADER = re.compile(r"^(\w+) 0x[0-9a-f]+ (?:parent 0x[0-9a-f]+ )?(?:prev 0x[0-9a-f]+ )?<(.*?)> ?(.*)$")
DUMP_BEGIN = re.compile(r"^(.+?):(\d+):(\d+)")
# The end of the source range: on another line, or in another file. An end on the same line has "col:" alone.
DUMP_END = re.compile(r", (?:line:(\d+):(\d+)|(.+?):(\d+):(\d+))$")
DUMP_END_COLUMN = re.compile(r", col:(\d+)$")
# A line of the compiler that says where an error is.
ERROR_PLACE = re.compile(r"^(.+?):(\d+):\d+: (?:fatal )?error: ")
# The error for an include that is not found. Behind it clang says no other
# error, though it reads on: the header is then read as an empty file, and the
# headers are read again. Each one costs a run, so there is a limit.
MISSING_HEADER = re.compile(r"fatal error: '([^']+)' file not found")
# A line that clang prints for -H: a dot for each level of inclusion, and the header it read.
HEADER_READ = re.compile(r"^\.+ (.+)$")
# The line of a stamp file that has the compiler flags of its run.
STAMP_FLAGS = "flags "
MISSING_HEADER_LIMIT = 8
DUMP_NAME_PREFIX = re.compile(r"^(?:line:\d+:\d+|col:\d+|\S+:\d+:\d+)$")
DUMP_FLAG_WORDS = frozenset(
    "implicit referenced used invalid constexpr consteval friend friend_undeclared "
    "inline static extern mutable class struct union".split()
)
# The first line of the dump of what has no place in the source, such as a type.
DUMP_WITHOUT_PLACE = re.compile(r"^\w+ 0x[0-9a-f]+ ")
MATCH_COUNT = re.compile(r"^\d+ match(?:es)?\.$")
BINDING = re.compile(r'^Binding for "(\w+)":$')


def regex_literal(text):
    """Quote text for a POSIX regex inside a clang-query string, without backslashes."""
    return "".join(character if character.isalnum() or character in "/_-" else "[%s]" % character for character in text)


def parse_dump_header(line):
    match = DUMP_HEADER.match(line)
    if not match:
        return None
    kind, source_range, rest = match.groups()
    begin = DUMP_BEGIN.match(source_range)
    path, line_number, column = (begin.group(1), int(begin.group(2)), int(begin.group(3))) if begin else ("", 0, 0)

    words = rest.split(" ")
    if words and DUMP_NAME_PREFIX.match(words[0]):
        words = words[1:]
    while words and words[0] in DUMP_FLAG_WORDS:
        words = words[1:]
    name = words[0] if words and not words[0].startswith("'") and words[0] != "definition" else ""
    if name == "operator" or name.count("<") > name.count(">"):
        # A name with spaces, such as 'operator bool' or 'Pair<T, U>': it ends where the type begins.
        for index, word in enumerate(words):
            if word.startswith("'"):
                name = " ".join(words[:index])
                break
    type_match = re.search(r"'([^']*)'", rest)
    return Node(kind, path, line_number, column, name, type_match.group(1) if type_match else "")


def range_end(bound):
    """(line, column) where the last token of a dumped declaration begins."""
    node = bound.node
    header = DUMP_HEADER.match(bound.dump[0]) if bound.dump else None
    if header is None:
        return (node.line, node.column)
    end = DUMP_END.search(header.group(2))
    if end is None:
        column = DUMP_END_COLUMN.search(header.group(2))
        return (node.line, int(column.group(1)) if column else node.column)
    if end.group(1):
        return (int(end.group(1)), int(end.group(2)))
    # An end in another file is the end of a macro: the declaration is taken to end where it begins.
    return (int(end.group(4)), int(end.group(5))) if end.group(3) == node.path else (node.line, node.column)


def error_lines(errors):
    """{path: {line}} for the lines of the compiler in errors that name a place."""
    lines = {}
    for error in errors:
        place = ERROR_PLACE.match(error)
        if place:
            lines.setdefault(place.group(1), set()).add(int(place.group(2)))
    return lines


def parse_query_output(output, query_count):
    """Return, for each query in order, its matches as {binding name: Node}."""
    results = []
    matches = []
    current = None
    pending_binding = None
    for line in output.splitlines():
        if pending_binding is not None:
            node = parse_dump_header(line)
            if node is None:
                raise CheckError("cannot read the clang-query output line: %s" % line)
            current[pending_binding] = node
            pending_binding = None
            continue
        if line.startswith("Match #"):
            current = {}
            matches.append(current)
            continue
        binding = BINDING.match(line)
        if binding and current is not None:
            pending_binding = binding.group(1)
            continue
        if MATCH_COUNT.match(line):
            results.append(matches)
            matches = []
            current = None
    if len(results) != query_count:
        raise CheckError(
            "clang-query answered %d of %d queries; its output starts with:\n%s"
            % (len(results), query_count, "\n".join(output.splitlines()[:20]))
        )
    return results


def parse_printed_output(output, query_count):
    """Return, for each query in order, its matches as {binding name: Bound}.

    For clang-query runs with both the dump and the print output: every binding
    comes twice, as the source text clang prints for the node and as its dump.
    """
    results = []
    matches = []
    blocks = None

    def close_match():
        if blocks is None:
            return
        nodes = {}
        texts = {}
        for name, lines in blocks:
            node = parse_dump_header(lines[0]) if lines else None
            if node is not None:
                nodes[name] = (node, lines)
            elif not (lines and DUMP_WITHOUT_PLACE.match(lines[0])):
                texts[name] = "\n".join(lines).strip()
        match = {name: Bound(node, texts.get(name, ""), lines) for name, (node, lines) in nodes.items()}
        # What is not a declaration or an expression, such as a type, has its printed text only.
        match.update((name, Bound(None, text, [])) for name, text in texts.items() if name not in nodes)
        matches.append(match)

    for line in output.splitlines():
        # Most lines are lines of a dump: only a line that can be one of the others is looked at.
        first = line[:1]
        if first == "M" and line.startswith("Match #"):
            close_match()
            blocks = []
            continue
        binding = BINDING.match(line) if first == "B" else None
        if binding and blocks is not None:
            blocks.append((binding.group(1), []))
            continue
        if first.isdigit() and MATCH_COUNT.match(line):
            close_match()
            results.append(matches)
            matches = []
            blocks = None
            continue
        if blocks:
            blocks[-1][1].append(line)
    if len(results) != query_count:
        raise CheckError(
            "clang-query answered %d of %d queries; its output starts with:\n%s"
            % (len(results), query_count, "\n".join(output.splitlines()[:20]))
        )
    return results


def clang_query_version(clang_query):
    """Major version of a clang-query, or None when its --version output does not say.

    Raises CheckError when --version cannot be run or fails: such a program,
    as one whose shared library is gone, cannot run the queries either.
    """
    try:
        result = subprocess.run([clang_query, "--version"], capture_output=True, text=True, check=False)
    except OSError as error:
        raise CheckError("%s --version failed with %s" % (clang_query, error.strerror or error))
    if result.returncode != 0:
        raise CheckError("%s --version failed with status %d" % (clang_query, result.returncode))
    match = CLANG_QUERY_VERSION.search(result.stdout)
    return int(match.group(1)) if match else None


def find_clang_query(requested):
    """The requested clang-query, or the first one on PATH that runs and is new enough."""
    unusable = []
    for name in [requested] if requested else CLANG_QUERY_NAMES:
        if shutil.which(name) is None:
            continue
        try:
            version = clang_query_version(name)
        except CheckError as error:
            unusable.append(str(error))
            continue
        if version is None or version >= MINIMUM_CLANG_QUERY_VERSION:
            return name
        unusable.append("%s is version %d" % (name, version))
    if unusable:
        raise CheckError(
            "clang-query %d or newer is needed, but %s" % (MINIMUM_CLANG_QUERY_VERSION, ", ".join(unusable))
        )
    if requested:
        raise CheckError("clang-query was not found: %s" % requested)
    raise CheckError("clang-query was not found; install it or pass --clang-query")


def pkg_config_flags(modules):
    """Include flags of the modules that pkg-config knows; the rest are skipped."""
    if not modules or shutil.which("pkg-config") is None:
        return []
    flags = []
    for module in modules:
        result = subprocess.run(["pkg-config", "--cflags", module], capture_output=True, text=True, check=False)
        if result.returncode == 0:
            # pkg-config writes a space of a path with a backslash before it.
            flags += shlex.split(result.stdout)
    return flags


def run_clang_query(
    clang_query, matchers, headers, include_roots, compile_flags, settings=("set output dump",), errors=None, read=None
):
    """Run the matchers over one source that includes every header; return what clang-query printed.

    The headers that clang read, those that the headers include as well, are
    added to the set read.

    Headers that do not compile raise CompileError. With a list as errors they
    are read as far as clang reads them, and the lines of the compiler are
    added to the list: what a line with an error declares may be missing from
    the result, or be there in another form. An include that is not found is
    read as an empty file, so that clang goes on to say the errors that follow
    from it. When it still stops at an error, CompileError is raised.
    """
    with tempfile.TemporaryDirectory(prefix="abi-type-design-") as directory:
        source = Path(directory) / "all-headers.cpp"
        source.write_text("".join("#include <%s>\n" % header for header in headers))
        query_file = Path(directory) / "queries.txt"
        query_file.write_text(
            "set bind-root false\n"
            + "".join(setting + "\n" for setting in settings)
            + "".join("match %s\n" % matcher for matcher in matchers)
        )
        command = [clang_query, "-f", str(query_file), str(source), "--", "-x", "c++", "-std=c++17", "-w", "-H"]
        if errors is not None:
            # clang stops reading at its limit of errors.
            command.append("-ferror-limit=0")
        command += ["-I" + str(root) for root in include_roots] + compile_flags
        missing = []
        if errors is not None:
            # The empty files are looked for last, behind every directory that has a header.
            stubs = (Path(directory) / "missing").resolve()
            command += ["-idirafter", str(stubs)]
        while True:
            result = subprocess.run(command, capture_output=True, text=True, errors="replace", check=False)
            fatal = MISSING_HEADER.search(result.stderr) if errors is not None else None
            stub = (stubs / fatal.group(1)).resolve() if fatal else None
            if stub is None or stub.exists() or stubs not in stub.parents or len(missing) == MISSING_HEADER_LIMIT:
                break
            missing += [line for line in result.stderr.splitlines() if MISSING_HEADER.search(line)][:1]
            stub.parent.mkdir(parents=True, exist_ok=True)
            stub.write_text("")

    # Compiler diagnostics go to stderr, and so do the lines of -H. stdout is
    # the AST dump, where a string literal of the checked code may contain the
    # same words.
    diagnostics = []
    for line in result.stderr.splitlines():
        header = HEADER_READ.match(line)
        if header is None:
            diagnostics.append(line)
        elif read is not None:
            read.add(str(Path(header.group(1)).absolute()))
    found = [line for line in diagnostics if re.search(r"\berror: |Error while processing", line)]
    query_errors = [line for line in result.stdout.splitlines() if re.match(r"^\d+:\d+: ", line)]
    found = missing + found
    stopped = any(" fatal error: " in line for line in found[len(missing) :])
    if found and (errors is None or stopped or (result.returncode != 0 and not query_errors)):
        raise CompileError(found)
    if query_errors or result.returncode != 0:
        raise CheckError("clang-query rejected a query:\n  %s" % "\n  ".join(query_errors or diagnostics))
    if found:
        errors += found
    return result.stdout


# ---------------------------------------------------------------------------
# Queries
# ---------------------------------------------------------------------------

STD_RECORD = (
    "hasUnqualifiedDesugaredType(recordType(hasDeclaration("
    'cxxRecordDecl(isInStdNamespace(), unless(hasName("initializer_list"))))))'
)
# Each alternative is wrapped in qualType(): anyOf() of a Type matcher and
# QualType matchers is accepted by clang-query but never matches the first.
STD_TYPE = "qualType(anyOf(qualType(%s), references(qualType(%s)), pointsTo(qualType(%s))))" % ((STD_RECORD,) * 3)
CLASS_ID = 'has(cxxRecordDecl(isImplicit()).bind("id"))'
COPY_CONSTRUCTOR = "cxxConstructorDecl(isCopyConstructor(), unless(isImplicit())%s)"
COPY_ASSIGNMENT = "cxxMethodDecl(isCopyAssignmentOperator(), unless(isImplicit())%s)"

# Facts about a class: name -> matcher fragment that is true for the class.
CLASS_FACTS = {
    "any": "",
    "destructor": "has(cxxDestructorDecl(unless(isImplicit())))",
    "destructor_written": "has(cxxDestructorDecl(unless(isImplicit()), unless(isDefaulted())))",
    "copy_constructor": "has(%s)" % (COPY_CONSTRUCTOR % ""),
    "copy_constructor_deleted": "has(%s)" % (COPY_CONSTRUCTOR % ", isDeleted()"),
    "copy_constructor_defaulted": "has(%s)" % (COPY_CONSTRUCTOR % ", isDefaulted()"),
    "copy_assignment": "has(%s)" % (COPY_ASSIGNMENT % ""),
    "copy_assignment_defaulted": "has(%s)" % (COPY_ASSIGNMENT % ", isDefaulted()"),
    "move_constructor": "has(cxxConstructorDecl(isMoveConstructor(), unless(isImplicit())))",
    "move_assignment": "has(cxxMethodDecl(isMoveAssignmentOperator(), unless(isImplicit())))",
    "noncopyable_base": "isDerivedFrom(cxxRecordDecl(has(cxxConstructorDecl(isCopyConstructor(), "
    "anyOf(isDeleted(), isPrivate())))))",
    "pointer_member": "has(fieldDecl(hasType(pointerType())))",
    "virtual": "has(cxxMethodDecl(isVirtual(), unless(isImplicit())))",
    "new_virtual": "has(cxxMethodDecl(isVirtual(), unless(isImplicit()), unless(isOverride()), "
    "unless(cxxDestructorDecl())))",
    "handle": 'isDerivedFrom(hasName("::Dali::BaseHandle"))',
    "ref_object": 'isDerivedFrom(hasName("::Dali::RefObject"))',
    "std_base": "hasDirectBase(hasType(%s))" % STD_TYPE,
}


def build_queries(scope_regex, extension_regex):
    """Return {query name: matcher}. Every matcher binds the nodes the checks read."""
    in_scope = 'isExpansionInFileMatching("%s")' % scope_regex
    in_extension = 'isExpansionInFileMatching("%s")' % extension_regex
    of_class = "ofClass(cxxRecordDecl(unless(isTemplateInstantiation()), %s))" % CLASS_ID

    queries = {}
    for fact, fragment in CLASS_FACTS.items():
        queries["class:" + fact] = (
            "cxxRecordDecl(isDefinition(), %s, unless(isImplicit()), unless(isLambda()), "
            "unless(isTemplateInstantiation())%s, %s)" % (in_scope, ", " + fragment if fragment else "", CLASS_ID)
        )

    method = "(%s, unless(isImplicit()), %%s%s)" % (in_scope, of_class)
    queries["new_virtual_methods"] = (
        "cxxMethodDecl" + method % "isVirtual(), unless(isOverride()), unless(cxxDestructorDecl()), "
    ) + '.bind("m")'
    queries["destructor_in_header"] = ("cxxDestructorDecl" + method % "isDefinition(), ") + '.bind("m")'
    queries["throwing_move_constructor"] = (
        "cxxConstructorDecl" + method % "isMoveConstructor(), unless(isDeleted()), unless(isNoThrow()), "
    ) + '.bind("m")'
    queries["throwing_move_assignment"] = (
        "cxxMethodDecl" + method % "isMoveAssignmentOperator(), unless(isDeleted()), unless(isNoThrow()), "
    ) + '.bind("m")'
    queries["nested_extension"] = (
        'cxxRecordDecl(%s, hasName("Extension"), hasParent(cxxRecordDecl(%s))).bind("x")' % (in_extension, CLASS_ID)
    )

    enumerator = "enumConstantDecl(%s%%s)" % in_scope
    queries["enumerators"] = enumerator % "" + '.bind("k")'
    queries["enumerator_initializer"] = enumerator % ", has(expr())" + '.bind("k")'
    queries["enumerator_literal"] = enumerator % ", hasDescendant(integerLiteral())" + '.bind("k")'
    queries["enumerator_zero"] = (
        enumerator % ", has(expr(ignoringImplicit(integerLiteral(equals(0)))))" + '.bind("k")'
    )
    queries["enumerator_complement"] = (
        enumerator % ', hasDescendant(unaryOperator(hasOperatorName("~")))' + '.bind("k")'
    )
    queries["enumerator_references"] = (
        enumerator % ', forEachDescendant(declRefExpr(to(enumConstantDecl().bind("ref"))))' + '.bind("k")'
    )

    queries["std_member"] = 'fieldDecl(%s, hasType(%s)).bind("d")' % (in_scope, STD_TYPE)
    queries["std_signature"] = (
        "functionDecl(%s, unless(isImplicit()), unless(isTemplateInstantiation()), "
        'anyOf(returns(%s), hasAnyParameter(hasType(%s)))).bind("d")' % (in_scope, STD_TYPE, STD_TYPE)
    )
    queries["std_variable"] = (
        "varDecl(%s, unless(parmVarDecl()), unless(isTemplateInstantiation()), "
        'hasType(%s)).bind("d")' % (in_scope, STD_TYPE)
    )
    return queries


# ---------------------------------------------------------------------------
# Checks
# ---------------------------------------------------------------------------


def location(node):
    return (node.path, node.line, node.column)


def names_joined(names):
    return ", ".join(names[:-1]) + (" and " if len(names) > 1 else "") + names[-1]


class Checker:
    def __init__(self, repo, results):
        self.repo = repo
        self.results = results
        self.findings = []
        self.classes = {location(match["id"]): match["id"] for match in results["class:any"]}
        self.facts = defaultdict(set)
        for name in CLASS_FACTS:
            for match in results["class:" + name]:
                self.facts[location(match["id"])].add(name)

    def relative(self, path):
        try:
            return Path(path).resolve().relative_to(self.repo).as_posix()
        except ValueError:
            return path

    def report(self, check, node, symbol, message):
        self.findings.append(Finding(check, self.relative(node.path), node.line, symbol, message))

    def methods_by_class(self, query):
        methods = defaultdict(list)
        for match in self.results[query]:
            methods[location(match["id"])].append(match["m"])
        return methods

    # -- rules 1 and 2 ------------------------------------------------------

    def check_special_members(self):
        destructors_in_header = self.methods_by_class("destructor_in_header")
        for key, node in sorted(self.classes.items()):
            facts = self.facts[key]
            copy = [fact in facts for fact in ("copy_constructor", "copy_assignment")]
            move = [fact in facts for fact in ("move_constructor", "move_assignment")]
            missing_copy = [
                text
                for text, declared in zip(("the copy constructor", "the copy assignment operator"), copy)
                if not declared
            ]
            missing_move = [
                text
                for text, declared in zip(("the move constructor", "the move assignment operator"), move)
                if not declared
            ]
            owner = "destructor_written" in facts and "pointer_member" in facts
            copyable_by_base = "noncopyable_base" not in facts
            # A declared move operation makes the compiler delete the copy operations
            # that are not declared, so no copy is generated.
            generated_copy = missing_copy and not any(move)

            if owner and copyable_by_base and generated_copy:
                self.report(
                    "owner-copy",
                    node,
                    node.name,
                    "%s has a destructor and a raw pointer member, but leaves %s to the compiler; "
                    "the generated copy releases the same object twice" % (node.name, names_joined(missing_copy)),
                )
            elif owner and ({"copy_constructor_defaulted", "copy_assignment_defaulted"} & facts):
                self.report(
                    "owner-copy",
                    node,
                    node.name,
                    "%s has a destructor and a raw pointer member, but defaults its copy operations" % node.name,
                )
            elif "handle" in facts:
                missing = missing_copy + missing_move + ([] if "destructor" in facts else ["the destructor"])
                if missing:
                    self.report(
                        "special-members",
                        node,
                        node.name,
                        "handle class %s does not declare %s" % (node.name, names_joined(missing)),
                    )
                if destructors_in_header.get(key):
                    self.report(
                        "special-members",
                        node,
                        node.name + "::~" + node.name,
                        "handle class %s defines its destructor in the header; define it in the .cpp file"
                        % node.name,
                    )
            elif (
                ("virtual" in facts or "ref_object" in facts)
                and copyable_by_base
                and "copy_constructor_deleted" not in facts
            ):
                self.report(
                    "special-members",
                    node,
                    node.name,
                    "%s %s but can be copied; delete its copy constructor and copy assignment operator"
                    % (node.name, "has virtual functions" if "virtual" in facts else "is a RefObject"),
                )
            elif "destructor" in facts and copyable_by_base and missing_copy:
                self.report(
                    "special-members",
                    node,
                    node.name,
                    "%s declares a destructor but leaves %s to the compiler" % (node.name, names_joined(missing_copy)),
                )
            elif "destructor" in facts and all(copy) and "copy_constructor_deleted" not in facts and missing_move:
                self.report(
                    "special-members",
                    node,
                    node.name,
                    "%s declares a destructor and copy operations but leaves %s to the compiler"
                    % (node.name, names_joined(missing_move)),
                )
            elif any(copy) and not all(copy):
                self.report(
                    "special-members",
                    node,
                    node.name,
                    "%s declares only one copy operation; %s is left to the compiler" % (node.name, missing_copy[0]),
                )
            elif any(move) and not all(move):
                self.report(
                    "special-members",
                    node,
                    node.name,
                    "%s declares only one move operation; %s is left to the compiler" % (node.name, missing_move[0]),
                )

    def check_move_noexcept(self):
        for query, text in (
            ("throwing_move_constructor", "move constructor"),
            ("throwing_move_assignment", "move assignment operator"),
        ):
            for match in self.results[query]:
                owner = match["id"].name
                self.report(
                    "move-noexcept",
                    match["m"],
                    "%s::%s" % (owner, match["m"].name),
                    "the %s of %s is not declared noexcept" % (text, owner),
                )

    # -- rule 3 -------------------------------------------------------------

    def enumerators_by_enum(self):
        enums = defaultdict(list)
        for match in self.results["enumerators"]:
            node = match["k"]
            enums[(node.path, node.type_name)].append(node)
        for nodes in enums.values():
            nodes.sort(key=location)
        return enums

    def enumerator_references(self):
        references = defaultdict(set)
        for match in self.results["enumerator_references"]:
            references[location(match["k"])].add(location(match["ref"]))
        return references

    @staticmethod
    def enumerator_symbol(node):
        enum_name = node.type_name.split("::")[-1]
        return "%s::%s" % (enum_name, node.name) if re.match(r"^\w+$", enum_name) else node.name

    def check_enum_sentinel(self):
        with_initializer = {location(match["k"]) for match in self.results["enumerator_initializer"]}
        references = self.enumerator_references()
        for nodes in self.enumerators_by_enum().values():
            for index, node in enumerate(nodes):
                symbol = self.enumerator_symbol(node)
                if VALID_RANGE_NAME.match(node.name):
                    self.report("enum-sentinel", node, symbol, "%s marks the range of valid values of the enum" % symbol)
                    continue
                if not SENTINEL_NAME.match(node.name) or index != len(nodes) - 1 or index == 0:
                    continue
                key = location(node)
                follows_previous = key not in with_initializer or location(nodes[index - 1]) in references[key]
                if follows_previous:
                    self.report(
                        "enum-sentinel",
                        node,
                        symbol,
                        "%s is the last enumerator and its value follows the one before it, "
                        "so it changes when an enumerator is added" % symbol,
                    )

    # -- rule 4 -------------------------------------------------------------

    def check_all_flag(self):
        with_initializer = {location(match["k"]) for match in self.results["enumerator_initializer"]}
        with_literal = {location(match["k"]) for match in self.results["enumerator_literal"]}
        with_complement = {location(match["k"]) for match in self.results["enumerator_complement"]}
        zero = {location(match["k"]) for match in self.results["enumerator_zero"]}
        references = self.enumerator_references()
        for nodes in self.enumerators_by_enum().values():
            for node in nodes:
                if not ALL_FLAG_NAME.match(node.name):
                    continue
                key = location(node)
                symbol = self.enumerator_symbol(node)
                if key not in with_initializer or key in with_literal or key in with_complement:
                    self.report(
                        "all-flag",
                        node,
                        symbol,
                        "%s is not defined as the OR of named flags only; a literal or ~ can set a bit "
                        "that no named flag owns" % symbol,
                    )
                    continue
                covered = set()
                pending = [key]
                while pending:
                    current = pending.pop()
                    if current not in covered:
                        covered.add(current)
                        pending += references[current]
                missing = [
                    other.name for other in nodes if location(other) not in covered and location(other) not in zero
                ]
                if missing:
                    self.report(
                        "all-flag",
                        node,
                        symbol,
                        "%s does not include %s; record the decision if the set grew after %s was released"
                        % (symbol, names_joined(missing), node.name),
                    )

    # -- rule 5 -------------------------------------------------------------

    def check_extension_slot(self):
        new_virtual_methods = self.methods_by_class("new_virtual_methods")
        for key, node in sorted(self.classes.items()):
            if "new_virtual" not in self.facts[key]:
                continue
            methods = sorted(new_virtual_methods.get(key, []), key=location)
            getters = [method for method in methods if EXTENSION_GETTER_NAME.match(method.name)]
            if not getters:
                self.report(
                    "extension-slot",
                    node,
                    node.name,
                    "%s adds virtual functions but has no extension slot (virtual <Type>* Get...Extension())"
                    % node.name,
                )
                continue
            getter = getters[-1]
            for method in methods:
                if location(method) > location(getter):
                    self.report(
                        "extension-slot",
                        method,
                        "%s::%s" % (node.name, method.name),
                        "virtual function %s is declared after the extension function %s of %s"
                        % (method.name, getter.name, node.name),
                    )
            if not self.banner_before(node, methods[0]):
                self.report(
                    "extension-slot",
                    node,
                    node.name + "::banner",
                    "%s has no '%s' banner before its first virtual function" % (node.name, BANNER_TEXT),
                )
        for match in self.results["nested_extension"]:
            owner = match["id"].name
            self.report(
                "extension-slot",
                match["x"],
                owner + "::Extension",
                "nested class Extension of %s hides the Extension namespace in every derived class; "
                "name it after the class" % owner,
            )

    def banner_before(self, class_node, first_virtual):
        try:
            lines = Path(class_node.path).read_text(errors="replace").splitlines()
        except OSError:
            return True
        return any(BANNER_TEXT in line for line in lines[class_node.line - 1 : first_virtual.line - 1])

    # -- rule 9 -------------------------------------------------------------

    def check_std_type(self):
        for query, text in (
            ("std_member", "data member %s has a standard library type"),
            ("std_signature", "function %s has a standard library type in its signature"),
            ("std_variable", "variable %s has a standard library type"),
        ):
            for match in self.results[query]:
                node = match["d"]
                self.report("std-type", node, node.name, (text % node.name) + " (%s)" % node.type_name)
        for key, node in sorted(self.classes.items()):
            if "std_base" in self.facts[key]:
                self.report("std-type", node, node.name, "%s derives from a standard library type" % node.name)

    def check_std_include(self, headers):
        include = re.compile(r"^\s*#\s*include\s*<([^>]+)>")
        for header in headers:
            for number, line in enumerate((self.repo / header).read_text(errors="replace").splitlines(), 1):
                match = include.match(line)
                if not match:
                    continue
                name = match.group(1).strip()
                if "/" in name or "." in name or name in ALLOWED_STANDARD_HEADERS:
                    continue
                self.findings.append(
                    Finding(
                        "std-include",
                        header,
                        number,
                        "<%s>" % name,
                        "<%s> is not part of the compile-time standard library or the C library" % name,
                    )
                )


# ---------------------------------------------------------------------------
# What differs from another commit (the comparison checks)
# ---------------------------------------------------------------------------

# Query name -> what the warning calls the declaration.
CHANGE_QUERIES = {
    "method": "inline definition",
    "function": "inline definition",
    "static_member": "value",
    "variable": "value",
    "member_initializer": "default member initializer",
    "default_of_method": "default argument",
    "default_of_function": "default argument",
    "class": "member layout",
    "field": "member layout",
    "bit_field": "member layout",
    "property_index": "property index",
    "enumerator": "enum value",
    "declared": "function",
    "declared_variable": "variable",
    "namespace": "namespace",
}
# What the warning calls the declaration -> the check the warning belongs to.
CHANGE_CHECKS = {
    "inline definition": "inline-change",
    "value": "inline-change",
    "default member initializer": "inline-change",
    "macro": "inline-change",
    "default argument": "default-arg-change",
    "function": "function-change",
    "member layout": "member-change",
    "property index": "property-index-change",
    "enum value": "enum-value-change",
}
# What the summary calls the warnings of each check.
CHANGE_SUMMARIES = (
    ("inline-change", "inline definition(s) or value(s)"),
    ("default-arg-change", "default argument(s)"),
    ("function-change", "function(s)"),
    ("enum-value-change", "enumerator value(s)"),
    ("member-change", "member layout(s)"),
    ("property-index-change", "property index(es)"),
    ("property-reg-change", "property registration(s)"),
    ("enum-string-change", "enum string(s)"),
    ("signal-name-change", "signal name(s)"),
    ("action-name-change", "action name(s)"),
)
BASE_FILE_SUFFIXES = (".h", ".hpp", ".inl")
# The files that the SOURCE_CHECKS read. A header can have a table of enum
# strings or a registration as well, and one of them can move into a header.
SOURCE_FILE_SUFFIXES = (".cpp",) + BASE_FILE_SUFFIXES
CONSTANT_VALUE = re.compile(r"value: Int (-?\d+)$")
# The place of a type without a name, as clang writes it into the name of the type.
TYPE_LOCATION = re.compile(r"\((anonymous|unnamed|lambda)([^()]*?) at [^()]*\)")
# The start of a property registration: a macro call or a registration object.
REGISTRATION = re.compile(
    r"\b(DALI_PROPERTY|\w*PROPERTY\w*REGISTRATION\w*|\w*PropertyRegistration)\b(?:\s+[\w:]+)?\s*\("
)
STRING_LITERAL = re.compile(r'^"((?:[^"\\]|\\.)*)"$')
Registration = namedtuple("Registration", "path line callee name arguments")
# The start of a table that gives the strings of an enum: the macro that begins one, or an array of StringEnum.
ENUM_TABLE = re.compile(
    r"\b(?:(DALI_ENUM_TO_STRING_TABLE_BEGIN\w*)\s*\(|StringEnum\s+(\w+)\s*\[[^\]]*\]\s*(?:=\s*)?\{)"
)
ENUM_TABLE_END = re.compile(r"\bDALI_ENUM_TO_STRING_TABLE_END\b")
# An entry of such a table: a macro that takes the name of the enumerator, or a
# pair of the string and its value. The string of a pair is written there, or
# it is that of a constant.
ENUM_STRING_MACRO = re.compile(r"\bDALI_ENUM(?:_CLASS)?_TO_STRING(\w*)\s*\(")
ENUM_STRING_PAIR = re.compile(r'\{\s*("(?:[^"\\]|\\.)*"|[^{}",]+?)\s*,\s*([^{}]*?)\s*\}')
# table is the name of the table, and value what the string stands for, as it
# is written. constant is the constant that the string was read from, and None
# for a string that is written in the table. For a string that is not read,
# name is None and constant is the constant that has it.
EnumString = namedtuple("EnumString", "path line table name value constant", defaults=(None,))
# The start of the registration of a signal or an action: an object of the type registry, or a macro.
NAME_REGISTRATION = re.compile(
    r"\b(?:(SignalConnectorType|TypeAction)\b(?:\s+\w+)?\s*[({]|(\w*(SIGNAL|ACTION)_REGISTRATION\w*)\s*\()"
)
# A constant that is a string, where it gets its value: from the string, or
# from a type that is made of the string, as in NAME = Dali::String("text").
STRING_CONSTANT = re.compile(
    r"\b([A-Za-z_]\w*)\s*(?:\[\s*\]\s*)?(?:=\s*|[({]\s*)"
    r'(?:(?:::\s*)?(?:\w+::)*\w+\s*[({]\s*)?"((?:[^"\\]|\\.)*)"'
)
# A word that can be a constant, with the scopes that are written in front of
# it: not a word that is called, which is a type or a function that the
# constant is given to, and not the name of a scope.
CONSTANT_WORD = re.compile(r"((?:::\s*)?(?:\b[A-Za-z_]\w*\s*::\s*)*)\b([A-Za-z_]\w*)\b(?!\s*(?:[({]|::))")
# The bracket that opens a namespace, with the names of the namespace: none for one without a name.
NAMESPACE_BLOCK = re.compile(r"\bnamespace\b\s*((?:[A-Za-z_]\w*\s*(?:::\s*(?:inline\s+)?[A-Za-z_]\w*\s*)*)?)\{")
# A bracket that opens or closes a block of source text, or a string, in which a bracket is no block.
BLOCK_TOKEN = re.compile(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'|[{}]')
# kind is "signal" or "action". constants has the constant that the name was
# read from, and none for a name that is a string. For a name that is not read,
# name is None and constants has every word that can be its constant.
NameRegistration = namedtuple("NameRegistration", "path line kind name constants")
NAME_CHECKS = {"signal": "signal-name-change", "action": "action-name-change"}
MACRO_DEFINITION = re.compile(r"^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)(.*)$", re.S)
# The attribute of a declaration that the library does not export, in the dump of the declaration.
HIDDEN_VISIBILITY = re.compile(r"^[|`]-VisibilityAttr .*\bHidden$")
# A base class in the dump of a class, and the attributes of a class or a data member that change the layout.
BASE_CLASS = re.compile(r"^[|`]-(virtual )?(?:public|protected|private) (?:virtual )?'")
LAYOUT_ATTRIBUTE = re.compile(r"^[|`]-(\w+Attr) 0x[0-9a-f]+ <.*?>+ ?(.*)$")
LAYOUT_ATTRIBUTES = {
    "AlignedAttr": "alignas",
    "PackedAttr": "packed",
    "MaxFieldAlignmentAttr": "pack",
    "NoUniqueAddressAttr": "no_unique_address",
}

# What the shape of a definition leaves out of its dump with all that is in it:
# the doc comment, and the attributes that only ask the compiler for a warning.
SHAPE_LEFT_OUT = frozenset({"FullComment", "WarnUnusedResultAttr", "DeprecatedAttr", "UnusedAttr"})
# The kinds of declaration that have parameters of their own.
FUNCTION_KINDS = frozenset(
    {"FunctionDecl", "CXXMethodDecl", "CXXConstructorDecl", "CXXDestructorDecl", "CXXConversionDecl"}
)
# The lines that draw the tree of a dump, in front of a node.
DUMP_TREE = re.compile(r"^(?:[| ] )*(?:[|`]-)?")
# A node of a dump that has an address: its kind, the address, and those of the nodes it is declared after.
DUMP_NODE = re.compile(r"^(\w+) (0x[0-9a-f]+)(?: (?:parent|prev) 0x[0-9a-f]+)*")
# An address in a line of a dump, and the name of the declaration it is the address of.
DUMP_ADDRESS = re.compile(r" 0x[0-9a-f]+\b( '(?:[^'\\]|\\.)*')?")
# An attribute that only asks the compiler for a warning, as clang prints it.
WARNING_ATTRIBUTE = re.compile(
    r"\[\[\s*(?:nodiscard|maybe_unused|deprecated)\b[^\[\]]*\]\]"
    r"|__attribute__\(\((?:warn_unused_result|unused|deprecated\b[^()]*(?:\([^()]*\))?)\)\)"
)
# The type that the compiler takes from an expression as it is written: with
# brackets around a name it is a reference, and without them it is not.
DEDUCED_AS_WRITTEN = re.compile(r"\bdecltype\s*\(\s*auto\s*\)")
# One token of the text clang prints for a definition.
TEXT_TOKEN = re.compile(
    r"\"(?:[^\"\\]|\\.)*\"|'(?:[^'\\]|\\.)*'|\d[\w.']*|[A-Za-z_]\w*|::|->|<<=|>>=|[-+*/%&|^!=<>]=|\S"
)

# symbol is what a line of the baseline accepts the change by: the name of the
# declaration, and for a function its signature as well, as the message has them.
Change = namedtuple("Change", "path line check message symbol")


class Definition:
    """One declaration of the headers: its line, every text clang prints for it, and the key of the class it is in.

    For a function and its default arguments, identity is the plain_signature()
    of the type behind every alias: the same for every spelling of the function.
    """

    __slots__ = ("line", "texts", "shapes", "parameters", "label", "owner", "identity")

    def __init__(self, line, label="", owner=None, identity=None):
        self.line = line
        self.texts = set()
        # For inline code and values, the definition_shape() of each text, and the names of the parameters in them.
        self.shapes = set()
        self.parameters = set()
        self.label = label
        self.owner = owner
        self.identity = identity


class Function:
    """A function that the headers declare: its first declaration, and the forms it is declared in."""

    __slots__ = ("path", "line", "owner", "body", "defaulted", "deleted", "hidden", "nothrow")

    def __init__(self, path, line, owner):
        self.path = path
        self.line = line
        self.owner = owner
        self.body = self.defaulted = self.deleted = self.hidden = self.nothrow = False


# What the headers of a tree give: {key: Definition}, {(name, identity): Function}, the
# names of the variables without a value and of the data members, and the number of
# declarations that were left out because an error of the compiler is in them.
Headers = namedtuple("Headers", "definitions functions variables fields left_out")


def change_scope(root, directories):
    """The regex of the files under the header directories of root."""
    return "^%s/(%s)/" % (regex_literal(root.as_posix()), "|".join(regex_literal(name) for name in directories))


# A class that has a name: its own name is bound as "id".
NAMED_CLASS = "cxxRecordDecl(unless(isTemplateInstantiation()), unless(isLambda()), %s)" % CLASS_ID


def build_change_queries(scope_regex):
    """Return {query name: matcher} for the code and values a header gives to every application."""
    in_scope = 'isExpansionInFileMatching("%s")' % scope_regex
    in_class = NAMED_CLASS
    # A body that somebody wrote: not a declaration, not '= default', not an instantiation.
    written = (
        "isDefinition(), unless(isDefaulted()), unless(isDeleted()), unless(isImplicit()), "
        "unless(isTemplateInstantiation())"
    )
    value = "hasInitializer(expr()), unless(isTemplateInstantiation())"
    # A parameter with a default argument, and the function it belongs to. A
    # parameter of a lambda is part of the body the lambda is written in.
    default = (
        "parmVarDecl(%s, hasDefaultArgument(), unless(hasAncestor(lambdaExpr())), "
        'hasInitializer(expr().bind("v")), hasAncestor(%%s.bind("d"))).bind("p")' % in_scope
    )
    declared = "unless(isImplicit()), unless(isTemplateInstantiation())"
    # The type of a function behind every alias, so that a function is known under every spelling.
    canonical = 'hasType(qualType(hasCanonicalType(qualType().bind("c"))))'
    # A function without a body that somebody wrote: a declaration, '= default' or '= delete'.
    unwritten = declared + ", anyOf(unless(isDefinition()), isDefaulted(), isDeleted())"
    method = 'cxxMethodDecl(%s, %%s, %s, ofClass(%s)).bind("d")' % (in_scope, canonical, in_class)
    function = 'functionDecl(%s, %%s, %s, unless(cxxMethodDecl())).bind("d")' % (in_scope, canonical)
    variable = "unless(hasInitializer(expr())), unless(isTemplateInstantiation())"
    return {
        "method": method % written,
        "function": function % written,
        "static_member": 'varDecl(%s, %s, hasParent(%s)).bind("d")' % (in_scope, value, in_class),
        "variable": (
            "varDecl(%s, %s, unless(parmVarDecl()), unless(hasAncestor(functionDecl())), "
            'unless(hasParent(cxxRecordDecl()))).bind("d")' % (in_scope, value)
        ),
        "member_initializer": 'fieldDecl(%s, hasInClassInitializer(expr()), hasParent(%s)).bind("d")'
        % (in_scope, in_class),
        "default_of_method": default % ("cxxMethodDecl(%s, %s, ofClass(%s))" % (declared, canonical, in_class)),
        "default_of_function": default % ("functionDecl(%s, %s, unless(cxxMethodDecl()))" % (declared, canonical)),
        # Every class, so that one without data members is known too, and the class it is written in.
        # The dump of the class has its base classes and the attributes that change its layout.
        "class": (
            "cxxRecordDecl(%s, isDefinition(), unless(isTemplateInstantiation()), unless(isLambda()), %s, "
            'optionally(hasParent(cxxRecordDecl(has(cxxRecordDecl(isImplicit()).bind("outer")))))).bind("d")'
            % (in_scope, CLASS_ID)
        ),
        # A data member belongs to the nearest class that has a name: the
        # members of an anonymous union are members of the class around it.
        "field": (
            "fieldDecl(%s, unless(hasAncestor(cxxRecordDecl(isTemplateInstantiation()))), "
            "unless(hasAncestor(cxxRecordDecl(isLambda()))), unless(hasAncestor(lambdaExpr())), "
            'hasAncestor(%s)).bind("d")' % (in_scope, in_class)
        ),
        "bit_field": 'fieldDecl(%s, isBitField()).bind("d")' % in_scope,
        # The index of a property: an enumerator of 'struct Property { enum { ... }; }' in a class.
        "property_index": (
            "enumConstantDecl(%s, hasParent(enumDecl(hasParent(cxxRecordDecl("
            'hasName("Property"), hasParent(%s)))))).bind("d")' % (in_scope, in_class)
        ),
        # Every other enumerator, with the class its enum is written in. One
        # of an enum inside a function is part of the body of that function.
        "enumerator": (
            "enumConstantDecl(%s, unless(hasAncestor(functionDecl())), "
            "unless(hasAncestor(cxxRecordDecl(isTemplateInstantiation()))), "
            'unless(hasParent(enumDecl(hasParent(cxxRecordDecl(hasName("Property"), hasParent(%s)))))), '
            'hasParent(enumDecl(optionally(hasParent(%s))))).bind("d")'
            % (in_scope, "cxxRecordDecl(unless(isTemplateInstantiation()), unless(isLambda()))", in_class)
        ),
        # What the headers declare without the body or the value. A function
        # that does not throw has "n" as well: the type that clang prints has
        # the 'noexcept' of a destructor in some translation units only.
        "declared": (
            "functionDecl(%s, %s, %s, anyOf(cxxMethodDecl(ofClass(%s)), unless(cxxMethodDecl())), "
            'optionally(functionDecl(isNoThrow(), hasType(qualType().bind("n"))))).bind("d")'
            % (in_scope, unwritten, canonical, in_class)
        ),
        "declared_variable": (
            "varDecl(%s, %s, unless(parmVarDecl()), unless(hasAncestor(functionDecl())), "
            'anyOf(hasParent(%s), unless(hasParent(cxxRecordDecl())))).bind("d")' % (in_scope, variable, in_class)
        ),
        # A namespace inside another one: what is declared in it and in no class is named with it.
        "namespace": 'namespaceDecl(%s, hasParent(namespaceDecl())).bind("d")' % in_scope,
    }


def relative_to_root(root, path):
    try:
        return Path(path).resolve().relative_to(root).as_posix()
    except ValueError:
        return path


def layout_key(root, owner):
    """The key of the member layout of a class."""
    return ("member layout", relative_to_root(root, owner.path), owner.name, "")


def strip_comments(text):
    """Replace the comments of C++ source by spaces; line breaks stay where they are."""
    result = []
    index = 0
    quote = None
    while index < len(text):
        character = text[index]
        pair = text[index : index + 2]
        if quote:
            if character == "\\":
                result.append(pair)
                index += 2
                continue
            if character == quote or character == "\n":
                quote = None
        elif character in "\"'":
            quote = character
        elif pair == "//":
            end = text.find("\n", index)
            index = len(text) if end < 0 else end
            continue
        elif pair == "/*":
            end = text.find("*/", index + 2)
            end = len(text) if end < 0 else end + 2
            result.append(" " + "\n" * text.count("\n", index, end))
            index = end
            continue
        result.append(character)
        index += 1
    return "".join(result)


def behind_range(text):
    """What follows the source range that text begins with: ' <line:3:1, col:9> rest' gives ' rest'."""
    depth = 0
    for index, character in enumerate(text):
        depth += {"<": 1, ">": -1}.get(character, 0)
        if character == ">" and depth == 0:
            return text[index + 1 :]
    return text


def shape_lines(dump, names=None):
    """The lines of the dump of a definition, without what does not change the code it compiles to.

    Left out are the addresses and the places in the source, the doc comment,
    the attributes that only ask for a warning, and the brackets around an
    expression: the tree says what they group. A parameter is called by its
    place, so its name can change, and the default arguments of the function
    itself are left to the check of their own. The names of the parameters are
    added to names.

    A dump does not say all that a definition names: not the arguments a
    template is called with, for one. So two definitions are the same code when
    these lines and their reduced_text() are both the same.
    """
    lines = []
    parameters = {}
    of_function = DUMP_NODE.match(dump[0]) and dump[0].split(" ", 1)[0] in FUNCTION_KINDS
    left_out = None
    lifted = []

    def without_address(match):
        address = match.group(0).split(" ", 2)[1]
        return " #%d" % parameters[address] if address in parameters else match.group(1) or ""

    for number, line in enumerate(dump):
        if not line:
            continue
        tree = DUMP_TREE.match(line).group(0)
        depth = len(tree) // 2
        if left_out is not None:
            if depth > left_out:
                continue
            left_out = None
        while lifted and lifted[-1] >= depth:
            lifted.pop()
        content = line[len(tree) :]
        node = DUMP_NODE.match(content)
        kind = node.group(1) if node else ""
        if kind in SHAPE_LEFT_OUT:
            left_out = depth
            continue
        if kind == "ParenExpr":
            # What is in the brackets takes their place in the tree.
            lifted.append(depth)
            continue
        if node:
            rest = content[node.end() :]
            if rest.startswith(" <"):
                rest = behind_range(rest)
            head, quote, tail = rest.partition(" '")
            words = head.split()
            if words and DUMP_NAME_PREFIX.match(words[0]):
                words = words[1:]
            if number == 0:
                # Whether other code names the declaration is not part of it.
                words = [word for word in words if word not in ("used", "referenced")]
            if kind == "ParmVarDecl":
                parameters[node.group(2)] = len(parameters) + 1
                if words and words[-1] not in DUMP_FLAG_WORDS:
                    if names is not None:
                        names.add(words[-1])
                    words = words[:-1]
                words.insert(0, "#%d" % len(parameters))
                if of_function and depth == 1:
                    left_out = depth
                    tail = tail[: -len(" cinit")] if tail.endswith(" cinit") else tail
            content = " ".join([kind] + words) + quote + tail
        content = TYPE_LOCATION.sub(r"(\1\2)", DUMP_ADDRESS.sub(without_address, content))
        lines.append("%d %s" % (depth - len(lifted), content))
    return lines


def definition_shape(dump, names=None):
    """The digest of the shape_lines() of a dumped definition."""
    return hashlib.sha1("\n".join(shape_lines(dump, names)).encode(errors="replace")).digest()


def reduced_text(text, names, of_function):
    """The tokens of the text clang prints for a definition, without what its shape_lines() answer for.

    Left out are the round brackets, the attributes that only ask for a
    warning, the given names of parameters, and for a function the default
    arguments of its own parameters. What is left names everything that the
    definition uses, with the scope and the template arguments it is written
    with.
    """
    tokens = []
    round_depth = curly_depth = 0
    in_default = False
    for token in TEXT_TOKEN.findall(WARNING_ATTRIBUTE.sub(" ", text)):
        if token in "()":
            round_depth += 1 if token == "(" else -1
            in_default = in_default and round_depth > 0
            continue
        if token in "{}":
            curly_depth += 1 if token == "{" else -1
        if of_function and round_depth == 1 and curly_depth == 0:
            # Between the brackets of the parameters: "= value" up to the next parameter.
            if token == "=" and not in_default:
                in_default = True
            elif token == "," and in_default:
                in_default = False
        if not in_default and token not in names:
            tokens.append(token)
    return tuple(tokens)


def same_code(old, new, of_function):
    """Whether two definitions with other texts are written in another way and compile to the same code."""
    if not old.shapes or old.shapes != new.shapes:
        return False
    # Brackets are not another way to write what decltype(auto) takes its type
    # from: 'return (t.x);' returns a reference and 'return t.x;' a value, and
    # the tree of a template does not have the type.
    if any(DEDUCED_AS_WRITTEN.search(text) for text in old.texts | new.texts):
        return False
    names = old.parameters | new.parameters
    return {reduced_text(text, names, of_function) for text in old.texts} == {
        reduced_text(text, names, of_function) for text in new.texts
    }


def constant_value(dump):
    """The value clang computed for the constant expression of a dumped declaration, or None."""
    for line in dump[1:]:
        match = CONSTANT_VALUE.search(line)
        if match:
            return int(match.group(1))
    return None


def member_type(dump_header):
    """The type of a data member as the layout sees it: the type behind an alias, without the place of an unnamed type."""
    types = re.findall(r"'([^']*)'", dump_header)
    return TYPE_LOCATION.sub(r"(\1\2)", types[-1]) if types else ""


def layout_attributes(dump):
    """What the dump of a class or of a data member has, besides the members, that changes the layout.

    For example ["alignas(16)", "packed"]: the alignment that is asked for,
    'packed', '#pragma pack' and 'no_unique_address'.
    """
    found = []
    for index, line in enumerate(dump):
        match = LAYOUT_ATTRIBUTE.match(line)
        if not match or match.group(1) not in LAYOUT_ATTRIBUTES:
            continue
        word = LAYOUT_ATTRIBUTES[match.group(1)]
        if word == "pack":
            # The alignment in bits is the last word.
            bits = match.group(2).split()[-1:]
            word += "(%s)" % (int(bits[0]) // 8 if bits and bits[0].isdigit() else " ".join(bits))
        elif word == "alignas":
            # The lines of the attribute follow, to the next line of the declaration itself.
            end = index + 1
            while end < len(dump) and not dump[end].startswith(("|-", "`-")):
                end += 1
            numbers = [number.group(1) for number in map(CONSTANT_VALUE.search, dump[index + 1 : end]) if number]
            value = numbers[0] if numbers else None
            if value is None:
                # The alignment of a type, or an expression of a template: the names it is written with.
                value = " ".join(re.findall(r"'([^']*)'", " ".join([match.group(2)] + dump[index + 1 : end])))
            word += "(%s)" % value
        found.append(word)
    return found


def base_classes(dump):
    """The base classes in the dump of a class, in the order they are written: ["base Dali::BaseHandle"]."""
    found = []
    for line in dump[1:]:
        match = BASE_CLASS.match(line)
        if match:
            virtual = "virtual " if "virtual " in line.split("'", 1)[0] else ""
            found.append("%sbase %s" % (virtual, member_type(line)))
    return found


def enum_name(type_name):
    """The name of an enum in the type of its enumerator; empty for an enum without a name."""
    name = type_name.rsplit("::", 1)[-1]
    return "" if name.startswith("(") else name


def closing_bracket(text, start):
    """The index of the bracket that closes the one at text[start], or -1."""
    depth = 0
    for index in range(start, len(text)):
        if text[index] in "<([":
            depth += 1
        elif text[index] in ">)]":
            depth -= 1
            if depth == 0:
                return index
    return -1


def class_name(name, text):
    """The name of a class with the arguments of a specialization, as clang prints its definition: 'Pair<T *, int>'.

    The classes of one template have one name: the arguments tell a
    specialization from the template and from the other specializations.
    """
    head = text.split("{", 1)[0]
    while head.lstrip().startswith("template"):
        end = closing_bracket(head, head.find("<")) if "<" in head else -1
        if end < 0:
            break
        head = head[end + 1 :]
    found = re.search(r"\b%s\b\s*" % re.escape(name), head)
    if not found or head[found.end() : found.end() + 1] != "<":
        return name
    end = closing_bracket(head, found.end())
    return name if end < 0 else name + head[found.end() : end + 1]


def namespace_prefix(spaces, node):
    """'Outer::Inner::' for the namespaces of spaces that the place of a node is in.

    spaces is {path: [(begin, end, name)]} for the namespaces that are inside
    another one, sorted: the outermost namespace is not written.
    """
    place = (node.line, node.column)
    return "".join(name + "::" for begin, end, name in spaces.get(node.path, ()) if name and begin <= place <= end)


def macro_definitions(root, headers):
    """{key: Definition} for every '#define' written in the headers."""
    definitions = {}
    for header in headers:
        lines = strip_comments((root / header).read_text(errors="replace")).split("\n")
        number = 0
        while number < len(lines):
            first = number
            logical = lines[number]
            while logical.endswith("\\") and number + 1 < len(lines):
                number += 1
                logical = logical[:-1] + " " + lines[number]
            number += 1
            match = MACRO_DEFINITION.match(logical)
            if match:
                entry = definitions.setdefault(("macro", header, match.group(1), ""), Definition(first + 1))
                entry.texts.add(" ".join(match.group(2).split()))
    return definitions


def inline_definitions(clang_query, root, include_roots, directories, headers, compile_flags, errors=None, read=None):
    """The Headers of the headers under root: what they give to applications, and what they declare.

    The definitions are the inline code, the values, the default arguments, the
    macros, the layout of each class, the property indices and the values of
    the other enumerators. The text is the declaration as clang prints it:
    without comments, laid out the same way whatever the source looks like, and
    with macros expanded. For a default argument it is the expression alone,
    for a class the list of its base classes and data members, and for a
    property index or an enumerator its value.

    The functions are all that the headers declare, with or without a body.

    A name has the class the declaration is in, with the arguments of a
    specialization, such as 'Pair<T *, int>::First'. What is in no class has
    the namespaces it is in, without the outermost one: 'Mode::Type::AUTO'.

    errors is the list of run_clang_query(): with it, headers that do not
    compile are read as far as clang reads them. A declaration that an error
    is in is left out: what clang makes of it is not what is written.
    """
    queries = build_change_queries(change_scope(root, directories))
    output = run_clang_query(
        clang_query,
        list(queries.values()),
        headers,
        include_roots,
        compile_flags,
        settings=("set output dump", "enable output print"),
        errors=errors,
        read=read,
    )
    results = dict(zip(queries, parse_printed_output(output, len(queries))))
    # The lines with an error, of a tree that is read with its errors.
    bad = error_lines(errors) if errors else {}

    def unread(bound):
        """Whether an error is in a declaration: on one of its lines, or in what clang made of it."""
        if not bad:
            return False
        first, last = bound.node.line, range_end(bound)[0]
        if any(first <= line <= last for line in bad.get(bound.node.path, ())):
            return True
        return " invalid " in bound.dump[0] or any("contains-errors" in line for line in bound.dump)

    spaces = {}
    for match in results.pop("namespace"):
        if "d" in match:
            node = match["d"].node
            spaces.setdefault(node.path, []).append(((node.line, node.column), range_end(match["d"]), node.name))
    for blocks in spaces.values():
        blocks.sort()
    # The classes of one template have one name: the arguments of a specialization are written behind it.
    named = {}
    for match in results["class"]:
        if "id" in match and "d" in match:
            named[match["id"].node] = match["id"].node._replace(
                name=class_name(match["id"].node.name, match["d"].text)
            )

    definitions = macro_definitions(root, headers)
    defaults = {}
    classes = {}
    shapes = {}
    spans = {}
    outers = {}
    owners = {}
    bit_fields = {}
    enums = {}
    functions = {}
    variables = set()
    # What is left out, the classes and the enums that an error is in, and the lines of each function.
    left_out = set()
    unread_classes = set()
    unread_enums = set()
    function_lines = {}
    for query, matches in results.items():
        kind = CHANGE_QUERIES[query]
        for match in matches:
            owner = named.get(match["id"].node, match["id"].node) if "id" in match else None
            if query == "class":
                classes.setdefault(owner, [])
                if owner and "outer" in match:
                    outers[owner] = named.get(match["outer"].node, match["outer"].node)
                if owner and "d" in match:
                    bound = match["d"]
                    shapes[owner] = base_classes(bound.dump) + layout_attributes(bound.dump[1:])
                    spans[owner] = (bound.node.path, bound.node.line, range_end(bound)[0])
                    if bad and " invalid " in bound.dump[0]:
                        unread_classes.add(owner)
                continue
            if "d" not in match:
                continue
            node, text, dump = match["d"]
            if query == "field":
                if owner:
                    classes.setdefault(owner, []).append(match["d"])
                    if unread(match["d"]):
                        unread_classes.add(owner)
                continue
            if query == "bit_field":
                bit_fields[location(node) + (node.name,)] = constant_value(dump)
                continue
            scope = owner.name + "::" if owner else namespace_prefix(spaces, node)
            inside = layout_key(root, owner) if owner else None
            if query in ("property_index", "enumerator"):
                enum = (kind, node.path, node.type_name)
                if unread(match["d"]):
                    # The values of the enumerators behind it follow its value.
                    unread_enums.add(enum)
                enums.setdefault(enum, []).append(
                    (node, constant_value(dump), text.partition("=")[2].strip(), scope, inside)
                )
                continue
            if bad and kind in ("function", "inline definition", "default argument"):
                function_lines.setdefault(node.path, []).append((node.line, range_end(match["d"])[0]))
            if unread(match["d"]):
                left_out.add(location(node))
                continue
            name = scope + node.name
            if kind in ("function", "inline definition") and text.startswith("template<>"):
                # An explicit specialization of a function template: its arguments tell it from the others.
                name = scope + class_name(node.name, text)
            path = relative_to_root(root, node.path)
            if kind == "variable":
                variables.add(name)
                continue
            identity = None
            if kind in ("function", "inline definition", "default argument"):
                identity = plain_signature(match["c"].text if "c" in match else node.type_name)
            if kind in ("function", "inline definition"):
                function = functions.get((name, identity))
                if function is None:
                    function = functions[(name, identity)] = Function(path, node.line, inside)
                elif (path, node.line) < (function.path, function.line):
                    function.path, function.line = path, node.line
                # What clang writes behind the type of a function says how it is defined.
                written = dump[0].rsplit("'", 1)[-1].split()
                function.body |= kind == "inline definition"
                function.defaulted |= "default" in written
                function.deleted |= "delete" in written
                function.hidden |= any("VisibilityAttr" in line and HIDDEN_VISIBILITY.match(line) for line in dump[1:])
                function.nothrow |= "n" in match
                if kind == "function":
                    continue
            key = (kind, path, name, node.type_name)
            if kind == "default argument":
                if "p" in match and "v" in match:
                    parameter = match["p"].node
                    declaration = key + (node.line, node.column)
                    owners[declaration] = (inside, identity)
                    defaults.setdefault(declaration, {})[(parameter.line, parameter.column)] = (
                        parameter,
                        match["v"].text,
                    )
                continue
            entry = definitions.setdefault(key, Definition(node.line, owner=inside, identity=identity))
            entry.line = min(entry.line, node.line)
            entry.texts.add(text)
            entry.shapes.add(definition_shape(dump, entry.parameters))

    # The layout of a class: its base classes, what is asked of the class as a
    # whole, and its data members in the order they are declared.
    # An error in a class and in none of its functions may be in a base class or in a data member that clang dropped.
    for owner, (path, first, last) in spans.items():
        for line in bad.get(path, ()):
            if first == line or (first < line <= last and not any(a <= line <= b for a, b in function_lines.get(path, ()))):
                unread_classes.add(owner)
    members_by_name = set()
    for owner, fields in classes.items():
        if owner in unread_classes:
            left_out.add(location(owner))
            continue
        members = list(shapes.get(owner, ()))
        for field in sorted(fields, key=lambda bound: (bound.node.line, bound.node.column)):
            members_by_name.add(owner.name + "::" + field.node.name)
            words = layout_attributes(field.dump[1:]) + [member_type(field.dump[0]), field.node.name]
            member = " ".join(word for word in words if word)
            place = location(field.node) + (field.node.name,)
            if place in bit_fields:
                member += " : %s" % bit_fields[place]
            members.append(member)
        outer = layout_key(root, outers[owner]) if owner in outers else None
        entry = definitions.setdefault(layout_key(root, owner), Definition(owner.line, owner=outer))
        entry.line = min(entry.line, owner.line)
        entry.texts.add(tuple(members))

    # The value of each enumerator: the one that is written, or one more than the enumerator before it.
    for (kind, path, type_name), enumerators in enums.items():
        if (kind, path, type_name) in unread_enums:
            left_out.add((path, type_name))
            continue
        start, value = "", -1
        enum = "Property" if kind == "property index" else enum_name(type_name)
        for node, written, initializer, scope, inside in sorted(
            enumerators, key=lambda item: (item[0].line, item[0].column)
        ):
            if written is not None:
                start, value = "", written
            elif initializer:
                # In a class template clang does not compute the value: it is
                # the text that is written, or the number when the text is one.
                literal = {"true": "1", "false": "0"}.get(initializer, initializer)
                try:
                    start, value = "", int(re.sub(r"(?<=[0-9a-fA-F])[uUlL]+$", "", literal), 0)
                except ValueError:
                    start, value = initializer, 0
            else:
                value += 1
            name = scope + (enum + "::" if enum else "") + node.name
            key = (kind, relative_to_root(root, node.path), name, "")
            shown = value if not start else start if value == 0 else "%s + %d" % (start, value)
            definitions.setdefault(key, Definition(node.line, owner=inside)).texts.add(shown)

    # Default arguments are the last parameters of a function, so a parameter
    # is known by its place counted from the end: the name can change.
    for declaration, parameters in defaults.items():
        for place, position in enumerate(sorted(parameters, reverse=True)):
            parameter, text = parameters[position]
            entry = definitions.setdefault(
                declaration[:4] + (place,), Definition(parameter.line, parameter.name, *owners[declaration])
            )
            entry.line = min(entry.line, parameter.line)
            entry.texts.add(text)
    return Headers(definitions, functions, variables, members_by_name, len(left_out))


def split_at_commas(text):
    """The parts of text between the commas that are not inside brackets."""
    parts = []
    depth = 0
    start = 0
    for index, character in enumerate(text):
        if character in "(<[":
            depth += 1
        elif character in ")>]":
            depth -= 1
        elif character == "," and depth == 0:
            parts.append(text[start:index])
            start = index + 1
    return parts + [text[start:]]


def without_noexcept(text):
    """What follows the parameters of a function type, without its exception specification."""
    start = text.find(" noexcept")
    if start < 0:
        return text
    end = start + len(" noexcept")
    if text[end : end + 1] == "(":
        depth = 0
        for index in range(end, len(text)):
            depth += {"(": 1, ")": -1}.get(text[index], 0)
            if depth == 0:
                end = index + 1
                break
    return text[:start] + text[end:]


def parameter_brackets(signature):
    """(start, end) of the brackets around the parameters of a function type, or None when there are none."""
    depth = 0
    start = None
    for index, character in enumerate(signature):
        if character in "<(":
            if character == "(" and depth == 0 and start is None:
                start = index
            depth += 1
        elif character in ">)":
            depth -= 1
            if character == ")" and depth == 0 and start is not None:
                return start, index
    return None


def plain_signature(signature):
    """A function type without 'noexcept' and without the 'const' of a parameter itself.

    'void (const int) noexcept' becomes 'void (int)'. That const says what the
    body does with its copy of the argument, and noexcept is not in the symbol
    of the function: a caller names the same function with and without them.
    """
    brackets = parameter_brackets(signature)
    if brackets is None:
        return signature
    start, index = brackets
    inside = signature[start + 1 : index]
    if inside[:1] in ("*", "&", "^"):
        # Not the parameters: the function returns a pointer to a function.
        return signature
    parameters = []
    for parameter in split_at_commas(inside):
        parameter = parameter.strip()
        if parameter.startswith("const ") and not parameter.endswith(("*", "&", ")", "]")):
            parameter = parameter[len("const ") :]
        elif parameter.endswith("*const"):
            parameter = parameter[: -len("const")]
        parameters.append(parameter)
    return signature[: start + 1] + ", ".join(parameters) + without_noexcept(signature[index:])


def git(repo, *arguments, **options):
    """Output of a git command as bytes, or None when it fails or there is no git."""
    try:
        result = subprocess.run(["git", "-C", str(repo)] + list(arguments), capture_output=True, check=False, **options)
    except OSError:
        return None
    return result.stdout if result.returncode == 0 else None


def git_line(repo, *arguments):
    output = git(repo, *arguments)
    return output.decode(errors="replace").strip() if output is not None else None


# The commit to compare with. previous says that it is the previous commit for
# want of an upstream branch. apart says that it was asked for and is not in
# the history of the current branch.
Base = namedtuple("Base", "name commit previous apart")


def comparison_base(repo, requested):
    """Return the Base to compare the headers with.

    None when the directory is not a git checkout, such as the source archive
    of a package build. A commit that is asked for is the one to compare with,
    whatever its history: what a release branch has and the current branch
    has not is then seen. Without a request the commit is the one where the
    current branch left its upstream branch, or the previous commit when the
    branch has no upstream.
    """
    top = git_line(repo, "rev-parse", "--show-toplevel")
    if not top:
        if (repo / ".git").exists() and shutil.which("git"):
            # For example a checkout that belongs to another user.
            raise CheckError("git cannot read this checkout: 'git -C %s status' says why" % repo)
        return None
    if Path(top).resolve() != repo:
        return None
    if requested:
        if requested.startswith("-"):
            raise CheckError("not a commit: %s" % requested)
        commit = git_line(repo, "rev-parse", "--verify", "--quiet", requested + "^{commit}")
        if not commit:
            raise CheckError("the commit %s cannot be read" % requested)
        parted = git_line(repo, "merge-base", "HEAD", commit)
        name = commit[:8] if commit.startswith(requested) else "%s (%s)" % (requested, commit[:8])
        return Base(name, commit, False, bool(parted) and parted != commit)
    upstream = git_line(repo, "rev-parse", "--abbrev-ref", "--symbolic-full-name", "@{upstream}")
    reference = upstream or "HEAD^"
    commit = git_line(repo, "merge-base", "HEAD", reference)
    if not commit and upstream:
        # The tip of the upstream branch is not that commit: what was merged
        # there since the branch left it would be reported as undone here.
        raise CheckError(
            "no commit to compare with: the commit where the branch left %s is not in this checkout, "
            "as in a shallow clone; name one with --base" % upstream
        )
    if not commit:
        raise CheckError("no commit to compare with: %s cannot be read; name one with --base" % reference)
    return Base("%s (%s)" % (reference, commit[:8]), commit, not upstream, False)


def write_stamp(path, read, started, compile_flags=None):
    """Write the stamp file of a run: its compiler flags, and the headers it read, each with its time of modification and its size.

    With that list a build can tell that one of them is not the file the run
    read any more, which nothing else tells it for a header that a public
    header includes: one of this repository, or one of an installed package.
    A header that was written after the run began counts as changed. One that
    is not there was read in a copy, that of the commit to compare with, and
    is left out.

    With the flags a build can tell that a run would read other headers
    though none of those has changed, as when the pkg-config file of a
    package names another directory. A run that read no header has none.
    """
    lines = [] if compile_flags is None else [STAMP_FLAGS + json.dumps(compile_flags) + "\n"]
    for name in sorted(read):
        try:
            status = Path(name).stat()
        except OSError:
            continue
        modified = status.st_mtime_ns if status.st_mtime_ns < started else 0
        lines.append("%d %d %s\n" % (modified, status.st_size, name))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("".join(lines))


def stamp_is_stale(stamp, compile_flags):
    """Whether a run would not read what the run of a stamp file read.

    That is so when the compiler flags are other ones, or when a header that
    the file lists is not the file that its run read: another time or size,
    or gone.
    """
    try:
        lines = stamp.read_text().splitlines()
    except OSError:
        # No run has passed yet: the check runs without being told.
        return False
    for line in lines:
        if line.startswith(STAMP_FLAGS):
            if line[len(STAMP_FLAGS) :] != json.dumps(compile_flags):
                return True
            continue
        fields = line.split(" ", 2)
        if len(fields) != 3:
            return True
        modified, size, name = fields
        try:
            status = Path(name).stat()
        except OSError:
            return True
        if (str(status.st_mtime_ns), str(status.st_size)) != (modified, size):
            return True
    return False


def write_base_file(repo, requested, path, stamp=None, compile_flags=()):
    """Write the commit to compare with to a file, unless the file names it already.

    For a build, which makes the file a dependency of the checks: they run
    again when the commit is another one, as after a fetch, a rebase or a
    commit, and the file stays as it is when the commit is the same.

    With the stamp file of the check, the file is also written again when
    the check would not read what it read: a header that it read has changed
    since, or the compiler flags are other ones. The check then runs again.
    """
    try:
        base = comparison_base(repo, requested)
        text = base.commit if base else "no git checkout"
    except CheckError as error:
        text = "no commit: %s" % in_one_line(error)
    text += "\n"
    if path.is_file() and path.read_text() == text and not (stamp and stamp_is_stale(stamp, list(compile_flags))):
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)


def read_base_files(repo, commit, names):
    """Return {name: content as bytes} of files of a commit."""
    names = list(names)
    request = "".join("%s:%s\n" % (commit, name) for name in names).encode(errors="surrogateescape")
    data = git(repo, "cat-file", "--batch", input=request)
    if data is None:
        raise CheckError("cannot read the files of %s" % commit)
    contents = {}
    offset = 0
    for name in names:
        end = data.index(b"\n", offset)
        fields = data[offset:end].split()
        if len(fields) != 3 or fields[1] != b"blob":
            raise CheckError("cannot read %s of %s" % (name, commit))
        size = int(fields[2])
        contents[name] = data[end + 1 : end + 1 + size]
        offset = end + 1 + size + 1
    return contents


def extract_base_files(repo, commit, destination):
    """Write the header files of a commit under destination."""
    listing = git(repo, "ls-tree", "-r", "-z", commit)
    if listing is None:
        raise CheckError("cannot list the files of %s" % commit)
    names = []
    for entry in listing.decode(errors="surrogateescape").split("\0"):
        information, _, name = entry.partition("\t")
        fields = information.split(" ")
        if len(fields) == 3 and fields[1] == "blob" and fields[0].startswith("100") and name.endswith(BASE_FILE_SUFFIXES):
            names.append(name)
    for name, content in read_base_files(repo, commit, names).items():
        target = destination / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(content)


def header_directories_of(repo, commit):
    """The public-api and extension-api directories of a commit, as discover_header_directories() finds them in a tree."""
    listing = git(repo, "ls-tree", "-d", "-r", "--name-only", "-z", commit)
    if listing is None:
        raise CheckError("cannot list the directories of %s" % commit[:8])
    names = listing.decode(errors="surrogateescape").split("\0")
    return sorted(name for name in names if name.count("/") == 1 and name.split("/")[1] in API_DIRECTORY_NAMES)


def changed_files(repo, commit):
    """Return {path: status} of the files that differ from a commit.

    The status is the letter git gives: A for a file the commit does not have,
    D for one that is gone, M for one that differs. A file git does not track
    yet counts as A.
    """
    status = git(repo, "diff", "--name-status", "--no-renames", "-z", commit, "--")
    untracked = git(repo, "ls-files", "--others", "--exclude-standard", "-z")
    if status is None or untracked is None:
        raise CheckError("cannot compare with %s" % commit[:8])
    fields = status.decode(errors="surrogateescape").split("\0")
    changed = {path: letter[:1] for letter, path in zip(fields[0::2], fields[1::2])}
    changed.update((path, "A") for path in untracked.decode(errors="surrogateescape").split("\0") if path)
    return changed


def blank_directives(text):
    """Empty the preprocessor lines of source text, so that a macro definition is not read as code."""
    lines = text.split("\n")
    continued = False
    for index, line in enumerate(lines):
        directive = continued or line.lstrip().startswith("#")
        continued = directive and line.endswith("\\")
        if directive:
            lines[index] = ""
    return "\n".join(lines)


def call_arguments(text, start):
    """The arguments of the call whose '(' is at text[start], or None when the call does not end."""
    arguments = []
    current = []
    depth = 0
    quote = None
    index = start
    while index < len(text):
        character = text[index]
        if quote:
            if character == "\\":
                current.append(text[index : index + 2])
                index += 2
                continue
            current.append(character)
            if character == quote:
                quote = None
        elif character in "\"'":
            quote = character
            current.append(character)
        elif character in "([{":
            depth += 1
            if depth > 1:
                current.append(character)
        elif character in ")]}":
            depth -= 1
            if depth == 0:
                arguments.append("".join(current))
                return [" ".join(argument.split()) for argument in arguments]
            current.append(character)
        elif character == "," and depth == 1:
            arguments.append("".join(current))
            current = []
        else:
            current.append(character)
        index += 1
    return None


def property_registrations(path, text):
    """The property registrations written in source text: each call that names a property with a string."""
    text = blank_directives(strip_comments(text))
    found = []
    for match in REGISTRATION.finditer(text):
        arguments = call_arguments(text, match.end() - 1)
        names = [name.group(1) for name in map(STRING_LITERAL.match, arguments or []) if name]
        if names:
            line = text.count("\n", 0, match.start()) + 1
            found.append(Registration(path, line, match.group(1), names[0], tuple(arguments)))
    return found


def registration_text(registration):
    return "%s(%s)" % (registration.callee, ", ".join(registration.arguments))


def bracket_end(text, start):
    """The index behind the bracket that closes the one at text[start], or the end of text."""
    depth = 0
    quote = None
    index = start
    while index < len(text):
        character = text[index]
        if quote:
            if character == "\\":
                index += 1
            elif character == quote:
                quote = None
        elif character in "\"'":
            quote = character
        elif character in "([{":
            depth += 1
        elif character in ")]}":
            depth -= 1
            if depth == 0:
                return index + 1
        index += 1
    return len(text)


def scope_at(text, position):
    """The namespaces and the blocks that a position of source text is in, the outermost first.

    A namespace is known by its name, so one that is opened again is the same
    scope. A namespace without a name is left out: what is in it belongs to
    the scope around it. Any other block is known by its place.
    """
    namespaces = {match.end() - 1: match.group(1) for match in NAMESPACE_BLOCK.finditer(text, 0, position)}
    blocks = []
    for token in BLOCK_TOKEN.finditer(text, 0, position):
        if token.group() == "{":
            names = namespaces.get(token.start())
            if names is None:
                blocks.append((token.start(),))
            else:
                blocks.append(tuple(name for name in re.findall(r"\w+", names) if name != "inline"))
        elif token.group() == "}" and blocks:
            blocks.pop()
    return tuple(label for block in blocks for label in block)


def string_constants(text):
    """{name: [(position, string)]} for the constants that source text gives a string to."""
    constants = {}
    for match in STRING_CONSTANT.finditer(text):
        constants.setdefault(match.group(1), []).append((match.start(1), match.group(2)))
    return constants


def constant_string(text, places, qualifier, position):
    """The string of the constant that is named at a position of source text, or None when the text does not tell.

    places has where the text gives a string to a constant of that name:
    [(position, string)]. When the strings differ, the constant is the one of
    the namespace that qualifier names, or without a qualifier the one of the
    innermost namespace or block that the position is in. None when no
    constant is found in that way, or constants with several strings are.
    """
    strings = {string for _, string in places}
    if len(strings) > 1:
        names = tuple(re.findall(r"\w+", qualifier))
        here = scope_at(text, position)
        visible = {}
        for place, string in places:
            scope = scope_at(text, place)
            if qualifier.startswith("::"):
                depth = 0 if scope == names else None
            elif names:
                depth = 0 if scope[-len(names) :] == names else None
            else:
                depth = len(scope) if scope == here[: len(scope)] else None
            if depth is not None:
                visible.setdefault(depth, set()).add(string)
        strings = visible[max(visible)] if visible else set()
    return next(iter(strings)) if len(strings) == 1 else None


def enum_tables(path, text):
    """The tables of source text that give strings to the values of an enum: the [EnumString] of each.

    A table is what DALI_ENUM_TO_STRING_TABLE_BEGIN begins, or an array of
    StringEnum. A property that takes the name of an enumerator as a string
    looks the string up in such a table.
    """
    text = blank_directives(strip_comments(text))
    constants = string_constants(text)
    tables = []
    for match in ENUM_TABLE.finditer(text):
        if match.group(1):
            arguments = call_arguments(text, match.end() - 1)
            if not arguments:
                continue
            table = arguments[-1]
            start = bracket_end(text, match.end() - 1)
            end = ENUM_TABLE_END.search(text, start)
            end = end.start() if end else len(text)
        else:
            table = match.group(2)
            start = match.end() - 1
            end = bracket_end(text, start)
        entries = []
        for entry in ENUM_STRING_MACRO.finditer(text, start, end):
            arguments = call_arguments(text, entry.end() - 1)
            if entry.group(1).startswith("_TABLE") or not arguments:
                continue
            # DALI_ENUM_TO_STRING(s) gives the string "s"; the others give the last argument, inside the others.
            entries.append((entry.start(), arguments[-1], "::".join(arguments), None))
        for entry in ENUM_STRING_PAIR.finditer(text, start, end):
            value = " ".join(entry.group(2).split())
            literal = STRING_LITERAL.match(entry.group(1))
            if literal:
                entries.append((entry.start(), literal.group(1), value, None))
                continue
            # {NAME, value}: the string is that of NAME, when this file gives NAME a string.
            words = CONSTANT_WORD.findall(entry.group(1))
            known = [(qualifier, word) for qualifier, word in words if word in constants]
            if known:
                qualifier, word = known[0]
                name = constant_string(text, constants[word], qualifier, entry.start())
                entries.append((entry.start(), name, value, word))
            elif words:
                entries.append((entry.start(), None, value, words[0][1]))
        tables.append(
            [
                EnumString(path, text.count("\n", 0, position) + 1, table, name, value, constant)
                for position, name, value, constant in sorted(entries, key=lambda entry: entry[0])
            ]
        )
    return tables


def enum_strings(path, text):
    """The strings that the tables of source text give to the values of an enum."""
    return [entry for table in enum_tables(path, text) for entry in table]


def name_registrations(path, text):
    """The signals and the actions that source text registers.

    The name of one is the string in the registration, or the string of a
    constant that the registration names and the same file gives a string to.
    One that names a constant of another file has no name.
    """
    text = blank_directives(strip_comments(text))
    constants = string_constants(text)
    found = []
    for match in NAME_REGISTRATION.finditer(text):
        arguments = call_arguments(text, match.end() - 1)
        if not arguments:
            continue
        if match.group(1):
            kind = "signal" if match.group(1) == "SignalConnectorType" else "action"
            # The type registration, the name, the function.
            named = arguments[1:2]
        else:
            kind = match.group(3).lower()
            named = arguments
        name = None
        words = ()
        for argument in named:
            literal = STRING_LITERAL.match(argument)
            if literal:
                name, words = literal.group(1), ()
                break
            if match.group(1) and '"' not in argument:
                # Dali::String(SIGNAL_TOUCHED) names SIGNAL_TOUCHED, and not String:
                # a call such as String("text") elsewhere in the file is no constant.
                qualified = CONSTANT_WORD.findall(argument)
                words = tuple(word for _, word in qualified)
                known = [(qualifier, word) for qualifier, word in qualified if word in constants]
                if known:
                    qualifier, word = known[0]
                    name, words = constant_string(text, constants[word], qualifier, match.start()), (word,)
                    break
        if name is not None or words:
            line = text.count("\n", 0, match.start()) + 1
            found.append(NameRegistration(path, line, kind, name, words))
    return found


def changed_sources(repo, commit, changed):
    """({path: text}, {path: text}) of the changed source files: as the base has them, and as the working tree has them.

    The source files are the .cpp files and the headers.
    """
    sources = {path: status for path, status in changed.items() if path.endswith(SOURCE_FILE_SUFFIXES)}
    in_base = sorted(path for path, status in sources.items() if status != "A")
    before = {
        path: content.decode(errors="replace")
        for path, content in (read_base_files(repo, commit, in_base).items() if in_base else ())
    }
    after = {
        path: (repo / path).read_text(errors="replace")
        for path in sorted(path for path, status in sources.items() if status != "D")
        if (repo / path).is_file()
    }
    return before, after


def read_all(reader, texts):
    """What reader finds in each of the texts of {path: text}, in one list."""
    return [entry for path in sorted(texts) for entry in reader(path, texts[path])]


def enum_string_changes(before, after, base_name):
    """[Change] for the enum strings of the changed source files that the base has and the working tree has not.

    Each table of the base has one table of the working tree to be compared
    with, and no two have the same one: the table of the same name in the
    same file first, then one of that name in another file. Of several, it is
    the one that shares the most strings. A table that is left over is the
    same table when one that is left over on the other side has all its
    strings with their values. A string that is new is not a change, and
    neither is one whose constant has its string in another file now.
    """
    check = "enum-string-change"

    def tables(texts):
        found = [table for path in sorted(texts) for table in enum_tables(path, texts[path]) if table]
        return sorted(found, key=lambda table: (table[0].path, table[0].table))

    def content(table):
        return sorted(
            (entry.name is None, entry.constant if entry.name is None else entry.name, entry.value) for entry in table
        )

    old_tables, new_tables = tables(before), tables(after)
    partners = {}
    free = set(range(len(new_tables)))

    def pair(same):
        candidates = []
        for index, old in enumerate(old_tables):
            names = {entry.name for entry in old}
            for other in sorted(free) if index not in partners else ():
                if same(old[0], new_tables[other][0]):
                    shared = len(names & {entry.name for entry in new_tables[other]})
                    candidates.append((-shared, index, other))
        for _, index, other in sorted(candidates):
            if index not in partners and other in free:
                partners[index] = other
                free.discard(other)

    pair(lambda old, new: (old.path, old.table) == (new.path, new.table))
    pair(lambda old, new: old.table == new.table)
    changes = []
    for index, entries in enumerate(old_tables):
        path, table = entries[0].path, entries[0].table
        if index not in partners:
            renamed = [other for other in sorted(free) if content(new_tables[other]) == content(entries)]
            if renamed:
                free.discard(renamed[0])
                continue
            message = "the enum string table %s of %s is gone: removed or renamed" % (table, base_name)
            changes.append(Change(path, entries[0].line, check, message, table))
            continue
        now = {}
        unread = set()
        for entry in new_tables[partners[index]]:
            if entry.name is None:
                unread.add(entry.constant)
            else:
                now.setdefault(entry.name, entry)
        for entry in entries:
            if entry.name is None:
                continue
            symbol = "%s::%s" % (table, entry.name)
            subject = 'the enum string "%s" of table %s' % (entry.name, table)
            other = now.get(entry.name)
            if other is None and entry.constant in unread:
                continue
            if other is None:
                message = "%s of %s is gone: removed or renamed" % (subject, base_name)
                changes.append(Change(path, entry.line, check, message, symbol))
            elif other.value != entry.value:
                message = "%s differs from %s: %s became %s" % (subject, base_name, entry.value, other.value)
                changes.append(Change(other.path, other.line, check, message, symbol))
    return changes


def name_changes(before, after, base_name):
    """[Change] for the signals and the actions of the changed source files that the working tree registers no more.

    One that is only moved, to another line or another file, is registered on
    both sides and is not a change. Neither is one that the file still
    registers with the constant it had, when the string of that constant is in
    another file now: the name is not read there, so it is not compared.
    """
    left = {}
    unread = []
    for entry in read_all(name_registrations, after):
        if entry.name is None:
            unread.append(entry)
        else:
            left[(entry.kind, entry.name)] = left.get((entry.kind, entry.name), 0) + 1
    changes = []
    for entry in read_all(name_registrations, before):
        if entry.name is None:
            continue
        if left.get((entry.kind, entry.name), 0) > 0:
            left[(entry.kind, entry.name)] -= 1
            continue
        same = [
            other
            for other in unread
            if (other.path, other.kind) == (entry.path, entry.kind) and set(entry.constants) & set(other.constants)
        ]
        if same:
            unread.remove(same[0])
            continue
        message = 'the %s "%s" of %s is gone: removed, or registered under another name' % (
            entry.kind,
            entry.name,
            base_name,
        )
        changes.append(Change(entry.path, entry.line, NAME_CHECKS[entry.kind], message, entry.name))
    return changes


def registration_changes(before, after, base_name):
    """[Change] for the property registrations of the changed source files that the base has in another form.

    A registration that is only moved, to another line or another file, is the
    same text on both sides and is not a change.
    """
    check = "property-reg-change"
    before = read_all(property_registrations, before)
    after = read_all(property_registrations, after)

    def unmatched(entries, others):
        left = {}
        for other in others:
            left[registration_text(other)] = left.get(registration_text(other), 0) + 1
        result = []
        for entry in entries:
            if left.get(registration_text(entry), 0) > 0:
                left[registration_text(entry)] -= 1
            else:
                result.append(entry)
        return result

    gone = unmatched(before, after)
    new = unmatched(after, before)
    changes = []
    for old in gone:
        # The same property of the same file, in the form that differs least.
        candidates = [entry for entry in new if entry.name == old.name and entry.path == old.path]
        if not candidates:
            message = 'the registration of property "%s" of %s is gone: removed, or registered under another name' % (
                old.name,
                base_name,
            )
            changes.append(Change(old.path, old.line, check, message, old.name))
            continue

        def difference(entry):
            if entry.callee != old.callee or len(entry.arguments) != len(old.arguments):
                return None
            return [(was, now) for was, now in zip(old.arguments, entry.arguments) if was != now]

        def distance(entry):
            pairs = difference(entry)
            return len(old.arguments) + 1 if pairs is None else len(pairs)

        partner = min(candidates, key=distance)
        new.remove(partner)
        pairs = difference(partner)
        detail = ", ".join("%s became %s" % pair for pair in pairs) if pairs else "the form of the registration changed"
        message = 'the registration of property "%s" differs from %s: %s' % (old.name, base_name, detail)
        changes.append(Change(partner.path, partner.line, check, message, old.name))
    return changes


def member_difference(before, after):
    """How the data members of a class differ, in a few words."""
    if len(before) != 1 or len(after) != 1:
        return ""
    old, new = next(iter(before)), next(iter(after))

    def listed(members):
        return ", ".join(members[:3]) + (", ..." if len(members) > 3 else "")

    added = [member for member in new if member not in old]
    removed = [member for member in old if member not in new]
    parts = ["added: " + listed(added)] if added else []
    parts += ["removed: " + listed(removed)] if removed else []
    return "; ".join(parts) or "the order changed"


# The kinds whose key has the type of a variable: the declaration is the same one when the type changes.
KINDS_OF_VARIABLES = ("value", "default member initializer")


# The kinds whose declaration is a function: one of the functions of its name.
KINDS_OF_FUNCTIONS = ("inline definition", "default argument")


def function_identity(key, entry):
    """The signature a function of a key is known by: the same for every spelling of it."""
    return entry.identity or plain_signature(key[3])


def function_symbol(name, identity):
    """What a line of the baseline accepts a change to a function by: one function, not every one of its name."""
    return "%s [%s]" % (name, identity)


def symbol_of(key, entry):
    """What a line of the baseline accepts a change to the declaration of a key by."""
    if key[0] in KINDS_OF_FUNCTIONS and key[3]:
        return function_symbol(key[2], function_identity(key, entry))
    return key[2]


def moved_declarations(before, after):
    """Return {key in before: key in after} for the declarations that are under another key now.

    That is a declaration in another file, a variable of another type, or a
    function whose signature is spelled in another way. A declaration with the
    same text is taken first, then one of a file with the same name, then the
    only one there is.
    """

    def identity(key, entry):
        if key[0] in KINDS_OF_VARIABLES:
            return (key[0], key[2])
        if key[0] in ("inline definition", "default argument"):
            return (key[0], key[2], function_identity(key, entry)) + key[4:]
        return (key[0],) + key[2:]

    def file_name(key):
        return key[1].rsplit("/", 1)[-1]

    candidates = {}
    for key in sorted(set(after) - set(before), key=str):
        candidates.setdefault(identity(key, after[key]), []).append(key)
    pairs = {}
    changed = {}
    for key in sorted(set(before) - set(after), key=str):
        group = candidates.get(identity(key, before[key]), [])
        same = [other for other in group if after[other].texts == before[key].texts]
        if same:
            pairs[key] = ([other for other in same if file_name(other) == file_name(key)] or same)[0]
            group.remove(pairs[key])
        elif group:
            changed.setdefault(identity(key, before[key]), []).append(key)
    for name, keys in changed.items():
        group = candidates[name]
        for key in keys:
            named = [other for other in group if file_name(other) == file_name(key)]
            if len(named) == 1 or (len(group) == 1 and len(keys) == 1):
                pairs[key] = named[0] if len(named) == 1 else group[0]
                group.remove(pairs[key])
    return pairs


def subject_of(key, entry):
    """What a warning calls the declaration of a key.

    A function is called by the signature it is known by, not by the one that
    is written: the line of the baseline that accepts the change has the same.
    """
    kind, _, name, signature = key[:4]
    if kind in KINDS_OF_FUNCTIONS and signature:
        signature = function_identity(key, entry)
    if kind == "macro":
        return "the definition of macro %s" % name
    if kind == "default argument":
        parameter = "parameter %s" % entry.label if entry.label else "an unnamed parameter"
        return "the default argument of %s [%s] for %s" % (name, signature, parameter)
    if kind == "inline definition" and signature:
        return "the inline definition of %s [%s]" % (name, signature)
    if kind == "member layout":
        return "the member layout of %s" % name
    if kind == "property index":
        return "the property index %s" % name
    if kind == "enum value":
        return "the value of enumerator %s" % name
    return "the %s of %s" % (kind, name)


# What follows when a body or a value is in a source file now: the script does not read it there.
OLD_COPY_STAYS = "and applications that are already built keep the old one"


def gone_declarations(before, after, gone, work):
    """[(key, why)] for the keys of gone that are to be reported: what the base has and the working tree has not.

    work is the Headers of the working tree: what it still declares says why a
    definition is gone.
    """
    values = {key[2] for key in after if key[0] == "value"}
    reported = []
    for key in sorted(gone, key=str):
        entry = before[key]
        if entry.owner in gone:
            # The class is gone with all that is in it: it is reported once, as the class.
            continue
        kind, _, name = key[:3]
        why = "removed or renamed"
        if kind == "macro":
            if entry.texts == {""}:
                # An include guard, or a macro that only says that something is there.
                continue
        elif kind == "inline definition":
            now = work.functions.get((name, function_identity(key, entry)))
            why = "removed, renamed or given another signature"
            if now is None:
                pass
            elif now.deleted:
                why = "the function is '= delete' now"
            elif now.defaulted:
                # Still code of the header, and for a copy, a move or a destructor the way the class is passed.
                why = "the function is '= default' now"
            elif now.body:
                # In another file, where it could not be told from the others of its name.
                continue
            else:
                why = "the body is not in the header any more, " + OLD_COPY_STAYS
        elif kind == "value":
            if name in work.variables:
                why = "the value is not in the header any more, " + OLD_COPY_STAYS
            elif name in values:
                continue
        elif kind == "default member initializer":
            if name not in work.fields:
                # The data member is gone: the member layout says so.
                continue
            why = "the member is declared without one"
        elif kind == "default argument":
            now = work.functions.get((name, function_identity(key, entry)))
            if now is None or now.deleted:
                # The function is gone or has other parameters: the function is what is reported.
                continue
            why = "the function is declared without it"
        reported.append((key, why))
    return reported


def function_changes(base, work, gone):
    """[(Function, symbol, message)] for the functions without a body in the header that work has no more as the base has them.

    The message has %s for the name of the base. The library exports such a
    function, and an application calls it by its name and signature. A
    function with a body in the header is an inline definition, and a function
    that the library does not export or that nobody can call has no caller to
    lose. The Function is the one of the tree that the warning points at.
    """
    reported = []
    for (name, identity), function in sorted(base.functions.items()):
        if function.body or function.hidden or function.deleted or function.owner in gone:
            continue
        symbol = function_symbol(name, identity)
        subject = "the function " + symbol
        now = work.functions.get((name, identity))
        if now is None:
            why = "removed, renamed or given another signature"
        elif now.deleted:
            why = "the function is '= delete' now"
        elif now.hidden:
            why = "the library does not export it any more"
        elif now.body:
            # A body that is new in the header is reported as an inline definition.
            continue
        elif now.defaulted == function.defaulted:
            # What a function that is '= default' may throw is not written, and clang works it out only when asked.
            if function.nothrow and not now.nothrow and not now.defaulted:
                # The symbol is the same, but a caller that is already built has no code for an exception.
                message = "it is not 'noexcept' any more, and applications that are already built take it not to throw"
                reported.append((now, symbol, subject + " differs from %s: " + message))
            continue
        elif now.defaulted:
            message = "it is '= default' now, and the library may not export it any more"
            reported.append((now, symbol, subject + " differs from %s: " + message))
            continue
        else:
            # For a copy, a move or a destructor that is another way to pass the class.
            reported.append((now, symbol, subject + " differs from %s: it is not '= default' any more"))
            continue
        reported.append((function, symbol, subject + " of %s is gone: " + why))
    return reported


def new_definitions(before, after, moved, base):
    """[(key, why)] for the bodies and the values that are new and that the base declares without one.

    Such a function or variable was in the library alone. One that the base
    does not declare is new as a whole, and is not reported.
    """
    not_exported = ", and the library may not export it any more"
    reported = []
    for key in sorted(set(after) - set(before) - set(moved.values()), key=str):
        if key[0] == "value":
            if key[2] in base.variables:
                reported.append((key, "declares the variable without a value" + not_exported))
            continue
        if key[0] != "inline definition":
            continue
        was = base.functions.get((key[2], function_identity(key, after[key])))
        if was is None or was.body or was.hidden or was.deleted:
            continue
        if was.defaulted:
            reported.append((key, "has the function as '= default'"))
        else:
            reported.append((key, "declares the function without a body" + not_exported))
    return reported


def header_changes(sources, directories, clang_query, commit, base_name):
    """([Change], incomplete, left out) for what the public headers of the base give to applications and the working tree gives no more.

    That is a declaration in another form, and one that is gone. A declaration
    is the same one in both when its file, its name and its signature are the
    same. One that is in another file now is looked for by name and signature.
    A declaration that is new has no earlier copy in any application, and is
    not reported, but for a body or a value that is new in the header: the
    library had it before.

    The headers of the base are compiled against the packages that are
    installed now. When they do not compile, as after a change that spans
    this repository and one below it, they are compared as far as clang reads
    them, and incomplete is the first error of the compiler. It is None
    otherwise. A declaration of the base that an error is in is not compared:
    what clang makes of it differs from one version of clang to the next, and
    is not what the commit has. left out is the number of them.

    directories has the directories of the public headers of both trees: what
    a directory that only the base has declared is gone.
    """
    with tempfile.TemporaryDirectory(prefix="abi-type-design-base-") as directory:
        base_root = Path(directory).resolve()
        extract_base_files(sources.repo, commit, base_root)
        base_directories = [name for name in directories if (base_root / name).is_dir()]
        base_headers = collect_headers(base_root, base_directories)
        if not base_headers:
            return [], None, 0
        # A file the build generates is not in the commit: it is taken from the working tree.
        base_errors = []
        try:
            base = inline_definitions(
                clang_query,
                base_root,
                [base_root, sources.repo],
                base_directories,
                base_headers,
                sources.compile_flags,
                errors=base_errors,
                read=sources.read,
            )
        except CompileError as error:
            # Behind the error clang stops at, it says no other: what it read there cannot be told from what is written.
            stop = next((line for line in reversed(error.errors) if " fatal error: " in line), error.errors[0])
            raise CheckError(
                "the headers of %s do not compile with the packages that are installed now, and the compiler "
                "stops at an error: %s" % (base_name, stop.replace(base_root.as_posix() + "/", ""))
            ) from None
    # The place of an error is in the copy of the headers, which is gone now.
    incomplete = base_errors[0].replace(base_root.as_posix() + "/", "") if base_errors else None
    work = inline_definitions(
        clang_query,
        sources.repo,
        [sources.repo],
        sources.directories,
        sources.headers,
        sources.compile_flags,
        read=sources.read,
    )
    before, after = base.definitions, work.definitions

    changes = []
    moved = moved_declarations(before, after)
    pairs = [(key, key) for key in set(before) & set(after)] + list(moved.items())
    for old, key in sorted(pairs, key=str):
        if before[old].texts == after[key].texts:
            continue
        if same_code(before[old], after[key], key[0] == "inline definition"):
            # Written in another way: other names of the parameters, other brackets.
            continue
        kind = key[0]
        detail = ""
        if kind == "member layout":
            detail = member_difference(before[old].texts, after[key].texts)
        elif kind in ("property index", "enum value"):
            if len(before[old].texts) == 1 and len(after[key].texts) == 1:
                detail = "%s became %s" % (next(iter(before[old].texts)), next(iter(after[key].texts)))
        where = ", where it is in %s" % old[1] if old[1] != key[1] else ""
        message = "%s differs from %s%s" % (subject_of(key, after[key]), base_name, where)
        message += ": " + detail if detail else ""
        changes.append(Change(key[1], after[key].line, CHANGE_CHECKS[kind], message, symbol_of(key, after[key])))

    gone = set(before) - set(after) - set(moved)
    for key, why in gone_declarations(before, after, gone, work):
        subject = subject_of(key, before[key])
        if key[0] == "member layout":
            subject = "the definition of class %s" % key[2]
        message = "%s of %s is gone: %s" % (subject, base_name, why)
        changes.append(Change(key[1], before[key].line, CHANGE_CHECKS[key[0]], message, symbol_of(key, before[key])))
    for key, why in new_definitions(before, after, moved, base):
        message = "%s is new: %s %s" % (subject_of(key, after[key]), base_name, why)
        changes.append(Change(key[1], after[key].line, CHANGE_CHECKS[key[0]], message, symbol_of(key, after[key])))
    for function, symbol, message in function_changes(base, work, gone):
        changes.append(Change(function.path, function.line, CHANGE_CHECKS["function"], message % base_name, symbol))
    return changes, incomplete, base.left_out


# What a comparison found: the Base, the [Change], the first compiler error of
# the headers of the base when they do not compile, or None, and the number of
# declarations of the base that were not compared because an error is in them.
Found = namedtuple("Found", "base changes incomplete left_out")


def find_changes(sources, clang_query, requested_base, selected):
    """Return the Found of the comparison, or None when there is no git checkout to compare in.

    clang_query is the program the user named, or None: it is only looked for
    when the headers have to be read.
    """
    base = comparison_base(sources.repo, requested_base)
    if base is None:
        return None
    base_name, commit = base.name, base.commit
    # The directories of the public headers: those of the working tree and,
    # unless --header-dir named them, those that only the commit has. What a
    # directory that is gone declared is gone with it.
    directories = list(sources.directories)
    if not sources.named:
        directories = sorted(set(directories) | set(header_directories_of(sources.repo, commit)))
    # The sources behind the public headers: those of the directories they are in.
    parents = {Path(directory).parent.as_posix() for directory in directories}
    modules = tuple("" if parent == "." else parent + "/" for parent in sorted(parents))
    everything = changed_files(sources.repo, commit)
    changed = {path: status for path, status in everything.items() if path.startswith(modules)}

    changes = []
    incomplete = None
    left_out = 0
    # Any header counts, not the public ones alone: one that a public header
    # includes may give another type to what the public header declares.
    headers_differ = any(path.endswith(BASE_FILE_SUFFIXES) for path in everything)
    if selected - SOURCE_CHECKS and headers_differ:
        changes, incomplete, left_out = header_changes(
            sources, directories, find_clang_query(clang_query), commit, base_name
        )
    if selected & SOURCE_CHECKS:
        before, after = changed_sources(sources.repo, commit, changed)
        changes += registration_changes(before, after, base_name)
        changes += enum_string_changes(before, after, base_name)
        changes += name_changes(before, after, base_name)
    return Found(base, sorted(change for change in changes if change.check in selected), incomplete, left_out)


# ---------------------------------------------------------------------------
# Baseline
# ---------------------------------------------------------------------------


def finding_key(finding):
    return (finding.check, finding.path, re.sub(r"\s+", "_", finding.symbol))


# What a baseline file accepts: {key: line as written} for the findings, and
# [(key, line as written)] for the lines of the comparison checks.
Baseline = namedtuple("Baseline", "entries changes")


def read_baseline(path):
    """Return the Baseline of a file. A line is 'check path symbol  # reason'.

    A line of a comparison check accepts a change, not a state of the headers,
    and the same change may be made and accepted again later: those lines are
    a list, and accepted_changes() says which of them count.
    """
    baseline = Baseline({}, [])
    if not path.is_file():
        return baseline
    for number, line in enumerate(path.read_text().splitlines(), 1):
        fields = line.split("#", 1)[0].split()
        if not fields:
            continue
        if len(fields) != 3:
            raise CheckError("%s:%d: expected '<check> <path> <symbol>  # reason'" % (path, number))
        if fields[0] not in CHECKS and fields[0] not in COMPARISON_CHECKS:
            raise CheckError(
                "%s:%d: '%s' is not a check of this script: a typing error, or a check of a newer dali-core "
                "(--list-checks prints the checks)" % (path, number, fields[0])
            )
        if fields[0] in COMPARISON_CHECKS:
            baseline.changes.append((tuple(fields), line))
        else:
            baseline.entries[tuple(fields)] = line
    return baseline


def words_of(line):
    return " ".join(line.split())


def reason_of(line):
    """The reason a line of the baseline gives, or None when it gives none yet.

    --update-baseline writes a line with TODO for the reason. Such a line
    accepts nothing, so that the command alone does not accept what it lists:
    a person gives the reason.
    """
    reason = line.partition("#")[2].strip()
    return None if not reason or reason.upper().startswith("TODO") else reason


def accepted_changes(repo, commit, path, lines):
    """Return {key: line} for the lines of the comparison checks that count against a commit.

    What a comparison check reports is gone once the change is in the commit
    to compare with, so a line that stayed would accept the next change to the
    same declaration unseen. A line therefore counts only while that commit
    does not have it: it comes with the change it accepts, and a reviewer sees
    both. A line the commit has is left alone and accepts nothing.
    """
    earlier = set()
    try:
        name = path.resolve().relative_to(repo).as_posix()
    except ValueError:
        name = None
    content = git(repo, "show", "%s:%s" % (commit, name)) if name else None
    if content is not None:
        earlier = {words_of(line) for line in content.decode(errors="replace").splitlines()}
    return {key: line for key, line in lines if words_of(line) not in earlier}


def default_baseline(repo):
    """Baseline file of a repository: each repository keeps its own, at the same path."""
    return repo / DEFAULT_BASELINE


def rules_document(repo, document=RULES_DOCUMENT):
    """The path of a document to name in the report, when this script runs from its source tree."""
    if (repo / document).is_file():
        return document
    beside_script = Path(__file__).resolve().parent.parent / document
    return str(beside_script) if beside_script.is_file() else None


def what_is_named(names):
    """The rules and the sections in names, in words: 'the rule', 'the rules and the section'."""
    rules = len(names - CHECK_DOCUMENT_SECTIONS)
    sections = len(names & CHECK_DOCUMENT_SECTIONS)
    parts = [what + ("s" if count > 1 else "") for what, count in (("the rule", rules), ("the section", sections)) if count]
    return " and ".join(parts)


BASELINE_HEADER = """\
# Findings of check-abi-safe-type-design.py in this repository that are accepted.
#
# One finding per line: <check> <path> <symbol>  # reason
#
# An entry is either a recorded decision, or a type that was already released
# when the rule was written and therefore keeps its shape. Give the reason.
# Do not add an entry to make a new type pass: fix the type, or record why the
# rule does not apply to it.
#
# An entry of a check that compares with an earlier commit accepts one change,
# and is added in the commit that makes the change. It counts only while the
# commit that is compared with does not have the entry. After that it accepts
# nothing, and can be removed.
#
# The symbol of such an entry is the name in the reported line. A function
# has its signature as well, as the line has it in brackets and with _ for
# each space, such as Actor::SetSize_[void_(float,_float)]: an entry accepts
# one function, not every function of that name.
#
# An entry without a reason, or with a reason that still starts with TODO,
# accepts nothing.
"""


# ---------------------------------------------------------------------------
# Command line
# ---------------------------------------------------------------------------


def discover_header_directories(repo):
    return sorted(
        directory.relative_to(repo).as_posix()
        for name in API_DIRECTORY_NAMES
        for directory in repo.glob("*/" + name)
        if directory.is_dir()
    )


def collect_headers(repo, directories):
    headers = []
    for directory in directories:
        root = repo / directory
        if not root.is_dir():
            raise CheckError("header directory does not exist: %s" % root)
        headers += sorted(path.relative_to(repo).as_posix() for path in root.rglob("*.h"))
    return headers


def parse_arguments(arguments):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument(
        "--repo",
        type=Path,
        default=Path.cwd(),
        help="root of the repository to check (default: the current directory)",
    )
    parser.add_argument(
        "--header-dir",
        action="append",
        metavar="DIR",
        help="directory of headers to check, relative to the repository root; may be repeated "
        "(default: every */public-api and */extension-api)",
    )
    parser.add_argument("--clang-query", metavar="PROGRAM", help="clang-query executable (default: found on PATH)")
    parser.add_argument(
        "--pkg-config-module",
        action="append",
        metavar="MODULE",
        help="module whose include flags the headers need; may be repeated (default: %s)"
        % " ".join(DEFAULT_PKG_CONFIG_MODULES),
    )
    parser.add_argument("--no-pkg-config", action="store_true", help="do not ask pkg-config for include flags")
    parser.add_argument(
        "--extra-arg", action="append", default=[], metavar="ARG", help="extra compiler argument; may be repeated"
    )
    parser.add_argument(
        "--check",
        action="append",
        choices=sorted(CHECKS) + sorted(COMPARISON_CHECKS),
        help="run only this check; may be repeated",
    )
    parser.add_argument(
        "--skip-check",
        action="append",
        default=[],
        choices=sorted(CHECKS) + sorted(COMPARISON_CHECKS),
        help="do not run this check; may be repeated",
    )
    parser.add_argument(
        "--source-checks",
        choices=("only", "skip"),
        help="'only' runs only the comparison checks that read the source files (%s), and 'skip' runs "
        "every check but them. For a build, which runs them in a step of its own" % ", ".join(sorted(SOURCE_CHECKS)),
    )
    parser.add_argument(
        "--base",
        metavar="COMMIT",
        help="commit to compare the working tree with, for the comparison checks "
        "(default: where the current branch left its upstream branch, or the previous commit)",
    )
    parser.add_argument(
        "--fail-on",
        action="append",
        default=[],
        metavar="CHECK",
        help="the comparison checks whose results fail; those of the others are warnings. 'all' names every "
        "comparison check and is the default, 'none' names no check; may be repeated, and takes a list "
        "separated by commas. When the option is given, a comparison that cannot be made is an error",
    )
    parser.add_argument(
        "--baseline",
        type=Path,
        help="baseline file (default: %s in the checked repository)" % DEFAULT_BASELINE,
    )
    parser.add_argument("--no-baseline", action="store_true", help="report every finding")
    parser.add_argument("--update-baseline", action="store_true", help="rewrite the baseline from the findings")
    parser.add_argument("--list-checks", action="store_true", help="list the checks and their rules")
    parser.add_argument(
        "--stamp",
        type=Path,
        metavar="FILE",
        help="file to write when the run has nothing to report and nothing is left to compare: it is not "
        "written when the comparison with another commit could not be made or is incomplete. It has the "
        "compiler flags of the run and lists the headers that the run read. For a build, which then runs "
        "the check again",
    )
    parser.add_argument(
        "--base-file",
        type=Path,
        metavar="FILE",
        help="write the commit to compare with to this file, unless the file names it already, and check "
        "nothing. With --stamp, write it again as well when a header that the stamp file lists has changed "
        "or is gone, or when the compiler flags are not those of the stamp file. For a build, which runs "
        "the checks again when the file was written",
    )
    options = parser.parse_args(arguments)
    names = [name.strip() for value in options.fail_on for name in value.split(",") if name.strip()]
    unknown = sorted(set(names) - set(COMPARISON_CHECKS) - {"all", "none"})
    if unknown:
        parser.error(
            "argument --fail-on: not a comparison check: %s (choose from all, none, %s)"
            % (", ".join(unknown), ", ".join(sorted(COMPARISON_CHECKS)))
        )
    if "none" in names and set(names) != {"none"}:
        parser.error("argument --fail-on: none cannot be given with another name")
    # Without the option every comparison check fails, where the comparison can be made.
    options.fail_on_named = bool(names) and "none" not in names
    options.fail_on = set() if "none" in names else set(names)
    if not names or "all" in names:
        options.fail_on = set(COMPARISON_CHECKS)
    return options


def selected_checks(options):
    selected = set(options.check or list(CHECKS) + list(COMPARISON_CHECKS)) - set(options.skip_check)
    if options.source_checks == "only":
        return selected & SOURCE_CHECKS
    return selected - SOURCE_CHECKS if options.source_checks == "skip" else selected


def compile_flags_of(options):
    """The compiler flags of a run: those that were given, and those that pkg-config has for the packages below."""
    flags = list(options.extra_arg)
    if not options.no_pkg_config:
        flags += pkg_config_flags(options.pkg_config_module or DEFAULT_PKG_CONFIG_MODULES)
    return flags


def read_sources(options, with_flags=True):
    """The headers to check and, unless they are not needed, the flags they compile with."""
    repo = options.repo.resolve()
    directories = options.header_dir or discover_header_directories(repo)
    if not directories:
        raise CheckError("no public-api or extension-api directory under %s" % repo)
    headers = collect_headers(repo, directories)
    if not headers:
        raise CheckError("no header under %s" % ", ".join(directories))

    compile_flags = compile_flags_of(options) if with_flags else list(options.extra_arg)
    return Sources(repo, directories, headers, compile_flags, bool(options.header_dir), set())


def analyze(options, sources=None):
    """Return (headers, findings) for the selected checks, before the baseline is applied."""
    sources = sources or read_sources(options)
    repo, directories, headers, compile_flags = sources[:4]

    prefix = "^" + regex_literal(repo.as_posix()) + "/"
    scope_regex = prefix + "(%s)/" % "|".join(regex_literal(directory) for directory in directories)
    extension_regex = prefix + "[^/]+/extension-api/"
    queries = build_queries(scope_regex, extension_regex)
    matchers = list(queries.values())
    output = run_clang_query(
        find_clang_query(options.clang_query), matchers, headers, [repo], compile_flags, read=sources.read
    )
    results = dict(zip(queries, parse_query_output(output, len(matchers))))
    if not results["class:any"] and not results["enumerators"]:
        # No header is that empty; the file filter did not match what clang saw.
        raise CheckError("clang-query found no class and no enumerator in %d header(s)" % len(headers))
    checker = Checker(repo, results)

    selected = selected_checks(options)
    if selected & {"owner-copy", "special-members"}:
        checker.check_special_members()
    if "move-noexcept" in selected:
        checker.check_move_noexcept()
    if "enum-sentinel" in selected:
        checker.check_enum_sentinel()
    if "all-flag" in selected:
        checker.check_all_flag()
    if "extension-slot" in selected:
        checker.check_extension_slot()
    if "std-type" in selected:
        checker.check_std_type()
    if "std-include" in selected:
        checker.check_std_include(headers)
    return headers, sorted({finding for finding in checker.findings if finding.check in selected})


# What the comparison checks give to a run. complete is False when a comparison
# that was to be made was not made, or was made with headers that do not
# compile. notes has the lines about the baseline entries that give no reason.
Comparison = namedtuple("Comparison", "lines summary failures error stale entries complete notes")
NOTHING_COMPARED = Comparison([], [], 0, None, [], None, True, [])
WITHOUT_REASON = "%s  # TODO: give the reason"
NO_REASON = "%s: baseline entry without a reason accepts nothing, give the reason: %s"
NO_SIGNATURE = "%s: baseline entry that names a function without its signature accepts nothing: %s: write %s"


def in_words(names):
    names = list(names)
    return names[0] if len(names) == 1 else "%s and %s" % (", ".join(names[:-1]), names[-1])


def in_one_line(error):
    """The message of an error in one line: its first line, and the first of the lines that say why."""
    lines = [line.strip() for line in str(error).splitlines() if line.strip()]
    return " ".join(lines[:2])


def compare_with_base(options, sources, selected, baseline, baseline_path):
    """Return the Comparison to print for the selected comparison checks.

    One line for each thing that differs from the base commit and that the
    baseline does not accept: a finding, or a warning when --fail-on leaves
    its check out. stale has the keys of the baseline lines that count and
    accept nothing. entries has what the baseline is to hold for the
    comparison checks, as [(key, line)], and is None when nothing was compared.

    A comparison that cannot be made, or that is incomplete because the
    headers of the base commit do not compile, is said in the summary: it is
    not an error of the checked headers. It is the error of the run when
    --fail-on names a check that was to run, because that check would pass
    without having looked at everything.
    """
    name = sources.repo.name
    failing = selected & options.fail_on
    required = failing if options.fail_on_named else set()
    needed = "--fail-on %s needs the comparison with another commit, which %%s: %%s" % ",".join(sorted(required))
    try:
        found = find_changes(sources, options.clang_query, options.base, selected)
        if found is None and required:
            raise CheckError("%s is not the root of a git checkout" % sources.repo)
    except CheckError as error:
        if required:
            return NOTHING_COMPARED._replace(error=needed % ("could not be made", error), complete=False)
        return NOTHING_COMPARED._replace(
            summary=["%s: the working tree was not compared with another commit: %s" % (name, in_one_line(error))],
            complete=False,
        )
    if found is None:
        return NOTHING_COMPARED
    base_name, commit, changes = found.base.name, found.base.commit, found.changes

    # The lines that count against this commit, and of them those that give a reason: only they accept.
    counting = accepted_changes(sources.repo, commit, baseline_path, baseline.changes)
    counting = {key: line for key, line in counting.items() if key[0] in selected}
    accepted = {key: line for key, line in counting.items() if reason_of(line)}
    found_keys = {finding_key(change) for change in changes}
    reported = [change for change in changes if finding_key(change) not in accepted]
    stale = sorted(set(counting) - found_keys)
    notes = [
        NO_REASON % (baseline_path.name, " ".join(key))
        for key in sorted(set(counting) & (found_keys - set(accepted)))
    ]
    # A line with the name of a function alone names no function: a line accepts one, and says which.
    for key in list(stale):
        named = sorted(found[2] for found in found_keys if found[:2] == key[:2] and found[2].startswith(key[2] + "_["))
        if named:
            stale.remove(key)
            notes.append(NO_SIGNATURE % (baseline_path.name, " ".join(key), " or ".join(named)))
    # The lines of the checks that did not run stay as they are. Of the others, those that accept a change stay.
    entries = [(key, line) for key, line in baseline.changes if key[0] not in selected]
    entries += [(key, line) for key, line in accepted.items() if key in found_keys]
    entries += [
        (key, WITHOUT_REASON % " ".join(key))
        for key in sorted({finding_key(change) for change in reported if change.check in failing})
    ]

    lines = [
        "%s:%d: %s[%s] %s"
        % (change.path, change.line, "" if change.check in failing else "warning: ", change.check, change.message)
        for change in reported
    ]
    summary = []
    error = None
    if found.base.previous:
        summary.append(
            "%s: compared with the previous commit only, because the branch has no upstream branch: "
            "--base names another commit." % name
        )
    if found.base.apart:
        summary.append(
            "%s: %s is not in the history of the current branch, so what changed on its side since the two "
            "parted is reported too, as undone here: 'git merge-base HEAD %s' names the commit where they parted."
            % (name, base_name, options.base)
        )
    if found.incomplete:
        why = "the headers of %s do not compile with the packages that are installed now: %s" % (
            base_name,
            found.incomplete,
        )
        if required:
            error = needed % ("is incomplete", why)
        else:
            without = ", without the %d declaration(s) that an error is in" % found.left_out if found.left_out else ""
            summary.append(
                "%s: %s. They were compared as far as they could be read%s, so the comparison is incomplete."
                % (name, why, without)
            )
    failed = [change.check for change in reported if change.check in failing]
    if reported:
        parts = []
        for check, what in CHANGE_SUMMARIES:
            count = sum(change.check == check for change in reported)
            if count:
                parts.append("%d %s" % (count, what))
        named = {COMPARISON_CHECKS[change.check] for change in reported}
        summary.append(
            "%s: %s differ from %s. Applications that are already built depend on them: check each against %s below."
            % (name, in_words(parts), base_name, what_is_named(named))
        )
    if failed:
        asked_for = ": --fail-on names %s" % in_words(sorted(set(failed))) if options.fail_on_named else ""
        summary.append(
            "%s: %d of them fail%s the check%s." % (name, len(failed), "s" if len(failed) == 1 else "", asked_for)
        )
    if len(changes) > len(reported):
        summary.append(
            "%s: %d difference(s) from %s accepted by the baseline." % (name, len(changes) - len(reported), base_name)
        )
    return Comparison(lines, summary, len(failed), error, stale, entries, not found.incomplete, notes)


def run(options, output):
    started = time.time_ns()
    selected = selected_checks(options)
    # Only the comparisons of the source files run without reading the headers.
    reads_headers = bool(selected - SOURCE_CHECKS)
    sources = read_sources(options, with_flags=reads_headers)
    headers, findings = analyze(options, sources) if reads_headers else ([], [])
    baseline_path = options.baseline or default_baseline(options.repo.resolve())
    baseline = Baseline({}, []) if options.no_baseline else read_baseline(baseline_path)
    found_keys = {finding_key(finding) for finding in findings}

    comparison_checks = selected & set(COMPARISON_CHECKS)
    comparison = NOTHING_COMPARED
    if comparison_checks:
        comparison = compare_with_base(options, sources, comparison_checks, baseline, baseline_path)

    if options.update_baseline:
        if comparison.error:
            raise CheckError(comparison.error)
        # Entries of checks that did not run are kept as they are.
        entries = {key: line for key, line in baseline.entries.items() if key[0] not in selected}
        for key in found_keys:
            entries[key] = baseline.entries.get(key, WITHOUT_REASON % " ".join(key))
        lines = [entries[key] for key in sorted(entries)]
        # The lines of the comparison checks follow: all of them when nothing was compared.
        lines += [line for _, line in sorted(baseline.changes if comparison.entries is None else comparison.entries)]
        header = BASELINE_HEADER
        baseline_path.parent.mkdir(parents=True, exist_ok=True)
        baseline_path.write_text(header + "\n" + "\n".join(lines) + ("\n" if lines else ""))
        print("Wrote %d entries to %s" % (len(lines), baseline_path), file=output)
        without_reason = sum(reason_of(line) is None for line in lines)
        if without_reason:
            print(
                "%d of them give no reason yet and accept nothing: replace each TODO by the reason." % without_reason,
                file=output,
            )
        return EXIT_OK

    # An entry accepts its finding when it gives the reason.
    explained = {key for key, line in baseline.entries.items() if reason_of(line)}
    reported = [finding for finding in findings if finding_key(finding) not in explained]
    stale = [key for key in baseline.entries if key[0] in selected and key not in found_keys]
    stale = sorted(stale + comparison.stale)
    notes = [
        NO_REASON % (baseline_path.name, " ".join(key))
        for key in sorted(set(baseline.entries) & (found_keys - explained))
    ]

    for finding in reported:
        print("%s:%d: [%s] %s" % (finding.path, finding.line, finding.check, finding.message), file=output)
    for key in stale:
        print("%s: stale baseline entry, remove it: %s" % (baseline_path.name, " ".join(key)), file=output)
    for line in notes + comparison.notes + comparison.lines:
        print(line, file=output)

    if reads_headers:
        print(
            "%s: %d header(s) checked: %d finding(s), %d accepted by the baseline, %d stale baseline entr%s."
            % (
                options.repo.resolve().name,
                len(headers),
                len(reported),
                len(findings) - len(reported),
                len(stale),
                "y" if len(stale) == 1 else "ies",
            ),
            file=output,
        )
    for line in comparison.summary:
        print(line, file=output)
    named = {CHECKS[finding.check] for finding in reported}
    named.update(
        rule for check, rule in COMPARISON_CHECKS.items() if any("[%s]" % check in line for line in comparison.lines)
    )
    for heading, document, names in (
        ("Rules", RULES_DOCUMENT, named - CHECK_DOCUMENT_SECTIONS),
        ("Sections", CHECK_DOCUMENT, named & CHECK_DOCUMENT_SECTIONS),
    ):
        if names:
            path = rules_document(options.repo.resolve(), document)
            print("%s, in %s:" % (heading, path or Path(document).name), file=output)
            for each in sorted(names):
                print("  - " + each, file=output)
    if comparison.error:
        # After the findings, so that they are not lost: the run is still not a result.
        raise CheckError(comparison.error)
    status = EXIT_FINDINGS if reported or stale or comparison.failures else EXIT_OK
    if options.stamp and status == EXIT_OK and comparison.complete:
        write_stamp(options.stamp, sources.read, started, sources.compile_flags if reads_headers else None)
    return status


def main(arguments=None, output=sys.stdout):
    options = parse_arguments(arguments)
    if options.list_checks:
        for check, rule in CHECKS.items():
            print("%-21s %s" % (check, rule), file=output)
        for check, rule in COMPARISON_CHECKS.items():
            print("%-21s %s (in a git checkout; a warning when --fail-on leaves it out)" % (check, rule), file=output)
        return EXIT_OK
    try:
        if options.base_file:
            flags = compile_flags_of(options) if options.stamp else ()
            write_base_file(options.repo.resolve(), options.base, options.base_file, options.stamp, flags)
            return EXIT_OK
        return run(options, output)
    except CheckError as error:
        print("check-abi-safe-type-design: %s" % error, file=sys.stderr)
        return EXIT_ERROR


if __name__ == "__main__":
    sys.exit(main())
