# Query interface generation

`DaliQueryInterfaces.cmake` and `scripts/dali-query-interface-generator.py`
are the shared SDK implementation. Downstream libraries and apps reuse them;
they do not fork the generator or maintain interface UUID/cast lists.

The CMake helper and generator ship in `dali3-integration-devel`.
Applications that only query installed interfaces use `dali3-devel` and
the relevant SDK headers. They need no generator or Clang at runtime.

Empty modules use Python 3 to emit their manifests. Scanning declarations
or implementations requires Python 3.9+, matching Clang Python bindings
and libclang 10+, a GCC/Clang or MSVC C++17 toolchain and RTTI.
For Ubuntu/CI, `build/scripts/setup-query-interface-tools.sh /path/to/tools`
installs the pinned binding/native-library pair in a private Python environment.
It requires Python's venv/pip support; see the repository README. Export
`DALI_QUERY_INTERFACE_PYTHON=/path/to/tools/bin/python` or pass that CMake
variable explicitly. Otherwise the helper uses `Python3_EXECUTABLE`.
When scanning, CMake checks the selected interpreter, binding, native library and AST API at
configure time, reporting their paths. `DALI_QUERY_INTERFACE_LIBCLANG_FILE`
selects an explicit native library, and the CLI accepts `--libclang`.
`--check-environment` performs the same check without generating files.
Library selection respects the binding's own packaged/versioned library; it
does not select an arbitrary highest LLVM version. No pip/network bootstrap runs
inside the build.
On Windows, run `build/scripts/setup-query-interface-tools.ps1 -ToolsDirectory
C:/path/to/tools` with Python 3.9+; it selects a private interpreter and matching
LLVM 20 bindings/library for current VS 2022 headers. The SDK's separate Python
selection is preserved. The MSVC driver receives the target architecture,
compiler version, SDK include directories, forced includes and runtime options
from CMake and the Visual Studio developer environment.

The AST driver uses the configured compiler's target, system include paths and
ABI switches (including `-m*`, defines and sysroot). Supply additional options
through `CLANG_ARGS` when the compiler uses target-specific settings elsewhere.
Linux vendor names are normalized, so Ubuntu and Tizen builds with the same ABI
produce the same current-build metadata. Target names and compiler flags do
not salt UUIDs. The release process below preserves published IDs.

The core pkg-config file exposes `query_interface_generator`,
`query_interface_cmake`, and `query_interface_manifest`. Core's optional
CMake package also exports `<core>_QUERY_INTERFACE_CMAKE` and
`<core>_QUERY_INTERFACE_MANIFEST`. Adaptor and UI export their own manifest
locations through pkg-config and their optional CMake packages.

```cmake
pkg_get_variable(_module dali3-core query_interface_cmake)
pkg_get_variable(_core_manifest dali3-core query_interface_manifest)
include("${_module}")
dali_generate_query_interfaces(
  TARGET my-library
  SOURCE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}"
  HEADER_DIRS include src
  INTERFACE_DIRS include/interfaces
  HEADER_LIST query-interface-headers.list
  DEPENDENCY_MANIFESTS "${_core_manifest}"
  INSTALL_INCLUDE_DIR include
  INSTALL_MANIFEST_DIR share/my-library)
```

Pass the manifests of the target SDK modules to `DEPENDENCY_MANIFESTS`.
The generator rejects a local declaration that reuses a dependency's
qualified interface name, even if the methods match. It also rejects two
dependencies that claim the same name. To implement an existing interface,
include its public header and list your implementation header in
`HEADER_LIST`. A module can provide several implementations of one interface.
Checks cover only the declarations in the scan and the supplied manifests.

`INTERFACE_DIRS` discovers declaration headers automatically.
`INTERFACE_HEADERS` accepts an explicit list of declaration headers, with
relative paths resolved from `SOURCE_ROOT`. Core takes this list from the
`public-api/interfaces/` entries in `dali/public-api/file.list`. Add the
public declaration there when introducing a core interface. The build
installs its generated header separately.

`HEADER_LIST`
is a plain text file with implementation header paths relative to `SOURCE_ROOT`,
one per line. Blank lines and `#` comments are allowed. For example:

```text
# Existing implementation; add it once, not once per interface.
src/my-impl.h
```

A module's CMake integration is configured once. Developers add a tagged
interface in a declaration directory, implement it, and add a new implementation
header to the list. UUIDs, supported interfaces and casts are discovered from
the AST, not maintained in the list. Inherited implementations are discovered
too. An empty list/declaration directory is valid. Missing listed files fail
with the list path and header name; remove the entry when deleting its header.
For platform alternatives, list a private umbrella header using the target's
preprocessor guards. Do not include inactive backend headers unconditionally.

`HEADER_DIRS` limits dependency/output discovery and defaults to `SOURCE_ROOT`.
List edits and added/deleted declaration files trigger CMake reconfiguration.
Existing header edits also update the generated-header outputs. The generator
removes obsolete generated headers from its output directory. An installed prefix
may still contain files from an older SDK: validate clean SDK installs when
removing public interfaces.
Only named, non-template implementation classes defined in accessible headers
are supported. Derive from the interface directly in such a class. A template
that inherits an interface through a type parameter can hide its base from
libclang. The generator diagnoses this pattern when it encounters the
specialization. Anonymous/private classes and cpp-local implementations should
be moved to a private header in the list. A provider derives from `BaseObject` or `CustomActorImpl`. A query retains
the owning handle. A scanned abstract base can supply a resolver for a
concrete subclass defined in an application. Within a module, subclasses
reuse inherited resolvers. Ambiguous casts still fail compilation.

