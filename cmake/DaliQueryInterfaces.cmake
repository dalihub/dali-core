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

# Shared SDK helper. Header lists contain paths, never UUIDs or interface maps.
include_guard(GLOBAL)
if(POLICY CMP0116)
  cmake_policy(SET CMP0116 NEW)
endif()
set_property(GLOBAL PROPERTY DALI_QUERY_MODULE_DIR "${CMAKE_CURRENT_LIST_DIR}")

option(DALI_QUERY_INTERFACE_REQUIRED "Require Clang when a target declares query interface inputs" OFF)

function(_dali_query_interface_command result)
  # Other tools may deliberately use an older Python (the Windows SDK uses
  # Python3_EXECUTABLE=3.7). Do not validate that interpreter before our override.
  if(DALI_QUERY_INTERFACE_PYTHON)
    set(_python "${DALI_QUERY_INTERFACE_PYTHON}")
  elseif(DEFINED ENV{DALI_QUERY_INTERFACE_PYTHON})
    set(_python "$ENV{DALI_QUERY_INTERFACE_PYTHON}")
  else()
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    set(_python "${Python3_EXECUTABLE}")
  endif()
  if(NOT DALI_QUERY_INTERFACE_GENERATOR)
    get_property(_module_dir GLOBAL PROPERTY DALI_QUERY_MODULE_DIR)
    if(EXISTS "${_module_dir}/../scripts/dali-query-interface-generator.py")
      set(DALI_QUERY_INTERFACE_GENERATOR "${_module_dir}/../scripts/dali-query-interface-generator.py")
    else()
      get_filename_component(DALI_QUERY_INTERFACE_GENERATOR
        "${_module_dir}/@QUERY_INTERFACE_GENERATOR_RELATIVE_PATH@" ABSOLUTE)
    endif()
  endif()
  set(_tool_args)
  if(DALI_QUERY_INTERFACE_LIBCLANG_FILE)
    list(APPEND _tool_args --libclang "${DALI_QUERY_INTERFACE_LIBCLANG_FILE}")
  endif()
  set(${result} "${_python}" "${DALI_QUERY_INTERFACE_GENERATOR}" ${_tool_args} PARENT_SCOPE)
endfunction()

# Samples can check prerequisites before adding an executable to the build.
function(dali_query_interface_tools_available result)
  _dali_query_interface_command(_command)
  execute_process(COMMAND ${_command} --check-environment
                  RESULT_VARIABLE _status OUTPUT_VARIABLE _info ERROR_VARIABLE _error)
  if("${_status}" STREQUAL "0")
    string(STRIP "${_info}" _info)
    message(STATUS "${_info}")
    set(${result} TRUE PARENT_SCOPE)
  elseif("${_status}" STREQUAL "3" AND NOT DALI_QUERY_INTERFACE_REQUIRED)
    message(WARNING "Query interface tools unavailable. Skipping provider registration.\n${_error}")
    set(${result} FALSE PARENT_SCOPE)
  else()
    message(FATAL_ERROR "Query interface generator environment check failed (${_status}).\n${_info}${_error}")
  endif()
endfunction()

