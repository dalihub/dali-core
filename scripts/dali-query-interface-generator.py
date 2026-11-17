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

"""Generate DALi interface IDs and cast providers from Clang ASTs.

AST discovery needs matching clang bindings and libclang (10+).
Empty modules and builds without providers emit metadata using plain Python.
"""
import argparse
from ctypes.util import find_library
import ctypes
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import uuid

GENERATED_LICENSE = """/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 */
"""

SCHEMA = 1
# This namespace is part of ID schema 1; never change it for a build or release.
NAMESPACE = uuid.UUID("04ed6539-d669-515d-be23-44f501bdd38d")
# DALi's forced Windows SDK header supplies MSVC replacements for Clang
# builtins. Rename only those forced-header declarations during AST analysis;
# restore builtin names before reading interface/implementation headers.
MSVC_ATOMIC_SHIMS = ("__sync_add_and_fetch", "__sync_sub_and_fetch", "__sync_fetch_and_or",
                     "__sync_val_compare_and_swap", "__sync_bool_compare_and_swap",
                     "__sync_lock_test_and_set", "__sync_fetch_and_xor")


def canonical(text):
    # Only the platform's outer namespace is an alias for Dali.
    text = re.sub(r"(?<![\w:])Tizen::Dali::", "Dali::", text)
    return re.sub(r"\s+", " ", text).strip()


def qualified(cursor):
    parts = []
    while cursor and cursor.kind.name != "TRANSLATION_UNIT":
        if cursor.kind.name in ("NAMESPACE", "CLASS_DECL", "STRUCT_DECL", "CLASS_TEMPLATE"):
            parts.append(cursor.spelling or "<anonymous>")
        cursor = cursor.semantic_parent
    return canonical("::".join(reversed(parts)))


def cpp_name(name):
    return "::" + ("DALI_NAMESPACE::" + name[6:] if name.startswith("Dali::") else name)


def uuid_initializer(entry):
    return "{" + ", ".join(f"0x{byte:02x}" for byte in uuid.UUID(entry["id"]).bytes) + "}"