An interface declaration uses `class DALI_QUERY_INTERFACE IName`, public
pure virtual methods, no data members, and an explicit protected non-virtual
destructor. Include `path/name.generated.h` after the declaration, guarded by
`#ifndef DALI_QUERY_INTERFACE_GENERATOR`. Tagged interface inheritance is
supported; inaccessible or ambiguous implementation casts fail compilation.

The helper forwards target include directories, definitions and preprocessing
options such as `-D`, `-U`, `-I`, `-isystem` and `-include` to Clang.
Explicit additional AST options can be supplied with `CLANG_ARGS`. This is not
an automatic translation of arbitrary compiler-specific CXX flags.

The build writes `providers.cpp`, `interfaces.json`, `providers.json`, generated
interface headers and a depfile under `query-interfaces/<target>`. The custom
target orders generation before compilation, including parallel builds.
Generated files are rewritten only when content changes. Shared libraries and
executables link provider registrations directly as translation units. Static
library builds still generate and install interface headers and manifests.
The generated registration unit is not part of the archive, so a provider
available only through that archive is not registered automatically.

ID schema 1 computes UUIDv5 from the UTF-8 fully qualified interface name
in the fixed DALi UUID namespace. The leading `Tizen::Dali::` prefix maps to
`Dali::`. For example, `Dali::IPlayback` and `Tizen::Dali::IPlayback` share
an ID, while `Dali::Ui::IPlayback` has a different ID. Reserve each name for
one interface across modules. The UUID stays the same across target ABIs
and edits to methods or base interfaces.

The manifest records the interface contract separately. It includes the
base interfaces and the ordered signatures of public pure virtual methods,
including conversion operators. Canonical function types ignore top-level
qualifiers on value parameters and preserve qualifiers on a pointee or
a referenced object.

### Published interfaces and source packages

Core, adaptor and UI generate and install the current
`share/<module>/query-interfaces.json` without requiring a previous release.
Development builds allow edits to unpublished interfaces. Rebuild providers
and consumers together after an incompatible edit. Runtime lookup uses
the UUID alone, so matching IDs do not guarantee ABI compatibility.
The scanner compares both IDs and contracts against installed dependency
manifests. Keep a published interface unchanged and give its successor
a new qualified name.

Release validation can supply a published manifest explicitly using the
CMake helper's `BASELINE` argument or the generator's `--baseline` option.
Use the last officially published SDK for the same module, target ABI and
compatibility line. Only scanned builds can serve as release references.
A scan rejects removed interfaces, changed contracts and changed IDs, and
allows additions. Continue running platform ABI checks for layout changes.

Prefer fixed-width types such as `int32_t` and `uint32_t` for 32-bit values.
If a contract and ID match on all targets, copy the single `{id, contract}`
entry. If canonical types differ (for example, `size_t` or `int64_t`), use
`interfaces[name].by_target` for that interface. Each key is the exact
`target` from a generated manifest and each value is the complete
`interfaces[name]` from that manifest. A scan fails if the active target
has no entry. Target names never enter the UUID calculation.

### Building with optional scanner tools

CMake checks for the scanner only when a module has input headers.
If the Python bindings or native library are missing, incompatible or too
old, configuration warns and the module builds without registrations.
Its manifest contains no interfaces. Empty generated headers allow the
declarations to compile without assigning unverified IDs. A consumer
compiling a query needs an SDK built with the scanner. An existing app
built with such an SDK receives an empty `InterfacePtr` when its runtime
has no provider for that object and ID.

An application can generate its own independent interfaces with a scanner
on its build host even when core has no registrations. Keep scanned headers
focused on their dependencies. Including a declaration from an unscanned SDK
module, even through an umbrella header, requires the missing dependency
metadata and stops generation.

Reconfigure and rebuild after installing the tools. Installing them on a
device cannot change an already built library. The scanner always reads
the current headers. Parse errors, invalid declarations and failed
contract checks still stop a scan. Builds without tools cannot check
declarations against a release baseline. Use
`-DDALI_QUERY_INTERFACE_REQUIRED=ON` in release validation to require
the scanner for modules with inputs.

On Tizen 10 and later, the RPM specs request the scanner packages in the
GBS build root and require the scanner for modules with inputs. Earlier
releases use CMake's automatic detection by default. Once the matching
packages are available, add `--define '_with_query_interface_scan 1'`
to `gbs build` to request them and require the scanner on those releases.

The standard desktop tools remain pinned to tested versions. Recent
MSVC headers may need a newer Clang than the minimum.

### Runtime behavior

The runtime registry is independent of DALi TypeRegistry. Generated resolvers
use dynamic_cast to identify the implementation and static_cast to obtain the
adjusted interface subobject. Object resolvers run on the owner. Custom
implementation resolvers run only on the Impl of a custom actor. Conflicting
matches log the interface ID and return an empty pointer. An unsupported
query returns an empty pointer without a diagnostic. Queries retain an
immutable resolver list while callbacks run outside the registry lock. Object calls
retain DALi's event-thread rules. Module unload while objects/queries exist is
unsupported. There is no per-object cached interface pointer or factory API.

Run the generator regression tests with:

```sh
python3 automated-tests/scripts/test-query-interface-generator.py
```

Playback and the native demonstration live in separate patches.
Core tests generate their own interfaces and providers. The public UTC build
requires the scanner at configure time even if the library has no interfaces.

The development RPMs package their modules' manifests and public headers.
The core integration development RPM also supplies the registration API
included by generated provider code, the generator and its CMake helper.
