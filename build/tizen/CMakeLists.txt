CMAKE_MINIMUM_REQUIRED(VERSION 3.8.2)
CMAKE_POLICY(SET CMP0012 NEW) # Prevent dereferencing of OFF/ON as variables
IF(POLICY CMP0177)
  CMAKE_POLICY(SET CMP0177 NEW) # install() DESTINATION paths are normalized.
ENDIF()

# API major version (Not DALi release version). It names the library, the
# pkg-config file and the CMake package (dali<major>-core) and the install
# layout (include/dali<major>, dali<major>-<tool>): everything this line
# installs carries the major, so it can sit beside a DALi 2.x installed from
# its own source. The 2.x names themselves are available as links through
# DALI_LEGACY_ALIASES (see dali-legacy-aliases.cmake).
SET(DALI_API_MAJOR 3)
SET(name "dali${DALI_API_MAJOR}-core")
SET(DALI_INCLUDE_SUBDIR "dali${DALI_API_MAJOR}")
SET(DALI_TOOL_PREFIX "dali${DALI_API_MAJOR}-")
SET(DALI_EXPORT_INCLUDE_DIR "include/${DALI_INCLUDE_SUBDIR}")
INCLUDE(${CMAKE_CURRENT_SOURCE_DIR}/dali-legacy-aliases.cmake)