def write_if_changed(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    output = path
    try:
        # A clean build needs no rename, which can fail on Windows while a file is open.
        stream = output.open("x")
    except FileExistsError:
        if path.read_text() == value:
            return
        # Keep the previous output intact until the replacement is complete.
        output = path.with_name(f"{uuid.uuid4().hex}.tmp")
        stream = output.open("x")

    try:
        with stream:
            stream.write(value)
        if output != path:
            output.replace(path)
    except BaseException:
        # Both open calls use exclusive creation, so cleanup owns this output.
        try:
            output.unlink(missing_ok=True)
        except OSError as error:
            print(f"query-interface-generator: could not remove {output}: {error}", file=sys.stderr)
        raise


def system_includes(compiler_command, arguments):
    result = subprocess.run([*compiler_command, *arguments, "-E", "-x", "c++", "-", "-v"],
                            input="", text=True, capture_output=True, check=True)
    active, arguments = False, []
    for line in result.stderr.splitlines():
        if "#include <...> search starts here:" in line:
            active = True
        elif "End of search list." in line:
            active = False
        elif active:
            directory = line.strip().removesuffix(" (framework directory)")
            if Path(directory).is_dir():
                arguments += ["-isystem", directory]
    return arguments


def msvc_arguments(arguments):
    """Keep MSVC preprocessing/language options, excluding output and warnings."""
    result = []
    values = iter(arguments)
    for value in values:
        if value in ("/D", "/U", "/I", "/FI", "-D", "-U", "-I"):
            operand = next(values, None)
            if operand is None:
                raise ValueError(f"Missing operand for MSVC option {value}")
            result.extend((value, operand))
        elif re.match(r"^(?:/D|/U|/I|/FI|/imsvc|-D|-U|-I).+", value):
            result.append(value)
        elif re.fullmatch(r"/(?:M[DT]d?|EH[a-z+-]+|GR-?|vm[bgmsv]|vd[012]|Zp[124816]+|"
                          r"Zc:[\w,+-]+|std:c\+\+[\w]+|permissive-?|J|utf-8)", value):
            result.append(value)
    return result


def preprocessing_options(options):
    """Keep option operands together. Do not pass arbitrary build flags to libclang."""
    result = []
    values = iter(value for item in options
                  for value in (shlex.split(item[6:]) if item.startswith("SHELL:") else [item]))
    for option in values:
        if option in ("-D", "-U", "-I", "-isystem", "-include", "-iquote"):
            operand = next(values, None)
            if operand is None:
                raise ValueError(f"Missing operand for {option}")
            if option in ("-D", "-U", "-I"):
                result.append(option + operand)
            else:
                result.extend((option, operand))
        elif option.startswith(("-D", "-U", "-I", "-isystem", "-iquote")):
            result.append(option)
    return result


def ast_arguments(args):
    """Select the native compiler's AST dialect without running cl as GCC."""
    if args.compiler_driver == "msvc":
        if not args.target or not args.msvc_version:
            raise ValueError("MSVC generation requires --target and --msvc-version from CMake")
        triple = args.target
        arguments = ["--driver-mode=cl", "/TP", "/std:c++17", "/EHsc",
                     "-fms-compatibility-version=" + args.msvc_version]
        arguments += ["-D" + name + "=__dali_query" + name for name in MSVC_ATOMIC_SHIMS]
        arguments += msvc_arguments(args.compiler_arg)
        for directory in args.system_include:
            arguments += ["/imsvc", directory]
    else:
        compiler_command = [args.compiler, *args.compiler_command_arg]
        triple = args.target
        arguments = ["-x", "c++", "-std=c++17"]
        arguments += system_includes(compiler_command, args.compiler_arg)
        arguments += args.compiler_arg
    arguments += ["-DDALI_QUERY_INTERFACE_GENERATOR=1", "--target=" + triple]
    return triple, arguments


def target_name(triple, arguments=()):
    """Label the compiler target independently of the Linux vendor name."""
    if "linux" not in triple:
        return triple
    arch = triple.split("-")[0]
    if arch == "x86_64" and "-m32" in arguments:
        arch = "i686"
    if re.fullmatch(r"i[3-6]86", arch):
        arch = "i686"
    if arch.startswith("arm"):
        hard = "eabihf" in triple
        for arg in arguments:
            if arg.startswith("-mfloat-abi="):
                hard = arg.endswith("=hard")
        return "arm-linux-gnueabi" + ("hf" if hard else "")
    return arch + ("-linux-musl" if "musl" in triple else "-linux-gnu")


class ClangUnavailable(RuntimeError):
    """Only toolchain probe failures permit a build without providers."""


def check_clang_version(version):
    major = re.search(r"(?:clang version |LLVM version )(\d+)", version)
    if not major or int(major[1]) < 10:
        raise ClangUnavailable(f"libclang 10+ is required, found {version}")


def load_clang(library=None):
    """Load the binding's own library and verify the AST API before generation."""
    if sys.version_info < (3, 9):
        raise ClangUnavailable(f"Python 3.9+ is required; selected {sys.executable}")
    try:
        from clang import cindex as ci
    except (ImportError, OSError) as error:
        raise ClangUnavailable(
            f"Cannot import clang.cindex with Python {sys.executable}: {error}. "
            "Install matching Python clang bindings and libclang, or select the "
            "prepared interpreter with DALI_QUERY_INTERFACE_PYTHON. "
            f"Python search path: {sys.path}") from error

    selected = (library or os.environ.get("DALI_QUERY_INTERFACE_LIBCLANG_FILE")
                or os.environ.get("LIBCLANG_LIBRARY_FILE"))
    if selected:
        ci.Config.set_library_file(selected)
    else:
        # Wheels carry their matching native library. Distribution bindings may
        # name a versioned library; never choose the highest installed version.
        default = ci.Config().get_filename()
        if not Path(default).is_file():
            name = Path(default).name
            match = re.match(r"lib(clang(?:-\d+)?)(?:\.so|\.dylib)", name)
            resolved = find_library(match[1]) if match else None
            if resolved:
                ci.Config.set_library_file(resolved)
            elif match and match[1] != "clang":
                major = match[1].split("-")[-1]
                candidate = Path(f"/usr/lib/llvm-{major}/lib/libclang.so.1")
                if candidate.is_file():
                    ci.Config.set_library_file(str(candidate))
    try:
        index = ci.Index.create()
        probe = index.parse("query-interface-environment.cpp", args=["-x", "c++", "-std=c++17"],
                            unsaved_files=[("query-interface-environment.cpp",
                                            "struct Probe { virtual void Run() = 0; };")])
        records = list(probe.cursor.get_children())
        if not records or not records[0].is_abstract_record():
            raise ClangUnavailable("The AST probe did not identify an abstract C++ class")
        # Use the stable C API rather than private Python string conversion
        # hooks, whose signatures differ between binding releases.
        class ClangString(ctypes.Structure):
            _fields_ = [("data", ctypes.c_void_p), ("private_flags", ctypes.c_uint)]

        native = ctypes.CDLL(ci.Config().get_filename())
        native.clang_getClangVersion.restype = ClangString
        native.clang_getCString.argtypes = [ClangString]
        native.clang_getCString.restype = ctypes.c_char_p
        native.clang_disposeString.argtypes = [ClangString]
        native.clang_disposeString.restype = None
        version_string = native.clang_getClangVersion()
        try:
            version = native.clang_getCString(version_string).decode("utf-8")
        finally:
            native.clang_disposeString(version_string)
        check_clang_version(version)
    except (ci.LibclangError, ci.TranslationUnitLoadError, OSError, AttributeError, ClangUnavailable) as error:
        raise ClangUnavailable(
            f"Clang environment check failed. Python: {sys.executable}; "
            f"bindings: {ci.__file__}; library: {ci.Config().get_filename()}; "
            f"cause: {error}. Use matching bindings/libclang; an explicit library "
            "can be selected with DALI_QUERY_INTERFACE_LIBCLANG_FILE in CMake "
            "or --libclang on the command line.") from error
    return ci, version


def scan(args, root, output, headers):
    ci, _ = load_clang(args.libclang)
    include_dirs = [Path(p).resolve() for p in args.include if p]
    allowed = [root] + include_dirs
    _, compiler_args = ast_arguments(args)
    compiler_args += ["-I" + str(p) for p in allowed]
    compiler_args += ["-D" + d for d in args.define if d]
    options = preprocessing_options(args.compile_option)
    compiler_args += options + args.clang_arg
    # A pkg-config dependency can supply declaration directories through -I.
    allowed.extend(Path(flag[2:]).resolve() for flag in options if flag.startswith("-I"))
    source = "\n".join('#include "' + str(h).replace("\\", "/") + '"' for h in headers)
    if args.compiler_driver == "msvc":
        source = "\n".join("#undef " + name for name in MSVC_ATOMIC_SHIMS) + "\n" + source
    tu_name = str(output / "query-interface-scan.cpp")
    output.mkdir(parents=True, exist_ok=True)
    unit = ci.Index.create().parse(tu_name, args=compiler_args,
                                  unsaved_files=[(tu_name, source)],
                                  options=ci.TranslationUnit.PARSE_SKIP_FUNCTION_BODIES)
    errors = [str(d) for d in unit.diagnostics if d.severity >= ci.Diagnostic.Error]
    if errors:
        raise ValueError("Clang could not analyze the target:\n" + "\n".join(errors))

    records = {}
    def visit(cursor):
        location = cursor.location.file
        if location and not any(Path(location.name).resolve().is_relative_to(p) for p in allowed):
            return
        if cursor.kind in (ci.CursorKind.CLASS_DECL, ci.CursorKind.STRUCT_DECL, ci.CursorKind.CLASS_TEMPLATE):
            if cursor.is_definition():
                records[cursor.get_usr()] = cursor
        for child in cursor.get_children():
            if child.kind in (ci.CursorKind.NAMESPACE, ci.CursorKind.LINKAGE_SPEC,
                              ci.CursorKind.CLASS_DECL, ci.CursorKind.STRUCT_DECL,
                              ci.CursorKind.CLASS_TEMPLATE):
                visit(child)
    visit(unit.cursor)

    interfaces = {usr: c for usr, c in records.items()
                  if any(x.kind == ci.CursorKind.ANNOTATE_ATTR and
                         x.spelling == "dali_query_interface" for x in c.get_children())}
    contracts = {}

    def inherits_parameter(template, index, visiting):
        # Follow forwarded type arguments. A helper such as Storage<I> can
        # accept an interface without inheriting it.
        if not template or template.get_usr() in visiting:
            return False
        template = template.get_definition() or template
        children = list(template.get_children())
        kinds = (ci.CursorKind.TEMPLATE_TYPE_PARAMETER, ci.CursorKind.TEMPLATE_NON_TYPE_PARAMETER,
                 ci.CursorKind.TEMPLATE_TEMPLATE_PARAMETER)
        parameters = [p for p in children if p.kind in kinds]
        if not parameters:
            return False
        # A trailing parameter pack can receive several arguments.
        parameter = parameters[min(index, len(parameters) - 1)].type.get_canonical()
        for parent in children:
            if parent.kind != ci.CursorKind.CXX_BASE_SPECIFIER:
                continue
            base = parent.type.get_canonical()
            if base == parameter:
                return True
            for i in range(base.get_num_template_arguments()):
                if (base.get_template_argument_type(i) == parameter and
                        inherits_parameter(base.get_declaration(), i, visiting | {template.get_usr()})):
                    return True
        return False

    def check_template_base(cursor, spec):
        # libclang omits the substituted bases of implicit specializations.
        base = spec.type.get_canonical()
        for i in range(base.get_num_template_arguments()):
            interface = base.get_template_argument_type(i).get_declaration()
            if interface.get_usr() not in interfaces:
                continue
            template = ci.conf.lib.clang_getSpecializedCursorTemplate(base.get_declaration())
            if inherits_parameter(template, i, set()):
                raise ValueError(f"Unsupported template base {spec.type.spelling} in {qualified(cursor)}. "
                                 f"Inherit {qualified(interface)} directly in a non-template class")

    def bases(cursor):
        result = []
        for spec in cursor.get_children():
            if spec.kind == ci.CursorKind.CXX_BASE_SPECIFIER:
                check_template_base(cursor, spec)
                base = spec.type.get_declaration()
                result.append(base.get_definition() or base)
        return result

    def contract(cursor):
        name = qualified(cursor)
        if name in contracts:
            return contracts[name]
        if "<anonymous>" in name or cursor.kind == ci.CursorKind.CLASS_TEMPLATE:
            raise ValueError(f"Interface needs a named, non-template SDK declaration: {name}")
        methods = []
        protected_destructor = False
        for member in cursor.get_children():
            if member.kind == ci.CursorKind.FIELD_DECL:
                raise ValueError(f"Interface must not contain data members: {name}")
            if member.kind == ci.CursorKind.DESTRUCTOR:
                if member.is_virtual_method() or member.access_specifier != ci.AccessSpecifier.PROTECTED:
                    raise ValueError(f"Use a protected non-virtual interface destructor: {name}")
                protected_destructor = True
            if member.kind in (ci.CursorKind.CXX_METHOD, ci.CursorKind.CONVERSION_FUNCTION):
                if not member.is_pure_virtual_method() or member.access_specifier != ci.AccessSpecifier.PUBLIC:
                    raise ValueError(f"Interface methods must be public pure virtual: {name}::{member.spelling}")
                # Function types discard top-level cv on value parameters
                # while preserving qualifiers on pointees and references.
                function = member.type.get_canonical()
                methods.append({"name": canonical(member.spelling),
                                "signature": canonical(function.spelling),
                                "result": canonical(member.result_type.get_canonical().spelling),
                                "arguments": [canonical(a.spelling) for a in function.argument_types()]})
        if not protected_destructor:
            raise ValueError(f"Declare a protected non-virtual interface destructor: {name}")
        parent_specs = [b for b in cursor.get_children() if b.kind == ci.CursorKind.CXX_BASE_SPECIFIER]
        parents = bases(cursor)
        if any(b.get_usr() not in interfaces for b in parents):
            raise ValueError(f"Interface bases must also be marked contracts: {name}")
        value = {"name": name, "bases": [{"contract": contract(b),
                                          "virtual": ci.conf.lib.clang_isVirtualBase(spec),
                                          "access": spec.access_specifier.name}
                                         for b, spec in zip(parents, parent_specs)], "methods": methods}
        contracts[name] = value
        return value

    all_entries = {}
    for cursor in interfaces.values():
        value = contract(cursor)
        # The qualified name identifies the interface. Compare the full
        # contract separately when validating dependencies or a release.
        name = value["name"]
        if name in all_entries:
            raise ValueError(f"Duplicate interface declaration: {name} after namespace normalization")
        all_entries[name] = {"id": str(uuid.uuid5(NAMESPACE, name)), "contract": value}
    owned = {qualified(c): all_entries[qualified(c)] for c in interfaces.values()
             if Path(c.location.file.name).resolve().is_relative_to(root)}

    def implemented(cursor, visiting=None):
        visiting = set() if visiting is None else visiting
        usr = cursor.get_usr()
        if usr in visiting:
            return set()
        found = {qualified(cursor)} if usr in interfaces else set()
        for base in bases(cursor):
            found |= implemented(base, visiting | {usr})
        return found

    def dispatch_bases(cursor):
        name = qualified(cursor)
        if name in ("Dali::BaseObject", "Dali::CustomActorImpl"):
            return {name}
        return {target for base in bases(cursor) for target in dispatch_bases(base)}

    checks = []
    providers = []
    for usr, cursor in records.items():
        if usr in interfaces or not Path(cursor.location.file.name).resolve().is_relative_to(root):
            continue
        supported = implemented(cursor)
        if not supported:
            continue
        name = qualified(cursor)
        targets = dispatch_bases(cursor)
        if len(targets) != 1:
            raise ValueError(f"Interface implementation must derive from BaseObject or CustomActorImpl: {name}")
        target = targets.pop()
        if "<anonymous>" in name or cursor.kind == ci.CursorKind.CLASS_TEMPLATE:
            raise ValueError(f"Provider must be a named class in a supplied header: {name}")
        # An abstract base can resolve a concrete instance owned by
        # an application. Only suppress resolvers already emitted by this module.
        inherited = set()
        for base in bases(cursor):
            if (base.get_usr() in records and base.get_usr() not in interfaces
                    and Path(base.location.file.name).resolve().is_relative_to(root)):
                inherited.update(implemented(base))
        for interface in supported:
            # Check the cast even for inherited contracts (e.g. diamonds).
            checks.append((name, interface))
            if interface not in inherited:
                providers.append((name, interface, target))
    providers.sort()

    generated_headers = {}
    for cursor in interfaces.values():
        name = qualified(cursor)
        if name not in owned:
            continue
        relative = Path(cursor.location.file.name).resolve().relative_to(root)
        relative = relative.with_suffix(".generated.h")
        generated_headers.setdefault(relative.as_posix(), []).append(name)
    includes = sorted({Path(i.include.name).resolve() for i in unit.get_includes()})
    return {"entries": all_entries, "owned": sorted(owned), "providers": providers,
            "checks": sorted(checks), "headers": generated_headers}, includes


def checked_path(root, relative):
    path = (root / relative).resolve()
    path.relative_to(root)
    return path


def validate(args, manifest, all_entries):
    owned = manifest["interfaces"]
    if args.baseline:
        released = json.loads(Path(args.baseline).read_text())
        if released["schema"] != SCHEMA or released["module"] != args.module:
            raise ValueError(f"Incorrect release baseline: {args.baseline}")
        # A disabled module publishes no IDs. Never substitute unverified
        # baseline IDs for a scan or mark a released interface as removed.
        for name, entry in released["interfaces"].items():
            if args.no_providers:
                continue
            # Most contracts have one portable entry. Only contracts whose
            # canonical types vary by ABI need explicit target entries.
            if "by_target" in entry:
                target = manifest["target"]
                if target not in entry["by_target"]:
                    raise ValueError(f"Missing release baseline for {name} on {target}")
                entry = entry["by_target"][target]
            if name not in owned or owned[name] != entry:
                raise ValueError(f"Released interface changed or removed: {name}")
    # A qualified name has one declaring module, even when two declarations
    # have identical methods. Other modules can implement the shared header.
    owners = dict.fromkeys(owned, args.module)
    dependencies = {}
    for path in args.dependency:
        data = json.loads(Path(path).read_text())
        if data["schema"] != SCHEMA:
            raise ValueError(f"Unsupported dependency schema: {path}")
        for name, entry in data["interfaces"].items():
            owner = owners.setdefault(name, data["module"])
            if name in owned or owner != data["module"]:
                raise ValueError(f"Duplicate interface declaration: {name} in {owner} and {data['module']}. "
                                 "Include the declaring module's header instead of redeclaring the interface")
            entry = {key: entry[key] for key in ("id", "contract")}
            if name in dependencies and dependencies[name] != entry:
                raise ValueError(f"Conflicting dependency contract: {name}")
            dependencies[name] = entry
    for name, entry in all_entries.items():
        if name not in owned:
            if name not in dependencies:
                raise ValueError(f"Missing installed dependency manifest for {name}")
            if entry != dependencies[name]:
                raise ValueError(f"Dependency UUID/contract mismatch: {name}")


def generate(args):
    root = Path(args.source_root).resolve()
    output = Path(args.output_dir).resolve()
    headers = [Path(h).resolve() for h in args.header]
    if not args.target and args.compiler_driver != "msvc":
        args.target = subprocess.check_output([args.compiler, *args.compiler_command_arg, "-dumpmachine"],
                                              text=True).strip()
    if not args.target:
        raise ValueError("MSVC generation requires --target and --msvc-version from CMake")
    target = target_name(args.target, args.compiler_arg + args.clang_arg)
    if headers and not args.no_providers:
        result, includes = scan(args, root, output, headers)
    else:
        result = {"entries": {}, "owned": [], "providers": [], "checks": [], "headers": {}}
        includes = []
        if args.no_providers:
            # Keep declaration headers includable without inventing UUIDs.
            # Replace any specializations left by a previous enabled build.
            result["headers"] = {path: [] for path in args.empty_header}
            headers = []
    all_entries = result["entries"]
    owned = {name: all_entries[name] for name in result["owned"]}
    providers = result["providers"]
    generated_headers = result["headers"]
    manifest = {"schema": SCHEMA, "module": args.module, "target": target, "interfaces": owned}
    validate(args, manifest, all_entries)
    for relative in generated_headers:
        if not relative.endswith(".generated.h"):
            raise ValueError(f"Invalid generated header: {relative}")
        checked_path(output / "include", relative)
    # Remove obsolete generated declarations after a header is removed or loses
    # its tag, so incremental builds cannot accidentally use stale UUID metadata.
    expected = {output / "include" / relative for relative in generated_headers}
    for stale in (output / "include").rglob("*.generated.h"):
        if stale not in expected:
            stale.unlink()
    for relative, names in generated_headers.items():
        if not names:
            write_if_changed(output / "include" / relative, GENERATED_LICENSE +
                             "// Query interface metadata unavailable for this build.\n"
                             "#pragma once\n#include <dali/public-api/object/query-interface.h>\n")
            continue
        lines = [GENERATED_LICENSE, "// Generated by dali-query-interface-generator. Do not edit.", "#pragma once",
                 "#include <dali/public-api/object/query-interface.h>", "/// @cond internal",
                 "namespace DALI_NAMESPACE", "{"]
        for name in sorted(names):
            lines += ["template<>",
                      f"inline constexpr auto InterfacePtr<{cpp_name(name)}>::GetInterfaceId() -> InterfaceId",
                      "{", "  return {" + uuid_initializer(owned[name]) + "};", "}"]
        lines += ["}", "/// @endcond", ""]
        write_if_changed(output / "include" / relative, "\n".join(lines))

    lines = [GENERATED_LICENSE, "// Generated by dali-query-interface-generator. Do not edit.",
             "#include <dali/integration-api/interface-registration.h>", "#include <type_traits>"]
    lines += [f'#include "{h.relative_to(root).as_posix()}"' for h in headers]
    lines += ["namespace", "{"]
    for implementation, interface in result["checks"]:
        impl, iface = cpp_name(implementation), cpp_name(interface)
        lines += [f"static_assert(std::is_convertible<{impl}*, {iface}*>::value,",
                  '              "Ambiguous or inaccessible query interface inheritance");']
    for i, (implementation, interface, base) in enumerate(providers):
        impl, iface = cpp_name(implementation), cpp_name(interface)
        lines += [f"void* Resolve{i}({cpp_name(base)}& object)", "{",
                  f"  auto* implementation = dynamic_cast<{impl}*>(&object);",
                  f"  return implementation ? static_cast<{iface}*>(implementation) : nullptr;", "}",
                  f"::DALI_NAMESPACE::Integration::InterfaceRegistration registration{i}(",
                  f"  {uuid_initializer(all_entries[interface])}, &Resolve{i});"]
    lines += ["}", ""]
    write_if_changed(output / "providers.cpp", "\n".join(lines))
    write_if_changed(output / "interfaces.json", json.dumps(manifest, indent=2, sort_keys=True) + "\n")
    write_if_changed(output / "providers.json", json.dumps(
        {"module": args.module, "providers": [{"implementation": p, "interface": i,
          "id": all_entries[i]["id"]} for p, i, _ in providers]}, indent=2, sort_keys=True) + "\n")
    if args.depfile:
        escape = lambda p: str(p).replace("\\", "/").replace(" ", "\\ ").replace("#", "\\#")
        write_if_changed(Path(args.depfile), escape(output / "stamp") + ": " + " ".join(map(escape, includes)) + "\n")
    (output / "stamp").touch()
    print(f"{args.module}: {len(owned)} interfaces, {len(providers)} generated providers")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check-environment", action="store_true", help="Check Python, bindings and libclang without generating files")
    for name in ("source-root", "output-dir", "module"):
        parser.add_argument("--" + name)
    parser.add_argument("--header", action="append", default=[])
    parser.add_argument("--include", action="append", default=[])
    parser.add_argument("--define", action="append", default=[])
    parser.add_argument("--clang-arg", action="append", default=[])
    parser.add_argument("--dependency", action="append", default=[])
    parser.add_argument("--compiler", default="c++")
    parser.add_argument("--compiler-command-arg", action="append", default=[],
                        help="Fixed argument of the native compiler command, in invocation order")
    parser.add_argument("--compiler-driver", choices=("gcc", "msvc"), default="gcc")
    parser.add_argument("--msvc-version")
    parser.add_argument("--system-include", action="append", default=[])
    parser.add_argument("--compiler-arg", action="append", default=[])
    parser.add_argument("--target", help="AST target triple; defaults to the configured compiler target")
    parser.add_argument("--libclang")
    parser.add_argument("--compile-option", action="append", default=[])
    parser.add_argument("--baseline", help="Previous release manifest for this module")
    parser.add_argument("--no-providers", action="store_true",
                        help="Emit empty metadata when CMake cannot load the scanner")
    parser.add_argument("--empty-header", action="append", default=[],
                        help="Declaration include path needed in a build without providers")
    parser.add_argument("--depfile")
    try:
        args = parser.parse_args()
        if args.check_environment:
            ci, version = load_clang(args.libclang)
            print(f"Query interface tools: Python {sys.executable}; bindings {ci.__file__}; "
                  f"library {ci.Config().get_filename()}; {version}")
        else:
            if not all((args.source_root, args.output_dir, args.module)):
                parser.error("--source-root, --output-dir and --module are required for generation")
            generate(args)
    except ClangUnavailable as error:
        print(f"query-interface-generator: {error}", file=sys.stderr)
        return 3  # Only this status from --check-environment permits a fallback.
    except Exception as error:
        print(f"query-interface-generator: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
