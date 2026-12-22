#!/usr/bin/env python3

import importlib.util
import contextlib
import io
import json
import os
import re
import shutil
import subprocess
import tempfile
import textwrap
import unittest
from unittest import mock
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent.parent / "check-abi-safe-type-design.py"
SPEC = importlib.util.spec_from_file_location("check_abi_safe_type_design", SCRIPT)
checker = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(checker)

CLANG_QUERY = next((name for name in checker.CLANG_QUERY_NAMES if shutil.which(name)), None)

# A stand-in for the DALi base classes, outside the checked directories.
DALI_BASE = """
#pragma once
namespace Dali
{
class RefObject
{
public:
  RefObject();

protected:
  virtual ~RefObject();
  RefObject(const RefObject&);
  RefObject& operator=(const RefObject&);
};

class BaseObject : public RefObject
{
public:
  BaseObject();
  BaseObject(const BaseObject&)            = delete;
  BaseObject& operator=(const BaseObject&) = delete;

protected:
  ~BaseObject() override;
};

class BaseHandle
{
public:
  BaseHandle();
  ~BaseHandle();
  BaseHandle(const BaseHandle&);
  BaseHandle& operator=(const BaseHandle&);
  BaseHandle(BaseHandle&&) noexcept;
  BaseHandle& operator=(BaseHandle&&) noexcept;
};
} // namespace Dali
"""

BANNER = """
  // ============================================================
  // ABI-frozen virtual API.
  // WARNING: Do NOT add, reorder, remove, or change signatures.
  // ============================================================
"""


class TemporaryRepository:
    """A repository with only the headers a test writes."""

    def __init__(self, test):
        self.root = Path(tempfile.mkdtemp(prefix="abi-type-design-test-")).resolve()
        test.addCleanup(shutil.rmtree, self.root, True)
        self.write("deps/dali/base.h", DALI_BASE)
        for directory in ("module/public-api", "module/extension-api"):
            (self.root / directory).mkdir(parents=True)

    def write(self, path, text):
        target = self.root / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(textwrap.dedent(text))

    def header(self, path, text):
        self.write(path, "#pragma once\n#include <dali/base.h>\n" + textwrap.dedent(text))

    def arguments(self, *extra):
        return [
            "--repo",
            str(self.root),
            "--no-pkg-config",
            "--extra-arg=-I" + str(self.root / "deps"),
            "--header-dir",
            "module/public-api",
            "--header-dir",
            "module/extension-api",
        ] + list(extra)

    def findings(self, *extra):
        _, findings = checker.analyze(checker.parse_arguments(self.arguments("--no-baseline", *extra)))
        return findings

    def symbols(self, check):
        return sorted(finding.symbol for finding in self.findings("--check", check))

    def run(self, *extra):
        """The status and the output of a run in which the comparison checks give warnings.

        The tests of what a comparison check reports read the warning lines. A
        test that names --fail-on has what it names.
        """
        if "--fail-on" not in extra:
            extra = ("--fail-on", "none") + extra
        return self.run_as_built(*extra)

    def run_as_built(self, *extra):
        """The status and the output of a run with the options of the test alone, as a build runs the script."""
        output = io.StringIO()
        status = checker.main(self.arguments(*extra), output)
        return status, output.getvalue()

    def git(self, *arguments):
        identity = ["-c", "user.name=test", "-c", "user.email=test@example.invalid", "-c", "commit.gpgsign=false"]
        subprocess.run(
            ["git", "-C", str(self.root)] + identity + ["-c", "core.hooksPath=/dev/null"] + list(arguments),
            check=True,
            capture_output=True,
        )

    def commit(self, message="commit"):
        if not (self.root / ".git").exists():
            self.git("init", "--quiet", "--initial-branch=work")
        self.git("add", "--all")
        self.git("commit", "--quiet", "--allow-empty", "--message", message)


class DumpHeaderTest(unittest.TestCase):
    def test_class(self):
        node = checker.parse_dump_header(
            "CXXRecordDecl 0x6404c8013388 </repo/a/public-api/x.h:43:1, line:119:1> line:43:19 "
            "referenced class ThemeLoaderInterface definition"
        )
        self.assertEqual(("CXXRecordDecl", "/repo/a/public-api/x.h", 43, 1), node[:4])
        self.assertEqual("ThemeLoaderInterface", node.name)

    def test_implicit_class_name(self):
        node = checker.parse_dump_header("CXXRecordDecl 0x1 </repo/x.h:43:1, col:19> col:19 implicit class View")
        self.assertEqual("View", node.name)

    def test_method(self):
        node = checker.parse_dump_header(
            "CXXMethodDecl 0x2 </repo/x.h:108:3, line:111:3> line:108:33 GetThemeLoaderExtension "
            "'ThemeLoaderExtension *()' virtual"
        )
        self.assertEqual("GetThemeLoaderExtension", node.name)
        self.assertEqual(108, node.line)

    def test_enumerator_carries_the_enum_type(self):
        node = checker.parse_dump_header(
            "EnumConstantDecl 0x3 </repo/x.h:166:3, col:31> col:3 referenced ALL 'Dali::Ui::ProportionFlags'"
        )
        self.assertEqual("ALL", node.name)
        self.assertEqual("Dali::Ui::ProportionFlags", node.type_name)

    def test_unnamed_declaration(self):
        node = checker.parse_dump_header("CXXRecordDecl 0x4 </repo/x.h:5:1, line:8:1> line:5:1 struct definition")
        self.assertEqual("", node.name)

    def test_other_text_is_not_a_node(self):
        self.assertIsNone(checker.parse_dump_header("|-CXXRecordDecl 0x1 <col:1, col:7> col:7 implicit class A"))

    def end_of(self, line):
        return checker.range_end(checker.Bound(checker.parse_dump_header(line), "", [line]))

    def test_end_of_a_declaration(self):
        self.assertEqual((119, 1), self.end_of("CXXRecordDecl 0x1 </repo/x.h:43:1, line:119:1> line:43:19 class A definition"))
        self.assertEqual((43, 58), self.end_of("NamespaceDecl 0x1 </repo/x.h:43:1, col:58> col:11 Mode"))
        self.assertEqual((5, 13), self.end_of("EnumConstantDecl 0x1 </repo/x.h:5:13> col:13 NEVER 'Mode::Type'"))
        # A range that ends in another file is that of a macro.
        self.assertEqual((7, 3), self.end_of("VarDecl 0x1 </repo/x.h:7:3, /repo/macro.h:9:40> /repo/x.h:7:9 A 'int'"))
        self.assertEqual((9, 4), self.end_of("FunctionDecl 0x1 </repo/x.h:7:3, /repo/x.h:9:4> /repo/x.h:7:9 F 'void ()'"))

    def test_lines_of_the_errors_of_the_compiler(self):
        errors = [
            "/base/a.h:17:38: error: use of undeclared identifier 'no_such_name'",
            "/base/a.h:20:1: error: unknown type name 'Gone'",
            "/base/b.h:2:10: fatal error: 'no/such/header.h' file not found",
            "Error while processing /tmp/all-headers.cpp.",
        ]
        self.assertEqual({"/base/a.h": {17, 20}, "/base/b.h": {2}}, checker.error_lines(errors))

    def test_name_of_a_class_has_the_arguments_of_a_specialization(self):
        self.assertEqual("Log<1, base>", checker.class_name("Log", "template <unsigned int base> struct Log<1, base> {\n}"))
        self.assertEqual("Log<0, 2>", checker.class_name("Log", "template<> struct Log<0, 2> {\n}"))
        self.assertEqual("Ptr<T[], D>", checker.class_name("Ptr", "template <typename T, typename D> class Ptr<T[], D> {"))
        self.assertEqual("Ptr", checker.class_name("Ptr", "template <typename T, typename D = Ptr<int>> class Ptr {"))
        self.assertEqual("Actor", checker.class_name("Actor", "class Actor : public Base<Actor> {\n}"))
        self.assertEqual("Kind<bool>", checker.class_name("Kind", "template<> inline int Kind<bool>() {\n}"))
        self.assertEqual("operator==", checker.class_name("operator==", "template<> bool operator==<int>(int a) {"))

    def test_name_has_the_namespaces_inside_the_outermost_one(self):
        node = checker.parse_dump_header("VarDecl 0x1 </repo/x.h:12:3, col:20> col:13 TOP 'const float'")
        spaces = {"/repo/x.h": [((10, 1), (30, 1), "Mode"), ((11, 1), (14, 1), "Detail"), ((20, 1), (22, 1), "Other")]}
        self.assertEqual("Mode::Detail::", checker.namespace_prefix(spaces, node))
        self.assertEqual("", checker.namespace_prefix({"/repo/y.h": spaces["/repo/x.h"]}, node))
        # A namespace without a name has nothing to write.
        self.assertEqual("Mode::", checker.namespace_prefix({"/repo/x.h": [((10, 1), (30, 1), "Mode"), ((11, 1), (14, 1), "")]}, node))


class DefinitionShapeTest(unittest.TestCase):
    """What is left of the dump of a definition when the way it is written is taken out."""

    DUMP = [
        "CXXMethodDecl 0x10 </src/a.h:9:3, col:60> col:21 used Scaled 'int (int) const' implicit-inline",
        "|-ParmVarDecl 0x20 <col:28, col:32> col:32 used factor 'int' cinit",
        "| `-IntegerLiteral 0x21 <col:41> 'int' 1",
        "|-CompoundStmt 0x30 <col:46, col:60>",
        "| `-ReturnStmt 0x31 <col:48, col:58>",
        "|   `-ParenExpr 0x32 <col:55, col:58> 'int'",
        "|     `-BinaryOperator 0x33 <col:56, col:57> 'int' '*'",
        "|       |-MemberExpr 0x34 <col:56> 'const int' lvalue ->mValue 0x99",
        "|       `-DeclRefExpr 0x35 <col:57> 'int' lvalue ParmVar 0x20 'factor' 'int'",
        "|-WarnUnusedResultAttr 0x40 <col:5> nodiscard \"\"",
        "`-FullComment 0x50 <line:6:5, line:7:33>",
        "  `-ParamCommandComment 0x51 <col:6, col:33> [in] explicitly Param=\"factor\" ParamIndex=0",
        "",
    ]

    def test_lines_without_the_way_it_is_written(self):
        self.assertEqual(
            [
                "0 CXXMethodDecl Scaled 'int (int) const' implicit-inline",
                "1 ParmVarDecl #1 used 'int'",
                "1 CompoundStmt",
                "2 ReturnStmt",
                "3 BinaryOperator 'int' '*'",
                "4 MemberExpr 'const int' lvalue ->mValue",
                "4 DeclRefExpr 'int' lvalue ParmVar #1 'int'",
            ],
            checker.shape_lines(self.DUMP),
        )

    def test_same_shape_for_other_names_places_and_brackets(self):
        other = [
            "CXXMethodDecl 0xa0 </src/b.h:30:3, line:33:3> line:30:7 Scaled 'int (int) const' implicit-inline",
            "|-ParmVarDecl 0xb0 <col:14, col:18> col:18 used scale 'int'",
            "`-CompoundStmt 0xc0 <line:31:3, line:33:3>",
            "  `-ReturnStmt 0xc1 <line:32:5, col:19>",
            "    `-BinaryOperator 0xc3 <col:12, col:19> 'int' '*'",
            "      |-MemberExpr 0xc4 <col:12> 'const int' lvalue ->mValue 0x77",
            "      `-DeclRefExpr 0xc5 <col:19> 'int' lvalue ParmVar 0xb0 'scale' 'int'",
        ]
        self.assertEqual(checker.definition_shape(self.DUMP), checker.definition_shape(other))

    def test_another_shape_for_another_parameter_or_another_tree(self):
        other = [line.replace("ParmVar 0x20 'factor'", "ParmVar 0x88 'factor'") for line in self.DUMP]
        self.assertNotEqual(checker.definition_shape(self.DUMP), checker.definition_shape(other))
        other = [line.replace("'*'", "'+'") for line in self.DUMP]
        self.assertNotEqual(checker.definition_shape(self.DUMP), checker.definition_shape(other))

    def test_default_argument_of_a_lambda_stays(self):
        dump = [
            "VarDecl 0x10 </src/a.h:3:1, col:40> col:6 add '(lambda at /src/a.h:3:12)' cinit",
            "`-LambdaExpr 0x11 <col:12, col:40> '(lambda at /src/a.h:3:12)'",
            "  `-CXXMethodDecl 0x12 <col:14, col:40> col:12 operator() 'int (int) const' inline",
            "    `-ParmVarDecl 0x13 <col:15, col:27> col:19 used value 'int' cinit",
            "      `-IntegerLiteral 0x14 <col:27> 'int' 9",
        ]
        self.assertEqual(
            [
                "0 VarDecl add '(lambda)' cinit",
                "1 LambdaExpr '(lambda)'",
                "2 CXXMethodDecl operator() 'int (int) const' inline",
                "3 ParmVarDecl #1 used 'int' cinit",
                "4 IntegerLiteral 'int' 9",
            ],
            checker.shape_lines(dump),
        )

    def test_names_of_the_parameters_are_given(self):
        names = set()
        checker.shape_lines(self.DUMP, names)
        self.assertEqual({"factor"}, names)
        unnamed = ["FunctionDecl 0x10 </src/a.h:3:1, col:20> col:5 Get 'int (int)'", "`-ParmVarDecl 0x20 <col:9> col:12 'int'"]
        checker.shape_lines(unnamed, names)
        self.assertEqual({"factor"}, names)


class ReducedTextTest(unittest.TestCase):
    """The tokens of a printed definition that are compared beside its shape."""

    def test_brackets_parameter_names_and_warning_attributes_are_left_out(self):
        self.assertEqual(
            ("int", "Scaled", "int", "const", "{", "return", "mValue", "*", ";", "}"),
            checker.reduced_text("[[nodiscard]] int Scaled(int factor) const { return (mValue * factor); }", {"factor"}, True),
        )
        self.assertEqual(
            checker.reduced_text("int Get(int) { return 1; }", {"value"}, True),
            checker.reduced_text(
                '__attribute__((deprecated("")))  int Get(int value [[maybe_unused]]) __attribute__((warn_unused_result)) { return 1; }',
                {"value"},
                True,
            ),
        )

    def test_other_attributes_stay(self):
        self.assertIn("noinline", checker.reduced_text("__attribute__((noinline)) int Get() { return 1; }", set(), True))
        self.assertIn("likely", checker.reduced_text("int Get() { if (mValue) [[likely]] return 1; return 0; }", set(), True))

    def test_what_a_definition_names_stays(self):
        names = {"value"}
        for old, new in (
            ("return Alpha::Of<int>(value);", "return Alpha::Of<long>(value);"),
            ("return Alpha::Get(value);", "return Beta::Get(value);"),
            ("return Run(value);", "return Base::Run(value);"),
            ('return Find("a (b)");', 'return Find("a b");'),
            ("return value == 1;", "return value >= 1;"),
        ):
            with self.subTest(new=new):
                self.assertNotEqual(
                    checker.reduced_text("int Get(int value) { %s }" % old, names, True),
                    checker.reduced_text("int Get(int value) { %s }" % new, names, True),
                )

    def test_default_arguments_of_the_function_itself_are_left_out(self):
        def reduced(text):
            return checker.reduced_text(text, {"first", "second", "callback", "value"}, True)

        self.assertEqual(
            reduced("int Get(int first, Size second, Callback callback) { return first; }"),
            reduced("int Get(int first = (1 + 2), Size second = {3, 4}, Callback callback = [](int value = 5) { return value; }) { return first; }"),
        )
        self.assertEqual(
            reduced("bool operator()(int first) const noexcept(LIMIT == 1) { return first == 1; }"),
            reduced("bool operator()(int first = 1) const noexcept(LIMIT == 1) { return first == 1; }"),
        )
        # Not those of a lambda in the body, and not an assignment.
        self.assertNotEqual(
            reduced("int Get() { auto add = [](int value = 1) { return value; }; return add(); }"),
            reduced("int Get() { auto add = [](int value = 2) { return value; }; return add(); }"),
        )
        self.assertNotEqual(reduced("int Get(int first) { return (first = 1); }"), reduced("int Get(int first) { return (first = 2); }"))

    def test_value_keeps_what_is_behind_its_equals_sign(self):
        self.assertNotEqual(
            checker.reduced_text("constexpr int COUNT = Twice(1)", set(), False),
            checker.reduced_text("constexpr int COUNT = Twice(2)", set(), False),
        )
        self.assertEqual(
            checker.reduced_text("constexpr int COUNT = 2", set(), False),
            checker.reduced_text("constexpr int COUNT = (2)", set(), False),
        )


class ClangQueryLookupTest(unittest.TestCase):
    def fake_clang_query(self, name, version_output):
        directory = Path(tempfile.mkdtemp(prefix="abi-type-design-test-"))
        self.addCleanup(shutil.rmtree, directory, True)
        program = directory / name
        program.write_text("#!/bin/sh\necho '%s'\n" % version_output)
        program.chmod(0o755)
        return str(program)

    def test_version_is_read_from_the_version_output(self):
        self.assertEqual(checker.clang_query_version(self.fake_clang_query("a", "Ubuntu LLVM version 18.1.3")), 18)
        self.assertEqual(checker.clang_query_version(self.fake_clang_query("b", "LLVM version 10.0.0")), 10)
        self.assertIsNone(checker.clang_query_version(self.fake_clang_query("c", "no number here")))

    def test_clang_query_that_is_too_old_is_an_error(self):
        old = self.fake_clang_query("clang-query", "LLVM version 10.0.0")
        with self.assertRaises(checker.CheckError) as raised:
            checker.find_clang_query(old)
        self.assertIn("%d or newer" % checker.MINIMUM_CLANG_QUERY_VERSION, str(raised.exception))
        self.assertIn("is version 10", str(raised.exception))

    def test_clang_query_of_the_minimum_version_or_of_an_unknown_version_is_used(self):
        minimum = self.fake_clang_query("minimum", "LLVM version %d.0.0" % checker.MINIMUM_CLANG_QUERY_VERSION)
        unknown = self.fake_clang_query("unknown", "no number here")
        self.assertEqual(checker.find_clang_query(minimum), minimum)
        self.assertEqual(checker.find_clang_query(unknown), unknown)

    def test_missing_clang_query_is_an_error(self):
        with self.assertRaises(checker.CheckError) as raised:
            checker.find_clang_query("/nonexistent/clang-query")
        self.assertIn("was not found", str(raised.exception))

    def directory_that_is_the_path(self):
        """A new directory that is the whole PATH until the test ends."""
        directory = Path(tempfile.mkdtemp(prefix="abi-type-design-test-"))
        self.addCleanup(shutil.rmtree, directory, True)
        path = os.environ.get("PATH", "")
        os.environ["PATH"] = str(directory)
        self.addCleanup(os.environ.__setitem__, "PATH", path)
        return directory

    def program(self, directory, name, text):
        program = directory / name
        program.write_bytes(text.encode())
        program.chmod(0o755)
        return str(program)

    # A program whose shared library is gone ends like this.
    FAILS = "#!/bin/sh\necho 'error while loading shared libraries' >&2\nexit 127\n"
    # Not a program of this machine: it cannot be started.
    CANNOT_START = "\x7fELF"

    def test_clang_query_whose_version_command_fails_is_an_error(self):
        failing = self.program(self.directory_that_is_the_path(), "clang-query", self.FAILS)
        with self.assertRaises(checker.CheckError) as raised:
            checker.find_clang_query(failing)
        self.assertIn("%s --version failed with status 127" % failing, str(raised.exception))

    def test_clang_query_that_cannot_be_started_is_an_error(self):
        broken = self.program(self.directory_that_is_the_path(), "clang-query", self.CANNOT_START)
        with self.assertRaises(checker.CheckError) as raised:
            checker.find_clang_query(broken)
        self.assertIn("%s --version failed with" % broken, str(raised.exception))

    def test_clang_query_that_does_not_run_or_is_too_old_is_passed_over_for_the_next_one(self):
        directory = self.directory_that_is_the_path()
        self.program(directory, "clang-query", self.FAILS)
        self.program(directory, "clang-query-22", self.CANNOT_START)
        self.program(directory, "clang-query-20", "#!/bin/sh\necho 'LLVM version 13.0.1'\n")
        self.program(directory, "clang-query-18", "#!/bin/sh\necho 'LLVM version 18.1.3'\n")
        self.assertEqual("clang-query-18", checker.find_clang_query(None))

    def test_error_names_each_clang_query_that_cannot_be_used(self):
        directory = self.directory_that_is_the_path()
        self.program(directory, "clang-query", self.FAILS)
        self.program(directory, "clang-query-15", "#!/bin/sh\necho 'LLVM version 13.0.1'\n")
        with self.assertRaises(checker.CheckError) as raised:
            checker.find_clang_query(None)
        self.assertIn("clang-query --version failed with status 127", str(raised.exception))
        self.assertIn("clang-query-15 is version 13", str(raised.exception))


class PkgConfigFlagsTest(unittest.TestCase):
    """The compiler flags that pkg-config gives for the packages below the checked repository."""

    def fake_pkg_config(self, output):
        directory = Path(tempfile.mkdtemp(prefix="abi-type-design-test-"))
        self.addCleanup(shutil.rmtree, directory, True)
        program = directory / "pkg-config"
        program.write_text("#!/bin/sh\ncat <<'END'\n%s\nEND\n" % output)
        program.chmod(0o755)
        path = os.environ.get("PATH", "")
        os.environ["PATH"] = str(directory) + os.pathsep + path
        self.addCleanup(os.environ.__setitem__, "PATH", path)

    def test_flags_are_split_at_spaces(self):
        self.fake_pkg_config("-I/sdk/include -DNAME=1 ")
        self.assertEqual(["-I/sdk/include", "-DNAME=1"], checker.pkg_config_flags(["any"]))

    def test_space_that_pkg_config_escaped_stays_in_the_flag(self):
        self.fake_pkg_config("-I/my\\ sdk/include -I/other ")
        self.assertEqual(["-I/my sdk/include", "-I/other"], checker.pkg_config_flags(["any"]))

    def test_flags_of_a_run_are_those_given_and_those_of_pkg_config(self):
        self.fake_pkg_config("-I/sdk/include")
        options = checker.parse_arguments(["--extra-arg=-DGIVEN", "--pkg-config-module", "any"])
        self.assertEqual(["-DGIVEN", "-I/sdk/include"], checker.compile_flags_of(options))
        options = checker.parse_arguments(["--extra-arg=-DGIVEN", "--pkg-config-module", "any", "--no-pkg-config"])
        self.assertEqual(["-DGIVEN"], checker.compile_flags_of(options))