function(dali_generate_query_interfaces)
  cmake_parse_arguments(QI "" "TARGET;SOURCE_ROOT;HEADER_LIST;BASELINE;INSTALL_INCLUDE_DIR;INSTALL_MANIFEST_DIR" "INTERFACE_DIRS;INTERFACE_HEADERS;HEADER_DIRS;DEPENDENCY_MANIFESTS;CLANG_ARGS" ${ARGN})
  if(QI_UNPARSED_ARGUMENTS OR NOT QI_TARGET OR NOT QI_SOURCE_ROOT)
    message(FATAL_ERROR "dali_generate_query_interfaces requires TARGET and SOURCE_ROOT; unknown arguments: ${QI_UNPARSED_ARGUMENTS}")
  endif()
  get_target_property(_type ${QI_TARGET} TYPE)
  get_filename_component(_root "${QI_SOURCE_ROOT}" ABSOLUTE)
  set(_headers)
  foreach(_entry IN LISTS QI_INTERFACE_HEADERS)
    get_filename_component(_header "${_entry}" ABSOLUTE BASE_DIR "${_root}")
    list(APPEND _headers "${_header}")
  endforeach()
  set(_list_file)
  if(QI_HEADER_LIST)
    get_filename_component(_list_file "${QI_HEADER_LIST}" ABSOLUTE BASE_DIR "${_root}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_list_file}")
    file(STRINGS "${_list_file}" _entries)
    foreach(_entry IN LISTS _entries)
      string(REGEX REPLACE "#.*$" "" _entry "${_entry}")
      string(STRIP "${_entry}" _entry)
      if(_entry)
        get_filename_component(_header "${_entry}" ABSOLUTE BASE_DIR "${_root}")
        if(NOT EXISTS "${_header}")
          message(FATAL_ERROR "Missing query interface header '${_entry}' listed in ${_list_file}")
        endif()
        list(APPEND _headers "${_header}")
      endif()
    endforeach()
  endif()
  foreach(_dir IN LISTS QI_INTERFACE_DIRS)
    get_filename_component(_dir "${_dir}" ABSOLUTE BASE_DIR "${_root}")
    file(GLOB_RECURSE _declarations CONFIGURE_DEPENDS "${_dir}/*.h" "${_dir}/*.hpp")
    list(FILTER _declarations EXCLUDE REGEX "\\.generated\\.h$")
    list(APPEND _headers ${_declarations})
  endforeach()
  list(REMOVE_DUPLICATES _headers)
  list(SORT _headers)

  # Do not probe Clang for empty modules. Once the probe succeeds all
  # scan errors, including invalid contracts and UUID changes, are fatal.
  _dali_query_interface_command(_command)
  list(GET _command 1 _generator)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_generator}")
  set(_scan FALSE)
  set(_tool_args)
  if(_headers)
    dali_query_interface_tools_available(_scan)
    if(NOT _scan)
      list(APPEND _tool_args --no-providers)
    endif()
  endif()

  set(_extra_deps)
  if(QI_BASELINE)
    get_filename_component(_baseline "${QI_BASELINE}" ABSOLUTE BASE_DIR "${_root}")
    list(APPEND _tool_args --baseline "${_baseline}")
    list(APPEND _extra_deps "${_baseline}")
  endif()
  set(_output "${CMAKE_CURRENT_BINARY_DIR}/query-interfaces/${QI_TARGET}")
  set(_args --source-root "${_root}" --output-dir "${_output}" --module "${QI_TARGET}" --compiler "${CMAKE_CXX_COMPILER}" ${_tool_args})
  # CXX="ccache g++" puts ccache in CMAKE_CXX_COMPILER and g++ in ARG1.
  separate_arguments(_compiler_command_args NATIVE_COMMAND "${CMAKE_CXX_COMPILER_ARG1}")
  foreach(_arg IN LISTS _compiler_command_args)
    list(APPEND _args "--compiler-command-arg=${_arg}")
  endforeach()
  # Preserve ordering and split operands. The driver filters unsupported options.
  set(_target_options "$<$<BOOL:$<TARGET_PROPERTY:${QI_TARGET},COMPILE_OPTIONS>>:--compile-option=$<JOIN:$<TARGET_PROPERTY:${QI_TARGET},COMPILE_OPTIONS>,;--compile-option=>>")
  if(MSVC)
    if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
      set(_arch x86_64)
    elseif(CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "X86")
      set(_arch i686)
    elseif(CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "ARM64")
      set(_arch aarch64)
    else()
      message(FATAL_ERROR "Unsupported MSVC query interface architecture: ${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}")
    endif()
    set(_msvc_version "${CMAKE_CXX_COMPILER_VERSION}")
    if(CMAKE_CXX_SIMULATE_VERSION)
      set(_msvc_version "${CMAKE_CXX_SIMULATE_VERSION}")
    endif()
    list(APPEND _args --compiler-driver msvc --target "${_arch}-pc-windows-msvc" --msvc-version "${_msvc_version}")
    set(_system_includes ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES} $ENV{INCLUDE})
    list(REMOVE_DUPLICATES _system_includes)
    foreach(_include IN LISTS _system_includes)
      if(_include)
        list(APPEND _args --system-include "${_include}")
      endif()
    endforeach()
    # /MD[d] is CMake's default; explicit compiler/runtime options below win.
    list(APPEND _args "--compiler-arg=/MD$<$<CONFIG:Debug>:d>")
    set(_target_options "$<$<BOOL:$<TARGET_PROPERTY:${QI_TARGET},COMPILE_OPTIONS>>:--compiler-arg=$<JOIN:$<TARGET_PROPERTY:${QI_TARGET},COMPILE_OPTIONS>,;--compiler-arg=>>")
    get_target_property(_runtime ${QI_TARGET} MSVC_RUNTIME_LIBRARY)
    if(_runtime)
      list(APPEND _target_options
        "$<$<STREQUAL:${_runtime},MultiThreaded>:--compiler-arg=/MT>"
        "$<$<STREQUAL:${_runtime},MultiThreadedDebug>:--compiler-arg=/MTd>"
        "$<$<STREQUAL:${_runtime},MultiThreadedDLL>:--compiler-arg=/MD>"
        "$<$<STREQUAL:${_runtime},MultiThreadedDebugDLL>:--compiler-arg=/MDd>")
    endif()
  elseif(CMAKE_CXX_COMPILER_TARGET)
    list(APPEND _args --target "${CMAKE_CXX_COMPILER_TARGET}")
  endif()
  if(CMAKE_SYSROOT)
    list(APPEND _args "--compiler-arg=--sysroot=${CMAKE_SYSROOT}")
  endif()
  string(TOUPPER "${CMAKE_BUILD_TYPE}" _config)
  separate_arguments(_compiler_flags NATIVE_COMMAND "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${_config}}")
  set(_operand FALSE)
  foreach(_flag IN LISTS _compiler_flags)
    if(_operand OR MSVC OR _flag MATCHES "^(-m|--sysroot=|--target=|-D|-U|-f(short-enums|short-wchar|pack-struct))")
      list(APPEND _args "--compiler-arg=${_flag}")
    endif()
    if(NOT _operand AND _flag MATCHES "^-[DU]$")
      set(_operand TRUE)
    else()
      set(_operand FALSE)
    endif()
  endforeach()

  foreach(_header IN LISTS _headers)
    list(APPEND _args --header "${_header}")
  endforeach()
  foreach(_manifest IN LISTS QI_DEPENDENCY_MANIFESTS)
    list(APPEND _args --dependency "${_manifest}")
  endforeach()
  foreach(_arg IN LISTS QI_CLANG_ARGS)
    list(APPEND _args "--clang-arg=${_arg}")
  endforeach()

  # Only explicit scan inputs can declare outputs. The compiler depfile
  # handles indirect includes without reconfiguring on unrelated header edits.
  set(_generated_headers)
  foreach(_header IN LISTS _headers)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_header}")
    file(STRINGS "${_header}" _marked REGEX "DALI_QUERY_INTERFACE")
    file(STRINGS "${_header}" _generated_include REGEX "#include.*\\.generated\\.h")
    if(_marked AND _generated_include)
      file(RELATIVE_PATH _relative "${_root}" "${_header}")
      string(REGEX REPLACE "\\.(h|hpp)$" ".generated.h" _relative "${_relative}")
      list(APPEND _generated_headers "${_output}/include/${_relative}")
      if(NOT _scan)
        list(APPEND _args --empty-header "${_relative}")
      endif()
    endif()
  endforeach()
  file(MAKE_DIRECTORY "${_output}/include")
  set(_depfile)
  if(CMAKE_GENERATOR MATCHES "Ninja" OR
     (CMAKE_GENERATOR MATCHES "Makefiles" AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.20) OR
     CMAKE_VERSION VERSION_GREATER_EQUAL 3.21)
    set(_depfile DEPFILE "${_output}/dependencies.d")
    list(APPEND _args --depfile "${_output}/dependencies.d")
  elseif(_headers)
    # Older Makefile/IDE generators cannot consume a custom command depfile.
    if(NOT QI_HEADER_DIRS)
      set(QI_HEADER_DIRS "${_root}")
    endif()
    foreach(_dir IN LISTS QI_HEADER_DIRS)
      get_filename_component(_dir "${_dir}" ABSOLUTE BASE_DIR "${_root}")
      file(GLOB_RECURSE _fallback CONFIGURE_DEPENDS "${_dir}/*.h" "${_dir}/*.hpp")
      list(APPEND _extra_deps ${_fallback})
    endforeach()
  endif()
  # Regenerate on a change of tool availability even with Makefile generators.
  file(GENERATE OUTPUT "${_output}/scan-mode" CONTENT "${_scan}\n")
  add_custom_command(
    OUTPUT "${_output}/stamp"
    BYPRODUCTS "${_output}/providers.cpp" "${_output}/interfaces.json" "${_output}/providers.json" ${_generated_headers}
    COMMAND ${_command} ${_args} "${_target_options}"
            "$<$<BOOL:$<TARGET_PROPERTY:${QI_TARGET},INCLUDE_DIRECTORIES>>:--include;$<JOIN:$<TARGET_PROPERTY:${QI_TARGET},INCLUDE_DIRECTORIES>,;--include;>>"
            "$<$<BOOL:$<TARGET_PROPERTY:${QI_TARGET},COMPILE_DEFINITIONS>>:--define;$<JOIN:$<TARGET_PROPERTY:${QI_TARGET},COMPILE_DEFINITIONS>,;--define;>>"
    DEPENDS "${_generator}" "${_output}/scan-mode" ${_list_file} ${_headers} ${_extra_deps} ${QI_DEPENDENCY_MANIFESTS}
    ${_depfile}
    COMMAND_EXPAND_LISTS VERBATIM
    COMMENT "Generating ${QI_TARGET} query interface IDs and providers")
  add_custom_target(${QI_TARGET}-query-interfaces DEPENDS "${_output}/stamp")
  add_dependencies(${QI_TARGET} ${QI_TARGET}-query-interfaces)
  if(_type STREQUAL "STATIC_LIBRARY")
    # Keep headers and the manifest available to consumers. An archive linker
    # can discard an unreferenced translation unit that only registers providers.
    if(_scan)
      message(WARNING "${QI_TARGET}: static archives install interface metadata only. Link the generated providers.cpp into the final executable or shared library to register providers.")
    endif()
  else()
    target_sources(${QI_TARGET} PRIVATE "${_output}/providers.cpp")
  endif()
  target_include_directories(${QI_TARGET} BEFORE PUBLIC "$<BUILD_INTERFACE:${_output}/include>" PRIVATE "${_root}")
  set_property(TARGET ${QI_TARGET} PROPERTY DALI_QUERY_INTERFACE_MANIFEST "${_output}/interfaces.json")
  if(QI_INSTALL_INCLUDE_DIR)
    install(DIRECTORY "${_output}/include/" DESTINATION "${QI_INSTALL_INCLUDE_DIR}" FILES_MATCHING PATTERN "*.generated.h")
  endif()
  if(QI_INSTALL_MANIFEST_DIR)
    install(FILES "${_output}/interfaces.json" DESTINATION "${QI_INSTALL_MANIFEST_DIR}" RENAME query-interfaces.json)
  endif()
endfunction()