SET(CMAKE_C_STANDARD 99)
SET(CMAKE_CXX_STANDARD 17)
PROJECT(${name})
# Enable shadow errors for GNU builds; validate other compilers separately.
IF(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  ADD_COMPILE_OPTIONS(-Werror=shadow)
ENDIF()

SET(PKG_NAME ${name})

SET(GCC_COMPILER_VERSION_REQUIRED "6")
IF(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  IF(CMAKE_CXX_COMPILER_VERSION VERSION_LESS GCC_COMPILER_VERSION_REQUIRED)
    MESSAGE(FATAL_ERROR "The GCC required compiler version is " ${GCC_COMPILER_VERSION_REQUIRED})
  ENDIF()
ENDIF()

# API VERSION (Not DALi release version)
SET(${name}_VERSION_MAJOR ${DALI_API_MAJOR})
SET(${name}_VERSION_MINOR 0)
SET(${name}_VERSION_PATCH 0)
SET(${name}_VERSION ${${name}_VERSION_MAJOR}.${${name}_VERSION_MINOR}.${${name}_VERSION_PATCH})

SET(DALI_VERSION ${${name}_VERSION} )

# Define options to CMake

OPTION(ENABLE_EXPORTALL      "Enable Export all symbols" OFF)
OPTION(ENABLE_DEBUG          "Enable Debug" OFF)
OPTION(ENABLE_BACKTRACE      "Enable Backtrace" OFF)
OPTION(ENABLE_LOCK_BACKTRACE "Enable" OFF)
OPTION(ENABLE_COVERAGE       "Coverage" OFF)
OPTION(ENABLE_TRACE          "Enable Trace" OFF)
OPTION(ENABLE_PKG_CONFIGURE  "Use pkgconfig" ON)
OPTION(ENABLE_LINK_TEST      "Enable the link test" ON)
OPTION(ENABLE_LOW_SPEC_MEMORY_MANAGEMENT "Enable Memory management for low spec devices" OFF)
OPTION(ENABLE_GPU_MEMORY_PROFILE "Enable GPU memory profiling by default when the environment variable is unset" OFF)
OPTION(ENABLE_TIZEN_NAMESPACE "Publish DALi under the Tizen top level namespace" OFF)

IF( WIN32 ) # WIN32 includes x64 as well according to the cmake doc.
  IF(STATIC)
    MESSAGE(FATAL_ERROR "Static Windows builds are not supported: the public ABI currently uses dllimport/dllexport")
  ENDIF()
  FIND_PACKAGE( dali-windows-dependencies CONFIG REQUIRED )
  GET_TARGET_PROPERTY(DALI_WINDOWS_DEPENDENCIES_INCLUDE_DIRS
    dali-windows-dependencies::dali-windows-dependencies
    INTERFACE_INCLUDE_DIRECTORIES)
  LIST(GET DALI_WINDOWS_DEPENDENCIES_INCLUDE_DIRS 0 DALI_WINDOWS_DEPENDENCIES_INCLUDE_DIR)
ENDIF()

SET( VCPKG_INCLUDE_DIR "${_VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/include")

# Set up compiler definitions

IF(CMAKE_BUILD_TYPE MATCHES Debug)
  SET( ENABLE_DEBUG ON )
ENDIF()

IF( ENABLE_DEBUG )
  MESSAGE( STATUS "CMAKE_BUILD_TYPE: " Debug )
  ADD_DEFINITIONS( "-DDEBUG_ENABLED" )
  SET( ENABLE_EXPORTALL ON )
ELSE()
  MESSAGE( STATUS "CMAKE_BUILD_TYPE: " Release )
ENDIF()

IF( WIN32 ) # WIN32 includes x64 as well according to the cmake doc.
ELSEIF( UNIX )

  IF( NOT ${ENABLE_EXPORTALL} )
    ADD_DEFINITIONS( "-DHIDE_DALI_INTERNALS" )
  ENDIF()

  ADD_DEFINITIONS(-DPIC -DSTDC_HEADERS)

  IF("${ARCH}" STREQUAL "arm")
    ADD_DEFINITIONS("-DTARGET")
  ENDIF()

ENDIF()

IF( ENABLE_BACKTRACE OR ENABLE_LOCK_BACKTRACE )
  ADD_DEFINITIONS( "-DBACKTRACE_ENABLED" )
ENDIF()

IF( ENABLE_LOCK_BACKTRACE )
  ADD_DEFINITIONS( "-DLOCK_BACKTRACE_ENABLED" )
ENDIF()

IF( ENABLE_TRACE )
  ADD_DEFINITIONS("-DTRACE_ENABLED")
ENDIF()

IF( ENABLE_LOW_SPEC_MEMORY_MANAGEMENT )
  ADD_DEFINITIONS("-DLOW_SPEC_MEMORY_MANAGEMENT_ENABLED")
ENDIF()

IF( ENABLE_GPU_MEMORY_PROFILE )
  ADD_DEFINITIONS("-DGPU_MEMORY_PROFILE_ENABLED")
ENDIF()


# Deployment folder should come from spec file or command line:
SET( PREFIX ${CMAKE_INSTALL_PREFIX})
SET( EXEC_PREFIX ${CMAKE_INSTALL_PREFIX})

# from root/build/tizen, get back to root
SET(ROOT_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../..)

# Make sure the path is absolute
GET_FILENAME_COMPONENT(ROOT_SRC_DIR ${ROOT_SRC_DIR} ABSOLUTE)

# Set up the include dir
SET( INCLUDE_DIR $ENV{includedir} )
IF( NOT INCLUDE_DIR )
  SET( INCLUDE_DIR ${CMAKE_INSTALL_INCLUDEDIR} )
ENDIF()
IF( NOT INCLUDE_DIR )
  SET( INCLUDE_DIR ${PREFIX}/include )
ENDIF()
SET( INCLUDE_DIR ${INCLUDE_DIR}/${DALI_INCLUDE_SUBDIR} )

# Set up the lib dir
SET( LIB_DIR $ENV{libdir} )
IF( NOT LIB_DIR )
  SET( LIB_DIR ${CMAKE_INSTALL_LIBDIR} )
ENDIF()
IF( NOT LIB_DIR )
  SET( LIB_DIR ${PREFIX}/lib )
ENDIF()

# Set up the bin dir
SET( BIN_DIR $ENV{bindir} )
IF( NOT BIN_DIR )
  SET( BIN_DIR ${CMAKE_INSTALL_BINDIR} )
ENDIF()
IF( NOT BIN_DIR )
  SET( BIN_DIR ${PREFIX}/bin )
ENDIF()

SET(QUERY_INTERFACE_GENERATOR_NAME ${DALI_TOOL_PREFIX}query-interface-generator)
GET_FILENAME_COMPONENT(TOOL_INSTALL_DIR "${BIN_DIR}" ABSOLUTE BASE_DIR "${PREFIX}")
FILE(RELATIVE_PATH QUERY_INTERFACE_GENERATOR_RELATIVE_PATH "${PREFIX}/share/${name}"
     "${TOOL_INSTALL_DIR}/${QUERY_INTERFACE_GENERATOR_NAME}")

IF( ENABLE_PKG_CONFIGURE )
  # Configure the pkg-config file
  # Requires the following variables to be setup:
  # @PREFIX@ @EXEC_PREFIX@ @DALI_VERSION@ @LIB_DIR@ @DEV_INCLUDE_PATH@
  SET( DEV_INCLUDE_PATH ${INCLUDE_DIR} )
  SET( INVOKE_METHOD_GENERATOR_NAME ${DALI_TOOL_PREFIX}invoke-method-generator )
  SET( ABI_TYPE_DESIGN_CHECK_NAME ${DALI_TOOL_PREFIX}check-abi-safe-type-design )
  SET( CORE_PKG_CFG_FILE ${CMAKE_CURRENT_SOURCE_DIR}/${name}.pc )
  CONFIGURE_FILE( ${CMAKE_CURRENT_SOURCE_DIR}/dali-core.pc.in ${CORE_PKG_CFG_FILE} @ONLY )
ENDIF()

IF( WIN32 ) # WIN32 includes x64 as well according to the cmake doc.

  # Use /Z7 (debug info embedded in .obj) instead of /Zi (shared .pdb) to avoid
  # fatal error C1090: PDB API call failed during parallel compilation.
  # Replace /Zi in CMake's default debug flags to avoid D9025 warning.
  STRING(REPLACE "/Zi" "/Z7" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
  STRING(REPLACE "/Zi" "/Z7" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
  ADD_COMPILE_OPTIONS( /W3 /WX )                       # Treat all level 3 warnings as errors.
  ADD_COMPILE_OPTIONS( /FI "${DALI_WINDOWS_DEPENDENCIES_INCLUDE_DIR}/dali-windows-dependencies.h" ) # Adds missing definitions.
  ADD_COMPILE_OPTIONS( /vmg )                           # Avoids a 'reinterpret_cast' compile error while compiling signals and callbacks.
  ADD_COMPILE_OPTIONS( /wd4251 )                        # Ignores warning C4251: "'identifier' : class 'type' needs to have dll-interface to be used by clients of class 'type2'"
  ADD_COMPILE_OPTIONS( /utf-8 )                         # Source files are UTF-8; avoids warning C4819 under non-UTF8 system code pages.

ELSEIF( UNIX )

  INCLUDE(CheckCXXCompilerFlag)

  # Set up compiler flags and warnings
  ADD_COMPILE_OPTIONS( -Wnon-virtual-dtor -Woverloaded-virtual -Wold-style-cast )

  # TODO: Clang is a lot more strict with warnings, we should address
  # those issues at some point.
  IF( NOT ${CMAKE_CXX_COMPILER_ID} MATCHES "Clang" )
    ADD_COMPILE_OPTIONS( -Werror )
  ENDIF()

  ADD_COMPILE_OPTIONS( -Wall -Wextra -Wno-unused-parameter -Wfloat-equal )
  CHECK_CXX_COMPILER_FLAG(-Wno-class-memaccess HAVE_NO_CLASS_MEMACCESS)
  IF (HAVE_NO_CLASS_MEMACCESS)
    ADD_COMPILE_OPTIONS( -Wno-class-memaccess )
  ENDIF()

  CHECK_CXX_COMPILER_FLAG(-Wno-cast-function-type HAVE_NO_CAST_FUNCTION_TYPE)
  IF (HAVE_NO_CAST_FUNCTION_TYPE)
    ADD_COMPILE_OPTIONS( -Wno-cast-function-type )
  ENDIF()

  CHECK_CXX_COMPILER_FLAG(-Wno-unused-result HAVE_NO_UNUSED_RESULT)
  IF (HAVE_NO_UNUSED_RESULT)
    ADD_COMPILE_OPTIONS( -Wno-unused-result )
  ENDIF()

  IF( ENABLE_COVERAGE OR "$ENV{CXXFLAGS}" MATCHES --coverage )
    ADD_COMPILE_OPTIONS( --coverage )
    SET(ENABLE_COVERAGE ON)
    SET(COVERAGE --coverage)
  ENDIF()

  IF( NOT ${ENABLE_EXPORTALL} )
    ADD_COMPILE_OPTIONS( "-fvisibility=hidden" )
  ENDIF()

ENDIF()

INCLUDE_DIRECTORIES(
  ${ROOT_SRC_DIR}
  ${VCPKG_INCLUDE_DIR}
  ${INCLUDE_DIR}
)

SET(SOURCE_DIR "${ROOT_SRC_DIR}/dali")
SET(PACKAGE_DOXY_SRC_DIR "${ROOT_SRC_DIR}/doc")

SET(SOURCES "")

# could use INCLUDE to get the source lists a different way;
# would then need to specify a build folder somehow...
INCLUDE( ${ROOT_SRC_DIR}/dali/internal/file.list )
INCLUDE( ${ROOT_SRC_DIR}/dali/integration-api/file.list )
INCLUDE( ${ROOT_SRC_DIR}/dali/public-api/file.list )
INCLUDE( ${ROOT_SRC_DIR}/dali/devel-api/file.list )
INCLUDE( ${ROOT_SRC_DIR}/dali/graphics-api/file.list )
IF( WIN32 )
  INCLUDE( ${ROOT_SRC_DIR}/dali/internal/file-windows.list )
ELSEIF( UNIX )
  INCLUDE( ${ROOT_SRC_DIR}/dali/internal/file-unix.list )
ENDIF()
INCLUDE( ${ROOT_SRC_DIR}/doc/file.list )

# Generate the header that names the top level namespace. When
# ENABLE_TIZEN_NAMESPACE is on, DALi is published as Tizen::Dali. The value is
# baked into the installed header so that an application cannot disagree with
# the library it links against.
#
# The header is generated next to its template in the source tree, not in the
# build directory, so that editors and other source based tooling resolve it
# without knowing the build layout. It is generated, so it is in .gitignore.
# Two build trees configured with different values share this one file: the
# last CMake configure wins, so reconfigure before building the other one.
IF( ENABLE_TIZEN_NAMESPACE )
  SET( DALI_TIZEN_NAMESPACE_VALUE 1 )
ELSE()
  SET( DALI_TIZEN_NAMESPACE_VALUE 0 )
ENDIF()
CONFIGURE_FILE(
  ${public_api_namespace_header_template}
  ${public_api_namespace_header}
  @ONLY )

OPTION(ENABLE_INVOKE_METHOD_WRAPPERS "Generate InvokeMethod wrappers for exported public API handle methods" ON)

SET(INVOKE_METHOD_GENERATOR ${ROOT_SRC_DIR}/scripts/dali-invoke-method-generator.py)
SET(INVOKE_METHOD_GENERATED_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated/invoke-method)
SET(INVOKE_METHOD_PUBLIC_API_CPP ${INVOKE_METHOD_GENERATED_DIR}/public-api-invoke-methods.cpp)
FILE(GLOB_RECURSE INVOKE_METHOD_PUBLIC_API_HEADERS CONFIGURE_DEPENDS ${ROOT_SRC_DIR}/dali/public-api/*.h)

IF(ENABLE_INVOKE_METHOD_WRAPPERS)
  FIND_PACKAGE(Python3 COMPONENTS Interpreter REQUIRED)
  FILE(GLOB_RECURSE INVOKE_METHOD_REGISTRATION_SCAN_FILES CONFIGURE_DEPENDS
       ${ROOT_SRC_DIR}/dali/*.cpp
       ${ROOT_SRC_DIR}/dali/*.h
       ${ROOT_SRC_DIR}/dali/*.hpp)

  ADD_CUSTOM_COMMAND(
    OUTPUT ${INVOKE_METHOD_PUBLIC_API_CPP}
    COMMAND ${Python3_EXECUTABLE} ${INVOKE_METHOD_GENERATOR}
            --scan-root ${ROOT_SRC_DIR}/dali/public-api
            --include-prefix dali/public-api
            --namespace Dali
            --auto-export-api DALI_CORE_API
            --registration-scan-root ${ROOT_SRC_DIR}/dali
            --output ${INVOKE_METHOD_PUBLIC_API_CPP}
    DEPENDS ${INVOKE_METHOD_GENERATOR}
            ${INVOKE_METHOD_PUBLIC_API_HEADERS}
            ${INVOKE_METHOD_REGISTRATION_SCAN_FILES}
    COMMENT "Generating DALi invoke-method wrappers for exported core public API"
    VERBATIM
  )

  LIST(APPEND SOURCES ${INVOKE_METHOD_PUBLIC_API_CPP})
ENDIF()

SET(LIBTYPE SHARED)
IF(STATIC)
  SET(LIBTYPE STATIC)
ENDIF()

ADD_LIBRARY( ${name} ${LIBTYPE} ${SOURCES} )
IF(WIN32 AND NOT STATIC)
  # dllexport belongs only to the core DLL. Consumers and linker tests must
  # see the public declarations as dllimport.
  TARGET_COMPILE_DEFINITIONS(${name} PRIVATE BUILDING_DALI_CORE)
ENDIF()
TARGET_INCLUDE_DIRECTORIES(${name}
  PUBLIC
    $<BUILD_INTERFACE:${ROOT_SRC_DIR}>
    $<INSTALL_INTERFACE:${DALI_EXPORT_INCLUDE_DIR}>
)

INCLUDE(${ROOT_SRC_DIR}/cmake/DaliQueryInterfaces.cmake)
DALI_GENERATE_QUERY_INTERFACES(
  TARGET ${name}
  SOURCE_ROOT ${ROOT_SRC_DIR}
  HEADER_DIRS dali
  INTERFACE_HEADERS ${CORE_QUERY_INTERFACE_HEADERS}
  HEADER_LIST dali/query-interface-headers.list
  INSTALL_INCLUDE_DIR ${INCLUDE_DIR}
  INSTALL_MANIFEST_DIR share/${name})
INSTALL(PROGRAMS ${ROOT_SRC_DIR}/scripts/dali-query-interface-generator.py
        DESTINATION ${BIN_DIR} RENAME ${QUERY_INTERFACE_GENERATOR_NAME})
CONFIGURE_FILE(${ROOT_SRC_DIR}/cmake/DaliQueryInterfaces.cmake
               ${CMAKE_CURRENT_BINARY_DIR}/generated/DaliQueryInterfaces.cmake @ONLY)
INSTALL(FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/DaliQueryInterfaces.cmake DESTINATION share/${name})

# pthread required due to gcc issue
IF( WIN32 )
    SET( OPTIONAL_LIBS ${OPTIONAL_LIBS} dali-windows-dependencies::dali-windows-dependencies )
ELSEIF( UNIX )
  FIND_LIBRARY(PTHREAD pthread)
  IF(PTHREAD)
    SET(OPTIONAL_LIBS ${OPTIONAL_LIBS} -lpthread)
  ENDIF()
ENDIF()

IF(WIN32)
  # dali-windows-dependencies is needed to build the DLL, but none of its
  # headers or symbols are part of the public core ABI.
  TARGET_LINK_LIBRARIES(${name} PRIVATE ${OPTIONAL_LIBS} ${COVERAGE})
ELSE()
  TARGET_LINK_LIBRARIES(${name} ${OPTIONAL_LIBS} ${COVERAGE})
ENDIF()

SET_TARGET_PROPERTIES( ${name}
  PROPERTIES
  VERSION ${DALI_VERSION}
  SOVERSION ${${name}_VERSION_MAJOR}
  CLEAN_DIRECT_OUPUT 1
)

IF( INSTALL_CMAKE_MODULES )
  # Install the library files.
  INSTALL( TARGETS ${name}
    EXPORT ${name}-targets
    LIBRARY DESTINATION ${LIB_DIR}
    ARCHIVE DESTINATION ${LIB_DIR}
    RUNTIME DESTINATION ${BIN_DIR}
  )

  # Install the cmake modules.
  INSTALL(
    EXPORT ${name}-targets
    NAMESPACE ${name}::
    FILE ${name}-targets.cmake
    DESTINATION share/${name}
  )

  FILE( WRITE ${CMAKE_CURRENT_BINARY_DIR}/${name}-config.cmake "
    include(CMakeFindDependencyMacro)
    include(\${CMAKE_CURRENT_LIST_DIR}/${name}-targets.cmake)
    set(${name}_INVOKE_METHOD_GENERATOR \${CMAKE_CURRENT_LIST_DIR}/../../bin/${DALI_TOOL_PREFIX}invoke-method-generator)
    set(${name}_QUERY_INTERFACE_CMAKE \${CMAKE_CURRENT_LIST_DIR}/DaliQueryInterfaces.cmake)
    set(${name}_QUERY_INTERFACE_MANIFEST \${CMAKE_CURRENT_LIST_DIR}/query-interfaces.json)
  ")
  INSTALL( FILES ${CMAKE_CURRENT_BINARY_DIR}/${name}-config.cmake DESTINATION share/${name} )

  # Install the pdb file.
  # Use the TARGET_PDB_FILE generator expression so the path resolves correctly for both
  # single-config (Ninja: <build>/${name}.pdb) and multi-config (VS: <build>/Debug/${name}.pdb) generators.
  IF( ENABLE_DEBUG AND WIN32 )
    install( FILES $<TARGET_PDB_FILE:${name}> DESTINATION ${BIN_DIR} )
  ENDIF()
ELSE()
  INSTALL(TARGETS ${name}
    LIBRARY DESTINATION ${LIB_DIR}
    ARCHIVE DESTINATION ${LIB_DIR}
    RUNTIME DESTINATION ${BIN_DIR}
  )
ENDIF()


# Install the pkg-config file
IF( ENABLE_PKG_CONFIGURE )
  INSTALL( FILES ${CORE_PKG_CFG_FILE} DESTINATION ${LIB_DIR}/pkgconfig )
ENDIF()

INSTALL(PROGRAMS ${INVOKE_METHOD_GENERATOR} DESTINATION ${BIN_DIR} RENAME ${DALI_TOOL_PREFIX}invoke-method-generator)

# The check of the ABI-safe type design rules, for the repositories above this
# one (see abi-type-design-check.cmake).
INSTALL(PROGRAMS ${ROOT_SRC_DIR}/scripts/check-abi-safe-type-design.py DESTINATION ${BIN_DIR} RENAME ${DALI_TOOL_PREFIX}check-abi-safe-type-design)

# DALi 2.x names as links to the files above (DALI_LEGACY_ALIASES=ON only).
dali_legacy_library_alias(${name} dali2-core 2)
dali_legacy_include_alias(dali)
dali_legacy_alias(${BIN_DIR}/dali-invoke-method-generator ${DALI_TOOL_PREFIX}invoke-method-generator)
IF( ENABLE_PKG_CONFIGURE )
  dali_legacy_pkgconfig_alias(${CORE_PKG_CFG_FILE} dali2-core)
ENDIF()
IF( INSTALL_CMAKE_MODULES )
  dali_legacy_cmake_package_alias(${name} dali2-core "set(dali2-core_INVOKE_METHOD_GENERATOR \${${name}_INVOKE_METHOD_GENERATOR})")
ENDIF()

# macro for installing headers by replacing prefix. (TODO, investigate
# if there is a CMAKE way of doing this automatically)
MACRO(INSTALL_HEADERS_WITH_DIRECTORY HEADER_LIST STRIP_PREFIX REPLACE_PREFIX)
  GET_FILENAME_COMPONENT( SPREFIX ${STRIP_PREFIX} ABSOLUTE )
  FOREACH(HEADER ${${HEADER_LIST}})
    STRING(REGEX MATCH "(.*)[/]" DIR ${HEADER})
    STRING(REPLACE ${SPREFIX} ${REPLACE_PREFIX} NEWDIR ${DIR})
    INSTALL(FILES ${HEADER} DESTINATION ${INCLUDE_DIR}/${NEWDIR})
  ENDFOREACH(HEADER)
ENDMACRO(INSTALL_HEADERS_WITH_DIRECTORY)

# Install headers using lists defined by ADD_SUBDIRECTORY
INSTALL_HEADERS_WITH_DIRECTORY(PUBLIC_API_HEADERS ${ROOT_SRC_DIR}/dali "dali")
INSTALL_HEADERS_WITH_DIRECTORY(DEVEL_API_HEADERS ${ROOT_SRC_DIR}/dali "dali")
INSTALL_HEADERS_WITH_DIRECTORY(GRAPHICS_API_HEADERS ${ROOT_SRC_DIR}/dali "dali")
INSTALL_HEADERS_WITH_DIRECTORY(INTEGRATION_API_HEADERS ${ROOT_SRC_DIR}/dali "dali")
INSTALL_HEADERS_WITH_DIRECTORY(PACKAGE_DOXY_HEADERS ${PACKAGE_DOXY_SRC_DIR} "dali/doc" )

# The DALI_CORE_PREFIX must be set if this CMakeLists.txt is executed
# from the top-level CMake script using ADD_SUBDIRECTORY() to avoid
# target names duplication with other DALi modules.
IF( ENABLE_COVERAGE )
  SET(FASTCOV_BIN "${PREFIX}/bin/fastcov.py")

  IF( EXISTS ${FASTCOV_BIN} )

    # Define custom rules for coverage
    SET(COVERAGE_DIR .cov)
    SET(COVERAGE_OUTPUT_DIR doc/coverage)

    # fastcov.py doesn't need version detection or complex rc options
    SET(FASTCOV_OPTS "--branch-coverage" "--lcov")

    ADD_CUSTOM_TARGET( ${DALI_CORE_PREFIX}rename_cov_data ./rename-cov-data )

    # fastcov.py combines capture and exclude into a single operation
    ADD_CUSTOM_TARGET( ${DALI_CORE_PREFIX}cov_data
      COMMAND ${FASTCOV_BIN} ${FASTCOV_OPTS}
        -d .
        --exclude /usr/include automated-tests dali-env build/tizen/generated
        -o dali.info )

    # genhtml works with fastcov.py output (lcov-compatible format)
    ADD_CUSTOM_TARGET( ${DALI_CORE_PREFIX}coverage
      COMMAND genhtml --branch-coverage -o ${COVERAGE_OUTPUT_DIR} dali.info
      DEPENDS cov_data )

    # Reset coverage using fastcov.py's zerocounters option
    ADD_CUSTOM_TARGET( ${DALI_CORE_PREFIX}reset_coverage
      COMMAND ${FASTCOV_BIN} -z -d . )

    # Define custom rule for distclean
    ADD_CUSTOM_TARGET( ${DALI_CORE_PREFIX}distclean @echo cleaning for source distribution )
    ADD_CUSTOM_COMMAND(
          DEPENDS ${DALI_CORE_PREFIX}clean
          COMMENT "distribution clean"
          COMMAND find
          ARGS    .
          -not -name config.cmake -and \(
          -name tester.c -or
          -name Testing -or
          -name CMakeFiles -or
          -name doc -or
          -name cmake.depends -or
          -name cmake.check_depends -or
          -name CMakeCache.txt -or
          -name cmake.check_cache -or
          -name *.cmake -or
          -name Makefile -or
          -name core -or
          -name core.* -or
          -name gmon.out -or
          -name install_manifest.txt -or
          -name *.pc -or
          -name *.gcov -or
          -name *.gcno -or
          -name *.gcda -or
          -name *~ -or
          -name libdali*.so* \)
          | grep -v TC | xargs rm -rf
          TARGET  ${DALI_CORE_PREFIX}distclean
VERBATIM
          )

  ELSE()
    MESSAGE( WARNING "fastcov.py not found at ${FASTCOV_BIN}, coverage targets will not be available" )
  ENDIF()
ENDIF()

# Check the public headers against the ABI-safe type design rules while building.
INCLUDE(${CMAKE_CURRENT_SOURCE_DIR}/abi-type-design-check.cmake)
dali_abi_type_design_check(${DALI_CORE_PREFIX}abi_type_design_check ${ROOT_SRC_DIR})

IF( ENABLE_LINK_TEST )
  # Linker Test
  SET( DALI_TEST_SUITE_DIR ${ROOT_SRC_DIR}/automated-tests/src/dali/dali-test-suite-utils )
  SET( LINKER_TEST_NAME ${DALI_CORE_PREFIX}linker-test )
  SET( LINKER_TEST_SOURCES
    linker-test.cpp
    ${DALI_TEST_SUITE_DIR}/test-application.cpp
    ${DALI_TEST_SUITE_DIR}/test-gl-abstraction.cpp
    ${DALI_TEST_SUITE_DIR}/test-graphics-sync-impl.cpp
    ${DALI_TEST_SUITE_DIR}/test-graphics-sync-object.cpp
    ${DALI_TEST_SUITE_DIR}/test-graphics-buffer.cpp
    ${DALI_TEST_SUITE_DIR}/test-graphics-command-buffer.cpp
    ${DALI_TEST_SUITE_DIR}/test-graphics-controller.cpp
    ${DALI_TEST_SUITE_DIR}/test-graphics-framebuffer.cpp
    ${DALI_TEST_SUITE_DIR}/test-graphics-pipeline.cpp
    ${DALI_TEST_SUITE_DIR}/test-graphics-program.cpp
    ${DALI_TEST_SUITE_DIR}/test-graphics-reflection.cpp
    ${DALI_TEST_SUITE_DIR}/test-graphics-sampler.cpp
    ${DALI_TEST_SUITE_DIR}/test-graphics-shader.cpp
    ${DALI_TEST_SUITE_DIR}/test-graphics-texture.cpp
    ${DALI_TEST_SUITE_DIR}/test-platform-abstraction.cpp
    ${DALI_TEST_SUITE_DIR}/test-render-controller.cpp
    ${DALI_TEST_SUITE_DIR}/test-render-surface.cpp
    ${DALI_TEST_SUITE_DIR}/test-trace-call-stack.cpp
    ${DALI_TEST_SUITE_DIR}/test-render-surface-if.cpp
  )
  ADD_EXECUTABLE( ${LINKER_TEST_NAME} ${LINKER_TEST_SOURCES} )
  TARGET_LINK_LIBRARIES(${LINKER_TEST_NAME} ${name})
  TARGET_INCLUDE_DIRECTORIES( ${LINKER_TEST_NAME} PRIVATE ${DALI_TEST_SUITE_DIR} )
ENDIF()

# Configuration Messages
MESSAGE( STATUS "Configuration:\n" )
MESSAGE( STATUS "Prefix:                " ${PREFIX} )
MESSAGE( STATUS "Lib Dir:               " ${LIB_DIR} )
MESSAGE( STATUS "Bin Dir:               " ${BIN_DIR} )
MESSAGE( STATUS "Include Dir:           " ${INCLUDE_DIR} )
MESSAGE( STATUS "Debug build:           " ${ENABLE_DEBUG} )
MESSAGE( STATUS "Export all symbols:    " ${ENABLE_EXPORTALL} )
MESSAGE( STATUS "Backtrace:             " ${ENABLE_BACKTRACE} )
MESSAGE( STATUS "Scoped Lock backtrace: " ${ENABLE_LOCK_BACKTRACE} )
MESSAGE( STATUS "Coverage:              " ${ENABLE_COVERAGE} )
MESSAGE( STATUS "Trace:                 " ${ENABLE_TRACE} )
MESSAGE( STATUS "Tizen namespace:       " ${ENABLE_TIZEN_NAMESPACE} )
MESSAGE( STATUS "Legacy (dali2) aliases:" ${DALI_LEGACY_ALIASES} )
MESSAGE( STATUS "Use pkg configure:     " ${ENABLE_PKG_CONFIGURE} )
MESSAGE( STATUS "Enable link test:      " ${ENABLE_LINK_TEST} )
MESSAGE( STATUS "Memory Management:     " ${ENABLE_LOW_SPEC_MEMORY_MANAGEMENT} )
MESSAGE( STATUS "GPU memory profiling:  " ${ENABLE_GPU_MEMORY_PROFILE} )
MESSAGE( STATUS "CXXFLAGS:              " ${CMAKE_CXX_FLAGS} )
MESSAGE( STATUS "LDFLAGS:               " ${CMAKE_SHARED_LINKER_FLAGS_INIT}${CMAKE_SHARED_LINKER_FLAGS} )