class BaselineFileTest(unittest.TestCase):
    def test_reads_entries_and_ignores_comments(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "baseline.txt"
            path.write_text("# header\n\nextension-slot a/public-api/x.h Holder  # closed set\n")
            baseline = checker.read_baseline(path)
            self.assertEqual([("extension-slot", "a/public-api/x.h", "Holder")], list(baseline.entries))
            self.assertEqual([], baseline.changes)

    def test_rejects_an_unknown_check(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "baseline.txt"
            path.write_text("no-such-check a/public-api/x.h Holder\n")
            with self.assertRaises(checker.CheckError) as raised:
                checker.read_baseline(path)
            # A baseline with a line of a check that is newer than the script is read by the older script too.
            self.assertIn("baseline.txt:1: 'no-such-check' is not a check of this script", str(raised.exception))

    def test_lines_of_a_comparison_check_are_read_apart_and_may_repeat(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "baseline.txt"
            first = "member-change a/public-api/x.h Holder  # 3.0.5: wanted"
            second = "member-change a/public-api/x.h Holder  # 3.0.6: wanted again"
            path.write_text("extension-slot a/public-api/x.h Holder  # closed set\n%s\n%s\n" % (first, second))
            baseline = checker.read_baseline(path)
            self.assertEqual([("extension-slot", "a/public-api/x.h", "Holder")], list(baseline.entries))
            key = ("member-change", "a/public-api/x.h", "Holder")
            self.assertEqual([(key, first), (key, second)], baseline.changes)

    def test_rejects_a_line_without_a_symbol(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "baseline.txt"
            path.write_text("member-change a/public-api/x.h  # wanted\n")
            with self.assertRaises(checker.CheckError):
                checker.read_baseline(path)

    def test_missing_file_is_empty(self):
        self.assertEqual(checker.Baseline({}, []), checker.read_baseline(Path("/nonexistent/baseline.txt")))

    def test_each_repository_keeps_its_own_baseline(self):
        self.assertEqual(
            Path("/work/some-repository/scripts/abi-safe-type-design-baseline.txt"),
            checker.default_baseline(Path("/work/some-repository")),
        )

    def test_rule_document_is_the_one_of_the_checked_repository_or_of_this_source_tree(self):
        beside_script = SCRIPT.parent.parent / checker.RULES_DOCUMENT
        self.assertTrue(beside_script.is_file())
        with tempfile.TemporaryDirectory() as directory:
            checked = Path(directory)
            self.assertEqual(str(beside_script), checker.rules_document(checked))
            (checked / "rules").mkdir()
            (checked / checker.RULES_DOCUMENT).write_text("# Rules\n")
            self.assertEqual(checker.RULES_DOCUMENT, checker.rules_document(checked))

    def test_check_document_is_found_as_the_rule_document_is(self):
        beside_script = SCRIPT.parent.parent / checker.CHECK_DOCUMENT
        self.assertTrue(beside_script.is_file())
        with tempfile.TemporaryDirectory() as directory:
            checked = Path(directory)
            self.assertEqual(str(beside_script), checker.rules_document(checked, checker.CHECK_DOCUMENT))
            (checked / "rules").mkdir()
            (checked / checker.CHECK_DOCUMENT).write_text("# Running\n")
            self.assertEqual(checker.CHECK_DOCUMENT, checker.rules_document(checked, checker.CHECK_DOCUMENT))

    def test_sections_are_headings_of_the_check_document(self):
        text = (SCRIPT.parent.parent / checker.CHECK_DOCUMENT).read_text()
        headings = set(re.findall(r"^## (.+)$", text, re.MULTILINE))
        self.assertTrue(checker.CHECK_DOCUMENT_SECTIONS)
        self.assertLessEqual(set(checker.CHECK_DOCUMENT_SECTIONS), headings)

    def test_rules_are_rules_of_the_rule_document(self):
        text = (SCRIPT.parent.parent / checker.RULES_DOCUMENT).read_text()
        rules = set(re.findall(r"^## Rule: (.+)$", text, re.MULTILINE))
        named = set(checker.CHECKS.values()) | set(checker.COMPARISON_CHECKS.values())
        self.assertEqual(set(), named - rules - checker.CHECK_DOCUMENT_SECTIONS)


@unittest.skipIf(CLANG_QUERY is None, "clang-query is not installed")
class CheckTest(unittest.TestCase):
    def setUp(self):
        self.repository = TemporaryRepository(self)

    def test_owner_copy(self):
        self.repository.header(
            "module/public-api/owner.h",
            """
            class Owner
            {
            public:
              Owner();
              ~Owner();

            private:
              struct Impl;
              Impl* mImpl;
            };

            class OwnerWithDefaultedCopy
            {
            public:
              ~OwnerWithDefaultedCopy();
              OwnerWithDefaultedCopy(const OwnerWithDefaultedCopy&)            = default;
              OwnerWithDefaultedCopy& operator=(const OwnerWithDefaultedCopy&) = default;

            private:
              int* mData;
            };

            class OwnerWithDeletedCopy
            {
            public:
              ~OwnerWithDeletedCopy();
              OwnerWithDeletedCopy(const OwnerWithDeletedCopy&)            = delete;
              OwnerWithDeletedCopy& operator=(const OwnerWithDeletedCopy&) = delete;

            private:
              int* mData;
            };

            class OwnerUnderNoncopyableBase : public Dali::BaseObject
            {
            protected:
              ~OwnerUnderNoncopyableBase() override;

            private:
              int* mData;
            };

            class OwnerThatOnlyMoves
            {
            public:
              ~OwnerThatOnlyMoves();
              OwnerThatOnlyMoves(OwnerThatOnlyMoves&&) noexcept;

            private:
              int* mData;
            };

            struct Borrower
            {
              int* mBorrowed;
            };
            """,
        )
        self.assertEqual(["Owner", "OwnerWithDefaultedCopy"], self.repository.symbols("owner-copy"))
        # The declared move constructor deletes the copy operations, so nothing is released twice;
        # what is left is an incomplete set of special member functions.
        self.assertIn("OwnerThatOnlyMoves", self.repository.symbols("special-members"))

    def test_special_members(self):
        self.repository.header(
            "module/public-api/members.h",
            """
            class CompleteHandle : public Dali::BaseHandle
            {
            public:
              CompleteHandle();
              ~CompleteHandle();
              CompleteHandle(const CompleteHandle&);
              CompleteHandle& operator=(const CompleteHandle&);
              CompleteHandle(CompleteHandle&&) noexcept;
              CompleteHandle& operator=(CompleteHandle&&) noexcept;
            };

            class BareHandle : public Dali::BaseHandle
            {
            public:
              BareHandle();
            };

            class InlineDestructorHandle : public Dali::BaseHandle
            {
            public:
              ~InlineDestructorHandle() = default;
              InlineDestructorHandle(const InlineDestructorHandle&);
              InlineDestructorHandle& operator=(const InlineDestructorHandle&);
              InlineDestructorHandle(InlineDestructorHandle&&) noexcept;
              InlineDestructorHandle& operator=(InlineDestructorHandle&&) noexcept;
            };

            class CopyableInterface
            {
            public:
              virtual ~CopyableInterface();
              virtual void Run() = 0;
            };

            class NoncopyableInterface
            {
            public:
              virtual ~NoncopyableInterface();
              virtual void Run() = 0;
              NoncopyableInterface(const NoncopyableInterface&)            = delete;
              NoncopyableInterface& operator=(const NoncopyableInterface&) = delete;
            };

            class CopyableBody : public Dali::RefObject
            {
            };

            class Body : public Dali::BaseObject
            {
            };

            class DestructorOnly
            {
            public:
              ~DestructorOnly();
            };

            class CopyWithoutMove
            {
            public:
              ~CopyWithoutMove();
              CopyWithoutMove(const CopyWithoutMove&);
              CopyWithoutMove& operator=(const CopyWithoutMove&);
            };

            class HalfCopy
            {
            public:
              HalfCopy(const HalfCopy&);
            };

            struct Value
            {
              int x;
              int y;
            };
            """,
        )
        self.assertEqual(
            [
                "BareHandle",
                "CopyWithoutMove",
                "CopyableBody",
                "CopyableInterface",
                "DestructorOnly",
                "HalfCopy",
                "InlineDestructorHandle::~InlineDestructorHandle",
            ],
            self.repository.symbols("special-members"),
        )

    def test_move_noexcept(self):
        self.repository.header(
            "module/public-api/move.h",
            """
            class Throwing
            {
            public:
              Throwing(Throwing&&);
              Throwing& operator=(Throwing&&);
            };

            class Nothrow
            {
            public:
              Nothrow(Nothrow&&) noexcept;
              Nothrow& operator=(Nothrow&&) noexcept;
            };

            class Immovable
            {
            public:
              Immovable(Immovable&&)            = delete;
              Immovable& operator=(Immovable&&) = delete;
            };
            """,
        )
        self.assertEqual(["Throwing::Throwing", "Throwing::operator="], self.repository.symbols("move-noexcept"))

    def test_enum_sentinel(self):
        self.repository.header(
            "module/public-api/enums.h",
            """
            enum class Implicit { A, B, MAX_COUNT };
            enum class FollowsPrevious { A, B, COUNT = B + 1 };
            enum class Pinned { START = 100, A, MAX_COUNT = START + 1000 };
            enum class Alignment { BEGIN, CENTER, END };
            enum Format { FIRST_VALID_FORMAT = 0, RGB = 0, RGBA, LAST_VALID_FORMAT = RGBA };
            enum class Property { LOOP_COUNT, DURATION };
            enum class RangeBound { A = 0, MODULE_PROPERTY_MAX = 10000 };
            """,
        )
        self.assertEqual(
            ["FollowsPrevious::COUNT", "Format::FIRST_VALID_FORMAT", "Format::LAST_VALID_FORMAT", "Implicit::MAX_COUNT"],
            self.repository.symbols("enum-sentinel"),
        )

    def test_all_flag(self):
        self.repository.header(
            "module/public-api/flags.h",
            """
            enum class Closed : unsigned { NONE = 0, A = 1 << 0, B = 1 << 1, ALL = A | B };
            enum class Transitive : unsigned { NONE = 0x0, A = 1 << 0, B = 1 << 1, AB = A | B, ALL = AB };
            enum class Complement : unsigned { NONE = 0, A = 1 << 0, ALL = ~0u };
            enum class Literal : unsigned { NONE = 0, A = 1 << 0, B = 1 << 1, ALL = 0x3 };
            enum class Grown : unsigned { A = 1 << 0, B = 1 << 1, C = 1 << 2, ALL = A | B };
            enum class Open : unsigned { A = 1 << 0, B = 1 << 1 };
            """,
        )
        findings = self.repository.findings("--check", "all-flag")
        self.assertEqual(["Complement::ALL", "Grown::ALL", "Literal::ALL"], sorted(f.symbol for f in findings))
        grown = next(f for f in findings if f.symbol == "Grown::ALL")
        self.assertIn("does not include C;", grown.message)

    def test_extension_slot(self):
        self.repository.header(
            "module/public-api/slot.h",
            """
            class WithSlot
            {
            public:
              class Extension;
            %(banner)s
              virtual ~WithSlot();
              virtual void OnEvent() = 0;
              virtual Extension* GetExtension()
              {
                return nullptr;
              }
            };

            class OverridesOnly : public WithSlot
            {
            public:
              void OnEvent() override;
            };

            class WithoutSlot
            {
            public:
              virtual ~WithoutSlot();
              virtual void OnEvent() = 0;
            };

            class SlotNotLast
            {
            public:
              class Extension;
            %(banner)s
              virtual void OnEvent() = 0;
              virtual Extension* GetExtension();
              virtual void OnLateEvent();
            };

            class WithoutBanner
            {
            public:
              class Extension;
              virtual void OnEvent() = 0;
              virtual Extension* GetExtension();
            };
            """
            % {"banner": BANNER},
        )
        self.repository.header(
            "module/extension-api/impl.h",
            """
            class HidingImpl
            {
            public:
              class Extension;
            %(banner)s
              virtual void OnEvent() = 0;
              virtual Extension* GetHidingImplExtension();
            };

            class NamedImpl
            {
            public:
              class NamedImplExtension;
            %(banner)s
              virtual void OnEvent() = 0;
              virtual NamedImplExtension* GetNamedImplExtension();
            };
            """
            % {"banner": BANNER},
        )
        self.assertEqual(
            ["HidingImpl::Extension", "SlotNotLast::OnLateEvent", "WithoutBanner::banner", "WithoutSlot"],
            self.repository.symbols("extension-slot"),
        )

    def test_std_type_and_include(self):
        self.repository.header(
            "module/public-api/std.h",
            """
            #include <cstdint>
            #include <initializer_list>
            #include <string>
            #include <vector>

            class Text
            {
            public:
              void Set(const std::string& text);
              std::vector<int> Get() const;
              void Fill(std::initializer_list<int> values);
              void Resize(std::size_t size, uint32_t flags);

            private:
              std::string mText;
            };

            inline int Count()
            {
              std::string local;
              return 0;
            }

            struct Sequence : std::vector<int>
            {
            };
            """,
        )
        self.assertEqual(["Get", "Sequence", "Set", "local", "mText"], self.repository.symbols("std-type"))
        self.assertEqual(["<string>", "<vector>"], self.repository.symbols("std-include"))

    def test_the_current_directory_is_checked_by_default(self):
        self.assertEqual(Path.cwd(), checker.parse_arguments([]).repo)

    def test_other_directories_are_not_checked(self):
        self.repository.header("module/public-api/empty.h", "struct Placeholder { int x; };\n")
        self.repository.header("module/internal/owner.h", "class Owner { public: ~Owner(); int* mData; };\n")
        self.assertEqual([], self.repository.findings())

    def test_baseline_accepts_a_finding_and_reports_a_stale_entry(self):
        self.repository.header("module/public-api/a.h", "class DestructorOnly { public: ~DestructorOnly(); };\n")
        baseline = self.repository.root / "baseline.txt"

        status, output = self.repository.run("--baseline", str(baseline))
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn("module/public-api/a.h:3: [special-members] DestructorOnly declares a destructor", output)
        self.assertIn("Write the Special Member Functions by Kind of Class", output)

        baseline.write_text("special-members module/public-api/a.h DestructorOnly  # released\n")
        status, output = self.repository.run("--baseline", str(baseline))
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("0 finding(s), 1 accepted by the baseline", output)

        self.repository.header("module/public-api/a.h", "struct Fixed { int x; };\n")
        status, output = self.repository.run("--baseline", str(baseline))
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn("stale baseline entry", output)

    def test_baseline_of_the_checked_repository_is_used_by_default(self):
        self.repository.header("module/public-api/a.h", "class DestructorOnly { public: ~DestructorOnly(); };\n")
        self.repository.write(
            "scripts/abi-safe-type-design-baseline.txt",
            "special-members module/public-api/a.h DestructorOnly  # released\n",
        )
        status, output = self.repository.run()
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(self.repository.root.name + ": 1 header(s) checked: 0 finding(s), 1 accepted", output)

    def test_update_baseline_keeps_reasons(self):
        self.repository.header(
            "module/public-api/a.h",
            "class First { public: ~First(); };\nclass Second { public: ~Second(); };\n",
        )
        baseline = self.repository.root / "baseline.txt"
        baseline.write_text("special-members module/public-api/a.h First  # released in 1.0\n")

        status, _ = self.repository.run("--baseline", str(baseline), "--update-baseline")
        self.assertEqual(checker.EXIT_OK, status)
        text = baseline.read_text()
        self.assertIn("special-members module/public-api/a.h First  # released in 1.0\n", text)
        self.assertIn("special-members module/public-api/a.h Second  # TODO: give the reason\n", text)

        # The line that was written accepts nothing until a person gives the reason.
        status, output = self.repository.run("--baseline", str(baseline))
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn("[special-members] Second", output)
        self.assertNotIn("[special-members] First", output)
        self.assertIn(
            "baseline.txt: baseline entry without a reason accepts nothing, give the reason: "
            "special-members module/public-api/a.h Second\n",
            output,
        )
        self.assertIn("1 finding(s), 1 accepted by the baseline, 0 stale baseline entries.", output)

        baseline.write_text(text.replace("TODO: give the reason", "released in 1.0 as well"))
        status, output = self.repository.run("--baseline", str(baseline))
        self.assertEqual(checker.EXIT_OK, status)
        self.assertNotIn("without a reason", output)

    def test_baseline_entry_without_a_reason_accepts_nothing(self):
        self.repository.header("module/public-api/a.h", "class First { public: ~First(); };\n")
        baseline = self.repository.root / "baseline.txt"
        for line in (
            "special-members module/public-api/a.h First",
            "special-members module/public-api/a.h First  #",
            "special-members module/public-api/a.h First  # todo",
        ):
            baseline.write_text(line + "\n")
            status, output = self.repository.run("--baseline", str(baseline))
            self.assertEqual(checker.EXIT_FINDINGS, status, line)
            self.assertIn("[special-members] First", output)
            self.assertIn("baseline entry without a reason accepts nothing", output)
            self.assertNotIn("stale", output.replace("0 stale baseline entries", ""))

    def test_update_baseline_says_how_many_entries_have_no_reason(self):
        self.repository.header("module/public-api/a.h", "class First { public: ~First(); };\n")
        baseline = self.repository.root / "baseline.txt"
        status, output = self.repository.run("--baseline", str(baseline), "--update-baseline")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("1 of them give no reason yet and accept nothing: replace each TODO by the reason.\n", output)

    def test_header_that_does_not_compile_is_an_error(self):
        self.repository.header("module/public-api/a.h", "#include <no/such/header.h>\nstruct A { int x; };\n")
        status, _ = self.repository.run("--no-baseline")
        self.assertEqual(checker.EXIT_ERROR, status)

    def test_string_literal_with_the_word_error_is_not_a_compile_error(self):
        self.repository.header(
            "module/public-api/a.h",
            'struct A { int x; };\ninline const char* Message() { return "error: not a diagnostic"; }\n',
        )
        status, _ = self.repository.run("--no-baseline")
        self.assertEqual(checker.EXIT_OK, status)


INLINE_HEADER = """
#define LIMIT 10
#define TWICE(x) ((x) + (x))
struct Example
{
  // Returns the value.
  int Get() const { return mValue; }
  int Limited() const { return mValue > LIMIT ? LIMIT : mValue; }
  int Scaled(int factor) const { return mValue * factor; }
  float Scaled(float factor) const { return static_cast<float>(mValue) * factor; }
  template<typename T> T As() const { return static_cast<T>(mValue); }
  static constexpr int COUNT = 2;
  int mValue{0};
};
constexpr float TOLERANCE = 0.01f;
inline int Twice(int value) { return TWICE(value); }
inline int UseTemplate() { return Example().As<int>() + Example().As<long>(); }
inline int Minus(int left, int right, int rest) { return left - right - rest; }
"""


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class InlineChangeTest(unittest.TestCase):
    """The warnings for inline code and values that differ from another commit."""

    PATH = "module/public-api/example.h"

    def setUp(self):
        self.repository = TemporaryRepository(self)
        self.repository.header(self.PATH, INLINE_HEADER)
        self.repository.commit("base")

    def edit(self, old, new):
        path = self.repository.root / self.PATH
        text = path.read_text()
        self.assertIn(old, text)
        path.write_text(text.replace(old, new))

    def warnings(self, *extra):
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", *extra)
        self.assertEqual(checker.EXIT_OK, status)
        return [line.split("[inline-change] ", 1)[1] for line in output.splitlines() if "[inline-change]" in line]

    def test_unchanged_headers_have_no_warning(self):
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertEqual(1, len(output.splitlines()), output)

    def test_changed_body_is_a_warning_and_not_a_failure(self):
        self.edit("return mValue; }", "return mValue + 1; }")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(self.PATH + ":9: warning: [inline-change] the inline definition of Example::Get", output)
        self.assertIn("1 inline definition(s) or value(s) differ from HEAD (", output)

    def test_base_given_as_a_hash_is_printed_once(self):
        self.edit("return mValue; }", "return mValue + 1; }")
        commit = subprocess.run(
            ["git", "-C", str(self.repository.root), "rev-parse", "HEAD"], check=True, capture_output=True, text=True
        ).stdout.strip()
        status, output = self.repository.run("--no-baseline", "--base", commit)
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("[int () const] differs from %s\n" % commit[:8], output)
        self.assertIn("Keep Changeable Logic and Values Out of Public Headers", output)
        self.assertIn("0 finding(s)", output)

    def test_comments_and_layout_are_not_a_change(self):
        self.edit("// Returns the value.", "// Returns the stored value,\n  // unchanged.")
        self.edit("int Get() const { return mValue; }", "int Get() const\n  {\n    return   mValue; /* same */\n  }")
        self.edit("#define LIMIT 10", "#define LIMIT    10 // the limit")
        self.assertEqual([], self.warnings())

    def test_renamed_parameter_is_not_a_change(self):
        self.edit("int Scaled(int factor) const { return mValue * factor; }", "int Scaled(int scale) const { return mValue * scale; }")
        self.edit("inline int Twice(int value) { return TWICE(value); }", "inline int Twice(int number) { return TWICE(number); }")
        self.assertEqual([], self.warnings())

    def test_renamed_parameter_with_its_doc_comment_is_not_a_change(self):
        self.edit(
            "  int Scaled(int factor) const { return mValue * factor; }",
            "  /**\n   * @brief Scales the value.\n   * @param[in] scale The scale\n   */\n"
            "  int Scaled(int scale) const { return mValue * scale; }",
        )
        self.assertEqual([], self.warnings())

    def test_parameters_that_change_places_are_a_change(self):
        self.edit("int Minus(int left, int right, int rest)", "int Minus(int right, int left, int rest)")
        warnings = self.warnings()
        self.assertEqual(1, len(warnings))
        self.assertIn("the inline definition of Minus [int (int, int, int)] differs", warnings[0])

    def test_parameter_that_another_name_stands_for_is_a_change(self):
        self.edit("inline int Twice(int value) { return TWICE(value); }", "inline int Twice(int number) { return TWICE(LIMIT); }")
        self.assertEqual(1, len(self.warnings()))

    def test_brackets_around_an_expression_are_not_a_change(self):
        self.edit("return mValue; }", "return (mValue); }")
        self.edit("return left - right - rest; }", "return ((left - right) - (rest)); }")
        self.edit("COUNT = 2;", "COUNT = (2);")
        self.edit("TOLERANCE = 0.01f;", "TOLERANCE = (0.01f);")
        self.edit("int mValue{0};", "int mValue{(0)};")
        self.assertEqual([], self.warnings())

    def test_brackets_that_change_the_order_are_a_change(self):
        self.edit("return left - right - rest; }", "return left - (right - rest); }")
        warnings = self.warnings()
        self.assertEqual(1, len(warnings))
        self.assertIn("the inline definition of Minus", warnings[0])

    def test_brackets_that_decltype_auto_takes_its_type_from_are_a_change(self):
        # 'return (t.x);' returns a reference where 'return t.x;' returns a value. In a template the tree has no type for it.
        path = "module/public-api/deduced.h"
        text = (
            "template<typename T> decltype(auto) First(T& t) { return t.x; }\n"
            "template<typename T> decltype(auto) Second(T& t) { return t.x; }\n"
            "template<typename T> auto Third(T& t) { return t.x; }\n"
        )
        self.repository.header(path, text)
        self.repository.commit("deduced")
        self.repository.header(path, text.replace("First(T& t) { return t.x; }", "First(T& t) { return (t.x); }").replace("Third(T& t) { return t.x; }", "Third(T& t) { return (t.x); }"))
        warnings = self.warnings("--check", "inline-change")
        self.assertEqual(1, len(warnings), warnings)
        self.assertIn("the inline definition of First ", warnings[0])

    def test_attribute_that_asks_for_a_warning_is_not_a_change(self):
        self.edit("  int Get() const {", "  [[nodiscard]] int Get() const {")
        self.edit("  int Scaled(int factor) const {", '  [[deprecated("use Limited")]] int Scaled([[maybe_unused]] int factor) const {')
        self.assertEqual([], self.warnings())

    def test_another_thing_of_the_same_name_and_type_is_a_change(self):
        # What the tree of a definition does not always say: the scope and the template arguments a name is written with.
        path = "module/public-api/scopes.h"
        text = (
            "namespace Alpha { int Get(); template<typename T> int Of(); }\n"
            "namespace Beta { int Get(); }\n"
            "struct Base { virtual int Run() const; };\n"
            "struct Caller : Base\n"
            "{\n"
            "  int Function(int value) const { return Alpha::Get() + value; }\n"
            "  int Template(int value) const { return Alpha::Of<int>() + value; }\n"
            "  int Virtual(int value) const { return Run() + value; }\n"
            "  int Unchanged(int value) const { return Alpha::Of<int>() + Alpha::Get() + Run() + value; }\n"
            "};\n"
        )
        self.repository.header(path, text)
        self.repository.commit("scopes")
        for old, new in (
            ("Function(int value) const { return Alpha::Get()", "Function(int number) const { return Beta::Get()"),
            ("Template(int value) const { return Alpha::Of<int>()", "Template(int number) const { return Alpha::Of<long>()"),
            ("Virtual(int value) const { return Run()", "Virtual(int number) const { return Base::Run()"),
            ("Unchanged(int value)", "Unchanged(int number)"),
        ):
            self.assertIn(old, text)
            text = text.replace(old, new)
        text = text.replace("+ value;", "+ number;")
        self.repository.header(path, text)
        warnings = self.warnings("--check", "inline-change")
        self.assertEqual(3, len(warnings), warnings)
        for name in ("Caller::Function", "Caller::Template", "Caller::Virtual"):
            self.assertTrue(any("the inline definition of %s " % name in line for line in warnings), name)

    def test_attribute_that_changes_the_code_is_a_change(self):
        self.edit("inline int Twice(int value)", "__attribute__((noinline)) inline int Twice(int value)")
        warnings = self.warnings()
        self.assertEqual(1, len(warnings))
        self.assertIn("the inline definition of Twice", warnings[0])

    def test_only_the_changed_overload_is_reported(self):
        self.edit("return mValue * factor; }", "return mValue * factor * 2; }")
        warnings = self.warnings()
        self.assertEqual(1, len(warnings))
        self.assertIn("Example::Scaled [int (int) const]", warnings[0])

    def test_template_body_is_reported_once(self):
        self.edit("return static_cast<T>(mValue); }", "return static_cast<T>(mValue + 1); }")
        warnings = self.warnings()
        self.assertEqual(1, len(warnings))
        self.assertIn("the inline definition of Example::As", warnings[0])

    def test_values_and_member_initializers(self):
        self.edit("COUNT = 2;", "COUNT = 3;")
        self.edit("TOLERANCE = 0.01f;", "TOLERANCE = 0.02f;")
        self.edit("int mValue{0};", "int mValue{1};")
        warnings = self.warnings()
        self.assertEqual(3, len(warnings))
        self.assertTrue(any(line.startswith("the value of Example::COUNT differs") for line in warnings))
        self.assertTrue(any(line.startswith("the value of TOLERANCE differs") for line in warnings))
        self.assertTrue(any(line.startswith("the default member initializer of Example::mValue") for line in warnings))

    def test_macro_and_the_inline_code_that_expands_it(self):
        self.edit("#define LIMIT 10", "#define LIMIT 20")
        warnings = self.warnings()
        self.assertEqual(2, len(warnings))
        self.assertTrue(any(line.startswith("the definition of macro LIMIT differs") for line in warnings))
        self.assertTrue(any(line.startswith("the inline definition of Example::Limited") for line in warnings))

    def test_new_definitions_are_not_reported(self):
        self.edit("inline int Twice(int value) { return TWICE(value); }", "inline int Twice(int value) { return TWICE(value); }\ninline int Thrice(int value) { return 3 * value; }")
        self.edit("constexpr float TOLERANCE = 0.01f;", "constexpr float TOLERANCE = 0.01f;\nconstexpr int ADDED = 1;")
        self.edit("#define LIMIT 10", "#define LIMIT 10\n#define ADDED_LIMIT 20")
        self.assertEqual([], self.warnings())

    def test_only_the_selected_checks_run(self):
        self.edit("return mValue; }", "return mValue + 1; }")
        self.assertEqual([], self.warnings("--check", "owner-copy"))
        self.assertEqual(1, len(self.warnings("--check", "inline-change")))

    def test_directory_that_is_not_a_git_checkout_is_not_compared(self):
        shutil.rmtree(self.repository.root / ".git")
        self.edit("return mValue; }", "return mValue + 1; }")
        status, output = self.repository.run("--no-baseline")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertEqual(1, len(output.splitlines()), output)

    def test_without_the_git_program_nothing_is_compared(self):
        self.edit("return mValue; }", "return mValue + 1; }")
        run_program = subprocess.run
        find_program = shutil.which

        def run_without_git(command, *arguments, **options):
            if command[0] == "git":
                raise FileNotFoundError(command[0])
            return run_program(command, *arguments, **options)

        def find_without_git(name, *arguments, **options):
            return None if name == "git" else find_program(name, *arguments, **options)

        with mock.patch.object(checker.subprocess, "run", run_without_git):
            with mock.patch.object(checker.shutil, "which", find_without_git):
                status, output = self.repository.run("--no-baseline")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertEqual(1, len(output.splitlines()), output)

    def test_checkout_that_git_cannot_read_is_said_and_is_not_a_failure(self):
        self.edit("return mValue; }", "return mValue + 1; }")
        (self.repository.root / ".git" / "HEAD").write_text("not a reference\n")
        status, output = self.repository.run("--no-baseline")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("was not compared with another commit: git cannot read this checkout", output)
        self.assertNotIn("[inline-change]", output)

    def test_base_is_the_previous_commit_or_where_the_branch_left_its_upstream(self):
        self.edit("return mValue; }", "return mValue + 1; }")
        self.repository.commit("first change")
        self.edit("TOLERANCE = 0.01f;", "TOLERANCE = 0.02f;")
        self.repository.commit("second change")

        # No upstream branch: the previous commit, and the run says that it is no more than that.
        only_previous = ": compared with the previous commit only, because the branch has no upstream branch: "
        status, output = self.repository.run("--no-baseline")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("the value of TOLERANCE differs from HEAD^ (", output)
        self.assertNotIn("Example::Get", output)
        self.assertIn(only_previous + "--base names another commit.\n", output)

        # A commit that is named is what was asked for.
        status, output = self.repository.run("--no-baseline", "--base", "HEAD^")
        self.assertNotIn(only_previous, output)

        # With an upstream branch: everything since the branch left it.
        self.repository.git("branch", "released", "HEAD~2")
        self.repository.git("branch", "--set-upstream-to=released")
        status, output = self.repository.run("--no-baseline")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("the value of TOLERANCE differs from released (", output)
        self.assertIn("the inline definition of Example::Get", output)
        self.assertNotIn(only_previous, output)

    def test_upstream_that_shares_no_commit_with_the_checkout_is_not_compared(self):
        # A shallow clone whose upstream branch has moved on: the commit where the branch left it is not there.
        clone = TemporaryRepository.__new__(TemporaryRepository)
        clone.root = Path(tempfile.mkdtemp(prefix="abi-type-design-test-")).resolve()
        self.addCleanup(shutil.rmtree, clone.root, True)
        origin = "file://" + str(self.repository.root)
        subprocess.run(["git", "clone", "--quiet", "--depth", "1", origin, str(clone.root)], check=True, capture_output=True)
        self.edit("TOLERANCE = 0.01f;", "TOLERANCE = 0.02f;")
        self.repository.commit("merged upstream after the branch left")
        # git keeps no directory that is empty.
        (clone.root / "module/extension-api").mkdir()
        header = clone.root / self.PATH
        header.write_text(header.read_text().replace("return mValue; }", "return mValue + 1; }"))
        clone.commit("local work")
        clone.git("fetch", "--quiet", "--depth", "1")

        status, output = clone.run("--no-baseline")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(
            "was not compared with another commit: no commit to compare with: the commit where the branch "
            "left origin/work is not in this checkout, as in a shallow clone; name one with --base\n",
            output,
        )
        # Not the tip of the upstream branch: its change would be reported as undone here.
        self.assertNotIn("TOLERANCE", output)
        self.assertNotIn("[inline-change]", output)

        # The commit that is named is compared with, whatever its history.
        status, output = clone.run("--no-baseline", "--base", "HEAD^")
        self.assertIn("[inline-change] the inline definition of Example::Get", output)
        self.assertNotIn("TOLERANCE", output)

    def test_commit_that_is_asked_for_is_compared_with_itself(self):
        # A release branch has a change that the current branch has not.
        self.repository.git("branch", "release")
        self.repository.git("checkout", "--quiet", "release")
        self.edit("TOLERANCE = 0.01f;", "TOLERANCE = 0.02f;")
        self.repository.commit("on the release branch only")
        self.repository.git("checkout", "--quiet", "work")
        self.repository.commit("on the current branch")

        status, output = self.repository.run("--no-baseline", "--base", "release")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("the value of TOLERANCE differs from release (", output)
        self.assertIn(") is not in the history of the current branch, so what changed on its side since ", output)
        self.assertIn("'git merge-base HEAD release' names the commit where they parted.\n", output)

        # The commit where the two parted has what the current branch has.
        status, output = self.repository.run("--no-baseline", "--base", "HEAD^")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertNotIn("TOLERANCE", output)
        self.assertNotIn("is not in the history of the current branch", output)

    def test_changes_that_are_not_committed_are_compared_too(self):
        self.repository.commit("nothing new")
        self.edit("return mValue; }", "return mValue + 1; }")
        status, output = self.repository.run("--no-baseline")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("the inline definition of Example::Get", output)

    def test_base_that_cannot_be_read_is_said_and_is_not_a_failure(self):
        self.edit("return mValue; }", "return mValue + 1; }")
        status, output = self.repository.run("--no-baseline", "--base", "no-such-commit")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("was not compared with another commit", output)
        self.assertNotIn("[inline-change]", output)

    def test_base_that_does_not_compile_is_compared_as_far_as_it_is_read(self):
        self.edit("constexpr float TOLERANCE = 0.01f;", "constexpr float TOLERANCE = no_such_name;")
        self.repository.commit("broken")
        self.edit("constexpr float TOLERANCE = no_such_name;", "constexpr float TOLERANCE = 0.02f;")
        self.edit("return mValue; }", "return mValue + 1; }")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        # The error is said with its place in the headers, not in the copy that was compiled.
        self.assertRegex(
            output,
            r": the headers of HEAD \([0-9a-f]+\) do not compile with the packages that are installed now: "
            r"module/public-api/example\.h:17:\d+: error: use of undeclared identifier 'no_such_name'\. "
            r"They were compared as far as they could be read",
        )
        self.assertIn(
            "They were compared as far as they could be read, without the 1 declaration(s) that an error is in, "
            "so the comparison is incomplete.\n",
            output,
        )
        self.assertNotIn("was not compared", output)
        self.assertIn("[inline-change] the inline definition of Example::Get", output)
        # What clang makes of the value it cannot compile differs from one version to the next.
        self.assertNotIn("TOLERANCE", output)

    def test_base_with_an_include_that_is_gone_is_compared_as_far_as_it_is_read(self):
        self.edit("#define LIMIT 10", "#include <no/such/header.h>\n#define LIMIT 10")
        self.repository.commit("broken")
        self.edit("#include <no/such/header.h>\n#define LIMIT 10", "#define LIMIT 10")
        self.edit("return mValue; }", "return mValue + 1; }")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("fatal error: 'no/such/header.h' file not found. They were compared as far as", output)
        self.assertIn("[inline-change] the inline definition of Example::Get", output)

    def test_error_of_more_than_one_line_is_said_with_its_first_reason(self):
        error = checker.CompileError(["a.h:3:1: error: unknown type name 'Gone'", "a.h:9:1: error: another"])
        self.assertEqual(
            "the headers do not compile, so the result would be incomplete: a.h:3:1: error: unknown type name 'Gone'",
            checker.in_one_line(error),
        )
        self.assertEqual("the commit x cannot be read", checker.in_one_line(checker.CheckError("the commit x cannot be read")))

    def test_generated_header_is_taken_from_the_working_tree(self):
        self.edit("#define LIMIT 10", "#include <module/public-api/generated.h>\n#define LIMIT 10")
        self.repository.commit("includes a generated header")
        self.repository.write("module/public-api/generated.h", "#pragma once\n#define GENERATED 1\n")
        self.edit("return mValue; }", "return mValue + GENERATED; }")
        warnings = self.warnings()
        self.assertEqual(1, len(warnings))
        self.assertIn("Example::Get", warnings[0])


DEFAULT_ARGUMENT_HEADER = """
#define DEFAULT_STEP 2
enum class Mode { FIRST, SECOND };
struct Size { float width; float height; static const Size ZERO; };
int Exported(int value, int count = 3, const char* name = nullptr);
int Unnamed(int = 7);
float Ratio(float value = 0.5f);
struct Example
{
  explicit Example(int step = DEFAULT_STEP);
  void Resize(const Size& size = Size::ZERO, Mode mode = Mode::FIRST);
  int Scaled(int factor = 1) const { return mValue * factor; }
  int Call() const { auto add = [](int value = 9) { return value; }; return add(); }
  template<typename T> T As(T fallback = T()) const;
  int mValue;
};
template<typename T> struct Holder { void Set(const T& value = T(), unsigned count = 4u); };
template<typename T> T Repeat(T value, int times = 2);
inline void Use() { Holder<int>().Set(); Example(1).As<int>(); Repeat(1); }
"""


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class DefaultArgumentChangeTest(unittest.TestCase):
    """The warnings for default arguments that differ from another commit."""

    PATH = "module/public-api/example.h"

    def setUp(self):
        self.repository = TemporaryRepository(self)
        self.repository.header(self.PATH, DEFAULT_ARGUMENT_HEADER)
        self.repository.commit("base")

    def edit(self, old, new):
        path = self.repository.root / self.PATH
        text = path.read_text()
        self.assertIn(old, text)
        path.write_text(text.replace(old, new))

    def warnings(self, *extra):
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", *extra)
        self.assertEqual(checker.EXIT_OK, status)
        return [line.split(": warning: ", 1)[1].split(" differs from ")[0] for line in output.splitlines() if ": warning: " in line]

    def test_unchanged_headers_have_no_warning(self):
        self.assertEqual([], self.warnings())

    def test_changed_value_is_a_warning_and_not_a_failure(self):
        self.edit("int count = 3", "int count = 4")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(
            self.PATH + ":7: warning: [default-arg-change] the default argument of Exported "
            "[int (int, int, const char *)] for parameter count differs from HEAD (",
            output,
        )
        self.assertIn("1 default argument(s) differ from HEAD (", output)
        self.assertIn("check each against the rule below.", output)
        self.assertIn("A Default Argument Value Is Permanent", output)
        self.assertNotIn("Keep Changeable Logic", output)
        self.assertIn("0 finding(s)", output)

    def test_each_changed_parameter_is_reported(self):
        self.edit("const Size& size = Size::ZERO, Mode mode = Mode::FIRST", "const Size& size = Size(), Mode mode = Mode::SECOND")
        self.assertEqual(
            [
                "[default-arg-change] the default argument of Example::Resize [void (const Size &, Mode)] for parameter size",
                "[default-arg-change] the default argument of Example::Resize [void (const Size &, Mode)] for parameter mode",
            ],
            sorted(self.warnings(), key=lambda line: "mode" in line),
        )

    def test_name_layout_and_spelling_of_the_same_value_are_not_a_change(self):
        self.edit("int count = 3, const char* name = nullptr", "int number   =   3,\n             const char* label = nullptr /* none */")
        self.edit("float value = 0.5f", "float ratio = 0.50F")
        self.assertEqual([], self.warnings())

    def test_default_added_to_another_parameter_is_not_a_change(self):
        self.edit("int Exported(int value, int count = 3", "int Exported(int value = 1, int count = 3")
        self.assertEqual([], self.warnings())

    def test_new_function_is_not_reported(self):
        self.edit("int Unnamed(int = 7);", "int Unnamed(int = 7);\nint Added(int value = 1);")
        self.assertEqual([], self.warnings())

    def test_unnamed_parameter(self):
        self.edit("int Unnamed(int = 7);", "int Unnamed(int = 8);")
        self.assertEqual(
            ["[default-arg-change] the default argument of Unnamed [int (int)] for an unnamed parameter"], self.warnings()
        )

    def test_macro_value_is_compared_expanded(self):
        self.edit("#define DEFAULT_STEP 2", "#define DEFAULT_STEP 3")
        self.assertEqual(
            [
                "[inline-change] the definition of macro DEFAULT_STEP",
                "[default-arg-change] the default argument of Example::Example [void (int)] for parameter step",
            ],
            self.warnings(),
        )

    def test_templates_are_reported_once(self):
        self.edit("unsigned count = 4u", "unsigned count = 8u")
        self.edit("int times = 2", "int times = 3")
        self.edit("T fallback = T()", "T fallback = T(1)")
        warnings = self.warnings()
        self.assertEqual(3, len(warnings), warnings)
        # A template parameter is named by its place: the name that is written can change.
        first = "type-parameter-0-0"
        self.assertTrue(any("Holder::Set [void (const %s &, unsigned int)] for parameter count" % first in line for line in warnings))
        self.assertTrue(any("Repeat [%s (%s, int)] for parameter times" % (first, first) in line for line in warnings))
        self.assertTrue(any("Example::As [%s (%s) const] for parameter fallback" % (first, first) in line for line in warnings))

    def test_default_argument_of_an_inline_function_is_one_warning(self):
        self.edit("int Scaled(int factor = 1) const", "int Scaled(int factor = 2) const")
        self.assertEqual(
            ["[default-arg-change] the default argument of Example::Scaled [int (int) const] for parameter factor"],
            self.warnings(),
        )

    def test_inline_function_with_another_body_gets_both_warnings(self):
        self.edit("int Scaled(int factor = 1) const { return mValue * factor; }", "int Scaled(int factor = 2) const { return mValue + factor; }")
        self.assertEqual(
            [
                "[default-arg-change] the default argument of Example::Scaled [int (int) const] for parameter factor",
                "[inline-change] the inline definition of Example::Scaled [int (int) const]",
            ],
            self.warnings(),
        )

    def test_renamed_lambda_parameter_is_not_a_change(self):
        self.edit("[](int value = 9) { return value; }", "[](int other = 9) { return other; }")
        self.assertEqual([], self.warnings())

    def test_lambda_parameter_is_not_a_parameter_of_the_function_around_it(self):
        self.edit("[](int value = 9)", "[](int value = 10)")
        self.assertEqual([], [line for line in self.warnings() if "default-arg-change" in line])

    def test_only_the_selected_checks_run(self):
        self.edit("int Scaled(int factor = 1) const { return mValue * factor; }", "int Scaled(int factor = 2) const { return mValue + factor; }")
        self.assertEqual(1, len(self.warnings("--check", "default-arg-change")))
        self.assertEqual(1, len(self.warnings("--check", "inline-change")))
        self.assertEqual([], self.warnings("--check", "owner-copy"))

    def test_summary_counts_both_kinds(self):
        self.edit("int Scaled(int factor = 1) const { return mValue * factor; }", "int Scaled(int factor = 2) const { return mValue + factor; }")
        self.edit("int count = 3", "int count = 4")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("1 inline definition(s) or value(s) and 2 default argument(s) differ from HEAD (", output)
        self.assertIn("check each against the rules below.", output)
        self.assertIn("A Default Argument Value Is Permanent", output)
        self.assertIn("Keep Changeable Logic and Values Out of Public Headers", output)


class ChangeTestCase(unittest.TestCase):
    """A git repository with one public header, and the warnings of a run against its last commit."""

    PATH = "module/public-api/example.h"
    HEADER = ""

    def setUp(self):
        self.repository = TemporaryRepository(self)
        self.repository.header(self.PATH, self.HEADER)
        self.prepare()
        self.repository.commit("base")

    def prepare(self):
        pass

    def edit(self, old, new, path=None, count=-1):
        """Replace old by new in the header: every one of them, or the last count of them."""
        path = self.repository.root / (path or self.PATH)
        text = path.read_text()
        self.assertIn(old, text)
        path.write_text(text.replace(old, new) if count < 0 else new.join(text.rsplit(old, count)))

    def warnings(self, *extra):
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", *extra)
        self.assertEqual(checker.EXIT_OK, status)
        return [line.split(": warning: ", 1)[1].split(" from HEAD (")[0] for line in output.splitlines() if ": warning: " in line]


MEMBER_HEADER = """
using Index = int;
struct Vector
{
  union { float x; float width; };
  union { float y; float height; };
};
struct Options
{
  // The flags.
  unsigned mVisible : 1;
  unsigned mMode : 3;
  Index mIndex{0};
  static int sCount;
};
class Handle
{
public:
  int Get() const { auto read = [this]() { return mValue; }; return read(); }
private:
  struct Impl;
  Impl* mImpl;
  int mValue;
};
struct Empty
{
  void Run();
};
template<typename T> struct Holder
{
  T mValue{};
  struct Node { T mItem; Node* mNext; };
};
inline void Use() { Holder<int> holder; (void)holder; }
"""


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class MemberChangeTest(ChangeTestCase):
    """The warnings for classes whose data members differ from another commit."""

    HEADER = MEMBER_HEADER

    def member_warnings(self):
        return [line for line in self.warnings() if line.startswith("[member-change]")]

    def member_warnings_with_detail(self):
        """The warnings with what differs, without the name of the base commit."""
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        lines = [line.split(": warning: ", 1)[1] for line in output.splitlines() if "[member-change]" in line]
        return [line.split(" from HEAD (")[0] + " (" + line.split("): ", 1)[1] + ")" for line in lines]

    def test_unchanged_headers_have_no_warning(self):
        self.assertEqual([], self.warnings())

    def test_added_member_is_a_warning_and_not_a_failure(self):
        self.edit("  int mValue;\n};", "  int mValue;\n  int mExtra;\n};")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(
            self.PATH + ":18: warning: [member-change] the member layout of Handle differs from HEAD (", output
        )
        self.assertIn("): added: int mExtra\n", output)
        self.assertIn("1 member layout(s) differ from HEAD (", output)
        self.assertIn("Do Not Expose Data Members of a Type That Can Grow", output)
        self.assertIn("0 finding(s)", output)

    def test_removed_reordered_and_retyped_members(self):
        self.edit("  Impl* mImpl;\n  int mValue;", "  int mValue;\n  Impl* mImpl;")
        self.edit("unsigned mVisible : 1;", "")
        self.edit("T mItem; Node* mNext;", "T* mItem; Node* mNext;")
        self.assertEqual(
            [
                "[member-change] the member layout of Options differs (removed: unsigned int mVisible : 1)",
                "[member-change] the member layout of Handle differs (the order changed)",
                "[member-change] the member layout of Node differs (added: T * mItem; removed: T mItem)",
            ],
            self.member_warnings_with_detail(),
        )

    def test_bit_width_and_type_behind_an_alias(self):
        self.edit("unsigned mMode : 3;", "unsigned mMode : 4;")
        self.assertEqual(
            ["[member-change] the member layout of Options differs (added: unsigned int mMode : 4; removed: unsigned int mMode : 3)"],
            self.member_warnings_with_detail(),
        )
        self.edit("unsigned mMode : 4;", "unsigned mMode : 3;")
        self.edit("using Index = int;", "using Index = long;")
        self.assertEqual(
            ["[member-change] the member layout of Options differs (added: long mIndex; removed: int mIndex)"],
            self.member_warnings_with_detail(),
        )

    def test_member_moved_between_anonymous_unions(self):
        self.edit("union { float x; float width; };\n  union { float y; float height; };", "union { float x; };\n  union { float width; float y; float height; };")
        self.assertEqual(["[member-change] the member layout of Vector differs"], self.member_warnings())

    def test_first_member_of_a_class_and_last_member_removed(self):
        self.edit("  void Run();\n};", "  void Run();\n  int mState;\n};")
        self.edit("  struct Impl;\n  Impl* mImpl;\n  int mValue;", "  struct Impl;")
        self.edit("return mValue; }; return read();", "return 0; }; return read();")
        # clang-query 16 and later write the type of mImpl with the class it is declared in.
        self.assertEqual(
            [
                "[member-change] the member layout of Handle differs (removed: Impl * mImpl, int mValue)",
                "[member-change] the member layout of Empty differs (added: int mState)",
            ],
            [line.replace("Handle::Impl", "Impl") for line in self.member_warnings_with_detail()],
        )

    def test_what_is_not_a_member_change(self):
        self.edit("// The flags.", "// The flags of the options,\n  // one bit each.")
        self.edit("  Index mIndex{0};", "  Index   mIndex{1};")
        self.edit("static int sCount;", "static long sCount;\n  static int sOther;")
        self.edit("void Run();", "void Run();\n  void Stop();")
        self.assertEqual([], self.member_warnings())

    def test_new_class_is_not_reported(self):
        self.edit("struct Empty\n{\n  void Run();\n};", "struct Empty\n{\n  void Run();\n};\nstruct Added\n{\n  int mValue;\n};")
        self.assertEqual([], self.warnings())

    def test_only_the_selected_check_runs(self):
        self.edit("  int mValue;\n};", "  int mValue;\n  int mExtra;\n};")
        self.assertEqual(1, len(self.warnings("--check", "member-change")))
        self.assertEqual([], self.warnings("--check", "inline-change"))
        self.assertEqual([], self.warnings("--skip-check", "member-change"))


LAYOUT_HEADER = """
struct Base { int mBase; };
struct Other { int mOther; };
struct Value : Base
{
  float mX;
  char mTag;
};
struct Both : Base, Other
{
  int mBoth;
};
struct Plain
{
  double mNumber;
  char mFlag;
};
template<typename T> struct Wrapper : T
{
  T* mNext;
};
inline void Use() { Wrapper<Base> wrapper; (void)wrapper; }
"""


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class ClassLayoutTest(ChangeTestCase):
    """The base classes and the alignment of a class are part of its member layout."""

    HEADER = LAYOUT_HEADER

    def differences(self):
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        lines = [line.split(": warning: ", 1)[1] for line in output.splitlines() if ": warning: " in line]
        self.assertEqual([], [line for line in lines if "[member-change]" not in line])
        return [line.split("the member layout of ")[1].split(" differs")[0] + ": " + line.split("): ", 1)[1] for line in lines]

    def test_unchanged_headers_have_no_warning(self):
        self.assertEqual([], self.warnings())

    def test_base_class_added_removed_and_replaced(self):
        self.edit("struct Plain\n", "struct Plain : Base\n")
        self.assertEqual(["Plain: added: base Base"], self.differences())
        self.edit("struct Plain : Base\n", "struct Plain\n")
        self.edit("struct Value : Base\n", "struct Value\n")
        self.assertEqual(["Value: removed: base Base"], self.differences())
        self.edit("struct Value\n", "struct Value : Other\n")
        self.assertEqual(["Value: added: base Other; removed: base Base"], self.differences())

    def test_order_of_the_base_classes(self):
        self.edit("struct Both : Base, Other\n", "struct Both : Other, Base\n")
        self.assertEqual(["Both: the order changed"], self.differences())

    def test_virtual_base_class(self):
        self.edit("struct Value : Base\n", "struct Value : virtual Base\n")
        self.assertEqual(["Value: added: virtual base Base; removed: base Base"], self.differences())

    def test_access_of_a_base_class_is_not_the_layout(self):
        self.edit("struct Value : Base\n", "struct Value : protected Base\n")
        self.assertEqual([], self.warnings())

    def test_base_class_of_a_template(self):
        self.edit("struct Wrapper : T\n", "struct Wrapper\n")
        self.assertEqual(["Wrapper: removed: base T"], self.differences())

    def test_alignment_of_a_class_and_of_a_member(self):
        self.edit("struct Plain\n", "struct alignas(16) Plain\n")
        self.assertEqual(["Plain: added: alignas(16)"], self.differences())
        self.edit("struct alignas(16) Plain\n", "struct Plain\n")
        self.edit("  double mNumber;", "  alignas(16) double mNumber;")
        self.assertEqual(["Plain: added: alignas(16) double mNumber; removed: double mNumber"], self.differences())

    def test_alignment_that_is_changed(self):
        self.edit("struct Plain\n", "struct alignas(16) Plain\n")
        self.repository.commit("aligned")
        self.assertEqual([], self.warnings())
        self.edit("struct alignas(16) Plain\n", "struct alignas(32) Plain\n")
        self.assertEqual(["Plain: added: alignas(32); removed: alignas(16)"], self.differences())
        self.edit("struct alignas(32) Plain\n", "struct alignas(double) Plain\n")
        # clang-query 14 writes the alignment of the type as a number.
        self.assertIn(
            self.differences(),
            (["Plain: added: alignas(double); removed: alignas(16)"], ["Plain: added: alignas(8); removed: alignas(16)"]),
        )

    def test_packed_class_and_pragma_pack(self):
        self.edit("  char mFlag;\n};", "  char mFlag;\n} __attribute__((packed));")
        self.assertEqual(["Plain: added: packed"], self.differences())
        self.edit("  char mFlag;\n} __attribute__((packed));", "  char mFlag;\n};\n#pragma pack(pop)")
        self.edit("struct Plain\n", "#pragma pack(push, 1)\nstruct Plain\n")
        self.assertEqual(["Plain: added: pack(1)"], self.differences())

    def test_member_that_takes_no_room_of_its_own(self):
        self.edit("  char mFlag;", "  [[no_unique_address]] Other mNothing;\n  char mFlag;")
        self.repository.commit("member")
        self.edit("  [[no_unique_address]] Other mNothing;", "  Other mNothing;")
        self.assertEqual(
            ["Plain: added: Other mNothing; removed: no_unique_address Other mNothing"], self.differences()
        )

    def test_dump_lines_of_base_classes_and_attributes(self):
        dump = [
            "CXXRecordDecl 0x1 <a.h:4:1, line:9:1> line:4:20 struct Value definition",
            "|-DefinitionData standard_layout",
            "| `-Destructor simple irrelevant trivial",
            "|-public 'Base':'N::Base'",
            "|-virtual private 'Other':'N::Other'",
            "|-AlignedAttr 0x2 <col:8> alignas",
            "| `-ConstantExpr 0x3 <col:16> 'int'",
            "|   |-value: Int 16",
            "|   `-IntegerLiteral 0x4 <col:16> 'int' 16",
            "|-PackedAttr 0x5 <line:9:18>",
            "|-MaxFieldAlignmentAttr 0x6 <<invalid sloc>> Implicit 8",
            "|-FinalAttr 0x7 <col:3> final",
            "|-FieldDecl 0x8 <line:7:14, col:19> col:19 tag 'char'",
            "| `-AlignedAttr 0x9 <col:3> alignas",
            "|   `-ConstantExpr 0xa <col:11> 'int'",
            "|     |-value: Int 8",
            "`-CXXRecordDecl 0xb <line:4:1, col:20> col:20 implicit struct Value",
        ]
        self.assertEqual(["base N::Base", "virtual base N::Other"], checker.base_classes(dump))
        # What is asked of a member is not asked of the class.
        self.assertEqual(["alignas(16)", "packed", "pack(1)"], checker.layout_attributes(dump[1:]))
        self.assertEqual(["alignas(8)"], checker.layout_attributes(["`-AlignedAttr 0x9 <col:3> alignas", "  `-ConstantExpr 0xa <col:11> 'int'", "    |-value: Int 8"]))


ENUM_HEADER = """
enum Plain { ZERO, ONE, TWO };
enum class Scoped : unsigned char { OFF, ON };
enum { LIMIT = 7 };
class Actor
{
public:
  struct Property
  {
    enum
    {
      SIZE = 100,
      COLOR,
    };
  };
  enum Mode { FIRST, SECOND };
  enum class Kind { FIRST, SECOND };
};
struct Layer
{
  enum Mode { FIRST = 4, SECOND };
};
template<typename T> struct Holder
{
  enum State { EMPTY, FULL };
};
inline int Count() { enum Local { A, B }; Holder<int> holder; (void)holder; return B; }
"""


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class EnumValueChangeTest(ChangeTestCase):
    """The warnings for enumerators whose value differs from another commit."""

    HEADER = ENUM_HEADER
    BASELINE = "scripts/abi-safe-type-design-baseline.txt"

    def enumerators(self, *extra):
        lines = [line for line in self.warnings(*extra) if line.startswith("[enum-value-change]")]
        return [line.split("the value of enumerator ")[1].split(" ")[0] for line in lines]

    def test_unchanged_headers_have_no_warning(self):
        self.assertEqual([], self.warnings())

    def test_enumerator_inserted_before_released_ones(self):
        self.edit("enum Plain { ZERO, ONE, TWO };", "enum Plain { ZERO, HALF, ONE, TWO };")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(
            self.PATH + ":4: warning: [enum-value-change] the value of enumerator Plain::ONE differs from HEAD (", output
        )
        self.assertIn("): 1 became 2\n", output)
        self.assertIn("): 2 became 3\n", output)
        self.assertIn("2 enumerator value(s) differ from HEAD (", output)
        self.assertRegex(output, r"\nSections, in \S*running-abi-safe-type-design-check\.md:\n  - Comparison With an Earlier Commit\n")
        self.assertNotIn("Rules, in ", output)
        self.assertIn("check each against the section below.", output)
        self.assertEqual(["Plain::ONE", "Plain::TWO"], self.enumerators())

    def test_enumerator_appended_at_the_end_is_not_a_change(self):
        self.edit("enum Plain { ZERO, ONE, TWO };", "enum Plain { ZERO, ONE, TWO, THREE };")
        self.edit("enum class Scoped : unsigned char { OFF, ON };", "enum class Scoped : unsigned char { OFF, ON, AUTO };")
        self.assertEqual([], self.warnings())

    def test_removed_and_renamed_enumerators_are_gone(self):
        self.edit("enum Plain { ZERO, ONE, TWO };", "enum Plain { ZERO, ONE };")
        self.edit("{ OFF, ON };", "{ OFF, ENABLED };")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(":4: warning: [enum-value-change] the value of enumerator Plain::TWO of HEAD (", output)
        self.assertIn(":5: warning: [enum-value-change] the value of enumerator Scoped::ON of HEAD (", output)
        self.assertEqual(2, output.count(") is gone: removed or renamed\n"))

    def test_value_that_is_written_and_enum_without_a_name(self):
        self.edit("enum { LIMIT = 7 };", "enum { LIMIT = 8 };")
        self.edit("enum Mode { FIRST = 4, SECOND };", "enum Mode { FIRST = 5, SECOND };")
        self.assertEqual(["LIMIT", "Layer::Mode::FIRST", "Layer::Mode::SECOND"], self.enumerators())

    def test_enumerators_of_the_same_name_are_told_apart(self):
        self.edit("  enum Mode { FIRST, SECOND };", "  enum Mode { NONE, FIRST, SECOND };")
        self.assertEqual(["Actor::Mode::FIRST", "Actor::Mode::SECOND"], self.enumerators())
        self.edit("  enum Mode { NONE, FIRST, SECOND };", "  enum Mode { FIRST, SECOND };")
        self.edit("enum class Kind { FIRST, SECOND };", "enum class Kind { SECOND, FIRST };")
        self.assertEqual(["Actor::Kind::FIRST", "Actor::Kind::SECOND"], self.enumerators())

    def test_enum_of_a_template(self):
        self.edit("enum State { EMPTY, FULL };", "enum State { EMPTY = 1, FULL };")
        self.assertEqual(["Holder::State::EMPTY", "Holder::State::FULL"], self.enumerators())
        self.repository.commit("from one")
        # A number is the same value however it is written.
        self.edit("enum State { EMPTY = 1, FULL };", "enum State { EMPTY = true, FULL = 0x2u };")
        self.assertEqual([], self.warnings())
        # A value that depends on the template is known by the text that is written.
        self.edit("enum State { EMPTY = true, FULL = 0x2u };", "enum State { EMPTY = sizeof(T), FULL };")
        self.repository.commit("sized")
        self.assertEqual([], self.warnings())
        self.edit("enum State { EMPTY = sizeof(T), FULL };", "enum State { EMPTY = sizeof(T), HALF, FULL };")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertIn("the value of enumerator Holder::State::FULL differs from HEAD (", output)
        self.assertIn("): sizeof(T) + 1 became sizeof(T) + 2\n", output)
        self.assertEqual(["Holder::State::FULL"], self.enumerators())

    def test_enum_inside_a_function_is_part_of_its_body(self):
        self.edit("enum Local { A, B };", "enum Local { A, MIDDLE, B };")
        self.assertEqual(["[inline-change] the inline definition of Count [int ()] differs"], self.warnings())

    def test_property_index_is_the_report_of_its_own_check(self):
        self.edit("      SIZE = 100,", "      SIZE = 200,")
        self.assertEqual([], self.enumerators())
        self.assertEqual(2, len(self.warnings()))

    def test_change_fails_until_a_line_of_the_baseline_accepts_it(self):
        self.edit("enum Plain { ZERO, ONE, TWO };", "enum Plain { ZERO, ONE, TWO = 5 };")
        status, output = self.repository.run_as_built("--base", "HEAD")
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn(":4: [enum-value-change] the value of enumerator Plain::TWO differs from HEAD (", output)
        self.assertIn(": 1 of them fails the check.\n", output)
        self.repository.write(self.BASELINE, "enum-value-change %s Plain::TWO  # 3.0.6: no release has it\n" % self.PATH)
        status, output = self.repository.run_as_built("--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(": 1 difference(s) from HEAD (", output)

    def test_only_the_named_check_fails(self):
        self.edit("enum Plain { ZERO, ONE, TWO };", "enum Plain { ZERO, ONE, TWO = 5 };")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", "--fail-on", "member-change")
        self.assertEqual(checker.EXIT_OK, status)
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", "--fail-on", "enum-value-change")
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn(": 1 of them fails the check: --fail-on names enum-value-change.\n", output)


NAMES_HEADER = """
namespace Outer
{
enum Direct { LEFT, RIGHT };
namespace DepthFunction
{
enum Type { NEVER, ALWAYS };
constexpr float TOP = 0.0f;
inline int Half(int value) { return value / 2; }
int Declared(int value = 1);
}
namespace StencilFunction
{
enum Type { NEVER, LESS, ALWAYS };
constexpr float TOP = 1.0f;
inline int Half(int value) { return value >> 1; }
int Declared(int value = 2);
namespace Detail { enum Type { OFF, ON }; }
}
class Actor
{
public:
  enum Mode { FIRST, SECOND };
};
template<int N, int B> struct Log { enum { value = 1 }; static constexpr bool EXACT = true; int Get() const { return N; } int mValue; };
template<int B> struct Log<1, B> { enum { value = 0 }; static constexpr bool EXACT = false; int Get() const { return B; } int mValue; };
template<> struct Log<0, 2> { enum { value = 5 }; int Get() const { return 0; } int mValue; };
template<typename T> inline int Kind() { return 0; }
template<> inline int Kind<bool>() { return 1; }
template<> inline int Kind<float>() { return 2; }
}
"""


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class DeclarationNameTest(ChangeTestCase):
    """The names that tell the declarations of one header apart: a line of the baseline accepts one of them."""

    HEADER = NAMES_HEADER
    BASELINE = "scripts/abi-safe-type-design-baseline.txt"

    def test_unchanged_headers_have_no_warning(self):
        self.assertEqual([], self.warnings())

    def test_enumerator_is_named_with_the_namespace_of_its_enum(self):
        self.edit("enum Type { NEVER, LESS, ALWAYS };", "enum Type { NEVER, KEEP, LESS, ALWAYS };")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        # The line is that of the enum that changed, and the values are said.
        self.assertIn(
            self.PATH + ":16: warning: [enum-value-change] the value of enumerator StencilFunction::Type::LESS differs from HEAD (",
            output,
        )
        self.assertIn("): 1 became 2\n", output)
        self.assertEqual(
            [
                "[enum-value-change] the value of enumerator StencilFunction::Type::ALWAYS differs",
                "[enum-value-change] the value of enumerator StencilFunction::Type::LESS differs",
            ],
            sorted(self.warnings()),
        )

    def test_outermost_namespace_is_not_written_and_the_others_are(self):
        self.edit("enum Direct { LEFT, RIGHT };", "enum Direct { NONE, LEFT, RIGHT };")
        self.edit("enum Type { OFF, ON };", "enum Type { ON, OFF };")
        self.edit("enum Mode { FIRST, SECOND };", "enum Mode { SECOND, FIRST };")
        self.assertEqual(
            [
                "Actor::Mode::FIRST",
                "Actor::Mode::SECOND",
                "Direct::LEFT",
                "Direct::RIGHT",
                "StencilFunction::Detail::Type::OFF",
                "StencilFunction::Detail::Type::ON",
            ],
            sorted(line.split("the value of enumerator ")[1].split(" ")[0] for line in self.warnings()),
        )

    def test_value_function_and_default_argument_are_named_with_their_namespace(self):
        self.edit("constexpr float TOP = 1.0f;", "constexpr float TOP = 2.0f;")
        self.edit("return value >> 1; }", "return value >> 2; }")
        self.edit("int Declared(int value = 2);", "int Declared(int value = 3);")
        self.assertEqual(
            [
                "[default-arg-change] the default argument of StencilFunction::Declared [int (int)] for parameter value differs",
                "[inline-change] the inline definition of StencilFunction::Half [int (int)] differs",
                "[inline-change] the value of StencilFunction::TOP differs",
            ],
            sorted(self.warnings()),
        )

    def test_function_that_is_gone_is_named_with_its_namespace(self):
        self.edit("int Declared(int value = 2);\n", "")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(":19: warning: [function-change] the function StencilFunction::Declared [int (int)] of HEAD (", output)
        self.assertNotIn("DepthFunction", output)

    def test_line_of_the_baseline_accepts_the_one_it_names(self):
        self.edit("constexpr float TOP = 0.0f;", "constexpr float TOP = 0.5f;")
        self.edit("constexpr float TOP = 1.0f;", "constexpr float TOP = 2.0f;")
        self.repository.write(
            self.BASELINE, "inline-change %s StencilFunction::TOP  # 3.0.6: no release has it\n" % self.PATH
        )
        status, output = self.repository.run_as_built("--base", "HEAD")
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn(":10: [inline-change] the value of DepthFunction::TOP differs from HEAD (", output)
        self.assertNotIn("StencilFunction", output)
        self.assertIn(": 1 of them fails the check.\n", output)
        self.assertIn(": 1 difference(s) from HEAD (", output)

    def test_class_of_a_specialization_is_named_with_its_arguments(self):
        self.edit("enum { value = 0 };", "enum { value = 2 };")
        self.edit("EXACT = false;", "EXACT = true;", count=1)
        self.edit("return B; }", "return B + 1; }")
        self.edit("return 0; } int mValue; };", "return 0; } int mValue; int mMore; };")
        self.assertEqual(
            [
                "[enum-value-change] the value of enumerator Log<1, B>::value differs",
                "[inline-change] the inline definition of Log<1, B>::Get [int () const] differs",
                "[inline-change] the value of Log<1, B>::EXACT differs",
                "[member-change] the member layout of Log<0, 2> differs",
            ],
            sorted(self.warnings()),
        )
        # A space of the name is _ in the baseline, as in a signature.
        self.repository.write(
            self.BASELINE,
            "enum-value-change %(path)s Log<1,_B>::value  # 3.0.6: no release has it\n"
            "member-change %(path)s Log<0,_2>  # 3.0.6: no release has it\n" % {"path": self.PATH},
        )
        status, output = self.repository.run_as_built("--base", "HEAD")
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn(": 2 of them fail the check.\n", output)
        self.assertIn(": 2 difference(s) from HEAD (", output)
        self.assertNotIn("stale", output.split("header(s) checked:")[0])

    def test_explicit_specialization_of_a_function_template_is_named_with_its_arguments(self):
        self.edit("return 2; }", "return 3; }")
        self.assertEqual(["[inline-change] the inline definition of Kind<float> [int ()] differs"], self.warnings())


UNREAD_HEADER = """
struct Base { int mBase; };
struct Derived : public Base
{
  int Get() const { return mValue; }
  int mValue;
};
struct Holder
{
  int mCount;
};
enum Plain { ZERO, ONE, TWO };
constexpr float TOLERANCE = 0.01f;
constexpr float DOUBLE_TOLERANCE = TOLERANCE * 2.0f;
inline int Twice(int value) { return value + value; }
int Declared(int value);
"""


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class UnreadBaseTest(ChangeTestCase):
    """A base commit whose headers do not compile: what an error is in is left out, and the rest is compared.

    What clang makes of a declaration it cannot compile is not what the commit
    has, and differs from one version of clang to the next. Each test commits
    a header with an error and compares the header without it.
    """

    HEADER = UNREAD_HEADER

    def broken_base(self, good, broken):
        self.edit(good, broken)
        self.repository.commit("broken")
        self.edit(broken, good)

    def left_out(self):
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("do not compile with the packages that are installed now", output)
        found = re.search(r"without the (\d+) declaration\(s\) that an error is in, so the comparison is incomplete", output)
        return int(found.group(1)) if found else 0

    def test_variable_read_without_its_value(self):
        # As a clang reads the base that drops a value it cannot compile: a variable without a value.
        self.broken_base(
            "constexpr float TOLERANCE = 0.01f;\nconstexpr float DOUBLE_TOLERANCE = TOLERANCE * 2.0f;",
            "extern const float TOLERANCE; int broken = no_such_name;",
        )
        self.assertEqual([], self.warnings())
        # The variable, and the one that the error is written in.
        self.assertEqual(2, self.left_out())

    def test_function_read_without_its_body(self):
        self.broken_base(
            "inline int Twice(int value) { return value + value; }", "int Twice(int value); int broken = no_such_name;"
        )
        self.assertEqual([], self.warnings())

    def test_value_that_follows_from_one_with_an_error(self):
        self.broken_base("constexpr float TOLERANCE = 0.01f;", "constexpr float TOLERANCE = no_such_name;")
        self.assertEqual([], self.warnings())

    def test_class_with_a_base_class_that_is_not_known(self):
        self.broken_base("struct Derived : public Base", "struct Derived : public NoSuchBase")
        self.assertEqual([], self.warnings())
        self.assertEqual(1, self.left_out())

    def test_class_with_a_data_member_of_a_type_that_is_not_known(self):
        self.broken_base("  int mCount;", "  NoSuchType mCount;")
        self.assertEqual([], self.warnings())
        self.assertEqual(1, self.left_out())

    def test_enum_with_an_enumerator_that_does_not_compile(self):
        self.broken_base("enum Plain { ZERO, ONE, TWO };", "enum Plain { ZERO, ONE = no_such_name, TWO };")
        self.assertEqual([], self.warnings())
        self.assertEqual(1, self.left_out())

    def test_function_with_a_parameter_of_a_type_that_is_not_known(self):
        self.broken_base("int Declared(int value);", "int Declared(NoSuchType value);")
        self.assertEqual([], self.warnings())

    def test_include_that_is_not_found_and_what_follows_from_it(self):
        # Behind such an error clang says no other: the class that needs the header has none of its own.
        self.broken_base("struct Base { int mBase; };", "#include <no/such/base.h>")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(": error: 'no/such/base.h' file not found. They were compared as far as", output.replace("fatal ", ""))
        self.assertEqual([], self.warnings())
        self.assertEqual(1, self.left_out())

    def test_more_than_one_include_that_is_not_found(self):
        self.edit("struct Base { int mBase; };", "#include <no/such/base.h>")
        self.broken_base("enum Plain { ZERO, ONE, TWO };", '#include "no/such/plain.h"\nenum Plain { ZERO, ONE = NO_SUCH, TWO };')
        self.edit("#include <no/such/base.h>", "struct Base { int mBase; };")
        self.assertEqual([], self.warnings())
        # The class that needs the first header, and the enum that needs the second.
        self.assertEqual(2, self.left_out())

    def test_include_that_cannot_be_read_as_an_empty_file(self):
        self.broken_base("struct Base { int mBase; };", '#include "/no/such/directory/base.h"')
        self.edit("  int mValue;", "  int mValue;\n  int mMore;")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertRegex(
            output,
            r": the working tree was not compared with another commit: the headers of HEAD \([0-9a-f]+\) do not compile "
            r"with the packages that are installed now, and the compiler stops at an error: "
            r"module/public-api/example\.h:4:10: fatal error: '/no/such/directory/base\.h' file not found\n",
        )
        self.assertNotIn("[member-change]", output)

    def test_more_includes_that_are_not_found_than_are_read_again(self):
        includes = "".join("#include <no/such/%d.h>\n" % number for number in range(checker.MISSING_HEADER_LIMIT + 1))
        self.broken_base("struct Base { int mBase; };", includes + "struct Base { int mBase; };")
        self.edit("  int mValue;", "  int mValue;\n  int mMore;")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("the working tree was not compared with another commit: the headers of HEAD (", output)
        self.assertIn("fatal error: 'no/such/%d.h' file not found\n" % checker.MISSING_HEADER_LIMIT, output)
        self.assertNotIn("[member-change]", output)

    def test_error_in_a_function_leaves_its_class_compared(self):
        self.broken_base("return mValue; }", "return no_such_name; }")
        self.edit("  int mValue;", "  int mValue;\n  int mMore;")
        self.edit("int mBase; };", "int mBase; int mOther; };")
        self.assertEqual(
            [
                "[member-change] the member layout of Base differs",
                "[member-change] the member layout of Derived differs",
            ],
            sorted(self.warnings()),
        )
        self.assertEqual(1, self.left_out())

    def test_what_no_error_is_in_is_compared(self):
        self.broken_base("  int mCount;", "  NoSuchType mCount;")
        self.edit("enum Plain { ZERO, ONE, TWO };", "enum Plain { ZERO, HALF, ONE, TWO };")
        self.edit("return value + value; }", "return 2 * value; }")
        self.assertEqual(
            [
                "[enum-value-change] the value of enumerator Plain::ONE differs",
                "[enum-value-change] the value of enumerator Plain::TWO differs",
                "[inline-change] the inline definition of Twice [int (int)] differs",
            ],
            sorted(self.warnings()),
        )

    def test_check_that_fail_on_names_is_an_error(self):
        self.broken_base("  int mCount;", "  NoSuchType mCount;")
        errors = io.StringIO()
        with contextlib.redirect_stderr(errors):
            status, _ = self.repository.run_as_built("--no-baseline", "--base", "HEAD", "--fail-on", "member-change")
        self.assertEqual(checker.EXIT_ERROR, status)
        self.assertIn(
            "--fail-on member-change needs the comparison with another commit, which is incomplete", errors.getvalue()
        )


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class StampTest(ChangeTestCase):
    """--stamp names a file that is written when nothing is reported and nothing is left to compare."""

    HEADER = ENUM_HEADER

    def setUp(self):
        super().setUp()
        self.stamp = self.repository.root / "build" / "check.stamp"

    def run_with_stamp(self, *extra):
        return self.repository.run_as_built("--no-baseline", "--stamp", str(self.stamp), *extra)[0]

    def test_stamp_is_written_when_nothing_is_reported(self):
        self.assertEqual(checker.EXIT_OK, self.run_with_stamp("--base", "HEAD"))
        self.assertTrue(self.stamp.is_file())

    def test_stamp_lists_the_headers_that_the_run_read(self):
        self.assertEqual(checker.EXIT_OK, self.run_with_stamp("--base", "HEAD"))
        lines = self.stamp.read_text().splitlines()[1:]
        names = [line.split(" ", 2)[2] for line in lines]
        self.assertIn(str(self.repository.root / self.PATH), names)
        # One that a public header includes, and that is not in the checked directories.
        included = self.repository.root / "deps/dali/base.h"
        self.assertIn(str(included), names)
        status = included.stat()
        self.assertIn("%d %d %s" % (status.st_mtime_ns, status.st_size, included), lines)

    def test_stamp_has_the_compiler_flags_of_the_run(self):
        other = "-I" + str(self.repository.root / "with a space")
        self.assertEqual(checker.EXIT_OK, self.run_with_stamp("--base", "HEAD", "--extra-arg=" + other))
        flags = ["-I" + str(self.repository.root / "deps"), other]
        self.assertEqual("flags " + json.dumps(flags), self.stamp.read_text().splitlines()[0])

    def test_stamp_is_not_written_for_a_change_that_fails(self):
        self.edit("enum { LIMIT = 7 };", "enum { LIMIT = 8 };")
        self.assertEqual(checker.EXIT_FINDINGS, self.run_with_stamp("--base", "HEAD"))
        self.assertFalse(self.stamp.exists())

    def test_stamp_is_not_written_for_a_finding(self):
        self.edit("enum Plain { ZERO, ONE, TWO };", "enum Plain { ZERO, ONE, TWO, COUNT };")
        self.assertEqual(checker.EXIT_FINDINGS, self.run_with_stamp("--base", "HEAD"))
        self.assertFalse(self.stamp.exists())

    def test_stamp_is_written_for_a_warning(self):
        self.edit("enum { LIMIT = 7 };", "enum { LIMIT = 8 };")
        self.assertEqual(checker.EXIT_OK, self.run_with_stamp("--base", "HEAD", "--fail-on", "none"))
        self.assertTrue(self.stamp.is_file())

    def test_stamp_is_not_written_when_nothing_could_be_compared(self):
        # The run passes, and the build is to say so again the next time.
        self.assertEqual(checker.EXIT_OK, self.run_with_stamp("--base", "no-such-commit"))
        self.assertFalse(self.stamp.exists())

    def test_stamp_is_not_written_when_the_base_does_not_compile(self):
        self.edit("enum { LIMIT = 7 };", "enum { LIMIT = no_such_name };")
        self.repository.commit("broken")
        self.edit("enum { LIMIT = no_such_name };", "enum { LIMIT = 7 };")
        status, output = self.repository.run_as_built(
            "--no-baseline", "--stamp", str(self.stamp), "--base", "HEAD", "--fail-on", "none"
        )
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("They were compared as far as they could be read", output)
        self.assertFalse(self.stamp.exists())

    def test_stamp_is_written_where_there_is_no_checkout_to_compare_in(self):
        self.edit("enum { LIMIT = 7 };", "enum { LIMIT = 8 };")
        shutil.rmtree(self.repository.root / ".git")
        self.assertEqual(checker.EXIT_OK, self.run_with_stamp())
        self.assertTrue(self.stamp.is_file())

    def test_stamp_of_the_comparison_of_the_source_files(self):
        self.assertEqual(checker.EXIT_OK, self.run_with_stamp("--base", "HEAD", "--check", "property-reg-change"))
        # It read no header, so it has no compiler flags and lists nothing.
        self.assertEqual("", self.stamp.read_text())
        self.stamp.unlink()
        self.assertEqual(checker.EXIT_OK, self.run_with_stamp("--base", "no-such-commit", "--check", "property-reg-change"))
        self.assertFalse(self.stamp.exists())


class BaseFileTest(ChangeTestCase):
    """--base-file names a file that says which commit the working tree is compared with."""

    HEADER = ENUM_HEADER

    def setUp(self):
        super().setUp()
        self.file = self.repository.root / "build" / "check.base"

    def written(self, *extra):
        status, output = self.repository.run_as_built("--base-file", str(self.file), *extra)
        self.assertEqual((checker.EXIT_OK, ""), (status, output))
        return self.file.read_text()

    def commit_of(self, name):
        command = ["git", "-C", str(self.repository.root), "rev-parse", name]
        return subprocess.run(command, check=True, capture_output=True, text=True).stdout

    def test_file_names_the_commit_and_nothing_is_checked(self):
        self.edit("enum { LIMIT = 7 };", "enum { LIMIT = 8 };")
        self.assertEqual(self.commit_of("HEAD"), self.written("--base", "HEAD"))

    def test_file_is_written_again_only_when_the_commit_is_another_one(self):
        self.repository.git("branch", "released")
        self.written("--base", "released")
        os.utime(self.file, (1, 1))
        self.written("--base", "released")
        self.assertEqual(1, self.file.stat().st_mtime)

        # The branch has moved, and its name is the same.
        self.repository.commit("next")
        self.repository.git("branch", "--force", "released")
        self.assertEqual(self.commit_of("HEAD"), self.written("--base", "released"))
        self.assertNotEqual(1, self.file.stat().st_mtime)

    def test_commit_of_a_run_without_a_base_is_named_too(self):
        self.repository.commit("first")
        self.repository.commit("second")
        self.assertEqual(self.commit_of("HEAD^"), self.written())
        self.repository.git("branch", "released", "HEAD~2")
        self.repository.git("branch", "--set-upstream-to=released")
        self.assertEqual(self.commit_of("HEAD~2"), self.written())

    def test_file_is_written_again_when_a_header_that_the_check_read_has_changed(self):
        stamp = self.repository.root / "build" / "check.stamp"
        check = ("--no-baseline", "--base", "HEAD", "--stamp", str(stamp))
        self.assertEqual(checker.EXIT_OK, self.repository.run_as_built(*check)[0])
        self.written("--base", "HEAD", "--stamp", str(stamp))
        os.utime(self.file, (1, 1))
        self.written("--base", "HEAD", "--stamp", str(stamp))
        self.assertEqual(1, self.file.stat().st_mtime)

        # A header that a public header includes: no file of the checked directories has changed.
        included = self.repository.root / "deps/dali/base.h"
        included.write_text(included.read_text() + "// changed\n")
        self.written("--base", "HEAD", "--stamp", str(stamp))
        self.assertNotEqual(1, self.file.stat().st_mtime)

        # The check has run again: its stamp file lists the header as it is now.
        self.assertEqual(checker.EXIT_OK, self.repository.run_as_built(*check)[0])
        os.utime(self.file, (1, 1))
        self.written("--base", "HEAD", "--stamp", str(stamp))
        self.assertEqual(1, self.file.stat().st_mtime)

        # The same content at another time is another file as well, and so is a header that is gone.
        os.utime(included, (2, 2))
        self.written("--base", "HEAD", "--stamp", str(stamp))
        self.assertNotEqual(1, self.file.stat().st_mtime)
        os.utime(self.file, (1, 1))
        included.unlink()
        self.written("--base", "HEAD", "--stamp", str(stamp))
        self.assertNotEqual(1, self.file.stat().st_mtime)

    def test_file_is_written_again_when_the_compiler_flags_are_other_ones(self):
        stamp = self.repository.root / "build" / "check.stamp"
        check = ("--no-baseline", "--base", "HEAD", "--stamp", str(stamp))
        self.assertEqual(checker.EXIT_OK, self.repository.run_as_built(*check)[0])
        self.written("--base", "HEAD", "--stamp", str(stamp))
        os.utime(self.file, (1, 1))
        self.written("--base", "HEAD", "--stamp", str(stamp))
        self.assertEqual(1, self.file.stat().st_mtime)

        # Another include directory: the check would read other headers, and none that it read has changed.
        other = "--extra-arg=-I" + str(self.repository.root / "other")
        self.written("--base", "HEAD", "--stamp", str(stamp), other)
        self.assertNotEqual(1, self.file.stat().st_mtime)

        # The check has run again with those flags.
        self.assertEqual(checker.EXIT_OK, self.repository.run_as_built(*check, other)[0])
        os.utime(self.file, (1, 1))
        self.written("--base", "HEAD", "--stamp", str(stamp), other)
        self.assertEqual(1, self.file.stat().st_mtime)

    def test_file_is_written_again_for_a_stamp_line_that_cannot_be_read(self):
        stamp = self.repository.root / "build" / "check.stamp"
        self.written("--base", "HEAD", "--stamp", str(stamp))
        os.utime(self.file, (1, 1))
        stamp.write_text("unreadable\n")
        self.written("--base", "HEAD", "--stamp", str(stamp))
        self.assertNotEqual(1, self.file.stat().st_mtime)

    def test_file_is_not_written_again_for_a_stamp_that_lists_nothing(self):
        # No run has passed yet, or a script of an older dali-core wrote the stamp file.
        stamp = self.repository.root / "build" / "check.stamp"
        self.written("--base", "HEAD", "--stamp", str(stamp))
        os.utime(self.file, (1, 1))
        self.written("--base", "HEAD", "--stamp", str(stamp))
        stamp.write_text("")
        self.written("--base", "HEAD", "--stamp", str(stamp))
        self.assertEqual(1, self.file.stat().st_mtime)

    def test_file_says_why_there_is_no_commit(self):
        self.assertEqual("no commit: the commit no-such-commit cannot be read\n", self.written("--base", "no-such-commit"))
        self.assertEqual(
            "no commit: no commit to compare with: HEAD^ cannot be read; name one with --base\n", self.written()
        )
        shutil.rmtree(self.repository.root / ".git")
        self.assertEqual("no git checkout\n", self.written())


COMPARED_TREE_HEADER = """
#include <module/devel-api/alias.h>
enum Plain { ZERO };
Alias Get();
"""


class ComparedTreeTest(ChangeTestCase):
    """The comparison reads the public headers of both trees, and what they include."""

    HEADER = COMPARED_TREE_HEADER

    def prepare(self):
        self.repository.write("module/devel-api/alias.h", "#pragma once\nusing Alias = int;\n")
        self.repository.header("module/extension-api/extension.h", "void Extended();\n")
        self.repository.header("other/public-api/other.h", "enum Other { NONE };\nvoid Another();\n")

    def found(self, *directories):
        """The output of a run that finds the directories of the public headers itself, unless it is given some."""
        root = self.repository.root
        arguments = ["--repo", str(root), "--no-pkg-config", "--extra-arg=-I" + str(root / "deps")]
        arguments += ["--no-baseline", "--fail-on", "none", "--base", "HEAD"]
        for directory in directories:
            arguments += ["--header-dir", directory]
        output = io.StringIO()
        self.assertEqual(checker.EXIT_OK, checker.main(arguments, output))
        return output.getvalue()

    def test_nothing_is_reported_for_the_same_tree(self):
        self.assertEqual(1, len(self.found().splitlines()))

    def test_directory_of_public_headers_that_is_gone(self):
        shutil.rmtree(self.repository.root / "module/extension-api")
        output = self.found()
        self.assertIn("module/extension-api/extension.h:3: warning: [function-change] the function Extended", output)
        self.assertIn(") is gone: removed, renamed or given another signature\n", output)
        self.assertNotIn("Another", output)

    def test_module_that_is_gone(self):
        shutil.rmtree(self.repository.root / "other")
        output = self.found()
        self.assertIn("other/public-api/other.h:4: warning: [function-change] the function Another [void ()]", output)
        self.assertNotIn("Extended", output)

    def test_directories_that_are_named_are_the_only_ones(self):
        shutil.rmtree(self.repository.root / "module/extension-api")
        self.assertNotIn("Extended", self.found("module/public-api"))

    def test_header_that_a_public_header_includes(self):
        # No public header has changed, and what one of them declares has.
        self.edit("using Alias = int;", "using Alias = float;", path="module/devel-api/alias.h")
        output = self.found()
        self.assertIn(self.PATH + ":6: warning: [function-change] the function Get [int ()] of HEAD (", output)
        self.assertIn(") is gone: removed, renamed or given another signature\n", output)

    def test_file_that_is_no_header_is_not_a_reason_to_compare(self):
        self.repository.write("module/internal/source.cpp", "// new\n")
        with mock.patch.object(checker, "header_changes", side_effect=AssertionError("the headers were compared")):
            self.assertEqual(1, len(self.found().splitlines()))


PROPERTY_HEADER = """
#define START_INDEX 10000
class Actor
{
public:
  struct Property
  {
    enum
    {
      PARENT_ORIGIN = START_INDEX,
      SIZE,
      COLOR,
      NAME = COLOR + 10,
      VISIBLE,
    };
  };
  enum Mode { FIRST, SECOND };
};
struct Property
{
  enum Type { NONE, BOOLEAN };
};
"""

PROPERTY_SOURCE = """\
#define DALI_PROPERTY(text, type, writable, animatable, constraint, index) {text, index, type},
#define LOCAL_PROPERTY_REGISTRATION(name, type, index) \\
  DALI_PROPERTY_REGISTRATION(Module, Actor, name, type, index)

// DALI_PROPERTY("comment", VECTOR2, true, false, false, Actor::Property::SIZE)
DALI_PROPERTY("parentOrigin", VECTOR3, true, false, true, Actor::Property::PARENT_ORIGIN)
DALI_PROPERTY("size", VECTOR3, true, true, true, Actor::Property::SIZE)
DALI_PROPERTY("color", VECTOR4, true, true, true, Actor::Property::COLOR)
DALI_PROPERTY_TABLE_END(START_INDEX, ActorDefaultProperties)

const PropertyRegistration ActorImpl::PROPERTY_1(typeRegistration, "name", Actor::Property::NAME, Property::STRING, &ActorImpl::Set, &ActorImpl::Get);
DALI_ANIMATABLE_PROPERTY_REGISTRATION(Module, Actor, "visible", BOOLEAN, VISIBLE)
"""


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class PropertyChangeTest(ChangeTestCase):
    """The warnings for property indices and property registrations that differ from another commit."""

    HEADER = PROPERTY_HEADER
    SOURCE = "module/internal/actor-impl.cpp"

    def prepare(self):
        self.repository.write(self.SOURCE, PROPERTY_SOURCE)

    def test_unchanged_tree_has_no_warning(self):
        self.assertEqual([], self.warnings())

    def test_index_inserted_before_released_ones(self):
        self.edit("      SIZE,\n", "      SIZE,\n      SCALE,\n")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(
            self.PATH + ":15: warning: [property-index-change] the property index Actor::Property::COLOR differs from HEAD (",
            output,
        )
        self.assertIn("): 10002 became 10003\n", output)
        self.assertIn("3 property index(es) differ from HEAD (", output)
        self.assertIn("A Registered Property Keeps Its Index, Type and Accepted Values", output)
        self.assertEqual(
            ["Actor::Property::COLOR", "Actor::Property::NAME", "Actor::Property::VISIBLE"],
            [line.split("the property index ")[1].split(" differs")[0] for line in self.warnings()],
        )

    def test_index_appended_at_the_end_is_not_a_change(self):
        self.edit("      VISIBLE,\n", "      VISIBLE,\n      OPACITY,\n")
        self.assertEqual([], self.warnings())

    def test_removed_and_renamed_indices_are_gone(self):
        self.edit("      VISIBLE,\n", "")
        self.edit("      PARENT_ORIGIN = START_INDEX,", "      ORIGIN = START_INDEX,")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(
            self.PATH + ":16: warning: [property-index-change] the property index Actor::Property::VISIBLE of HEAD (",
            output,
        )
        self.assertIn(":12: warning: [property-index-change] the property index Actor::Property::PARENT_ORIGIN of ", output)
        self.assertEqual(2, output.count(") is gone: removed or renamed\n"))
        self.assertIn("2 property index(es) differ from HEAD (", output)

    def test_written_value_and_start_index(self):
        self.edit("NAME = COLOR + 10,", "NAME = COLOR + 11,")
        self.assertEqual(2, len([line for line in self.warnings() if "[property-index-change]" in line]))
        self.edit("NAME = COLOR + 11,", "NAME = COLOR + 10,")
        self.edit("#define START_INDEX 10000", "#define START_INDEX 20000")
        self.assertEqual(5, len([line for line in self.warnings() if "[property-index-change]" in line]))

    def test_enumerators_that_are_not_property_indices(self):
        self.edit("enum Mode { FIRST, SECOND };", "enum Mode { ZERO, FIRST, SECOND };")
        self.edit("enum Type { NONE, BOOLEAN };", "enum Type { UNSET, NONE, BOOLEAN };")
        # They are the enumerators of another check.
        self.assertEqual(
            [
                "[enum-value-change] the value of enumerator Actor::Mode::FIRST differs",
                "[enum-value-change] the value of enumerator Actor::Mode::SECOND differs",
                "[enum-value-change] the value of enumerator Property::Type::BOOLEAN differs",
                "[enum-value-change] the value of enumerator Property::Type::NONE differs",
            ],
            self.warnings(),
        )
        self.assertEqual([], self.warnings("--skip-check", "enum-value-change"))

    def test_property_index_is_not_reported_as_an_enumerator_too(self):
        self.edit("      SIZE,\n", "      SIZE,\n      SCALE,\n")
        self.assertEqual(3, len(self.warnings()))
        self.assertEqual([], self.warnings("--check", "enum-value-change"))

    def test_changed_registration_is_a_warning_and_not_a_failure(self):
        self.edit('DALI_PROPERTY("size", VECTOR3,', 'DALI_PROPERTY("size", VECTOR2,', self.SOURCE)
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(
            self.SOURCE + ':7: warning: [property-reg-change] the registration of property "size" differs from HEAD (',
            output,
        )
        self.assertIn("): VECTOR3 became VECTOR2\n", output)
        self.assertIn("1 property registration(s) differ from HEAD (", output)
        self.assertIn("A Registered Property Keeps Its Index, Type and Accepted Values", output)
        self.assertIn("0 finding(s)", output)

    def test_registration_object_and_macro_forms(self):
        self.edit("Property::STRING, &ActorImpl::Set", "Property::INTEGER, &ActorImpl::Set", self.SOURCE)
        self.edit('"visible", BOOLEAN, VISIBLE', '"visible", BOOLEAN, COLOR', self.SOURCE)
        self.assertEqual(
            [
                '[property-reg-change] the registration of property "name" differs',
                '[property-reg-change] the registration of property "visible" differs',
            ],
            self.warnings(),
        )

    def test_removed_and_renamed_registrations_are_gone(self):
        self.edit('DALI_PROPERTY("color", VECTOR4, true, true, true, Actor::Property::COLOR)\n', "", self.SOURCE)
        self.edit('"parentOrigin"', '"origin"', self.SOURCE)
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(': warning: [property-reg-change] the registration of property "color" of HEAD (', output)
        self.assertIn(': warning: [property-reg-change] the registration of property "parentOrigin" of HEAD (', output)
        self.assertIn(") is gone: removed, or registered under another name\n", output)
        self.assertIn("2 property registration(s) differ from HEAD (", output)

    def test_layout_comments_definitions_and_new_registrations_are_not_a_change(self):
        self.edit(
            'DALI_PROPERTY("size", VECTOR3, true, true, true, Actor::Property::SIZE)',
            'DALI_PROPERTY("size",   VECTOR3,\n              true, true, true, // animatable\n              Actor::Property::SIZE)\n'
            'DALI_PROPERTY("scale", VECTOR3, true, true, true, Actor::Property::SCALE)',
            self.SOURCE,
        )
        self.edit("{text, index, type},", "{text, index, type, writable},", self.SOURCE)
        self.edit('// DALI_PROPERTY("comment", VECTOR2,', '// DALI_PROPERTY("comment", VECTOR3,', self.SOURCE)
        self.edit("const PropertyRegistration ActorImpl::PROPERTY_1(", "const PropertyRegistration ActorImpl::PROPERTY_7(", self.SOURCE)
        self.assertEqual([], self.warnings())

    def test_registration_moved_to_another_file_is_not_a_change(self):
        line = 'DALI_PROPERTY("color", VECTOR4, true, true, true, Actor::Property::COLOR)\n'
        self.edit(line, "", self.SOURCE)
        self.repository.write("module/internal/actor-color.cpp", line)
        self.assertEqual([], self.warnings())

    def test_sources_are_compared_without_reading_the_headers(self):
        self.edit('DALI_PROPERTY("size", VECTOR3,', 'DALI_PROPERTY("size", VECTOR2,', self.SOURCE)
        status, output = self.repository.run(
            "--no-baseline", "--base", "HEAD", "--check", "property-reg-change", "--clang-query", "/no/such/clang-query"
        )
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn('[property-reg-change] the registration of property "size" differs from HEAD (', output)
        self.assertNotIn("header(s) checked", output)

    def test_unchanged_sources_print_nothing(self):
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", "--check", "property-reg-change")
        self.assertEqual((checker.EXIT_OK, ""), (status, output))

    def test_skipped_check_does_not_run(self):
        self.edit('DALI_PROPERTY("size", VECTOR3,', 'DALI_PROPERTY("size", VECTOR2,', self.SOURCE)
        self.edit("      SIZE,\n", "      SIZE,\n      SCALE,\n")
        warnings = self.warnings("--skip-check", "property-reg-change")
        self.assertEqual(3, len(warnings))
        self.assertTrue(all("[property-index-change]" in line for line in warnings))

    def test_summary_names_the_rule_once(self):
        self.edit('DALI_PROPERTY("size", VECTOR3,', 'DALI_PROPERTY("size", VECTOR2,', self.SOURCE)
        self.edit("NAME = COLOR + 10,", "NAME = COLOR + 11,")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("2 property index(es) and 1 property registration(s) differ from HEAD (", output)
        self.assertIn("check each against the rule below.", output)
        self.assertEqual(1, output.count("A Registered Property Keeps Its Index, Type and Accepted Values"))


STRING_SOURCE = """\
#define DALI_ENUM_TO_STRING_TABLE_BEGIN(t) const StringEnum t##_TABLE[] = {
#define DALI_SIGNAL_REGISTRATION(space, type, text, variable) SignalConnectorType variable##Connector(typeRegistration, text, &type::DoConnectSignal);
static constexpr std::string_view SIGNAL_TOUCHED = "touched";
const char* const ACTION_SHOW = "show";

// DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, COMMENT)
DALI_ENUM_TO_STRING_TABLE_BEGIN(DRAW_MODE)
  DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, NORMAL)
  DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, OVERLAY_2D)
DALI_ENUM_TO_STRING_TABLE_END(DRAW_MODE)

const Scripting::StringEnum HintsTable[] = {
  {"NONE", Shader::Hint::NONE},
  {"OUTPUT_IS_TRANSPARENT", Shader::Hint::OUTPUT_IS_TRANSPARENT}};

SignalConnectorType signalConnector1(mType, SIGNAL_TOUCHED.data(), &DoConnectSignal);
SignalConnectorType signalConnector2(mType, "hovered", &DoConnectSignal);
TypeAction a1(mType, std::string(ACTION_SHOW), &DoAction);
DALI_SIGNAL_REGISTRATION(Module, Actor, "pressed", SIGNAL_PRESSED)
DALI_ACTION_REGISTRATION(Module, Actor, "click", ACTION_CLICK)
"""


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class SourceStringChangeTest(ChangeTestCase):
    """The warnings for the strings of the source files that an application names: enum strings, signals and actions."""

    HEADER = PROPERTY_HEADER
    SOURCE = "module/internal/actor-impl.cpp"
    CHECKS = ("--check", "enum-string-change", "--check", "signal-name-change", "--check", "action-name-change")

    def prepare(self):
        self.repository.write(self.SOURCE, STRING_SOURCE)

    def change(self, old, new):
        self.edit(old, new, self.SOURCE)

    def lines(self, *extra):
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", *(extra or self.CHECKS))
        self.assertEqual(checker.EXIT_OK, status)
        lines = [line.split(": warning: ", 1)[1] for line in output.splitlines() if ": warning: " in line]
        return [re.sub(r"HEAD \([0-9a-f]+\)", "HEAD", line) for line in lines]

    def test_unchanged_sources_have_no_warning(self):
        self.assertEqual([], self.lines())

    def test_removed_and_renamed_enum_strings_are_gone(self):
        self.change("DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, OVERLAY_2D)", "DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, OVERLAY)")
        self.change('  {"NONE", Shader::Hint::NONE},\n', "")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", *self.CHECKS)
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(
            self.SOURCE + ':9: warning: [enum-string-change] the enum string "OVERLAY_2D" of table DRAW_MODE of HEAD (', output
        )
        self.assertIn("is gone: removed or renamed\n", output)
        self.assertIn(self.SOURCE + ':13: warning: [enum-string-change] the enum string "NONE" of table HintsTable of HEAD (', output)
        self.assertIn("2 enum string(s) differ from HEAD (", output)
        self.assertIn("A Registered Property Keeps Its Index, Type and Accepted Values", output)
        self.assertNotIn("header(s) checked", output)

    def test_enum_string_for_another_value_differs(self):
        self.change('{"NONE", Shader::Hint::NONE}', '{"NONE", Shader::Hint::MODIFIES_GEOMETRY}')
        self.change("DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, NORMAL)", "DALI_ENUM_TO_STRING_WITH_SCOPE(Mode, NORMAL)")
        self.assertEqual(
            [
                '[enum-string-change] the enum string "NORMAL" of table DRAW_MODE differs from HEAD: '
                "DrawMode::NORMAL became Mode::NORMAL",
                '[enum-string-change] the enum string "NONE" of table HintsTable differs from HEAD: '
                "Shader::Hint::NONE became Shader::Hint::MODIFIES_GEOMETRY",
            ],
            self.lines(),
        )

    def test_new_enum_strings_and_another_order_are_not_a_change(self):
        self.change(
            "  DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, NORMAL)\n  DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, OVERLAY_2D)\n",
            "  DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, STENCIL)\n  DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, OVERLAY_2D)\n"
            "  DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, NORMAL)\n",
        )
        self.change('{"NONE", Shader::Hint::NONE},', '{"NONE", Shader::Hint::NONE},\n  {"FILE_CACHE", Shader::Hint::FILE_CACHE},')
        self.assertEqual([], self.lines())

    def test_enum_string_table_under_another_name_is_not_a_change(self):
        self.change("(DRAW_MODE)", "(DRAW_MODES)")
        self.change("HintsTable[]", "ShaderHints[]")
        self.assertEqual([], self.lines())

    def test_enum_string_table_that_is_gone_is_one_warning(self):
        self.change(
            "DALI_ENUM_TO_STRING_TABLE_BEGIN(DRAW_MODE)\n  DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, NORMAL)\n"
            "  DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, OVERLAY_2D)\nDALI_ENUM_TO_STRING_TABLE_END(DRAW_MODE)\n",
            "",
        )
        self.assertEqual(
            ["[enum-string-change] the enum string table DRAW_MODE of HEAD is gone: removed or renamed"], self.lines()
        )

    def test_enum_string_table_moved_to_another_file_is_not_a_change(self):
        table = (
            "const Scripting::StringEnum HintsTable[] = {\n  {\"NONE\", Shader::Hint::NONE},\n"
            "  {\"OUTPUT_IS_TRANSPARENT\", Shader::Hint::OUTPUT_IS_TRANSPARENT}};\n"
        )
        self.change(table, "")
        self.repository.write("module/internal/shader-impl.cpp", table)
        self.assertEqual([], self.lines())

    def test_signal_under_another_name_is_gone(self):
        self.change('SIGNAL_TOUCHED = "touched"', 'SIGNAL_TOUCHED = "touchEvent"')
        self.change('"hovered"', '"hoverEvent"')
        self.change('"pressed"', '"buttonPressed"')
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", *self.CHECKS)
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(self.SOURCE + ':16: warning: [signal-name-change] the signal "touched" of HEAD (', output)
        self.assertIn("is gone: removed, or registered under another name\n", output)
        self.assertIn(self.SOURCE + ':17: warning: [signal-name-change] the signal "hovered" of HEAD (', output)
        self.assertIn(self.SOURCE + ':19: warning: [signal-name-change] the signal "pressed" of HEAD (', output)
        self.assertIn("3 signal name(s) differ from HEAD (", output)
        self.assertIn("check each against the section below.", output)
        self.assertRegex(output, r"\nSections, in \S*running-abi-safe-type-design-check\.md:\n  - Comparison With an Earlier Commit\n")

    def test_action_under_another_name_is_gone(self):
        self.change('ACTION_SHOW = "show"', 'ACTION_SHOW = "display"')
        self.change('DALI_ACTION_REGISTRATION(Module, Actor, "click", ACTION_CLICK)\n', "")
        self.assertEqual(
            [
                '[action-name-change] the action "show" of HEAD is gone: removed, or registered under another name',
                '[action-name-change] the action "click" of HEAD is gone: removed, or registered under another name',
            ],
            self.lines(),
        )

    def test_another_way_to_register_the_same_name_is_not_a_change(self):
        self.change("SignalConnectorType signalConnector1(mType, SIGNAL_TOUCHED.data(), &DoConnectSignal);", 'SignalConnectorType touched(gType, "touched", &Actor::Connect);')
        self.change('SignalConnectorType signalConnector2(mType, "hovered", &DoConnectSignal);', 'DALI_SIGNAL_REGISTRATION(Module, Actor, "hovered", SIGNAL_HOVERED)')
        self.change("TypeAction a1(mType, std::string(ACTION_SHOW), &DoAction);", "TypeAction showAction{mType, ACTION_SHOW, &DoAction};")
        self.assertEqual([], self.lines())

    def test_new_names_and_names_moved_to_another_file_are_not_a_change(self):
        line = 'SignalConnectorType signalConnector2(mType, "hovered", &DoConnectSignal);\n'
        self.change(line, 'TypeAction a2(mType, "hide", &DoAction);\n')
        self.repository.write("module/internal/actor-signals.cpp", line)
        self.assertEqual([], self.lines())

    def test_call_with_a_string_does_not_stand_for_the_name(self):
        # std::string("hello") is no constant named 'string' that the action of std::string(ACTION_SHOW) is named by.
        call = 'std::string Greeting() { return std::string("hello"); }\n'
        self.change("const char* const ACTION_SHOW", call + "const char* const ACTION_SHOW")
        self.assertEqual([], self.lines())
        self.repository.commit("with the call")
        self.change('ACTION_SHOW = "show"', 'ACTION_SHOW = "display"')
        self.assertEqual(
            ['[action-name-change] the action "show" of HEAD is gone: removed, or registered under another name'],
            self.lines(),
        )

    def test_constant_that_gets_its_string_through_a_type_is_compared(self):
        lines = (
            'const Dali::String SIGNAL_TAPPED = Dali::String("tapped");\n'
            "SignalConnectorType signalConnector3(mType, SIGNAL_TAPPED, &DoConnectSignal);\n"
        )
        self.repository.write(self.SOURCE, STRING_SOURCE + lines)
        self.repository.commit("through a type")
        self.change('Dali::String("tapped")', 'Dali::String("renamed")')
        self.assertEqual(
            ['[signal-name-change] the signal "tapped" of HEAD is gone: removed, or registered under another name'],
            self.lines(),
        )

    def test_enum_string_of_a_header_is_compared(self):
        header = "module/internal/font-style.h"
        self.repository.write(
            header,
            'const Scripting::StringEnum FONT_WEIGHT_TABLE[] = {\n  {"bold", FontWeight::BOLD},\n  {"light", FontWeight::LIGHT}};\n',
        )
        self.repository.commit("header")
        self.edit('"bold"', '"heavy"', header)
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", "--source-checks", "only")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(
            header + ':2: warning: [enum-string-change] the enum string "bold" of table FONT_WEIGHT_TABLE of HEAD (', output
        )
        self.assertNotIn("header(s) checked", output)

    def test_enum_string_table_moved_to_a_header_is_not_a_change(self):
        table = (
            "const Scripting::StringEnum HintsTable[] = {\n  {\"NONE\", Shader::Hint::NONE},\n"
            "  {\"OUTPUT_IS_TRANSPARENT\", Shader::Hint::OUTPUT_IS_TRANSPARENT}};\n"
        )
        self.change(table, "")
        self.repository.write("module/internal/shader-hints.h", table)
        self.assertEqual([], self.lines())
        self.edit('"NONE"', '"NOTHING"', "module/internal/shader-hints.h")
        self.assertEqual(
            ['[enum-string-change] the enum string "NONE" of table HintsTable of HEAD is gone: removed or renamed'],
            self.lines(),
        )

    def test_enum_string_of_the_enum_class_macro_is_compared(self):
        self.repository.write(
            self.SOURCE,
            STRING_SOURCE + "DALI_ENUM_TO_STRING_TABLE_BEGIN(LOAD_POLICY)\n"
            "  DALI_ENUM_CLASS_TO_STRING_WITH_SCOPE(Image::LoadPolicy, IMMEDIATE)\n"
            "  DALI_ENUM_CLASS_TO_STRING_WITH_SCOPE(Image::LoadPolicy, ATTACHED)\n"
            "DALI_ENUM_TO_STRING_TABLE_END(LOAD_POLICY)\n",
        )
        self.repository.commit("enum class")
        self.change("  DALI_ENUM_CLASS_TO_STRING_WITH_SCOPE(Image::LoadPolicy, IMMEDIATE)\n", "")
        self.assertEqual(
            ['[enum-string-change] the enum string "IMMEDIATE" of table LOAD_POLICY of HEAD is gone: removed or renamed'],
            self.lines(),
        )

    def test_enum_string_of_a_constant_is_compared(self):
        self.repository.write(
            self.SOURCE,
            STRING_SOURCE + 'const char* TOKEN_IMAGE("image");\n'
            "DALI_ENUM_TO_STRING_TABLE_BEGIN(SHADER_TYPE)\n"
            "  {TOKEN_IMAGE, static_cast<int32_t>(ShaderType::IMAGE)},\n"
            "DALI_ENUM_TO_STRING_TABLE_END(SHADER_TYPE)\n",
        )
        self.repository.commit("constant")
        self.change('TOKEN_IMAGE("image")', 'TOKEN_IMAGE("picture")')
        self.assertEqual(
            ['[enum-string-change] the enum string "image" of table SHADER_TYPE of HEAD is gone: removed or renamed'],
            self.lines(),
        )
        # The string of the constant is in another file now: it is not read there, so it is not compared.
        self.change('const char* TOKEN_IMAGE("picture");\n', '#include "tokens.h"\n')
        self.assertEqual([], self.lines())
        self.change("{TOKEN_IMAGE, ", "{TOKEN_PICTURE, ")
        self.assertEqual(
            ['[enum-string-change] the enum string "image" of table SHADER_TYPE of HEAD is gone: removed or renamed'],
            self.lines(),
        )

    def test_table_of_another_file_does_not_stand_for_one_that_is_gone(self):
        # Two files have a table of the same name. The one that stays is the partner of its own, not of the one that is gone.
        other = "module/internal/animated-impl.cpp"
        table = (
            "DALI_ENUM_TO_STRING_TABLE_BEGIN(DRAW_MODE)\n  DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, NORMAL)\n"
            "  DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, OVERLAY_2D)\nDALI_ENUM_TO_STRING_TABLE_END(DRAW_MODE)\n"
        )
        self.repository.write(other, table)
        self.repository.commit("two tables")
        self.change(table, "")
        gone = ["[enum-string-change] the enum string table DRAW_MODE of HEAD is gone: removed or renamed"]
        self.assertEqual(gone, self.lines())
        self.repository.write(other, "// A comment.\n" + table)
        self.assertEqual(gone, self.lines())

    def test_string_that_one_of_two_tables_of_a_file_has_no_more_is_gone(self):
        tables = (
            'namespace First {\nconst StringEnum MODE_TABLE[] = {{"ON", 1}, {"OFF", 0}};\n}\n'
            'namespace Second {\nconst StringEnum MODE_TABLE[] = {{"ON", 1}, {"OFF", 0}, {"AUTO", 2}};\n}\n'
        )
        self.repository.write(self.SOURCE, STRING_SOURCE + tables)
        self.repository.commit("two tables of one name")
        self.change('{"ON", 1}, {"OFF", 0}, {"AUTO", 2}', '{"ON", 1}, {"AUTO", 2}')
        self.assertEqual(
            ['[enum-string-change] the enum string "OFF" of table MODE_TABLE of HEAD is gone: removed or renamed'],
            self.lines(),
        )

    def test_two_tables_that_become_one_are_one_table_gone(self):
        other = "module/internal/animated-impl.cpp"
        table = 'const Scripting::StringEnum WrapTable[] = {{"REPEAT", Wrap::REPEAT}};\n'
        self.repository.write(self.SOURCE, STRING_SOURCE + table)
        self.repository.write(other, table)
        self.repository.commit("two tables")
        self.change(table, "")
        self.repository.write(other, "")
        self.repository.write("module/internal/wrap-table.h", table)
        self.assertEqual(
            ["[enum-string-change] the enum string table WrapTable of HEAD is gone: removed or renamed"], self.lines()
        )

    def test_name_of_a_constant_of_one_namespace_is_compared_apart_from_another(self):
        self.repository.write(
            self.SOURCE,
            STRING_SOURCE + 'namespace A\n{\nconst char* const NAME = "first";\nTypeAction a(mType, NAME, &DoAction);\n}\n'
            'namespace B\n{\nconst char* const NAME = "second";\nTypeAction b(mType, NAME, &DoAction);\n}\n',
        )
        self.repository.commit("two namespaces")
        self.change('NAME = "second"', 'NAME = "new"')
        self.assertEqual(
            ['[action-name-change] the action "second" of HEAD is gone: removed, or registered under another name'],
            self.lines(),
        )
        self.change('NAME = "new"', 'NAME = "second"')
        self.change('NAME = "first"', 'NAME = "new"')
        self.assertEqual(
            ['[action-name-change] the action "first" of HEAD is gone: removed, or registered under another name'],
            self.lines(),
        )

    def test_name_whose_constant_moved_to_another_file_is_not_compared(self):
        constant = 'static constexpr std::string_view SIGNAL_TOUCHED = "touched";\n'
        self.change(constant, '#include "actor-names.h"\n')
        self.repository.write("module/internal/actor-names.h", constant)
        self.assertEqual([], self.lines())

    def test_name_given_by_another_constant_of_another_file_is_gone(self):
        self.change("SIGNAL_TOUCHED.data()", "SIGNAL_OF_A_HEADER.data()")
        self.assertEqual(
            ['[signal-name-change] the signal "touched" of HEAD is gone: removed, or registered under another name'],
            self.lines(),
        )

    def test_signal_and_action_of_one_name_are_told_apart(self):
        self.change('SignalConnectorType signalConnector2(mType, "hovered", &DoConnectSignal);', 'TypeAction a2(mType, "hovered", &DoAction);')
        self.assertEqual(
            ['[signal-name-change] the signal "hovered" of HEAD is gone: removed, or registered under another name'],
            self.lines(),
        )

    def test_summary_counts_each_kind(self):
        self.change("DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, OVERLAY_2D)", "DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, OVERLAY)")
        self.change('"hovered"', '"hoverEvent"')
        self.change('ACTION_SHOW = "show"', 'ACTION_SHOW = "display"')
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", *self.CHECKS)
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("1 enum string(s), 1 signal name(s) and 1 action name(s) differ from HEAD (", output)
        self.assertIn("check each against the rule and the section below.", output)

    def test_source_checks_run_alone_without_reading_the_headers(self):
        self.change('"hovered"', '"hoverEvent"')
        self.edit("      SIZE,\n", "      SIZE,\n      SCALE,\n")
        status, output = self.repository.run(
            "--no-baseline", "--base", "HEAD", "--source-checks", "only", "--clang-query", "/no/such/clang-query"
        )
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn('[signal-name-change] the signal "hovered"', output)
        self.assertNotIn("[property-index-change]", output)
        self.assertNotIn("header(s) checked", output)

    @unittest.skipIf(CLANG_QUERY is None, "clang-query is not installed")
    def test_source_checks_are_left_to_a_step_of_their_own(self):
        self.change('"hovered"', '"hoverEvent"')
        self.edit("      SIZE,\n", "      SIZE,\n      SCALE,\n")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", "--source-checks", "skip")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertNotIn("[signal-name-change]", output)
        self.assertIn("[property-index-change]", output)

    def test_only_the_selected_checks_run(self):
        self.change('"hovered"', '"hoverEvent"')
        self.change('ACTION_SHOW = "show"', 'ACTION_SHOW = "display"')
        self.assertEqual(1, len(self.lines("--check", "signal-name-change")))
        self.assertEqual(1, len(self.lines("--check", "action-name-change")))
        self.assertEqual([], self.lines("--check", "enum-string-change"))
        self.assertEqual([], self.lines("--check", "property-reg-change"))

    def test_baseline_line_with_a_reason_accepts_the_change(self):
        self.change("DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, OVERLAY_2D)", "DALI_ENUM_TO_STRING_WITH_SCOPE(DrawMode, OVERLAY)")
        self.change('"hovered"', '"hoverEvent"')
        status, output = self.repository.run_as_built("--base", "HEAD", *self.CHECKS)
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn("2 of them fail the check.", output)
        self.repository.write(
            "scripts/abi-safe-type-design-baseline.txt",
            "enum-string-change %s DRAW_MODE::OVERLAY_2D  # renamed before the first release\n"
            "signal-name-change %s hovered  # renamed before the first release\n" % (self.SOURCE, self.SOURCE),
        )
        status, output = self.repository.run_as_built("--base", "HEAD", *self.CHECKS)
        self.assertEqual(checker.EXIT_OK, status, output)
        self.assertIn("2 difference(s) from HEAD (", output)


GONE_HEADER = """
#ifndef MODULE_EXAMPLE_H
#define MODULE_EXAMPLE_H
#define LIMIT 10
#define HAS_EXAMPLE
struct Example
{
  Example() {}
  int Get() const { return mValue; }
  int Scaled(int factor = 1) const;
  void Reset(int value = 0, int count = 1);
  static constexpr int COUNT = 2;
  struct Property
  {
    enum
    {
      SIZE = 100,
      COLOR,
    };
  };
  struct Node
  {
    int Next() const { return mItem + 1; }
    int mItem{0};
  };
  int mValue{0};
};
constexpr float TOLERANCE = 0.01f;
inline int Twice(int value) { return value + value; }
int Declared(int value = 7);
#endif
"""

GONE_CLASS = """
struct Options
{
  int Get() const { return mValue; }
  void Set(int value = 3);
  int mValue{0};
};
"""


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class GoneDeclarationTest(ChangeTestCase):
    """The warnings for what another commit has and the working tree has no more, or has in another file."""

    HEADER = GONE_HEADER
    OTHER = "module/public-api/options.h"
    LEFT = "the body is not in the header any more, and applications that are already built keep the old one"

    def prepare(self):
        self.repository.header(self.OTHER, GONE_CLASS)

    def lines(self, *extra):
        """The warnings as they are printed, with the name of the base commit without its hash."""
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", *extra)
        self.assertEqual(checker.EXIT_OK, status)
        lines = [line.replace(": warning: ", ": ", 1) for line in output.splitlines() if ": warning: " in line]
        return [re.sub(r"HEAD \([0-9a-f]+\)", "HEAD", line) for line in lines]

    def test_removed_renamed_and_resigned_inline_definitions_are_gone(self):
        self.edit("inline int Twice(int value) { return value + value; }\n", "")
        self.edit("int Get() const { return mValue; }", "int Value() const { return mValue; }")
        self.edit("int Next() const { return mItem + 1; }", "int Next(int step) const { return mItem + step; }")
        gone = ": removed, renamed or given another signature"
        self.assertEqual(
            [
                self.PATH + ":11: [inline-change] the inline definition of Example::Get [int () const] of HEAD is gone" + gone,
                self.PATH + ":25: [inline-change] the inline definition of Node::Next [int () const] of HEAD is gone" + gone,
                self.PATH + ":31: [inline-change] the inline definition of Twice [int (int)] of HEAD is gone" + gone,
            ],
            self.lines(),
        )

    def test_gone_declarations_are_counted_in_the_summary(self):
        self.edit("inline int Twice(int value) { return value + value; }\n", "")
        self.edit("int Declared(int value = 7);", "int Declared(int value);")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("1 inline definition(s) or value(s) and 1 default argument(s) differ from HEAD (", output)
        self.assertIn("0 finding(s)", output)

    def test_body_that_left_the_header(self):
        self.edit("Example() {}", "Example();")
        self.edit("int Get() const { return mValue; }", "int Get() const;")
        self.edit("inline int Twice(int value) { return value + value; }", "int Twice(int value);")
        left = " of HEAD is gone: " + self.LEFT
        self.assertEqual(
            [
                self.PATH + ":10: [inline-change] the inline definition of Example::Example [void ()]" + left,
                self.PATH + ":11: [inline-change] the inline definition of Example::Get [int () const]" + left,
                self.PATH + ":31: [inline-change] the inline definition of Twice [int (int)]" + left,
            ],
            self.lines(),
        )

    def test_const_of_a_parameter_itself_is_not_another_signature(self):
        self.edit("inline int Twice(int value) { return value + value; }", "inline int Twice(const int value) { return value + value; }")
        self.edit("int Declared(int value = 7);", "int Declared(const int value = 7);")
        self.assertEqual([self.PATH + ":31: [inline-change] the inline definition of Twice [int (int)] differs from HEAD"], self.lines())
        self.repository.commit("const")
        self.edit("int Declared(const int value = 7);", "int Declared(int value);")
        self.edit("inline int Twice(const int value) { return value + value; }", "int Twice(int value);")
        self.assertEqual(
            [
                self.PATH + ":31: [inline-change] the inline definition of Twice [int (int)] of HEAD is gone: " + self.LEFT,
                self.PATH + ":32: [default-arg-change] the default argument of Declared [int (int)] for parameter value "
                "of HEAD is gone: the function is declared without it",
            ],
            self.lines(),
        )

    def test_function_that_became_noexcept_is_compared(self):
        self.edit("int Get() const { return mValue; }", "int Get() const noexcept { return mValue; }")
        self.edit("inline int Twice(int value) { return value + value; }", "int Twice(int value) noexcept;")
        self.assertEqual(
            [
                self.PATH + ":11: [inline-change] the inline definition of Example::Get [int () const] differs from HEAD",
                self.PATH + ":31: [inline-change] the inline definition of Twice [int (int)] of HEAD is gone: " + self.LEFT,
            ],
            self.lines(),
        )

    def test_function_that_became_defaulted_is_gone(self):
        self.edit("Example() {}", "Example() = default;")
        self.assertEqual(
            [
                self.PATH + ":10: [inline-change] the inline definition of Example::Example [void ()] of HEAD is gone: "
                "the function is '= default' now"
            ],
            self.lines(),
        )

    def test_function_that_is_deleted_is_gone(self):
        self.edit("int Get() const { return mValue; }", "int Get() const = delete;")
        self.assertEqual(1, len(self.lines()))
        self.assertIn("the inline definition of Example::Get [int () const] of HEAD is gone", self.lines()[0])

    def test_removed_default_argument_is_gone(self):
        self.edit("int Declared(int value = 7);", "int Declared(int value);")
        self.edit("void Reset(int value = 0, int count = 1);", "void Reset(int value, int count = 1);")
        gone = " of HEAD is gone: the function is declared without it"
        self.assertEqual(
            [
                self.PATH + ":13: [default-arg-change] the default argument of Example::Reset [void (int, int)] "
                "for parameter value" + gone,
                self.PATH + ":32: [default-arg-change] the default argument of Declared [int (int)] for parameter value" + gone,
            ],
            self.lines(),
        )

    def test_function_that_is_gone_or_has_other_parameters_is_reported_and_its_default_argument_is_not(self):
        self.edit("int Declared(int value = 7);", "int Declared(int value = 7, int more = 0);")
        self.edit("  int Scaled(int factor = 1) const;\n", "")
        self.edit("void Reset(int value = 0, int count = 1);", "void Reset(float value = 0.0f, int count = 1);")
        gone = " of HEAD is gone: removed, renamed or given another signature"
        self.assertEqual(
            [
                self.PATH + ":12: [function-change] the function Example::Scaled [int (int) const]" + gone,
                self.PATH + ":13: [function-change] the function Example::Reset [void (int, int)]" + gone,
                self.PATH + ":32: [function-change] the function Declared [int (int)]" + gone,
            ],
            self.lines(),
        )

    def test_removed_and_renamed_classes_are_gone_once_with_all_that_is_in_them(self):
        self.edit("struct Example\n{\n  Example() {}", "struct Sample\n{\n  Sample() {}")
        self.edit("struct Options", "struct Settings", self.OTHER)
        gone = " of HEAD is gone: removed or renamed"
        self.assertEqual(
            [
                self.PATH + ":8: [member-change] the definition of class Example" + gone,
                self.OTHER + ":4: [member-change] the definition of class Options" + gone,
            ],
            self.lines(),
        )

    def test_class_inside_a_class_that_is_gone(self):
        self.edit(
            "  struct Node\n  {\n    int Next() const { return mItem + 1; }\n    int mItem{0};\n  };\n",
            "",
        )
        self.assertEqual(
            [self.PATH + ":23: [member-change] the definition of class Node of HEAD is gone: removed or renamed"],
            self.lines(),
        )

    def test_header_that_is_gone(self):
        (self.repository.root / self.OTHER).unlink()
        self.assertEqual(
            [self.OTHER + ":4: [member-change] the definition of class Options of HEAD is gone: removed or renamed"],
            self.lines(),
        )

    def test_declarations_moved_to_another_file_are_not_gone(self):
        self.edit("constexpr float TOLERANCE = 0.01f;\ninline int Twice(int value) { return value + value; }\n", "")
        self.edit("int Declared(int value = 7);\n", "")
        self.edit("#define LIMIT 10\n", "")
        (self.repository.root / self.OTHER).rename(self.repository.root / "module/public-api/settings.h")
        self.repository.header(
            "module/public-api/moved.h",
            "#define LIMIT 10\nconstexpr float TOLERANCE = 0.01f;\n"
            "inline int Twice(int value) { return value + value; }\nint Declared(int value = 7);\n",
        )
        self.assertEqual([], self.lines())

    def test_declarations_moved_and_changed_are_compared(self):
        self.edit("inline int Twice(int value) { return value + value; }\n", "")
        (self.repository.root / self.OTHER).unlink()
        self.repository.header(
            "module/public-api/moved.h",
            "inline int Twice(int value) { return 2 * value; }\n"
            + GONE_CLASS.replace("int value = 3", "int value = 4").replace("int mValue{0};", "int mValue{0};\n  int mMore;"),
        )
        moved = "module/public-api/moved.h"
        self.assertEqual(
            [
                moved + ":3: [inline-change] the inline definition of Twice [int (int)] differs from HEAD, "
                "where it is in " + self.PATH,
                moved + ":5: [member-change] the member layout of Options differs from HEAD, "
                "where it is in " + self.OTHER + ": added: int mMore",
                moved + ":8: [default-arg-change] the default argument of Options::Set [void (int)] for parameter value "
                "differs from HEAD, where it is in " + self.OTHER,
            ],
            self.lines(),
        )

    def test_macros(self):
        self.edit("#define LIMIT 10\n", "")
        self.edit("MODULE_EXAMPLE_H", "MODULE_PUBLIC_EXAMPLE_H")
        self.edit("#define HAS_EXAMPLE\n", "")
        self.assertEqual(
            [self.PATH + ":6: [inline-change] the definition of macro LIMIT of HEAD is gone: removed or renamed"],
            self.lines(),
        )

    def test_values(self):
        self.edit("constexpr float TOLERANCE = 0.01f;\n", "")
        self.assertEqual(
            [self.PATH + ":30: [inline-change] the value of TOLERANCE of HEAD is gone: removed or renamed"], self.lines()
        )

    def test_value_that_left_the_header(self):
        self.edit("static constexpr int COUNT = 2;", "static const int COUNT;")
        self.edit("constexpr float TOLERANCE = 0.01f;", "extern const float TOLERANCE;")
        left = " of HEAD is gone: the value is not in the header any more, and applications that are already built keep the old one"
        self.assertEqual(
            [
                self.PATH + ":14: [inline-change] the value of Example::COUNT" + left,
                self.PATH + ":30: [inline-change] the value of TOLERANCE" + left,
            ],
            self.lines(),
        )

    def test_value_of_another_type_is_compared(self):
        self.edit("constexpr float TOLERANCE = 0.01f;", "constexpr double TOLERANCE = 0.01f;")
        self.assertEqual([self.PATH + ":30: [inline-change] the value of TOLERANCE differs from HEAD"], self.lines())

    def test_default_member_initializer(self):
        self.edit("  int mValue{0};\n};\nconstexpr", "  int mValue;\n};\nconstexpr")
        self.assertEqual(
            [
                self.PATH + ":28: [inline-change] the default member initializer of Example::mValue of HEAD is gone: "
                "the member is declared without one"
            ],
            self.lines(),
        )

    def test_default_member_initializer_of_a_member_that_is_gone_is_a_member_change_only(self):
        self.edit("  int mValue{0};\n};\nconstexpr", "};\nconstexpr")
        self.edit("int Get() const { return mValue; }", "int Get() const { return 0; }")
        self.assertEqual(
            [
                self.PATH + ":8: [member-change] the member layout of Example differs from HEAD: removed: int mValue",
                self.PATH + ":11: [inline-change] the inline definition of Example::Get [int () const] differs from HEAD",
            ],
            self.lines(),
        )

    def test_gone_declaration_fails_when_its_check_is_named(self):
        self.edit("inline int Twice(int value) { return value + value; }\n", "")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", "--fail-on", "inline-change")
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn(self.PATH + ":31: [inline-change] the inline definition of Twice [int (int)] of HEAD (", output)
        self.assertNotIn(": warning: ", output)


FUNCTION_HEADER = """
#define HIDDEN __attribute__((visibility("hidden")))
namespace Library
{
using Count = unsigned int;
struct Size { float width; float height; };
class Actor
{
public:
  Actor();
  Actor(const Actor& other);
  ~Actor() = default;
  HIDDEN explicit Actor(int* internal);
  static Actor New(Count count, const Size& size);
  void SetSize(const Size& size);
  Size GetSize() const;
  void Raise();
  void OnRaise();
  template<typename T> void Add(T&& item);
  int Inline() const { return 1; }
  struct Impl;
private:
  Actor& operator=(const Actor&) = delete;
  void Update(int flags);
};
class Layer
{
public:
  void Lower();
  struct Options { void Reset(); };
};
Actor Find(const char* name);
bool operator==(const Actor& lhs, const Actor& rhs);
struct Limits { static const int COUNT; };
extern const float TOLERANCE;
void Flush() noexcept;
}
"""


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class FunctionChangeTest(ChangeTestCase):
    """The warnings for functions without a body in the header that another commit has and the working tree has not."""

    HEADER = FUNCTION_HEADER
    GONE = " of HEAD is gone: removed, renamed or given another signature"
    # The class of the header is written for its functions, not for the checks of a class.
    COMPARISON = [argument for check in sorted(checker.COMPARISON_CHECKS) for argument in ("--check", check)]

    def run_comparison(self, *extra):
        """The status and the output of the comparison checks.

        clang-query older than 16 writes a type with its namespace where a
        newer one writes it as the header does; the namespace is taken out.
        """
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", *extra)
        return status, output.replace("Library::", "")

    def lines(self, *extra):
        status, output = self.run_comparison(*(extra or self.COMPARISON))
        self.assertEqual(checker.EXIT_OK, status)
        lines = [line.replace(": warning: ", ": ", 1) for line in output.splitlines() if ": warning: " in line]
        return [re.sub(r"HEAD \([0-9a-f]+\)", "HEAD", line) for line in lines]

    def test_unchanged_headers_have_no_warning(self):
        self.assertEqual([], self.lines())

    def test_removed_and_renamed_functions_are_a_warning_and_not_a_failure(self):
        self.edit("  void Raise();\n", "")
        self.edit("Actor Find(const char* name);", "Actor FindByName(const char* name);")
        status, output = self.run_comparison(*self.COMPARISON)
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(self.PATH + ":19: warning: [function-change] the function Actor::Raise [void ()] of HEAD (", output)
        self.assertIn(self.PATH + ":34: warning: [function-change] the function Find [Actor (const char *)] of HEAD (", output)
        self.assertEqual(2, output.count(") is gone: removed, renamed or given another signature\n"))
        self.assertIn("2 function(s) differ from HEAD (", output)
        self.assertRegex(output, r"\nSections, in \S*running-abi-safe-type-design-check\.md:\n  - Comparison With an Earlier Commit\n")
        self.assertNotIn("Rules, in ", output)
        self.assertIn("check each against the section below.", output)
        self.assertIn("0 finding(s)", output)

    def test_rules_and_sections_are_listed_under_their_documents(self):
        self.edit("  void Raise();\n", "")
        self.edit("int Inline() const { return 1; }", "int Inline() const { return 2; }")
        status, output = self.run_comparison(*self.COMPARISON)
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("check each against the rule and the section below.", output)
        self.assertRegex(
            output,
            r"\nRules, in \S*abi-safe-type-design\.md:\n  - Keep Changeable Logic and Values Out of Public Headers\n"
            r"Sections, in \S*running-abi-safe-type-design-check\.md:\n  - Comparison With an Earlier Commit\n",
        )

    def test_documents_that_are_not_found_are_named_without_a_path(self):
        # The script as dali-core installs it, run in a repository that has neither document.
        self.edit("  void Raise();\n", "")
        self.edit("int Inline() const { return 1; }", "int Inline() const { return 2; }")
        with mock.patch.object(checker, "rules_document", return_value=None):
            status, output = self.run_comparison(*self.COMPARISON)
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn("\nRules, in abi-safe-type-design.md:\n", output)
        self.assertIn("\nSections, in running-abi-safe-type-design-check.md:\n", output)

    def test_other_parameters_return_type_and_qualifiers(self):
        self.edit("void SetSize(const Size& size);", "void SetSize(const Size& size, bool animate = false);")
        self.edit("Size GetSize() const;", "Size GetSize();")
        self.edit("void Update(int flags);", "bool Update(int flags);")
        self.edit("template<typename T> void Add(T&& item);", "template<typename T> void Add(const T& item);")
        self.assertEqual(
            [
                self.PATH + ":17: [function-change] the function Actor::SetSize [void (const Size &)]" + self.GONE,
                self.PATH + ":18: [function-change] the function Actor::GetSize [Size () const]" + self.GONE,
                self.PATH + ":21: [function-change] the function Actor::Add [void (type-parameter-0-0 &&)]" + self.GONE,
                self.PATH + ":26: [function-change] the function Actor::Update [void (int)]" + self.GONE,
            ],
            self.lines(),
        )

    def test_same_function_under_another_spelling_is_not_a_change(self):
        self.edit("static Actor New(Count count, const Size& size);", "static Library::Actor New(const unsigned count, const Library::Size& value) noexcept;")
        self.edit("void SetSize(const Size& size);", "void SetSize(Size const& value);")
        self.edit("template<typename T> void Add(T&& item);", "template<typename Item> void Add(Item&& item);")
        self.edit("bool operator==(const Actor& lhs, const Actor& rhs);", "bool operator==(const Actor& first,\n                const Actor& second);")
        self.assertEqual([], self.lines())

    def test_alias_that_names_another_type_is_another_signature(self):
        self.edit("using Count = unsigned int;", "using Count = unsigned long;")
        self.assertEqual(
            [self.PATH + ":16: [function-change] the function Actor::New [Actor (unsigned int, const Size &)]" + self.GONE],
            self.lines(),
        )

    def test_function_moved_to_another_file_is_not_gone(self):
        self.edit("Actor Find(const char* name);\n", "")
        self.repository.header("module/public-api/find.h", '#include "example.h"\nnamespace Library\n{\nActor Find(const char* name);\n}\n')
        self.assertEqual([], self.lines())

    def test_new_function_is_not_reported(self):
        self.edit("  void Raise();\n", "  void Raise();\n  void RaiseToTop();\n")
        self.assertEqual([], self.lines())

    def test_deleted_and_hidden_functions(self):
        self.edit("Actor(const Actor& other);", "Actor(const Actor& other) = delete;")
        self.edit("  void Raise();", "  HIDDEN void Raise();")
        self.assertEqual(
            [
                self.PATH + ":13: [function-change] the function Actor::Actor [void (const Actor &)] of HEAD is gone: "
                "the function is '= delete' now",
                self.PATH + ":19: [function-change] the function Actor::Raise [void ()] of HEAD is gone: "
                "the library does not export it any more",
            ],
            self.lines(),
        )

    def test_function_that_became_defaulted_and_one_that_is_defaulted_no_more(self):
        self.edit("  Actor(const Actor& other);", "  Actor(const Actor& other) = default;")
        self.edit("  ~Actor() = default;", "  ~Actor();")
        self.assertEqual(
            [
                self.PATH + ":13: [function-change] the function Actor::Actor [void (const Actor &)] differs from HEAD: "
                "it is '= default' now, and the library may not export it any more",
                self.PATH + ":14: [function-change] the function Actor::~Actor [void ()] differs from HEAD: "
                "it is not '= default' any more",
            ],
            self.lines(),
        )

    def test_function_that_is_noexcept_no_more(self):
        expected = [
            self.PATH + ":38: [function-change] the function Flush [void ()] differs from HEAD: "
            "it is not 'noexcept' any more, and applications that are already built take it not to throw"
        ]
        self.edit("void Flush() noexcept;", "void Flush();")
        self.assertEqual(expected, self.lines())
        self.edit("void Flush();", "void Flush() noexcept(false);")
        self.assertEqual(expected, self.lines())

    def test_destructor_is_noexcept_without_the_word(self):
        self.edit("  ~Actor() = default;", "  ~Actor();")
        self.repository.commit("destructor that is declared")
        # Something that destroys an Actor makes clang work out what the destructor may throw.
        self.edit("Actor Find(const char* name);", "Actor Find(const char* name);\ninline void Drop(Actor* actor) { delete actor; }")
        self.assertEqual([], self.lines())
        self.edit("  ~Actor();", "  ~Actor() noexcept(false);")
        self.assertEqual(
            [
                self.PATH + ":14: [function-change] the function Actor::~Actor [void ()] differs from HEAD: "
                "it is not 'noexcept' any more, and applications that are already built take it not to throw"
            ],
            [re.sub(r"\[void \(\)( noexcept)?\]", "[void ()]", line) for line in self.lines()],
        )

    def test_function_that_became_noexcept_is_not_reported(self):
        self.edit("  void Raise();", "  void Raise() noexcept;")
        self.edit("Actor Find(const char* name);", "Actor Find(const char* name) noexcept(true);")
        self.assertEqual([], self.lines())

    def test_function_that_was_hidden_or_deleted_is_not_reported(self):
        self.edit("  HIDDEN explicit Actor(int* internal);\n", "")
        self.edit("  Actor& operator=(const Actor&) = delete;\n", "")
        self.assertEqual([], self.lines())

    def test_defaulted_function_that_is_gone(self):
        self.edit("  ~Actor() = default;\n", "")
        self.assertEqual([self.PATH + ":14: [function-change] the function Actor::~Actor [void ()]" + self.GONE], self.lines())

    def test_class_that_is_gone_is_reported_once(self):
        self.edit("class Layer\n{\npublic:\n  void Lower();\n  struct Options { void Reset(); };\n};\n", "")
        self.assertEqual(
            [self.PATH + ":28: [member-change] the definition of class Layer of HEAD is gone: removed or renamed"],
            self.lines(),
        )

    def test_body_that_is_new_in_the_header(self):
        self.edit("  void Raise();", "  void Raise() { OnRaise(); }")
        self.edit("  ~Actor() = default;", "  ~Actor() {}")
        self.edit("  int Inline() const { return 1; }", "  int Inline() const { return 1; }\n  int Added() const { return 2; }")
        self.assertEqual(
            [
                self.PATH + ":14: [inline-change] the inline definition of Actor::~Actor [void ()] is new: "
                "HEAD has the function as '= default'",
                self.PATH + ":19: [inline-change] the inline definition of Actor::Raise [void ()] is new: "
                "HEAD declares the function without a body, and the library may not export it any more",
            ],
            self.lines(),
        )

    def test_value_that_is_new_in_the_header(self):
        self.edit("struct Limits { static const int COUNT; };", "struct Limits { static constexpr int COUNT = 2; };")
        self.edit("extern const float TOLERANCE;", "constexpr float TOLERANCE = 0.01f;\nconstexpr float ADDED = 1.0f;")
        new = " is new: HEAD declares the variable without a value, and the library may not export it any more"
        self.assertEqual(
            [
                self.PATH + ":36: [inline-change] the value of Limits::COUNT" + new,
                self.PATH + ":37: [inline-change] the value of TOLERANCE" + new,
            ],
            self.lines(),
        )

    def test_function_with_a_body_in_the_header_is_an_inline_change(self):
        self.edit("  int Inline() const { return 1; }\n", "")
        self.assertEqual(
            [
                self.PATH + ":22: [inline-change] the inline definition of Actor::Inline [int () const] of HEAD is gone: "
                "removed, renamed or given another signature"
            ],
            self.lines(),
        )

    def test_only_the_selected_check_runs_and_fail_on_fails(self):
        self.edit("  void Raise();\n", "")
        self.assertEqual(1, len(self.lines("--check", "function-change")))
        self.assertEqual([], self.lines("--check", "inline-change", "--check", "default-arg-change"))
        status, output = self.run_comparison("--fail-on", "function-change", *self.COMPARISON)
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn(self.PATH + ":19: [function-change] the function Actor::Raise [void ()] of HEAD (", output)
        self.assertNotIn(": warning: ", output)
        self.assertIn(": 1 of them fails the check: --fail-on names function-change.\n", output)


class MovedDeclarationTest(unittest.TestCase):
    """How a declaration of the base is paired with one of the working tree that has another key."""

    @staticmethod
    def definitions(entries):
        result = {}
        for key, text in entries.items():
            result[key] = checker.Definition(1)
            result[key].texts.add(text)
        return result

    def test_same_text_is_paired_first_and_the_same_file_name_before_another(self):
        before = self.definitions(
            {
                ("member layout", "a/one.h", "Property", ""): ("int x",),
                ("member layout", "a/two.h", "Property", ""): ("int x",),
                ("member layout", "a/three.h", "Property", ""): ("int y",),
            }
        )
        after = self.definitions(
            {
                ("member layout", "b/two.h", "Property", ""): ("int x",),
                ("member layout", "b/one.h", "Property", ""): ("int x",),
                ("member layout", "b/three.h", "Property", ""): ("int y", "int z"),
            }
        )
        self.assertEqual(
            {
                ("member layout", "a/one.h", "Property", ""): ("member layout", "b/one.h", "Property", ""),
                ("member layout", "a/two.h", "Property", ""): ("member layout", "b/two.h", "Property", ""),
                ("member layout", "a/three.h", "Property", ""): ("member layout", "b/three.h", "Property", ""),
            },
            checker.moved_declarations(before, after),
        )

    def test_changed_declaration_is_paired_only_when_there_is_one_choice(self):
        before = self.definitions(
            {
                ("inline definition", "a/one.h", "Get", "int ()"): "1",
                ("inline definition", "a/two.h", "Get", "int ()"): "2",
                ("inline definition", "a/one.h", "Set", "void (int)"): "1",
                ("inline definition", "a/one.h", "Other", "void ()"): "1",
            }
        )
        after = self.definitions(
            {
                ("inline definition", "b/first.h", "Get", "int ()"): "3",
                ("inline definition", "b/second.h", "Get", "int ()"): "4",
                ("inline definition", "b/first.h", "Set", "void (int)"): "5",
                ("inline definition", "b/first.h", "Other", "void (int)"): "1",
            }
        )
        self.assertEqual(
            {("inline definition", "a/one.h", "Set", "void (int)"): ("inline definition", "b/first.h", "Set", "void (int)")},
            checker.moved_declarations(before, after),
        )

    def test_function_is_the_same_one_with_and_without_the_const_of_a_parameter(self):
        before = self.definitions({("inline definition", "a/one.h", "Get", "int (const int, const char *)"): "1"})
        after = self.definitions({("inline definition", "a/one.h", "Get", "int (int, const char *)"): "2"})
        self.assertEqual(
            {
                ("inline definition", "a/one.h", "Get", "int (const int, const char *)"): (
                    "inline definition",
                    "a/one.h",
                    "Get",
                    "int (int, const char *)",
                )
            },
            checker.moved_declarations(before, after),
        )

    def test_signature_without_noexcept_and_the_const_of_the_parameters(self):
        for signature, expected in (
            ("const float &(const uint32_t) const", "const float &(uint32_t) const"),
            ("const T (const float, const T &, const T &)", "const T (float, const T &, const T &)"),
            ("void (const char *, char *const, const Pair<const int *, int>)", "void (const char *, char *, Pair<const int *, int>)"),
            ("Holder<void (const int)> (const int) const", "Holder<void (const int)> (int) const"),
            ("void (const void (*)(const int), const int[3])", "void (const void (*)(const int), const int[3])"),
            ("void (*(const int))(const float)", "void (*(const int))(const float)"),
            ("void (T *, void (T::*)(P1))", "void (T *, void (T::*)(P1))"),
            ("void (Holder &&) noexcept", "void (Holder &&)"),
            ("T &(const T) const noexcept(noexcept(T()))", "T &(T) const"),
            ("void (void (*)() noexcept)", "void (void (*)() noexcept)"),
            ("void ()", "void ()"),
            ("int", "int"),
        ):
            self.assertEqual(expected, checker.plain_signature(signature), signature)

    def test_variable_is_the_same_one_when_its_type_changes(self):
        before = self.definitions({("value", "a/one.h", "LIMIT", "const int"): "const int LIMIT = 1"})
        after = self.definitions({("value", "a/one.h", "LIMIT", "const long"): "const long LIMIT = 1"})
        self.assertEqual(
            {("value", "a/one.h", "LIMIT", "const int"): ("value", "a/one.h", "LIMIT", "const long")},
            checker.moved_declarations(before, after),
        )


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class FailOnTest(ChangeTestCase):
    """--fail-on makes what a comparison check reports a finding that fails."""

    HEADER = PROPERTY_HEADER
    SOURCE = "module/internal/actor-impl.cpp"

    def prepare(self):
        self.repository.write(self.SOURCE, PROPERTY_SOURCE)

    def change_three_indices_and_one_registration(self):
        self.edit("      SIZE,\n", "      SIZE,\n      SCALE,\n")
        self.edit('DALI_PROPERTY("size", VECTOR3,', 'DALI_PROPERTY("size", VECTOR2,', self.SOURCE)

    def run_with_errors(self, *extra):
        errors = io.StringIO()
        with contextlib.redirect_stderr(errors):
            status, output = self.repository.run("--no-baseline", *extra)
        return status, output, errors.getvalue()

    def test_named_check_fails_and_the_others_still_warn(self):
        self.change_three_indices_and_one_registration()
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", "--fail-on", "property-reg-change")
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn(self.SOURCE + ':7: [property-reg-change] the registration of property "size" differs', output)
        self.assertNotIn("warning: [property-reg-change]", output)
        self.assertEqual(3, output.count(": warning: [property-index-change] "))
        self.assertIn("3 property index(es) and 1 property registration(s) differ from HEAD (", output)
        self.assertIn(": 1 of them fails the check: --fail-on names property-reg-change.\n", output)
        self.assertIn("A Registered Property Keeps Its Index, Type and Accepted Values", output)

    def test_check_that_is_not_named_still_warns(self):
        self.change_three_indices_and_one_registration()
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", "--fail-on", "member-change")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertEqual(4, output.count(": warning: ["))
        self.assertNotIn("fail", output)

    def test_all_names_every_comparison_check(self):
        self.change_three_indices_and_one_registration()
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", "--fail-on", "all")
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertNotIn("warning:", output)
        self.assertIn(
            "4 of them fail the check: --fail-on names property-index-change and property-reg-change.\n", output
        )

    def test_names_in_one_list_and_in_repeated_options(self):
        self.change_three_indices_and_one_registration()
        for arguments in (
            ("--fail-on", "member-change,property-index-change"),
            ("--fail-on", "member-change", "--fail-on", "property-index-change"),
        ):
            status, output = self.repository.run("--no-baseline", "--base", "HEAD", *arguments)
            self.assertEqual(checker.EXIT_FINDINGS, status)
            self.assertIn("3 of them fail the check: --fail-on names property-index-change.\n", output)
            self.assertEqual(1, output.count(": warning: [property-reg-change] "))

    def test_tree_without_a_change_passes(self):
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", "--fail-on", "all")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertEqual(1, len(output.splitlines()), output)

    def test_check_that_does_not_run_cannot_fail(self):
        self.change_three_indices_and_one_registration()
        status, output = self.repository.run(
            "--no-baseline", "--base", "HEAD", "--fail-on", "all", "--skip-check", "property-reg-change"
        )
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertNotIn("[property-reg-change]", output)
        self.assertIn("3 of them fail the check: --fail-on names property-index-change.\n", output)
        status, output = self.repository.run(
            "--no-baseline", "--base", "HEAD", "--fail-on", "property-reg-change", "--skip-check", "property-reg-change"
        )
        self.assertEqual(checker.EXIT_OK, status)

    def test_comparison_of_the_source_files_alone_fails(self):
        self.change_three_indices_and_one_registration()
        status, output = self.repository.run("--base", "HEAD", "--check", "property-reg-change", "--fail-on", "all")
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertNotIn("header(s) checked", output)
        self.assertIn("1 of them fails the check: --fail-on names property-reg-change.\n", output)

    def test_failing_change_and_finding_of_another_check_are_both_reported(self):
        self.change_three_indices_and_one_registration()
        self.edit("  enum Mode { FIRST, SECOND };", "  enum Mode { FIRST, SECOND, MODE_COUNT };")
        status, output = self.repository.run("--no-baseline", "--base", "HEAD", "--fail-on", "property-reg-change")
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn("[enum-sentinel]", output)
        self.assertIn("1 finding(s)", output)
        self.assertIn("1 of them fails the check", output)

    def test_base_that_cannot_be_read_is_an_error_and_not_a_pass(self):
        self.change_three_indices_and_one_registration()
        status, output, errors = self.run_with_errors("--base", "no-such-commit", "--fail-on", "property-reg-change")
        self.assertEqual(checker.EXIT_ERROR, status)
        self.assertIn(
            "--fail-on property-reg-change needs the comparison with another commit, which could not be made: "
            "the commit no-such-commit cannot be read",
            errors,
        )
        # What the other checks found is still printed.
        self.assertIn("0 finding(s)", output)
        self.assertNotIn("was not compared", output)

    def test_base_that_does_not_compile_is_compared_and_is_an_error_for_a_named_check(self):
        self.edit("enum Mode { FIRST, SECOND };", "enum Mode { FIRST = no_such_name, SECOND };")
        self.repository.commit("broken")
        self.edit("enum Mode { FIRST = no_such_name, SECOND };", "enum Mode { FIRST, SECOND };")
        self.edit("      SIZE,\n", "      SIZE,\n      SCALE,\n")
        said = "do not compile with the packages that are installed now: module/public-api/example.h:19:"
        # Without the option the headers are compared as far as they are read, and the run says so.
        status, output = self.repository.run("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(said, output)
        self.assertEqual(3, output.count(": warning: [property-index-change] "))
        status, output = self.repository.run_as_built("--no-baseline", "--base", "HEAD")
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn(said, output)
        self.assertIn(": 3 of them fail the check.\n", output)
        # A check that the option names is to have looked at everything.
        status, output, errors = self.run_with_errors("--base", "HEAD", "--fail-on", "property-index-change")
        self.assertEqual(checker.EXIT_ERROR, status)
        self.assertIn(
            "--fail-on property-index-change needs the comparison with another commit, which is incomplete: "
            "the headers of HEAD (",
            errors,
        )
        self.assertIn("error: use of undeclared identifier 'no_such_name'", errors)
        self.assertEqual(3, output.count("[property-index-change] "))

    def test_directory_without_git_is_an_error_and_not_a_pass(self):
        self.change_three_indices_and_one_registration()
        shutil.rmtree(self.repository.root / ".git")
        for run in (self.repository.run, self.repository.run_as_built):
            # A package build has no git checkout: nothing is compared, and that is not an error.
            status, output = run("--no-baseline")
            self.assertEqual(checker.EXIT_OK, status)
            self.assertEqual(1, len(output.splitlines()), output)
        status, output, errors = self.run_with_errors("--fail-on", "all")
        self.assertEqual(checker.EXIT_ERROR, status)
        self.assertIn("is not the root of a git checkout", errors)

    def test_check_that_fails_but_does_not_run_needs_no_comparison(self):
        shutil.rmtree(self.repository.root / ".git")
        status, output, errors = self.run_with_errors("--fail-on", "all", "--check", "enum-sentinel")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertEqual("", errors)


ACCEPTED_SOURCE = "module/internal/actor-impl.cpp"
ACCEPTED_HEADER = (
    PROPERTY_HEADER
    + """
#define LIMIT 4
struct Options
{
  int mFlags;
};
class Layer
{
public:
  void Raise();
  void Lower(int steps = 1);
  int Depth() const { return 0; }
};
"""
)


@unittest.skipIf(CLANG_QUERY is None, "clang-query is not installed")
@unittest.skipUnless(shutil.which("git"), "git is not installed")
class AcceptedChangeTest(ChangeTestCase):
    """What a comparison check reports fails, until a line of the baseline that comes with the change accepts it."""

    HEADER = ACCEPTED_HEADER
    BASELINE = "scripts/abi-safe-type-design-baseline.txt"
    MEMBER = "member-change module/public-api/example.h Options"
    COMPARISON = [argument for check in sorted(checker.COMPARISON_CHECKS) for argument in ("--check", check)]
    STALE = "stale baseline entry, remove it"

    def prepare(self):
        self.repository.write(ACCEPTED_SOURCE, PROPERTY_SOURCE)

    def add_member(self, name="mExtra"):
        self.edit("  int mFlags;\n", "  int mFlags;\n  int %s;\n" % name)

    def accept(self, *lines):
        self.repository.write(self.BASELINE, "".join(line + "\n" for line in lines))

    def build(self, *extra):
        return self.repository.run_as_built("--base", "HEAD", *(self.COMPARISON + list(extra)))

    def test_change_fails_without_an_option(self):
        self.add_member()
        status, output = self.build()
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn(":27: [member-change] the member layout of Options differs from HEAD (", output)
        self.assertNotIn("warning:", output)
        self.assertIn(": 1 of them fails the check.\n", output)
        self.assertNotIn("--fail-on", output)

    def test_line_that_comes_with_the_change_accepts_it(self):
        self.add_member()
        self.accept(self.MEMBER + "  # 3.0.6: decided with the owner")
        status, output = self.build()
        self.assertEqual(checker.EXIT_OK, status)
        self.assertNotIn("[member-change]", output)
        self.assertNotIn(self.STALE, output)
        self.assertRegex(output, r": 1 difference\(s\) from HEAD \([0-9a-f]+\) accepted by the baseline\.\n")

    def test_line_accepts_the_changes_of_its_declaration_only(self):
        self.add_member()
        self.edit("  void Raise();\n", "")
        self.accept(self.MEMBER + "  # decided")
        status, output = self.build()
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertNotIn("[member-change]", output)
        self.assertIn("[function-change] the function Layer::Raise [void ()] of HEAD (", output)
        self.assertIn(": 1 of them fails the check.\n", output)
        self.assertIn(": 1 difference(s) from HEAD (", output)

    def test_line_that_the_base_has_accepts_nothing_and_is_left_alone(self):
        self.add_member()
        self.accept(self.MEMBER + "  # decided")
        self.repository.commit("accepted change")
        status, output = self.build()
        self.assertEqual(checker.EXIT_OK, status)
        self.assertNotIn(self.STALE, output)
        self.assertNotIn("difference(s) from", output)
        # The next change to the same class is seen again.
        self.add_member("mMore")
        status, output = self.build()
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn("[member-change] the member layout of Options differs from HEAD (", output)
        self.assertNotIn(self.STALE, output)

    def test_line_with_another_reason_than_the_one_of_the_base_counts_again(self):
        self.add_member()
        self.accept(self.MEMBER + "  # decided")
        self.repository.commit("accepted change")
        self.add_member("mMore")
        self.accept(self.MEMBER + "  # decided", self.MEMBER + "  # decided again, for mMore")
        status, output = self.build()
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(": 1 difference(s) from HEAD (", output)

    def test_line_is_compared_with_the_base_that_is_named(self):
        self.add_member()
        self.accept(self.MEMBER + "  # decided")
        self.repository.commit("accepted change")
        status, output = self.repository.run_as_built("--base", "HEAD^", *self.COMPARISON)
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(": 1 difference(s) from HEAD^ (", output)

    def test_line_that_accepts_nothing_is_stale(self):
        self.accept(self.MEMBER + "  # decided")
        status, output = self.build()
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn("abi-safe-type-design-baseline.txt: %s: %s\n" % (self.STALE, self.MEMBER), output)
        self.assertIn("1 stale baseline entry.", output)

    def test_line_of_a_check_that_does_not_run_is_not_stale(self):
        self.accept(self.MEMBER + "  # decided")
        status, output = self.repository.run_as_built("--base", "HEAD", "--check", "inline-change")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertNotIn(self.STALE, output)

    def test_line_is_not_read_without_the_baseline(self):
        self.add_member()
        self.accept(self.MEMBER + "  # decided")
        status, output = self.build("--no-baseline")
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn("[member-change]", output)

    def test_line_counts_for_nothing_where_nothing_is_compared(self):
        self.add_member()
        self.accept(self.MEMBER + "  # decided")
        shutil.rmtree(self.repository.root / ".git")
        status, output = self.repository.run_as_built(*self.COMPARISON)
        self.assertEqual(checker.EXIT_OK, status)
        self.assertEqual(1, len(output.splitlines()), output)
        self.assertIn("0 finding(s), 0 accepted by the baseline, 0 stale baseline entries.", output)

    def test_line_accepts_a_warning_too(self):
        self.add_member()
        status, output = self.build("--fail-on", "none")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(": warning: [member-change] ", output)
        self.accept(self.MEMBER + "  # decided")
        status, output = self.build("--fail-on", "none")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertNotIn("[member-change]", output)

    def change_one_of_each_kind(self):
        self.add_member()
        self.edit("  void Raise();\n", "")
        self.edit("int steps = 1", "int steps = 2")
        self.edit("return 0; }", "return 1; }")
        self.edit("#define LIMIT 4", "#define LIMIT 8")
        self.edit("      VISIBLE,\n", "      OPACITY,\n      VISIBLE,\n")
        self.edit('DALI_PROPERTY("size", VECTOR3,', 'DALI_PROPERTY("size", VECTOR2,', ACCEPTED_SOURCE)

    def lines_of_the_baseline(self):
        text = (self.repository.root / self.BASELINE).read_text()
        return [line for line in text.splitlines() if line and not line.startswith("#")]

    def test_update_writes_a_line_for_each_declaration_that_fails(self):
        self.change_one_of_each_kind()
        self.assertEqual(checker.EXIT_FINDINGS, self.build()[0])
        status, output = self.build("--update-baseline")
        self.assertEqual(checker.EXIT_OK, status)
        path = "module/public-api/example.h"
        self.assertEqual(
            [
                "default-arg-change %s Layer::Lower_[void_(int)]  # TODO: give the reason" % path,
                "function-change %s Layer::Raise_[void_()]  # TODO: give the reason" % path,
                "inline-change %s LIMIT  # TODO: give the reason" % path,
                "inline-change %s Layer::Depth_[int_()_const]  # TODO: give the reason" % path,
                "member-change %s Options  # TODO: give the reason" % path,
                "property-index-change %s Actor::Property::VISIBLE  # TODO: give the reason" % path,
                "property-reg-change %s size  # TODO: give the reason" % ACCEPTED_SOURCE,
            ],
            self.lines_of_the_baseline(),
        )
        self.assertIn("Wrote 7 entries to ", output)
        self.assertIn("7 of them give no reason yet and accept nothing: replace each TODO by the reason.\n", output)
        # The command does not accept what it lists: a person gives each reason.
        status, output = self.build()
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertEqual(7, output.count(": baseline entry without a reason accepts nothing, give the reason: "))
        self.assertIn(": 7 of them fail the check.\n", output)
        self.assertNotIn("difference(s) from", output)
        self.assertNotIn(self.STALE, output)
        # Writing the baseline again keeps the lines as they are.
        self.assertEqual(checker.EXIT_OK, self.build("--update-baseline")[0])
        self.assertEqual(7, len(self.lines_of_the_baseline()))
        baseline = self.repository.root / self.BASELINE
        baseline.write_text(baseline.read_text().replace("TODO: give the reason", "3.0.6: decided with the owner"))
        status, output = self.build()
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(": 7 difference(s) from HEAD (", output)
        self.assertNotIn("without a reason", output)

    def test_line_without_a_reason_accepts_nothing(self):
        self.add_member()
        for line in (self.MEMBER, self.MEMBER + "  #", self.MEMBER + "  # TODO: give the reason", self.MEMBER + " # todo later"):
            self.accept(line)
            status, output = self.build()
            self.assertEqual(checker.EXIT_FINDINGS, status, line)
            self.assertIn("[member-change] the member layout of Options differs from HEAD (", output)
            self.assertIn(
                "abi-safe-type-design-baseline.txt: baseline entry without a reason accepts nothing, "
                "give the reason: %s\n" % self.MEMBER,
                output,
            )
            self.assertNotIn(self.STALE, output)
        # A warning stays a warning, and the line still does not hide it.
        status, output = self.build("--fail-on", "none")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(": warning: [member-change] ", output)
        self.assertIn("without a reason", output)

    def test_line_without_a_reason_that_accepts_nothing_is_stale(self):
        self.accept(self.MEMBER + "  # TODO: give the reason")
        status, output = self.build()
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn("abi-safe-type-design-baseline.txt: %s: %s\n" % (self.STALE, self.MEMBER), output)
        self.assertNotIn("without a reason", output)

    def test_line_accepts_one_function_of_its_name(self):
        overloads = "  void Raise();\n  void Raise(int steps);\n  template<typename T> void Raise(T&& from);\n"
        self.edit("  void Raise();\n", overloads)
        self.repository.commit("overloads")
        self.edit(overloads, "")
        line = "function-change module/public-api/example.h Layer::Raise_[%s]  # 3.0.6: nobody calls it"
        self.accept(line % "void_()")
        status, output = self.build()
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertNotIn("the function Layer::Raise [void ()] of HEAD (", output)
        self.assertIn("[function-change] the function Layer::Raise [void (int)] of HEAD (", output)
        self.assertIn("[function-change] the function Layer::Raise [void (type-parameter-0-0 &&)] of HEAD (", output)
        self.assertIn(": 2 of them fail the check.\n", output)
        self.assertIn(": 1 difference(s) from HEAD (", output)
        self.assertNotIn(self.STALE, output)
        self.accept(line % "void_()", line % "void_(int)", line % "void_(type-parameter-0-0_&&)")
        status, output = self.build()
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(": 3 difference(s) from HEAD (", output)

    def test_line_with_the_name_of_a_function_alone_accepts_nothing(self):
        self.edit("  void Raise();\n", "  void Raise();\n  void Raise(int steps);\n")
        self.repository.commit("overloads")
        self.edit("  void Raise();\n  void Raise(int steps);\n", "")
        bare = "function-change module/public-api/example.h Layer::Raise"
        self.accept(bare + "  # 3.0.6: nobody calls it")
        status, output = self.build()
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertIn("[function-change] the function Layer::Raise [void ()] of HEAD (", output)
        self.assertIn("[function-change] the function Layer::Raise [void (int)] of HEAD (", output)
        self.assertIn(
            "abi-safe-type-design-baseline.txt: baseline entry that names a function without its signature accepts "
            "nothing: %s: write Layer::Raise_[void_()] or Layer::Raise_[void_(int)]\n" % bare,
            output,
        )
        self.assertNotIn(self.STALE, output)
        self.assertNotIn("difference(s) from", output)
        # A warning stays a warning, and the line still does not hide it.
        status, output = self.build("--fail-on", "none")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertEqual(2, output.count(": warning: [function-change] "))
        self.assertIn("without its signature", output)

    def test_line_of_an_inline_definition_and_of_a_default_argument_has_the_signature_too(self):
        self.edit("int steps = 1", "int steps = 2")
        self.edit("return 0; }", "return 1; }")
        path = "module/public-api/example.h"
        self.accept(
            "default-arg-change %s Layer::Lower  # decided" % path,
            "inline-change %s Layer::Depth  # decided" % path,
        )
        status, output = self.build()
        self.assertEqual(checker.EXIT_FINDINGS, status)
        self.assertEqual(2, output.count("without its signature accepts nothing: "))
        self.accept(
            "default-arg-change %s Layer::Lower_[void_(int)]  # decided" % path,
            "inline-change %s Layer::Depth_[int_()_const]  # decided" % path,
        )
        status, output = self.build()
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(": 2 difference(s) from HEAD (", output)

    def test_line_of_a_function_accepts_each_of_its_default_arguments(self):
        self.edit("void Lower(int steps = 1);", "void Lower(int steps = 1, bool animated = false);")
        self.repository.commit("two default arguments")
        self.edit("void Lower(int steps = 1, bool animated = false);", "void Lower(int steps = 2, bool animated = true);")
        self.assertEqual(2, self.build()[1].count("[default-arg-change] the default argument of Layer::Lower [void (int, bool)] for "))
        self.accept("default-arg-change module/public-api/example.h Layer::Lower_[void_(int,_bool)]  # decided")
        status, output = self.build()
        self.assertEqual(checker.EXIT_OK, status)
        self.assertIn(": 2 difference(s) from HEAD (", output)

    def test_update_keeps_the_reason_and_drops_what_accepts_nothing(self):
        self.add_member()
        self.accept(self.MEMBER + "  # decided")
        self.repository.commit("accepted change")
        self.edit("  void Raise();\n", "")
        raised = "function-change module/public-api/example.h Layer::Raise_[void_()]  # 3.0.6: nobody calls it"
        lowered = "function-change module/public-api/example.h Layer::Lower_[void_(int)]  # not changed after all"
        self.accept(self.MEMBER + "  # decided", raised, lowered)
        self.assertEqual(checker.EXIT_OK, self.build("--update-baseline")[0])
        self.assertEqual([raised], self.lines_of_the_baseline())

    def test_update_writes_no_line_for_a_warning(self):
        self.add_member()
        self.assertEqual(checker.EXIT_OK, self.build("--fail-on", "none", "--update-baseline")[0])
        self.assertEqual([], self.lines_of_the_baseline())

    def test_update_of_other_checks_keeps_the_lines_as_they_are(self):
        self.add_member()
        self.accept(self.MEMBER + "  # decided")
        self.repository.commit("accepted change")
        fresh = "function-change module/public-api/example.h Layer::Raise_[void_()]  # not made yet"
        self.accept(self.MEMBER + "  # decided", fresh)
        status, output = self.repository.run_as_built("--check", "enum-sentinel", "--update-baseline")
        self.assertEqual(checker.EXIT_OK, status)
        self.assertEqual([fresh, self.MEMBER + "  # decided"], self.lines_of_the_baseline())

    def test_update_keeps_the_lines_where_nothing_is_compared(self):
        self.accept(self.MEMBER + "  # decided")
        shutil.rmtree(self.repository.root / ".git")
        self.assertEqual(checker.EXIT_OK, self.repository.run_as_built(*self.COMPARISON, "--update-baseline")[0])
        self.assertEqual([self.MEMBER + "  # decided"], self.lines_of_the_baseline())


class CommandLineTest(unittest.TestCase):
    def test_list_of_checks_names_the_comparison_checks_and_their_option(self):
        output = io.StringIO()
        self.assertEqual(checker.EXIT_OK, checker.main(["--list-checks"], output))
        lines = output.getvalue().splitlines()
        self.assertEqual(len(checker.CHECKS) + len(checker.COMPARISON_CHECKS), len(lines))
        for check in checker.COMPARISON_CHECKS:
            # The build looks for both in this output, to know what the script can do.
            self.assertEqual(1, sum(line.startswith(check + " ") and "--fail-on" in line for line in lines))

    def test_fail_on_takes_comparison_checks_only(self):
        errors = io.StringIO()
        with self.assertRaises(SystemExit) as raised, contextlib.redirect_stderr(errors):
            checker.parse_arguments(["--fail-on", "member-change,owner-copy"])
        self.assertEqual(checker.EXIT_ERROR, raised.exception.code)
        self.assertIn("argument --fail-on: not a comparison check: owner-copy", errors.getvalue())
        self.assertEqual({"member-change"}, checker.parse_arguments(["--fail-on", " member-change, "]).fail_on)
        self.assertEqual(set(checker.COMPARISON_CHECKS), checker.parse_arguments(["--fail-on", "all"]).fail_on)

    def test_every_comparison_check_fails_without_the_option(self):
        options = checker.parse_arguments([])
        self.assertEqual(set(checker.COMPARISON_CHECKS), options.fail_on)
        # Only a check that the option names needs the comparison to be made.
        self.assertFalse(options.fail_on_named)
        self.assertTrue(checker.parse_arguments(["--fail-on", "all"]).fail_on_named)
        self.assertTrue(checker.parse_arguments(["--fail-on", "member-change"]).fail_on_named)

    def test_none_makes_every_comparison_check_a_warning(self):
        options = checker.parse_arguments(["--fail-on", "none"])
        self.assertEqual(set(), options.fail_on)
        self.assertFalse(options.fail_on_named)
        errors = io.StringIO()
        with self.assertRaises(SystemExit) as raised, contextlib.redirect_stderr(errors):
            checker.parse_arguments(["--fail-on", "none,member-change"])
        self.assertEqual(checker.EXIT_ERROR, raised.exception.code)
        self.assertIn("argument --fail-on: none cannot be given with another name", errors.getvalue())


class PropertyRegistrationTextTest(unittest.TestCase):
    def test_calls_are_read_with_their_arguments(self):
        text = (
            '#define WRAP(name) DALI_PROPERTY(name, FLOAT, true, false, false, 0)\n'
            'DALI_PROPERTY("a,b", Pair(1, 2), true,\n'
            '              Class::Property::A) // "trailing"\n'
            "PropertyRegistration::PropertyRegistration(TypeRegistration& registered, String name)\n"
            'AnimatablePropertyRegistration second(registered, "second", Index::SECOND, Property::FLOAT);\n'
            "DALI_PROPERTY_TABLE_END(0, Table)\n"
        )
        found = checker.property_registrations("a.cpp", text)
        self.assertEqual(
            [
                ("a.cpp", 2, "DALI_PROPERTY", "a,b", ('"a,b"', "Pair(1, 2)", "true", "Class::Property::A")),
                ("a.cpp", 5, "AnimatablePropertyRegistration", "second", ("registered", '"second"', "Index::SECOND", "Property::FLOAT")),
            ],
            [tuple(entry) for entry in found],
        )

    def test_enum_strings_are_read_with_their_table_and_value(self):
        text = (
            "#define DALI_ENUM_TO_STRING(s) {#s, s},\n"
            "// DALI_ENUM_TO_STRING_TABLE_BEGIN(COMMENT)\n"
            "DALI_ENUM_TO_STRING_TABLE_BEGIN_WITH_TYPE(Dali::Scripting::StringEnum, FIT)\n"
            "  DALI_ENUM_TO_STRING(Fit::  COVER)\n"
            "  DALI_ENUM_TO_STRING_WITH_SCOPE(Dali::Fit, CONTAIN)\n"
            "DALI_ENUM_TO_STRING_TABLE_END(FIT)\n"
            "DALI_ENUM_TO_STRING_WITH_SCOPE(Fit, OUTSIDE)\n"
            'static const StringEnum NAMES[2] {{"first", 1}, {"se\\"cond", Make(2, 3)}};\n'
            "DALI_ENUM_TO_STRING_TABLE_BEGIN(POLICY)\n"
            "  DALI_ENUM_CLASS_TO_STRING_WITH_SCOPE(Dali::Policy, IMMEDIATE)\n"
            "DALI_ENUM_TO_STRING_TABLE_END(POLICY)\n"
        )
        self.assertEqual(
            [
                ("a.cpp", 4, "FIT", "Fit:: COVER", "Fit:: COVER", None),
                ("a.cpp", 5, "FIT", "CONTAIN", "Dali::Fit::CONTAIN", None),
                ("a.cpp", 8, "NAMES", "first", "1", None),
                ("a.cpp", 8, "NAMES", 'se\\"cond', "Make(2, 3)", None),
                ("a.cpp", 10, "POLICY", "IMMEDIATE", "Dali::Policy::IMMEDIATE", None),
            ],
            [tuple(entry) for entry in checker.enum_strings("a.cpp", text)],
        )

    def test_every_macro_of_the_enum_helper_is_read(self):
        # The macros that write a table of enum strings are those of this header: one that is added to it is read too.
        header = SCRIPT.parent.parent / "dali" / "devel-api" / "scripting" / "enum-helper.h"
        macros = re.findall(r"^#define (DALI_ENUM\w*)\(([^)]*)\)", header.read_text(), re.M)
        self.assertIn("DALI_ENUM_CLASS_TO_STRING_WITH_SCOPE", [name for name, _ in macros])
        for name, parameters in macros:
            count = len(parameters.split(","))
            call = "%s(%s)" % (name, ", ".join(["Scope", "NAME"][-count:]))
            if "_TABLE_END" in name:
                self.assertTrue(checker.ENUM_TABLE_END.match(name), name)
                continue
            if "_TABLE_BEGIN" in name:
                text = call + "\n  DALI_ENUM_TO_STRING(FIRST)\nDALI_ENUM_TO_STRING_TABLE_END(NAME)\n"
                expected = ("a.cpp", 2, "NAME", "FIRST", "FIRST", None)
            else:
                text = "DALI_ENUM_TO_STRING_TABLE_BEGIN(TABLE)\n  " + call + "\nDALI_ENUM_TO_STRING_TABLE_END(TABLE)\n"
                expected = ("a.cpp", 2, "TABLE", "NAME", "Scope::NAME" if count > 1 else "NAME", None)
            self.assertEqual([expected], [tuple(entry) for entry in checker.enum_strings("a.cpp", text)], name)

    def test_enum_string_of_a_pair_is_read_through_a_constant(self):
        text = (
            'const char* TOKEN_IMAGE("image");\n'
            'const std::string_view TOKEN_TEXT = "text";\n'
            "DALI_ENUM_TO_STRING_TABLE_BEGIN(SHADER_TYPE)\n"
            "  {TOKEN_IMAGE,    static_cast<int32_t>(ShaderType::IMAGE)},\n"
            "  {Names::TOKEN_TEXT.data(), static_cast<int32_t>(ShaderType::TEXT)},\n"
            "  {TOKEN_OF_A_HEADER, static_cast<int32_t>(ShaderType::COLOR)},\n"
            '  {"custom", static_cast<int32_t>(ShaderType::CUSTOM)},\n'
            "DALI_ENUM_TO_STRING_TABLE_END(SHADER_TYPE)\n"
        )
        self.assertEqual(
            [
                ("a.cpp", 4, "SHADER_TYPE", "image", "static_cast<int32_t>(ShaderType::IMAGE)", "TOKEN_IMAGE"),
                ("a.cpp", 5, "SHADER_TYPE", "text", "static_cast<int32_t>(ShaderType::TEXT)", "TOKEN_TEXT"),
                # One whose constant is of another file has no string, and says which constant it is.
                ("a.cpp", 6, "SHADER_TYPE", None, "static_cast<int32_t>(ShaderType::COLOR)", "TOKEN_OF_A_HEADER"),
                ("a.cpp", 7, "SHADER_TYPE", "custom", "static_cast<int32_t>(ShaderType::CUSTOM)", None),
            ],
            [tuple(entry) for entry in checker.enum_strings("a.cpp", text)],
        )

    def test_tables_of_one_name_are_read_apart(self):
        text = (
            "namespace First {\n"
            'const StringEnum MODE_TABLE[] = {{"ON", 1}, {"OFF", 0}};\n'
            "}\n"
            "namespace Second {\n"
            'const StringEnum MODE_TABLE[] = {{"ON", 1}};\n'
            "}\n"
        )
        self.assertEqual(
            [["ON", "OFF"], ["ON"]],
            [[entry.name for entry in table] for table in checker.enum_tables("a.cpp", text)],
        )

    def test_signals_and_actions_are_read_with_the_string_of_their_name(self):
        text = (
            "#define DALI_SIGNAL_REGISTRATION(space, type, text, variable) Dali::SignalConnectorType variable(text);\n"
            'const char* SIGNAL_TILTED = "tilted";\n'
            'Dali::String SIGNAL_FINISHED("finished");\n'
            "SignalConnectorType::SignalConnectorType(TypeRegistration& typeRegistration, std::string name, Function function)\n"
            "Dali::SignalConnectorType connector1(typeRegistration, Dali::String(SIGNAL_TILTED), DoConnectSignal);\n"
            "SignalConnectorType connector2(typeRegistration,\n"
            "                              SIGNAL_FINISHED.c_str(), &DoConnectSignal); // \"comment\"\n"
            "SignalConnectorType connector3(typeRegistration, SIGNAL_OF_A_HEADER, &DoConnectSignal);\n"
            'TypeAction action1(typeRegistration, "show", &DoAction);\n'
            'DALI_ACTION_REGISTRATION_FULL(Dali::Ui, View, Dali::Ui::Internal, ViewImpl, "activate", ACTION_ACTIVATE)\n'
            'DALI_SIGNAL_REGISTRATION(Ui, View, "focused", SIGNAL_FOCUSED)\n'
            'DALI_LOG_INFO("TypeAction received: %s", name);\n'
        )
        found = checker.name_registrations("a.cpp", text)
        self.assertEqual(
            [
                ("a.cpp", 5, "signal", "tilted"),
                ("a.cpp", 6, "signal", "finished"),
                ("a.cpp", 9, "action", "show"),
                ("a.cpp", 10, "action", "activate"),
                ("a.cpp", 11, "signal", "focused"),
            ],
            [tuple(entry)[:4] for entry in found if entry.name is not None],
        )
        # One that names a constant of another file has no name, and says which constant it is.
        self.assertIn(("a.cpp", 8, "signal", None, ("SIGNAL_OF_A_HEADER",)), [tuple(entry) for entry in found])
        self.assertEqual(("SIGNAL_TILTED",), found[1].constants)

    def test_type_that_a_constant_is_given_to_is_not_read_as_the_constant(self):
        text = (
            'const char* const SIGNAL_TAPPED = "tapped";\n'
            'const Dali::String GREETING = prefix + Dali::String("hello");\n'
            'std::string Other() { return string{"other"}; }\n'
            "SignalConnectorType connector1(typeRegistration, Dali::String(SIGNAL_TAPPED), &DoConnectSignal);\n"
            "TypeAction action1{typeRegistration, std::string{SIGNAL_TAPPED}, &DoAction};\n"
            "SignalConnectorType connector2(typeRegistration, Names::SIGNAL_TAPPED.data(), &DoConnectSignal);\n"
        )
        self.assertEqual(
            [("a.cpp", 4, "signal", "tapped"), ("a.cpp", 5, "action", "tapped"), ("a.cpp", 6, "signal", "tapped")],
            [tuple(entry)[:4] for entry in checker.name_registrations("a.cpp", text)],
        )

    def test_constant_that_gets_its_string_through_a_type_is_read(self):
        text = (
            'const Dali::String SIGNAL_FIRST = Dali::String("first");\n'
            'static const std::string SIGNAL_SECOND = std::string{"second"};\n'
            'const Dali::String ACTION_THIRD(Dali::String("third"));\n'
            'constexpr Dali::StringView ACTION_FOURTH{::Dali::StringView{"fourth"}};\n'
            "SignalConnectorType connector1(typeRegistration, SIGNAL_FIRST, &DoConnectSignal);\n"
            "SignalConnectorType connector2(typeRegistration, SIGNAL_SECOND.c_str(), &DoConnectSignal);\n"
            "TypeAction action1(typeRegistration, ACTION_THIRD, &DoAction);\n"
            "TypeAction action2(typeRegistration, Dali::String(ACTION_FOURTH), &DoAction);\n"
        )
        self.assertEqual(
            [
                ("a.cpp", 5, "signal", "first"),
                ("a.cpp", 6, "signal", "second"),
                ("a.cpp", 7, "action", "third"),
                ("a.cpp", 8, "action", "fourth"),
            ],
            [tuple(entry)[:4] for entry in checker.name_registrations("a.cpp", text)],
        )

    def test_constant_of_one_name_in_two_namespaces_is_read_by_its_scope(self):
        text = (
            'const char* const NAME = "global";\n'
            "namespace A\n{\n"
            'const char* const NAME = "first";\n'
            "TypeAction action1(typeRegistration, NAME, &DoAction);\n"
            "} // namespace A\n"
            "namespace B\n{\n"
            "namespace\n{\n"
            'const char* const NAME = "second";\n'
            'const char* const BRACKET = "{";\n'
            "} // namespace\n"
            "TypeAction action2(typeRegistration, NAME, &DoAction);\n"
            "TypeAction action3(typeRegistration, A::NAME, &DoAction);\n"
            "TypeAction action4(typeRegistration, ::NAME, &DoAction);\n"
            "void Function() { if(BRACKET[0] == '{') { TypeAction action5(typeRegistration, NAME, &DoAction); } }\n"
            "} // namespace B\n"
            "namespace A\n{\n"
            "namespace Inner\n{\n"
            "TypeAction action6(typeRegistration, NAME, &DoAction);\n"
            "} // namespace Inner\n"
            "} // namespace A\n"
            "TypeAction action7(typeRegistration, NAME, &DoAction);\n"
        )
        self.assertEqual(
            [
                ("a.cpp", 5, "action", "first"),
                ("a.cpp", 14, "action", "second"),
                ("a.cpp", 15, "action", "first"),
                ("a.cpp", 16, "action", "global"),
                ("a.cpp", 17, "action", "second"),
                ("a.cpp", 23, "action", "first"),
                ("a.cpp", 26, "action", "global"),
            ],
            [tuple(entry)[:4] for entry in checker.name_registrations("a.cpp", text)],
        )

    def test_constant_whose_scope_does_not_tell_its_string_is_not_read(self):
        text = (
            "struct First { static constexpr const char* NAME = \"first\"; };\n"
            "struct Second { static constexpr const char* NAME = \"second\"; };\n"
            "TypeAction action1(typeRegistration, First::NAME, &DoAction);\n"
            'const char* const SIGNAL_ONE = "one";\n'
            'const char* const SIGNAL_ONE = "other";\n'
            "SignalConnectorType connector1(typeRegistration, SIGNAL_ONE, &DoConnectSignal);\n"
            'const char* const SAME = "same";\n'
            'namespace Other { const char* const SAME = "same"; }\n'
            "SignalConnectorType connector2(typeRegistration, Third::SAME, &DoConnectSignal);\n"
        )
        self.assertEqual(
            [
                ("a.cpp", 3, "action", None, ("NAME",)),
                ("a.cpp", 6, "signal", None, ("SIGNAL_ONE",)),
                # Every constant of the name has the same string: it is the string whichever one is meant.
                ("a.cpp", 9, "signal", "same", ("SAME",)),
            ],
            [tuple(entry) for entry in checker.name_registrations("a.cpp", text)],
        )

    def test_value_and_member_type_are_read_from_the_dump(self):
        self.assertEqual(5, checker.constant_value(["FieldDecl 0x1 <a.h:1:1> col:3 a 'unsigned int'", "`-ConstantExpr 0x2 <col:9> 'int'", "  |-value: Int 5"]))
        self.assertIsNone(checker.constant_value(["EnumConstantDecl 0x1 <a.h:1:1> col:3 A 'E'"]))
        self.assertEqual("int", checker.member_type("FieldDecl 0x1 <a.h:1:1> col:3 mIndex 'Index':'int'"))
        self.assertEqual(
            "Vector::(anonymous union)",
            checker.member_type("FieldDecl 0x1 <a.h:4:3> col:3 implicit 'Vector::(anonymous union at /r/a.h:4:3)'"),
        )


class InlineChangeTextTest(unittest.TestCase):
    def test_name_with_spaces_is_read_whole(self):
        for line, name in (
            ("CXXConversionDecl 0x55 </r/a.h:9:3, col:60> col:12 operator bool 'bool () const' implicit-inline", "operator bool"),
            ("CXXConstructorDecl 0x55 </r/a.h:9:3, col:60> col:3 Pair<T, U> 'void (const T &)' implicit-inline", "Pair<T, U>"),
            ("CXXMethodDecl 0x55 </r/a.h:9:3, col:60> col:8 operator< 'bool (const A &) const' implicit-inline", "operator<"),
            ("CXXMethodDecl 0x55 </r/a.h:9:3, col:60> col:8 operator() 'void ()' implicit-inline", "operator()"),
            ("CXXRecordDecl 0x55 </r/a.h:9:1, line:12:1> line:9:8 struct Example definition", "Example"),
        ):
            self.assertEqual(name, checker.parse_dump_header(line).name)

    def test_friend_defined_in_a_class_keeps_its_name(self):
        node = checker.parse_dump_header(
            "FunctionDecl 0x55 parent 0x44 </r/module/public-api/a.h:9:3, col:60> col:15 "
            "friend_undeclared operator== 'bool (const Point &, const Point &)' implicit-inline"
        )
        self.assertEqual(("operator==", "bool (const Point &, const Point &)"), (node.name, node.type_name))

    def test_comments_are_removed_but_not_inside_literals(self):
        text = 'int a; // one\nconst char* b = "// kept"; /* two\nlines */ int c;\n'
        self.assertEqual('int a; \nconst char* b = "// kept";  \n int c;\n', checker.strip_comments(text))

    def test_macro_definitions_are_read_with_their_continuation_lines(self):
        repository = TemporaryRepository(self)
        repository.write(
            "module/public-api/m.h",
            """\
            #pragma once
            /* #define HIDDEN 1 */
            #define VALUE   3   // three
            #  define CALL(x) \\
                 Run( x )
            #define GUARD
            """,
        )
        definitions = checker.macro_definitions(repository.root, ["module/public-api/m.h"])
        self.assertEqual(
            {
                ("macro", "module/public-api/m.h", "VALUE", ""): (3, {"3"}),
                ("macro", "module/public-api/m.h", "CALL", ""): (4, {"(x) Run( x )"}),
                ("macro", "module/public-api/m.h", "GUARD", ""): (6, {""}),
            },
            {key: (definition.line, definition.texts) for key, definition in definitions.items()},
        )

    def test_print_and_dump_output_are_read_together(self):
        output = "\n".join(
            [
                "Match #1:",
                "",
                'Binding for "d":',
                "int Get() const {",
                "    return this->mValue;",
                "}",
                "",
                'Binding for "d":',
                "CXXMethodDecl 0x55 </r/module/public-api/a.h:7:3, col:40> col:7 Get 'int () const' implicit-inline",
                "`-CompoundStmt 0x56 <col:19, col:40>",
                "",
                'Binding for "id":',
                "struct Example",
                "",
                'Binding for "id":',
                "CXXRecordDecl 0x57 </r/module/public-api/a.h:4:1, col:8> col:8 implicit struct Example",
                "",
                "1 match.",
                "0 matches.",
            ]
        )
        first, second = checker.parse_printed_output(output, 2)
        self.assertEqual([], second)
        node, text, dump = first[0]["d"]
        self.assertEqual(("Get", "int () const", 7), (node.name, node.type_name, node.line))
        self.assertEqual("int Get() const {\n    return this->mValue;\n}", text)
        self.assertTrue(dump[0].startswith("CXXMethodDecl "))
        self.assertEqual("Example", first[0]["id"].node.name)


if __name__ == "__main__":
    unittest.main()
