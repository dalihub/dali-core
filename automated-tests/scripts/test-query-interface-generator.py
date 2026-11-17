#!/usr/bin/env python3
#
# Copyright (c) 2026 Samsung Electronics Co., Ltd.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
#

"""Regression tests for interface generation, release manifests and optional tooling."""
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import uuid

GENERATOR = Path(__file__).resolve().parents[2] / "scripts/dali-query-interface-generator.py"
# UUIDv5 of the UTF-8 name Example::IValue in the fixed DALi namespace.
VALUE_ID = "a977cdab-e339-513e-89cf-14d90ce04cc8"
PREAMBLE = '''#define DALI_QUERY_INTERFACE [[clang::annotate("dali_query_interface")]]
namespace Dali { class RefObject { public: virtual ~RefObject() = default; };
class BaseObject : public RefObject {}; }
'''
CONTRACT = '''namespace Example {
class DALI_QUERY_INTERFACE IValue {
public: virtual int Get() const = 0; virtual void Set(int value) = 0;
protected: ~IValue() = default;
};
class Ordinary { public: virtual void Other() = 0; };
class Impl : public Dali::BaseObject, public IValue {
public: int Get() const override { return 7; } void Set(int) override {}
};
}
'''

# Minimal C++ SDK used by the standalone generator build fixtures.
QUERY_HEADER = """#pragma once
#include <dali/public-api/object/query-interface-types.h>
namespace Dali {
template<class I> class InterfacePtr {
  struct InterfaceId { unsigned char bytes[16]; };
  static constexpr InterfaceId GetInterfaceId();
};
}
"""

class GeneratedFileTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.path = Path(directory.name) / "providers.cpp"
        self.write = runpy.run_path(str(GENERATOR))["write_if_changed"]

    def test_new_output_succeeds_when_rename_is_denied(self):
        with mock.patch.object(Path, "replace", side_effect=PermissionError("rename denied")):
            self.write(self.path, "first")
        self.assertEqual(self.path.read_text(), "first")

    def test_open_failure_preserves_existing_output(self):
        self.path.write_text("previous")
        with mock.patch.object(Path, "open", side_effect=PermissionError("open denied")):
            with self.assertRaisesRegex(PermissionError, "open denied"):
                self.write(self.path, "next")
        self.assertEqual(self.path.read_text(), "previous")

    def test_write_failure_removes_partial_new_output(self):
        def open_for_partial_write(path, mode, *args, **kwargs):
            self.assertEqual((path, mode), (self.path, "x"))
            stream = open(path, mode, *args, **kwargs)
            stream.write("partial")
            stream.write = mock.Mock(side_effect=OSError("write failed"))
            return stream

        with mock.patch.object(Path, "open", open_for_partial_write):
            with self.assertRaisesRegex(OSError, "write failed"):
                self.write(self.path, "first")
        self.assertEqual(list(self.path.parent.iterdir()), [])
        self.write(self.path, "complete")
        self.assertEqual(self.path.read_text(), "complete")

    def test_failed_replace_preserves_previous_output_and_removes_temporary(self):
        self.path.write_text("previous")

        def deny_replace(temporary, destination):
            self.assertEqual(destination, self.path)
            self.assertEqual(temporary.read_text(), "next")
            self.assertEqual(destination.read_text(), "previous")
            raise PermissionError("rename denied")

        with mock.patch.object(Path, "replace", deny_replace):
            with self.assertRaisesRegex(PermissionError, "rename denied"):
                self.write(self.path, "next")
        self.assertEqual(list(self.path.parent.iterdir()), [self.path])
        self.assertEqual(self.path.read_text(), "previous")
        self.write(self.path, "next")
        self.assertEqual(self.path.read_text(), "next")


class GeneratorTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / "source"
        self.root.mkdir()
        self.header = self.root / "contracts.h"
        self.header.write_text(PREAMBLE + CONTRACT)
        self.output = Path(self.temp.name) / "generated"

    def run_generator(self, *extra, success=True, root=None, output=None, header=None, env=None):
        result = subprocess.run([sys.executable, str(GENERATOR), "--source-root", str(root or self.root),
                                 "--output-dir", str(output or self.output), "--module", "test-module",
                                 "--header", str(header or self.header), *map(str, extra)],
                                text=True, capture_output=True, env=env)
        self.assertEqual(result.returncode == 0, success, result.stdout + result.stderr)
        return result

    def manifest(self):
        return json.loads((self.output / "interfaces.json").read_text())

    def test_reproducible_across_paths_module_names_and_method_bodies(self):
        self.run_generator()
        first = self.manifest()["interfaces"]
        generated = (self.output / "include/contracts.generated.h").read_bytes()
        new_root = Path(self.temp.name) / "relocated"
        shutil.copytree(self.root, new_root)
        new_header = new_root / "contracts.h"
        new_header.write_text(new_header.read_text().replace("return 7", "return 999"))
        self.run_generator("--module", "another-build", root=new_root, header=new_header)
        self.assertEqual(first, self.manifest()["interfaces"])
        self.assertEqual(generated, (self.output / "include/contracts.generated.h").read_bytes())

    def test_only_tagged_contracts_and_one_resolver_per_base(self):
        self.header.write_text(self.header.read_text() + "namespace Example { class Derived : public Impl {}; }")
        self.run_generator()
        self.assertEqual(list(self.manifest()["interfaces"]), ["Example::IValue"])
        providers = json.loads((self.output / "providers.json").read_text())["providers"]
        self.assertEqual([p["implementation"] for p in providers], ["Example::Impl"])
        cpp = (self.output / "providers.cpp").read_text()
        self.assertNotIn("dynamic_cast<::Example::Derived*>", cpp)
        self.assertIn("dynamic_cast<::Example::Impl*>", cpp)
        self.assertIn("static_cast<::Example::IValue*>", cpp)
        self.assertNotIn("reinterpret_cast", cpp)

    def test_abstract_provider_and_unreachable_implementation(self):
        self.header.write_text(self.header.read_text().replace("void Set(int) override {}", ""))
        self.run_generator()
        self.assertIn("dynamic_cast<::Example::Impl*>", (self.output / "providers.cpp").read_text())
        self.header.write_text(self.header.read_text().replace("Dali::BaseObject", "Dali::RefObject"))
        self.assertIn("BaseObject or CustomActorImpl", self.run_generator(success=False).stderr)

    def test_template_base_must_not_silently_drop_a_provider(self):
        source = PREAMBLE + CONTRACT.split("class Ordinary")[0] + """
template<class I> class Implements : public Dali::BaseObject, public I {};
using Alias = IValue;
class Impl : public Implements<Alias> {
public: int Get() const override { return 7; } void Set(int) override {}
}; }
"""
        for declaration in ("class Impl : public Implements<Alias>",
                            "template<class T> struct Wrapper : Implements<T> {}; class Impl : Wrapper<IValue>"):
            self.header.write_text(source.replace("class Impl : public Implements<Alias>", declaration))
            error = self.run_generator(success=False).stderr
            self.assertIn("Unsupported template base", error)
            self.assertIn("Example::Impl", error)
            self.assertIn("Example::IValue", error)

    def test_template_helper_can_take_an_interface_without_inheriting_it(self):
        self.header.write_text(PREAMBLE + CONTRACT.replace(
            "class Impl : public Dali::BaseObject",
            "template<class T> struct Storage { T* slot; };\n"
            "template<class T> struct Wrapper : Storage<T> {};\n"
            "class Impl : public Wrapper<IValue>, public Dali::BaseObject"))
        self.run_generator()
        self.assertIn("dynamic_cast<::Example::Impl*>", (self.output / "providers.cpp").read_text())

    def test_released_interfaces_must_remain_compatible(self):
        self.run_generator()
        baseline = self.root / "released.json"
        shutil.copyfile(self.output / "interfaces.json", baseline)
        self.header.write_text(PREAMBLE + CONTRACT + "class DALI_QUERY_INTERFACE INew { "
                               "public: virtual void Run() = 0; protected: ~INew() = default; };")
        self.run_generator("--baseline", baseline)
        self.assertIn("INew", self.manifest()["interfaces"])
        for changed in (PREAMBLE, PREAMBLE + CONTRACT.replace("Get() const", "Get()")):
            self.header.write_text(changed)
            error = self.run_generator("--baseline", baseline, success=False)
            self.assertIn("Released interface changed or removed: Example::IValue", error.stderr)

    def test_minimum_clang_version(self):
        module = runpy.run_path(str(GENERATOR))
        check = module["check_clang_version"]
        for version in ("clang version 10.0.0", "LLVM version 19.1.4"):
            check(version)
        for version in ("clang version 9.0.1", "unknown"):
            with self.assertRaises(module["ClangUnavailable"]):
                check(version)

    def test_unavailable_scan_does_not_publish_or_reuse_ids(self):
        self.run_generator()
        released = self.root / "baseline.json"
        shutil.copyfile(self.output / "interfaces.json", released)
        header = self.output / "include/contracts.generated.h"
        enabled = header.read_bytes()
        self.run_generator("--baseline", released, "--no-providers",
                           "--empty-header", "contracts.generated.h", "--libclang", "missing")
        self.assertEqual(self.manifest()["interfaces"], {})
        self.assertNotIn("GetInterfaceId", header.read_text())
        self.assertNotIn("registration0", (self.output / "providers.cpp").read_text())
        self.run_generator("--baseline", released)
        self.assertEqual(header.read_bytes(), enabled)

    def test_signature_changes_preserve_id(self):
        source = PREAMBLE + CONTRACT.split("class Ordinary")[0] + "}"
        self.header.write_text(source)
        self.run_generator()
        old = self.manifest()["interfaces"]["Example::IValue"]
        for before, after in (("Get() const", "Get()"), ("int Get", "bool Get"),
                              ("int value", "float value"), ("virtual void Set(int value) = 0;", "")):
            with self.subTest(before=before, after=after):
                self.header.write_text(source.replace(before, after))
                self.run_generator()
                current = self.manifest()["interfaces"]["Example::IValue"]
                self.assertEqual(old["id"], current["id"])
                self.assertNotEqual(old["contract"], current["contract"])

    def test_conversion_operators_are_part_of_the_contract_only(self):
        source = PREAMBLE + CONTRACT.split("class Ordinary")[0] + "}"
        self.header.write_text(source)
        self.run_generator()
        baseline = self.root / "released.json"
        shutil.copyfile(self.output / "interfaces.json", baseline)
        generated = self.output / "include/contracts.generated.h"
        original = generated.read_bytes()
        for result in ("bool", "int"):
            with self.subTest(result=result):
                self.header.write_text(source.replace(
                    "protected:", f"virtual explicit operator {result}() const = 0; protected:"))
                self.run_generator()
                entry = self.manifest()["interfaces"]["Example::IValue"]
                self.assertEqual(entry["id"], VALUE_ID)
                self.assertEqual(generated.read_bytes(), original)
                method = entry["contract"]["methods"][-1]
                self.assertEqual(method["name"], "operator " + result)
                self.assertEqual(method["result"], result)
                self.assertIn("const", method["signature"])
                error = self.run_generator("--baseline", baseline, success=False)
                self.assertIn("Released interface changed", error.stderr)
                shutil.copyfile(self.output / "interfaces.json", baseline)

    def test_only_top_level_parameter_qualifiers_are_ignored(self):
        baseline = self.root / "released.json"
        source = PREAMBLE + CONTRACT.split("class Ordinary")[0] + "}"
        for original, changed, compatible in (("int", "const int", True), ("int", "volatile int", True),
                                               ("int*", "int* const", True), ("int*", "const int*", False),
                                               ("int&", "const int&", False)):
            with self.subTest(original=original, changed=changed):
                self.header.write_text(source.replace("int value", original + " value"))
                self.run_generator()
                shutil.copyfile(self.output / "interfaces.json", baseline)
                self.header.write_text(source.replace("int value", changed + " value"))
                result = self.run_generator("--baseline", baseline, success=compatible)
                if not compatible:
                    self.assertIn("Released interface changed", result.stderr)

    def test_virtual_interface_inheritance_changes_contract_only(self):
        source = PREAMBLE + CONTRACT + '''namespace Example {
class DALI_QUERY_INTERFACE IChild : public IValue {
public: virtual void Clear() = 0; protected: ~IChild() = default; }; }
'''
        self.header.write_text(source)
        self.run_generator()
        old = self.manifest()["interfaces"]["Example::IChild"]
        self.header.write_text(source.replace("IChild : public IValue", "IChild : public virtual IValue"))
        self.run_generator()
        current = self.manifest()["interfaces"]["Example::IChild"]
        self.assertEqual(old["id"], current["id"])
        self.assertNotEqual(old["contract"], current["contract"])

    def test_invalid_contracts_fail(self):
        for fragment, expected in [
            ("public: int value; virtual void Get() = 0;", "data members"),
            ("public: virtual int Get() { return 0; }", "pure virtual"),
            ("public: explicit operator bool() const { return true; }", "pure virtual"),
            ("private: virtual operator int() const = 0;", "public pure virtual"),
            ("public: virtual ~IBad() = default;", "protected non-virtual"),
        ]:
            with self.subTest(fragment=fragment):
                self.header.write_text(PREAMBLE + "class DALI_QUERY_INTERFACE IBad { " + fragment + " };")
                self.assertIn(expected, self.run_generator(success=False).stderr)

    def test_dependency_interface_cannot_be_redeclared(self):
        self.run_generator("--module", "core")
        dependency = self.root / "core.json"
        shutil.copyfile(self.output / "interfaces.json", dependency)
        for source in (CONTRACT, CONTRACT.replace("Get() const", "Get()")):
            with self.subTest(source=source):
                self.header.write_text(PREAMBLE + source)
                error = self.run_generator("--module", "adaptor", "--dependency", dependency, success=False)
                self.assertIn("Duplicate interface declaration: Example::IValue in adaptor and core", error.stderr)
        self.header.write_text(PREAMBLE + CONTRACT.replace("namespace Example", "namespace Other"))
        self.run_generator("--module", "adaptor", "--dependency", dependency)
        self.assertEqual(list(self.manifest()["interfaces"]), ["Other::IValue"])

    def test_distinct_dependencies_cannot_own_the_same_interface(self):
        self.run_generator("--module", "core")
        core = self.root / "core.json"
        adaptor = self.root / "adaptor.json"
        core.write_text(json.dumps(self.manifest()))
        self.run_generator("--module", "adaptor")
        adaptor.write_text(json.dumps(self.manifest()))
        self.header.write_text(PREAMBLE)
        self.run_generator("--dependency", core, "--dependency", core)
        error = self.run_generator("--dependency", core, "--dependency", adaptor, success=False)
        self.assertIn("Duplicate interface declaration: Example::IValue in core and adaptor", error.stderr)

    def test_namespace_alias_cannot_hide_duplicate_declarations(self):
        declaration = CONTRACT.split("class Ordinary")[0] + "}"
        self.header.write_text(PREAMBLE + declaration.replace("Example", "Dali")
                               + declaration.replace("Example", "Tizen::Dali"))
        self.assertIn("Duplicate interface declaration: Dali::IValue", self.run_generator(success=False).stderr)

    def test_dependency_contract_must_match_and_is_not_reissued(self):
        self.run_generator()
        dependency = self.output / "interfaces.json"
        app = Path(self.temp.name) / "app"
        app.mkdir()
        header = app / "app.h"
        header.write_text('#include "contracts.h"\nclass Custom : public Example::Impl {};')
        app_output = Path(self.temp.name) / "app-generated"
        self.run_generator("--include", self.root, root=app, header=header, output=app_output, success=False)
        self.run_generator("--include", self.root, "--dependency", dependency,
                           root=app, header=header, output=app_output)
        self.assertEqual(json.loads((app_output / "interfaces.json").read_text())["interfaces"], {})
        providers = json.loads((app_output / "providers.json").read_text())["providers"]
        self.assertEqual(providers[0]["id"], self.manifest()["interfaces"]["Example::IValue"]["id"])
        self.header.write_text(self.header.read_text().replace("Get() const", "Get()"))
        error = self.run_generator("--include", self.root, "--dependency", dependency,
                                   root=app, header=header, output=app_output, success=False)
        self.assertIn("Dependency UUID/contract mismatch", error.stderr)

    def test_depfile_tracks_transitive_header_and_unchanged_output_timestamp(self):
        depfile = self.output / "dependencies.d"
        self.run_generator("--depfile", depfile)
        generated = self.output / "providers.cpp"
        timestamp = generated.stat().st_mtime_ns
        self.run_generator("--depfile", depfile)
        self.assertEqual(timestamp, generated.stat().st_mtime_ns)
        self.assertIn(str(self.header), depfile.read_text())

    def test_empty_module_can_generate_before_first_interface(self):
        result = subprocess.run([sys.executable, str(GENERATOR), "--source-root", str(self.root),
                                 "--output-dir", str(self.output), "--module", "reserved",
                                 "--libclang", "no-such-library"],
                                text=True, capture_output=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.manifest()["interfaces"], {})
        self.assertEqual(json.loads((self.output / "providers.json").read_text())["providers"], [])

    def test_method_order_changes_contract_only(self):
        self.run_generator()
        old = self.manifest()["interfaces"]["Example::IValue"]
        self.header.write_text(self.header.read_text().replace(
            "virtual int Get() const = 0; virtual void Set(int value) = 0;",
            "virtual void Set(int value) = 0; virtual int Get() const = 0;"))
        self.run_generator()
        current = self.manifest()["interfaces"]["Example::IValue"]
        self.assertEqual(old["id"], current["id"])
        self.assertEqual(old["contract"]["methods"][::-1], current["contract"]["methods"])
        self.assertFalse(list(self.root.glob("*.abi.json")))

    def test_comments_parameter_names_and_aliases_do_not_change_id(self):
        self.run_generator()
        original = self.manifest()["interfaces"]
        self.header.write_text(self.header.read_text().replace("namespace Example {", "namespace Example { using Number = int;")
            .replace("int Get()", "Number Get()")
            .replace("int value", "Number renamed")
            .replace("class DALI_QUERY_INTERFACE IValue", "/** New docs @SINCE_3_0.3 */\nclass DALI_QUERY_INTERFACE IValue"))
        self.run_generator()
        self.assertEqual(original, self.manifest()["interfaces"])

    def test_record_layout_is_not_an_id_input_or_a_build_gate(self):
        source = PREAMBLE + """namespace Example {
struct Payload { int value; };
class DALI_QUERY_INTERFACE IPayload { public: virtual Payload Get() = 0;
protected: ~IPayload() = default; }; }
"""
        self.header.write_text(source)
        self.run_generator()
        original = self.manifest()["interfaces"]
        self.header.write_text(source.replace("int value;", "long value; ~Payload();"))
        self.run_generator()
        self.assertEqual(original, self.manifest()["interfaces"])
        self.assertNotIn("abi", original["Example::IPayload"])

    def test_current_declarations_can_be_added_or_removed(self):
        self.run_generator()
        original = self.manifest()["interfaces"]["Example::IValue"]
        self.header.write_text(self.header.read_text() + """namespace Example {
class DALI_QUERY_INTERFACE IExtra { public: virtual void Clear() = 0;
protected: ~IExtra() = default; }; }
""")
        self.run_generator()
        self.assertEqual(original, self.manifest()["interfaces"]["Example::IValue"])
        self.header.write_text(self.header.read_text().replace("class DALI_QUERY_INTERFACE IExtra", "class IExtra"))
        self.run_generator()
        self.assertEqual(list(self.manifest()["interfaces"]), ["Example::IValue"])

    def test_target_and_compiler_switches_do_not_salt_ids(self):
        self.run_generator("--target", "x86_64-linux-gnu")
        original = self.manifest()["interfaces"]
        for triple in ("x86_64-tizen-linux-gnu", "i586-tizen-linux-gnu", "aarch64-linux-gnu",
                       "arm-linux-gnueabi", "arm-linux-gnueabihf", "riscv64-linux-gnu"):
            with self.subTest(target=triple):
                self.run_generator("--target", triple)
                self.assertEqual(original, self.manifest()["interfaces"])
        self.run_generator("--target", "x86_64-linux-gnu", "--compiler-arg=-m32")
        self.assertEqual(original, self.manifest()["interfaces"])
        self.assertEqual(self.manifest()["target"], "i686-linux-gnu")

    def test_schema_one_uuid_matches_independent_known_vector(self):
        # Test-only golden value locks the namespace/canonicalization algorithm.
        self.run_generator()
        entry = self.manifest()["interfaces"]["Example::IValue"]
        self.assertEqual(entry["id"], VALUE_ID)
        self.assertEqual(uuid.UUID(entry["id"]).version, 5)

    def test_namespace_and_interface_name_distinguish_ids(self):
        declaration = CONTRACT.split("class Ordinary")[0] + "}"
        self.header.write_text(PREAMBLE + declaration + declaration.replace("IValue", "IOther")
                               + declaration.replace("Example", "Dali")
                               + declaration.replace("Example", "OtherTizen::Dali")
                               + declaration.replace("Example", "OtherDali"))
        self.run_generator()
        entries = self.manifest()["interfaces"]
        self.assertEqual(set(entries), {"Example::IValue", "Example::IOther", "Dali::IValue",
                                        "OtherTizen::Dali::IValue", "OtherDali::IValue"})
        self.assertEqual(len({entry["id"] for entry in entries.values()}), len(entries))

    def test_fixed_width_32_bit_parameters_share_a_baseline(self):
        source = PREAMBLE + CONTRACT.split("class Ordinary")[0] + "}"
        self.header.write_text("using int32_t = __INT32_TYPE__; using uint32_t = __UINT32_TYPE__;\n"
                               + source.replace("int value", "int32_t x, uint32_t y"))
        self.run_generator("--target", "arm-linux-gnueabi")
        baseline = self.root / "released.json"
        shutil.copyfile(self.output / "interfaces.json", baseline)
        for target in ("i586-linux-gnu", "x86_64-linux-gnu", "aarch64-linux-gnu", "x86_64-pc-windows-msvc"):
            with self.subTest(target=target):
                self.run_generator("--target", target, "--baseline", baseline)

    def test_abi_dependent_contract_requires_correct_target_entry(self):
        source = PREAMBLE + CONTRACT.split("class Ordinary")[0] + "}"
        source = ("using size_t = __SIZE_TYPE__; using int64_t = __INT64_TYPE__;\n"
                  + source.replace("int value", "size_t x, int64_t y"))
        self.header.write_text(source)
        name = "Example::IValue"
        targets = ("arm-linux-gnueabi", "i586-linux-gnu", "x86_64-linux-gnu",
                   "aarch64-linux-gnu", "x86_64-pc-windows-msvc")
        entries = {}
        for target in targets:
            self.run_generator("--target", target)
            manifest = self.manifest()
            entries[manifest["target"]] = manifest["interfaces"][name]
        self.assertEqual({entry["id"] for entry in entries.values()}, {VALUE_ID})
        self.assertEqual(len({json.dumps(entry["contract"], sort_keys=True) for entry in entries.values()}), 3)
        baseline = self.root / "released.json"
        baseline.write_text(json.dumps({"schema": 1, "module": "test-module",
                                        "interfaces": {name: {"by_target": entries}}}))
        for target in targets:
            self.run_generator("--target", target, "--baseline", baseline)
        self.run_generator("--target", "x86_64-tizen-linux-gnu", "--compiler-arg=-m32", "--baseline", baseline)
        error = self.run_generator("--target", "riscv64-linux-gnu", "--baseline", baseline, success=False)
        self.assertIn("Missing release baseline", error.stderr)
        self.header.write_text(source.replace("size_t x", "float x"))
        for target in targets:
            error = self.run_generator("--target", target, "--baseline", baseline, success=False)
            self.assertIn("Released interface changed", error.stderr)

    def test_dali_namespace_alias_is_stable(self):
        source = PREAMBLE + """namespace Dali {
class DALI_QUERY_INTERFACE IOne { public: virtual void Use(RefObject*) = 0;
virtual operator RefObject*() const = 0;
protected: ~IOne() = default; }; }
"""
        self.header.write_text(source)
        self.run_generator()
        original = self.manifest()["interfaces"]
        self.header.write_text(source.replace("namespace Dali {", "namespace Tizen::Dali {"))
        self.run_generator()
        self.assertEqual(original, self.manifest()["interfaces"])

    def test_scan_order_and_python_hash_seed_keep_ids_and_provider_order(self):
        self.header.write_text("#pragma once\n" + self.header.read_text())
        second = self.root / "second.h"
        second.write_text('#include "contracts.h"\nclass Derived : public Example::Impl {};')
        self.run_generator("--header", second, env={**os.environ, "PYTHONHASHSEED": "1"})
        original = self.manifest()
        providers = (self.output / "providers.json").read_bytes()
        self.run_generator("--header", self.header, header=second,
                           env={**os.environ, "PYTHONHASHSEED": "937"})
        self.assertEqual(original, self.manifest())
        self.assertEqual(providers, (self.output / "providers.json").read_bytes())

    def test_inconsistent_installed_uuid_is_rejected(self):
        self.run_generator()
        data = self.manifest()
        data["interfaces"]["Example::IValue"]["id"] = "00000000-0000-5000-8000-000000000001"
        dependency = self.output / "interfaces.json"
        dependency.write_text(json.dumps(data))
        app = Path(self.temp.name) / "app"
        app.mkdir()
        header = app / "app.h"
        header.write_text('#include "contracts.h"\nclass Custom : public Example::Impl {};')
        error = self.run_generator("--include", self.root, "--dependency", dependency,
                                   root=app, header=header, output=app / "generated", success=False)
        self.assertIn("Dependency UUID/contract mismatch", error.stderr)

    def compile_providers(self):
        stub = self.root / "dali/public-api/object/query-interface-types.h"
        stub.parent.mkdir(parents=True, exist_ok=True)
        stub.write_text('''#pragma once
#define DALI_NAMESPACE Dali
namespace Dali { class BaseObject; }
''')
        stub.with_name("query-interface.h").write_text(QUERY_HEADER)
        registration = self.root / "dali/integration-api/interface-registration.h"
        registration.parent.mkdir(parents=True, exist_ok=True)
        registration.write_text('''#pragma once
#include <dali/public-api/object/query-interface-types.h>
namespace Dali { namespace Integration { struct InterfaceRegistration {
InterfaceRegistration(const unsigned char (&)[16], void* (*)(BaseObject&)); }; } }
''')
        return subprocess.run(["c++", "-std=c++17", "-fsyntax-only", "-I" + str(self.root),
                               "-I" + str(self.output / "include"), str(self.output / "providers.cpp")],
                              text=True, capture_output=True)

    def test_multi_interface_casts_compile_and_ambiguous_diamond_fails(self):
        suffix = '''\n#ifndef DALI_QUERY_INTERFACE_GENERATOR
#include "contracts.generated.h"
#endif
'''
        self.header.write_text(PREAMBLE + CONTRACT + '''namespace Example {
class DALI_QUERY_INTERFACE IOther { public: virtual void Clear() = 0;
protected: ~IOther() = default; };
class Multi : public Impl, public IOther { public: void Clear() override {} };
}''' + suffix)
        self.run_generator()
        result = self.compile_providers()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.header.write_text(self.header.read_text().replace(suffix, '''namespace Example {
class Left : public Impl {}; class Right : public Impl {};
class Diamond : public Left, public Right {};
}''' + suffix))
        self.run_generator()
        result = self.compile_providers()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Ambiguous or inaccessible query interface inheritance", result.stderr)


    def test_environment_check_reports_selected_tools_without_output(self):
        result = subprocess.run([sys.executable, str(GENERATOR), "--check-environment"],
                                text=True, capture_output=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn(sys.executable, result.stdout)
        self.assertIn("bindings", result.stdout)
        self.assertIn("library", result.stdout)
        self.assertFalse(self.output.exists())

    def test_missing_binding_diagnostic_names_interpreter_and_original_error(self):
        environment = {k: v for k, v in os.environ.items() if k != "PYTHONPATH"}
        result = subprocess.run([sys.executable, "-S", str(GENERATOR), "--check-environment"],
                                text=True, capture_output=True, env=environment)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(sys.executable, result.stderr)
        self.assertIn("No module named", result.stderr)
        self.assertFalse(self.output.exists())

    def test_invalid_library_is_not_silently_replaced(self):
        result = subprocess.run([sys.executable, str(GENERATOR), "--check-environment",
                                 "--libclang", str(self.root / "missing.so")],
                                text=True, capture_output=True)
        self.assertEqual(result.returncode, 3)
        self.assertIn("missing.so", result.stderr)
        self.assertIn("bindings:", result.stderr)

    def test_removed_interface_cleans_stale_generated_header(self):
        self.run_generator()
        self.assertTrue((self.output / "include/contracts.generated.h").exists())
        self.header.write_text(self.header.read_text().replace(
            "class DALI_QUERY_INTERFACE IValue", "class IValue"))
        self.run_generator()
        self.assertFalse((self.output / "include/contracts.generated.h").exists())
        self.assertEqual(self.manifest()["interfaces"], {})

    @unittest.skipIf(os.name == "nt", "Uses the host c++ compiler")
    def test_cmake_preserves_wrapped_compiler_command(self):
        self.header.write_text("#include <cstddef>\n" + PREAMBLE + CONTRACT)
        self.run_generator()
        (self.root / "main.cpp").write_text("int main() {}\n")
        module = GENERATOR.parent.parent / "cmake/DaliQueryInterfaces.cmake"
        (self.root / "CMakeLists.txt").write_text(f'''cmake_minimum_required(VERSION 3.20)
project(CompilerWrapper LANGUAGES CXX)
add_executable(test-module main.cpp)
include("{module}")
dali_generate_query_interfaces(TARGET test-module SOURCE_ROOT "${{CMAKE_CURRENT_SOURCE_DIR}}" INTERFACE_DIRS .)
''')
        # Exercise a wrapped compiler without making ccache a test dependency.
        env = dict(os.environ, CXX="cmake -E env c++")
        build = Path(self.temp.name) / "build"
        for command in (["cmake", "-S", str(self.root), "-B", str(build),
                         "-DDALI_QUERY_INTERFACE_PYTHON=" + sys.executable],
                        ["cmake", "--build", str(build), "--target", "test-module-query-interfaces"]):
            result = subprocess.run(command, env=env, text=True, capture_output=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        for filename in ("interfaces.json", "providers.json"):
            wrapped = build / "query-interfaces/test-module" / filename
            self.assertEqual(json.loads(wrapped.read_text()), json.loads((self.output / filename).read_text()))

    def test_cmake_header_list_and_incremental_discovery(self):
        cmake_module = GENERATOR.parent.parent / "cmake/DaliQueryInterfaces.cmake"
        for generator in ["Unix Makefiles"] + (["Ninja"] if shutil.which("ninja") else []):
            with self.subTest(generator=generator):
                source = Path(self.temp.name) / generator.replace(" ", "-")
                source.mkdir()
                interfaces = source / "interfaces"
                interfaces.mkdir()
                (source / "main.cpp").write_text('''#include "interfaces/value.h"
Dali::InterfacePtr<Example::IValue> result;
int main() { return 0; }
''')
                (source / "query-interface-headers.list").write_text("# No implementations yet\n")
                native = source / "dali/public-api/object/query-interface-types.h"
                native.parent.mkdir(parents=True)
                native.write_text('''#pragma once
#define DALI_NAMESPACE Dali
#define DALI_QUERY_INTERFACE [[clang::annotate("dali_query_interface")]]
namespace Dali {
class RefObject { public: virtual ~RefObject() = default; };
class BaseObject : public RefObject {};
}
''')
                native.with_name("query-interface.h").write_text(QUERY_HEADER)
                registration = source / "dali/integration-api/interface-registration.h"
                registration.parent.mkdir(parents=True)
                registration.write_text('''#pragma once
#include <dali/public-api/object/query-interface-types.h>
namespace Dali::Integration {
struct InterfaceRegistration {
InterfaceRegistration(const unsigned char (&)[16], void* (*)(BaseObject&)) {}
}; }
''')
                declaration = interfaces / "value.h"
                declaration.write_text('''#pragma once
#include <dali/public-api/object/query-interface-types.h>
namespace Example {
class DALI_QUERY_INTERFACE IValue {
public: virtual int Get() const = 0;
protected: ~IValue() = default;
}; }
#ifndef DALI_QUERY_INTERFACE_GENERATOR
#include "interfaces/value.generated.h"
#endif
''')
                (source / "impl.h").write_text('''#pragma once
#include "interfaces/value.h"
#if !defined(FEATURE) || defined(DISABLED) || LIMIT != 3
#error Incorrect compile options
#endif
class Impl : public Dali::BaseObject, public Example::IValue {
public: int Get() const override { return 7; }
};
''')
                cmake_text = f'''cmake_minimum_required(VERSION 3.20)
project(QueryInterfaceBuildProbe LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
add_compile_options(-DFEATURE -UDISABLED "SHELL:-D LIMIT=3")
add_compile_definitions(DISABLED)
if(PROBE_STATIC)
  add_library(probe STATIC main.cpp)
else()
  add_executable(probe main.cpp)
endif()
include("{cmake_module}")
dali_generate_query_interfaces(TARGET probe SOURCE_ROOT "${{CMAKE_CURRENT_SOURCE_DIR}}"
  INTERFACE_DIRS interfaces HEADER_LIST query-interface-headers.list
  INSTALL_INCLUDE_DIR include INSTALL_MANIFEST_DIR share/probe)
'''
                (source / "CMakeLists.txt").write_text(cmake_text)
                build = source.parent / (source.name + "-build")
                def run(*args, success=True):
                    result = subprocess.run(args, text=True, capture_output=True)
                    self.assertEqual(result.returncode == 0, success, result.stdout + result.stderr)
                    return result
                run("cmake", "-S", str(source), "-B", str(build), "-G", generator,
                    "-DDALI_QUERY_INTERFACE_PYTHON=" + sys.executable)
                output = build / "query-interfaces/probe"
                def rebuild(count):
                    run("cmake", "--build", str(build), "--parallel", "2")
                    providers = json.loads((output / "providers.json").read_text())["providers"]
                    self.assertEqual(len(providers), count)
                    self.assertEqual((source / "CMakeLists.txt").read_text(), cmake_text)
                rebuild(0)
                original = json.loads((output / "interfaces.json").read_text())["interfaces"]
                (source / "query-interface-headers.list").write_text("# Add once\n impl.h  # comment\n\nimpl.h\n")
                rebuild(1)
                self.assertEqual(json.loads((output / "interfaces.json").read_text())["interfaces"], original)
                # Toggle tooling in the same tree, including the installed SDK.
                configure = ["cmake", "-S", str(source), "-B", str(build)]
                generated = output / "include/interfaces/value.generated.h"
                enabled = generated.read_bytes()
                missing = run(*configure, "-DDALI_QUERY_INTERFACE_LIBCLANG_FILE=missing.so")
                self.assertIn("Skipping provider registration", missing.stderr)
                rebuild(0)
                self.assertNotIn("GetInterfaceId", generated.read_text())
                self.assertEqual(json.loads((output / "interfaces.json").read_text())["interfaces"], {})
                install = build / "sdk"
                run("cmake", "--install", str(build), "--prefix", str(install))
                self.assertEqual((install / "include/interfaces/value.generated.h").read_bytes(),
                                 generated.read_bytes())
                strict = run(*configure, "-DDALI_QUERY_INTERFACE_REQUIRED=ON", success=False)
                self.assertIn("environment check failed", strict.stderr)
                run(*configure, "-DDALI_QUERY_INTERFACE_REQUIRED=OFF", "-UDALI_QUERY_INTERFACE_LIBCLANG_FILE")
                rebuild(1)
                self.assertEqual(generated.read_bytes(), enabled)
                # A valid scanner must report invalid declarations instead of dropping providers.
                valid = declaration.read_text()
                declaration.write_text(valid.replace("Get() const = 0", "Get() const"))
                error = run("cmake", "--build", str(build), success=False)
                self.assertIn("pure virtual", error.stdout + error.stderr)
                declaration.write_text(valid)
                rebuild(1)
                # Header edits outside the scan dependency graph must not rerun the generator.
                stamp = (output / "stamp").stat().st_mtime_ns
                (source / "unrelated.h").write_text("// No query interfaces here")
                rebuild(1)
                self.assertEqual((output / "stamp").stat().st_mtime_ns, stamp)
                # A static target still compiles with and installs the generated
                # header. Only the registration translation unit is omitted.
                archive = build.with_name(build.name + "-static")
                prefix = archive / "install"
                run("cmake", "-S", str(source), "-B", str(archive), "-G", generator,
                    "-DPROBE_STATIC=ON", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
                    "-DDALI_QUERY_INTERFACE_PYTHON=" + sys.executable,
                    "-DCMAKE_INSTALL_PREFIX=" + str(prefix))
                run("cmake", "--build", str(archive), "--parallel", "2")
                run("cmake", "--install", str(archive))
                self.assertTrue((prefix / "include/interfaces/value.generated.h").is_file())
                self.assertEqual(json.loads((prefix / "share/probe/query-interfaces.json").read_text())["interfaces"], original)
                commands = json.loads((archive / "compile_commands.json").read_text())
                self.assertFalse(any(Path(command["file"]).name == "providers.cpp" for command in commands))
                # Editing an existing listed header discovers inherited providers.
                with (source / "impl.h").open("a") as stream:
                    stream.write("class Derived : public Impl {};\n")
                rebuild(1)
                self.assertIn("::Derived*", (output / "providers.cpp").read_text())
                # Adding/removing an interface file needs no list or CMake edit.
                second = interfaces / "second.h"
                second.write_text(declaration.read_text().replace("IValue", "ISecond")
                                  .replace("value.generated.h", "second.generated.h"))
                rebuild(1)
                self.assertTrue((output / "include/interfaces/second.generated.h").exists())
                # A tag added/removed inside an existing header also refreshes outputs.
                second_source = second.read_text()
                second.write_text(second_source.replace("class DALI_QUERY_INTERFACE ISecond", "class ISecond")
                                  .replace('#include "interfaces/second.generated.h"', ""))
                rebuild(1)
                self.assertFalse((output / "include/interfaces/second.generated.h").exists())
                second.write_text(second_source)
                rebuild(1)
                self.assertTrue((output / "include/interfaces/second.generated.h").exists())
                second.unlink()
                rebuild(1)
                self.assertFalse((output / "include/interfaces/second.generated.h").exists())
                # Removing a list entry removes its providers on the next build.
                (source / "query-interface-headers.list").write_text("# Empty again\n")
                rebuild(0)
                (source / "impl.h").unlink()
                rebuild(0)
                (source / "query-interface-headers.list").write_text("missing.h\n")
                failure = run("cmake", "--build", str(build), success=False)
                self.assertIn("missing.h", failure.stdout + failure.stderr)
                self.assertIn("query-interface-headers.list", failure.stdout + failure.stderr)


class MsvcGeneratorTests(unittest.TestCase):
    """Exercise the MSVC AST on any host, without a cl.exe/GCC probe."""
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="query interface ")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.header = self.root / "contracts.h"
        self.header.write_text(PREAMBLE + CONTRACT)
        self.output = self.root / "generated"

    def generate(self, *extra, success=True):
        result = subprocess.run([
            sys.executable, str(GENERATOR), "--compiler-driver", "msvc",
            "--compiler", str(self.root / "must-not-execute-cl.exe"),
            "--target", "x86_64-pc-windows-msvc", "--msvc-version", "19.44.35207",
            "--source-root", str(self.root), "--output-dir", str(self.output),
            "--module", "msvc-probe", "--header", str(self.header), *map(str, extra)],
            text=True, capture_output=True)
        self.assertEqual(result.returncode == 0, success, result.stdout + result.stderr)
        return result

    def test_schema_one_uuid_and_provider_casts_on_windows_targets(self):
        for target in ("x86_64-pc-windows-msvc", "i686-pc-windows-msvc", "aarch64-pc-windows-msvc"):
            with self.subTest(target=target):
                self.generate("--target", target)
                manifest = json.loads((self.output / "interfaces.json").read_text())
                self.assertEqual(manifest["target"], target)
                # x86 MSVC spells the default member convention as __thiscall.
                # Compare two scans of the same ABI, not different C++ ABIs.
                first = manifest["interfaces"]
                self.generate("--target", target, "--compiler-arg=/vmg", "--compiler-arg=/MDd")
                self.assertEqual(first, json.loads((self.output / "interfaces.json").read_text())["interfaces"])
                self.assertEqual(first["Example::IValue"]["id"], VALUE_ID)
                cpp = (self.output / "providers.cpp").read_text()
                self.assertIn("dynamic_cast<::Example::Impl*>", cpp)
                self.assertIn("static_cast<::Example::IValue*>", cpp)

    def test_forced_include_defines_runtime_and_msvc_version(self):
        forced = self.root / "forced header.h"
        forced.write_text("#define FROM_FORCED_HEADER 1\n#define __attribute__(x)\n"
                          "template<class T> T __sync_add_and_fetch(T*, int);\n")
        system = self.root / "sdk include"
        system.mkdir()
        (system / "platform.h").write_text("#define FROM_SDK 1\n")
        self.header.write_text('''#include <platform.h>
#if !FROM_FORCED_HEADER || !FROM_SDK || SELECTED_VALUE != 7 || defined(REMOVED_VALUE)
#error Missing target preprocessing options
#endif
#if _MSC_VER != 1944 || !defined(_WIN64) || !defined(_MT) || !defined(_DLL) || !defined(_DEBUG)
#error Wrong MSVC version, target or runtime
#endif
''' + PREAMBLE + CONTRACT)
        self.generate("--system-include", system, "--compiler-arg=/FI", "--compiler-arg=" + str(forced),
                      "--compiler-arg=/DSELECTED_VALUE=7", "--compiler-arg=/DREMOVED_VALUE",
                      "--compiler-arg=/UREMOVED_VALUE", "--compiler-arg=/MDd", "--compiler-arg=/vmg",
                      "--compiler-arg=/WX", "--compiler-arg=/Foignored.obj")
        self.assertFalse((self.root / "ignored.obj").exists())

    def test_missing_msvc_target_metadata_fails(self):
        failure = self.generate("--msvc-version", "", success=False)
        self.assertIn("requires --target and --msvc-version", failure.stderr)

    @unittest.skipIf(os.name == "nt", "Uses a host GCC CMake configure to emulate an MSVC build")
    def test_cmake_forwards_options_and_overrides_other_python(self):
        (self.root / "main.cpp").write_text("int main() {}\n")
        forced = self.root / "forced.h"
        forced.write_text("#define FORCED 1\n")
        self.header.write_text('''#if !FORCED || FROM_TARGET != 3 || FROM_FLAGS != 5 || !defined(_DEBUG)
#error Missing CMake preprocessing options
#endif
''' + PREAMBLE + CONTRACT)
        (self.root / "headers.list").write_text("contracts.h\n")
        module = GENERATOR.parent.parent / "cmake/DaliQueryInterfaces.cmake"
        (self.root / "CMakeLists.txt").write_text(f'''cmake_minimum_required(VERSION 3.20)
project(MsvcQueryProbe LANGUAGES CXX)
add_executable(probe main.cpp)
set(MSVC TRUE)
set(CMAKE_CXX_COMPILER_ARCHITECTURE_ID x64)
set(CMAKE_CXX_COMPILER_VERSION 19.44.35207)
set(CMAKE_CXX_COMPILER must-not-execute-cl.exe)
set(CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES "")
set(CMAKE_CXX_FLAGS "/DFROM_FLAGS=5")
set(CMAKE_CXX_FLAGS_DEBUG "")
set(Python3_EXECUTABLE must-not-use-the-sdk-python3.7)
target_compile_options(probe PRIVATE /FI "${{CMAKE_CURRENT_SOURCE_DIR}}/forced.h" /vmg /WX)
target_compile_definitions(probe PRIVATE FROM_TARGET=3)
include("{module}")
dali_generate_query_interfaces(TARGET probe SOURCE_ROOT "${{CMAKE_CURRENT_SOURCE_DIR}}"
  HEADER_LIST headers.list)
''')
        for generator in ("Unix Makefiles", "Ninja"):
            if generator == "Ninja" and not shutil.which("ninja"):
                continue
            build = self.root / generator
            environment = dict(os.environ, DALI_QUERY_INTERFACE_PYTHON=sys.executable)
            override = ["-DDALI_QUERY_INTERFACE_PYTHON=" + sys.executable] if generator == "Unix Makefiles" else []
            for command in (["cmake", "-S", str(self.root), "-B", str(build), "-G", generator,
                             "-DCMAKE_BUILD_TYPE=Debug", *override],
                            ["cmake", "--build", str(build), "--target", "probe-query-interfaces"]):
                result = subprocess.run(command, text=True, capture_output=True, env=environment)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            providers = json.loads((build / "query-interfaces/probe/providers.json").read_text())["providers"]
            self.assertEqual(len(providers), 1)

if __name__ == "__main__":
    unittest.main(verbosity=2)
