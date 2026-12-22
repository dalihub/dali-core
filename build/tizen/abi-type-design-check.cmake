# Check of the public headers against the ABI-safe type design rules, as a
# step of the build.
#
# The check is scripts/check-abi-safe-type-design.py of dali-core, which
# dali-core installs as dali<major>-check-abi-safe-type-design. It reads the
# public-api and extension-api headers of the repository with clang-query and
# fails the build when a type breaks a rule. The findings a repository has
# accepted are listed in its scripts/abi-safe-type-design-baseline.txt.
#
# ENABLE_ABI_TYPE_DESIGN_CHECK selects when the check runs:
#
#   AUTO  (default) When clang-query 14 or newer, Python and the script are
#         found. Never for a cross build or on a host other than Linux.
#   ON    Always. A missing tool or script is an error.
#   OFF   Never.
#
# clang-query is looked for as the script does it: clang-query, then
# clang-query-22 down to clang-query-14, and the first one that runs and is
# version 14 or newer is used. CLANG_QUERY_EXECUTABLE names one to try before
# them.
#
# ABI_TYPE_DESIGN_CHECK_SCRIPT names the script. When it is empty, the script
# is the one of this repository (dali-core), then the one the installed
# dali-core publishes in its pkg-config file, then the one of a dali-core
# source tree beside this repository or inside it.
#
# In a git checkout the script also compares the working tree with an earlier
# commit: the inline code, the values, the default arguments, the functions
# without a body, the values of the enumerators, the layout of the classes and
# the property indices of the headers, and the property registrations, the
# enum strings and the names of the signals and the actions of the source
# files, which are the .cpp files and the headers beside them. A difference
# fails the build, until a line of the baseline that the earlier commit does
# not have accepts it.
# ABI_TYPE_DESIGN_CHECK_BASE names that commit, and the working tree is
# compared with that commit itself, also when it is on another branch. When it
# is empty, the commit is the one where the current branch left its upstream
# branch, or the previous commit when the branch has no upstream. Every build
# reads again which commit that is: a branch that is named may have moved.
#
# ABI_TYPE_DESIGN_CHECK_FAIL_ON lists the comparison checks whose differences
# fail the build, when those of the others are to be warnings only: the names
# that --list-checks of the script gives them, such as inline-change and
# member-change, all for every one of them, or none. When it is empty, every
# one of them fails the build. When it names a check, the build also fails
# when the commit to compare with cannot be read, or its headers do not
# compile.
# Where there is no git checkout, as in a package build, nothing is compared
# and the list has no effect.
#
# This file is kept identical in dali-core, dali-adaptor and dali-ui.

SET(ENABLE_ABI_TYPE_DESIGN_CHECK "AUTO" CACHE STRING "Check the public headers against the ABI-safe type design rules: AUTO, ON or OFF")
SET_PROPERTY(CACHE ENABLE_ABI_TYPE_DESIGN_CHECK PROPERTY STRINGS AUTO ON OFF)
SET(ABI_TYPE_DESIGN_CHECK_SCRIPT "" CACHE FILEPATH "check-abi-safe-type-design.py of dali-core; empty to find it in this repository, in the installed dali-core or in a dali-core source tree")
SET(ABI_TYPE_DESIGN_CHECK_BASE "" CACHE STRING "Commit to compare the working tree with; empty for the commit where the branch left its upstream branch, or the previous commit")
SET(ABI_TYPE_DESIGN_CHECK_FAIL_ON "" CACHE STRING "Comparison checks whose differences fail the build, those of the others being warnings: a list of the names that --list-checks of the script gives them, such as inline-change and member-change, or all, or none; empty for all")

# dali_abi_type_design_check_stamp(<variable> <stamp file> <usage of the script>)
#
# Sets <variable> to what follows the arguments of the script in a custom
# command, so that <stamp file> is written when the check has passed. The
# script writes it itself, and does not when it could not compare with the
# earlier commit: the build then runs the check again and shows why. A script
# of an older dali-core cannot do that, and the file is written whenever it
# passes.
FUNCTION(dali_abi_type_design_check_stamp variable stamp usage)
  IF(usage MATCHES "--stamp")
    SET(${variable} --stamp ${stamp} PARENT_SCOPE)
  ELSE()
    SET(${variable} COMMAND ${CMAKE_COMMAND} -E touch ${stamp} PARENT_SCOPE)
  ENDIF()
ENDFUNCTION()

# dali_abi_type_design_check_list(<file> <item>...)
#
# Writes the items to <file>, one in a line, when the file does not have them
# already. A check depends on the file with the list of what it reads: a file
# that is deleted leaves the dependencies of the check, and none of those that
# are left is newer than the stamp.
FUNCTION(dali_abi_type_design_check_list file)
  STRING(REPLACE ";" "\n" items "${ARGN}")
  SET(previous_items "")
  IF(EXISTS ${file})
    FILE(READ ${file} previous_items)
  ENDIF()
  IF(NOT EXISTS ${file} OR NOT previous_items STREQUAL items)
    FILE(WRITE ${file} "${items}")
  ENDIF()
ENDFUNCTION()

# dali_abi_type_design_check(<target> <repository root>)
#
# Adds <target> to the default build. It runs the check again when a public
# header, a header that one of them includes, the baseline or the script has
# changed, a public header or the baseline was added or deleted, or pkg-config
# gives other compiler flags for the packages below. In a git checkout it also
# compares what it reads in the source files again when a source file or the
# baseline has changed, or a source file was added or deleted, and runs both
# again when the commit to compare with is another one. A check that could
# not compare with the earlier commit, or not all of it, runs again in every
# build, and says so each time.
FUNCTION(dali_abi_type_design_check target root)
  IF(NOT ENABLE_ABI_TYPE_DESIGN_CHECK)
    MESSAGE(STATUS "ABI type design check: off")
    RETURN()
  ENDIF()

  STRING(TOUPPER "${ENABLE_ABI_TYPE_DESIGN_CHECK}" mode)
  IF(mode STREQUAL "AUTO")
    SET(unsuitable "")
    IF(CMAKE_CROSSCOMPILING)
      SET(unsuitable "cross build")
    ELSEIF(NOT CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
      SET(unsuitable "the host is not Linux")
    ENDIF()
    IF(unsuitable)
      MESSAGE(STATUS "ABI type design check: skipped (${unsuitable})")
      RETURN()
    ENDIF()
  ENDIF()

  SET(script "${ABI_TYPE_DESIGN_CHECK_SCRIPT}")
  IF(NOT script AND EXISTS ${root}/scripts/check-abi-safe-type-design.py)
    SET(script ${root}/scripts/check-abi-safe-type-design.py)
  ENDIF()
  IF(NOT script)
    FIND_PACKAGE(PkgConfig QUIET)
    IF(PKG_CONFIG_FOUND)
      PKG_GET_VARIABLE(installed dali${DALI_API_MAJOR}-core abi_type_design_check)
      IF(installed AND EXISTS "${installed}")
        SET(script "${installed}")
      ENDIF()
    ENDIF()
  ENDIF()
  IF(NOT script)
    FOREACH(candidate ${root}/../dali-core/scripts ${root}/dali-core/scripts)
      IF(NOT script AND EXISTS ${candidate}/check-abi-safe-type-design.py)
        GET_FILENAME_COMPONENT(script ${candidate}/check-abi-safe-type-design.py ABSOLUTE)
      ENDIF()
    ENDFOREACH()
  ENDIF()

  # The script needs clang-query 14 or newer: an older one rejects its
  # matchers. The first candidate that runs and is new enough is used, so that
  # a clang-query that is old or broken does not hide a clang-query-18 beside
  # it. A candidate runs when its --version command succeeds: one whose shared
  # library is gone, or that is not a program of this machine, cannot run the
  # queries either. One that runs and whose version cannot be read from the
  # output is used as well, as the script does. A candidate that does not run
  # or is too old is passed over also when it is the one that was named, or
  # the one that an earlier configuration left in the cache.
  SET(clang_query "")
  SET(clang_query_unusable "")
  FOREACH(candidate "${CLANG_QUERY_EXECUTABLE}" clang-query
                    clang-query-22 clang-query-21 clang-query-20 clang-query-19 clang-query-18
                    clang-query-17 clang-query-16 clang-query-15 clang-query-14)
    IF(NOT clang_query AND NOT "${candidate}" STREQUAL "")
      SET(found "${candidate}")
      IF(NOT IS_ABSOLUTE "${candidate}")
        UNSET(ABI_TYPE_DESIGN_CHECK_CLANG_QUERY CACHE)
        FIND_PROGRAM(ABI_TYPE_DESIGN_CHECK_CLANG_QUERY NAMES ${candidate})
        SET(found "${ABI_TYPE_DESIGN_CHECK_CLANG_QUERY}")
        UNSET(ABI_TYPE_DESIGN_CHECK_CLANG_QUERY CACHE)
      ENDIF()
      IF(EXISTS "${found}" AND NOT IS_DIRECTORY "${found}")
        SET(clang_query_version "")
        SET(clang_query_result "")
        EXECUTE_PROCESS(COMMAND ${found} --version
                        RESULT_VARIABLE clang_query_result
                        OUTPUT_VARIABLE clang_query_version ERROR_QUIET)
        IF(NOT "${clang_query_result}" STREQUAL "0")
          # The result is the exit status, or what kept the program from starting.
          IF(clang_query_result MATCHES "^-?[0-9]+$")
            SET(clang_query_result "status ${clang_query_result}")
          ENDIF()
          LIST(APPEND clang_query_unusable "${found} --version failed with ${clang_query_result}")
        ELSE()
          SET(clang_query "${found}")
          IF(clang_query_version MATCHES "version ([0-9]+)")
            IF(CMAKE_MATCH_1 LESS 14)
              SET(clang_query "")
              LIST(APPEND clang_query_unusable "${found} is version ${CMAKE_MATCH_1}")
            ENDIF()
          ENDIF()
        ENDIF()
      ENDIF()
    ENDIF()
  ENDFOREACH()
  IF(clang_query)
    SET(CLANG_QUERY_EXECUTABLE "${clang_query}" CACHE FILEPATH "clang-query 14 or newer, for the ABI type design check" FORCE)
  ENDIF()
  FIND_PACKAGE(Python3 COMPONENTS Interpreter QUIET)

  SET(missing "")
  IF(NOT script OR NOT EXISTS "${script}")
    LIST(APPEND missing "the check script of dali-core (ABI_TYPE_DESIGN_CHECK_SCRIPT)")
  ENDIF()
  IF(NOT clang_query AND clang_query_unusable)
    LIST(REMOVE_DUPLICATES clang_query_unusable)
    STRING(REPLACE ";" " and " clang_query_unusable "${clang_query_unusable}")
    LIST(APPEND missing "clang-query 14 or newer (${clang_query_unusable})")
  ELSEIF(NOT clang_query)
    LIST(APPEND missing "clang-query")
  ENDIF()
  IF(NOT Python3_EXECUTABLE)
    LIST(APPEND missing "python3")
  ENDIF()
  IF(missing)
    STRING(REPLACE ";" ", " missing "${missing}")
    IF(mode STREQUAL "AUTO")
      MESSAGE(STATUS "ABI type design check: skipped (not found: ${missing})")
      RETURN()
    ENDIF()
    MESSAGE(FATAL_ERROR "ENABLE_ABI_TYPE_DESIGN_CHECK is ${ENABLE_ABI_TYPE_DESIGN_CHECK}, but these were not found: ${missing}")
  ENDIF()

  # The same directories the script reads. One that is added later makes the
  # configuration run again, as a header that is added to one of them does.
  FILE(GLOB directories CONFIGURE_DEPENDS ${root}/*/public-api ${root}/*/extension-api)
  SET(headers "")
  FOREACH(directory ${directories})
    FILE(GLOB_RECURSE found CONFIGURE_DEPENDS ${directory}/*.h)
    LIST(APPEND headers ${found})
  ENDFOREACH()
  SET(headers_list ${CMAKE_CURRENT_BINARY_DIR}${CMAKE_FILES_DIRECTORY}/${target}.headers)
  dali_abi_type_design_check_list(${headers_list} ${headers})

  # The baseline is optional. It is found with a glob, so that the
  # configuration runs again when the file is added or deleted: a build does
  # not wait for a file that is gone. The options file below then makes the
  # checks run again.
  FILE(GLOB baseline CONFIGURE_DEPENDS ${root}/scripts/abi-safe-type-design-baseline.txt)

  SET(base_arguments "")
  IF(ABI_TYPE_DESIGN_CHECK_BASE)
    SET(base_arguments --base ${ABI_TYPE_DESIGN_CHECK_BASE})
  ENDIF()

  SET(checks "")
  IF(EXISTS ${root}/.git)
    EXECUTE_PROCESS(COMMAND ${Python3_EXECUTABLE} ${script} --list-checks OUTPUT_VARIABLE checks ERROR_QUIET)
  ENDIF()

  # What the script can do: one of an older dali-core does not have every option.
  EXECUTE_PROCESS(COMMAND ${Python3_EXECUTABLE} ${script} --help OUTPUT_VARIABLE usage ERROR_QUIET)

  # The comparison checks that fail the build, when the list is not empty. A
  # list with commas is taken too, because a semicolon needs quotes on a
  # command line.
  SET(fail_arguments "")
  IF(ABI_TYPE_DESIGN_CHECK_FAIL_ON)
    STRING(REPLACE ";" "," fail_on "${ABI_TYPE_DESIGN_CHECK_FAIL_ON}")
    IF(NOT EXISTS ${root}/.git)
      MESSAGE(STATUS "ABI type design check: ABI_TYPE_DESIGN_CHECK_FAIL_ON has no effect (${root} is not a git checkout, so nothing is compared)")
    ELSEIF(NOT checks MATCHES "--fail-on")
      MESSAGE(FATAL_ERROR "ABI_TYPE_DESIGN_CHECK_FAIL_ON is ${ABI_TYPE_DESIGN_CHECK_FAIL_ON}, but ${script} is of an older dali-core and cannot fail on a comparison check")
    ELSE()
      EXECUTE_PROCESS(COMMAND ${Python3_EXECUTABLE} ${script} --list-checks --fail-on ${fail_on}
                      RESULT_VARIABLE fail_on_result OUTPUT_QUIET ERROR_VARIABLE fail_on_error)
      IF(fail_on_result)
        # The last line of what the script says, after the usage text.
        STRING(REGEX REPLACE ".*error: " "" fail_on_error "${fail_on_error}")
        STRING(STRIP "${fail_on_error}" fail_on_error)
        MESSAGE(FATAL_ERROR "ABI_TYPE_DESIGN_CHECK_FAIL_ON is ${ABI_TYPE_DESIGN_CHECK_FAIL_ON}: ${fail_on_error}")
      ENDIF()
      SET(fail_arguments --fail-on ${fail_on})
    ENDIF()
  ENDIF()

  # The check runs again when the commit to compare with or the checks that
  # fail are changed: a difference that was a warning may now fail the build.
  # It also runs again when the baseline is added or deleted.
  SET(options_file ${CMAKE_CURRENT_BINARY_DIR}${CMAKE_FILES_DIRECTORY}/${target}.options)
  SET(options "${base_arguments};${fail_arguments};baseline=${baseline}")
  SET(previous_options "")
  IF(EXISTS ${options_file})
    FILE(READ ${options_file} previous_options)
  ENDIF()
  IF(NOT EXISTS ${options_file} OR NOT previous_options STREQUAL options)
    FILE(WRITE ${options_file} "${options}")
  ENDIF()

  # The script asks pkg-config for the headers of the packages below this one:
  # those of this major version. It is given the environment of this
  # configuration, so that a later build does not depend on the shell it is
  # started from.
  #
  # CMake finds a package also in a prefix that only CMAKE_PREFIX_PATH names,
  # where pkg-config does not look by itself: the build has the package then,
  # and the script would not find its headers. So where CMake finds the
  # pkg-config file of a package in another directory than pkg-config does by
  # itself, or pkg-config finds none, the script is given that directory too.
  # It comes after the directories of PKG_CONFIG_PATH, as CMake looks in them
  # first.
  SET(module_arguments "")
  SET(pkg_config_path "")
  IF(DALI_API_MAJOR)
    SET(module_arguments --pkg-config-module dali${DALI_API_MAJOR}-core --pkg-config-module dali${DALI_API_MAJOR}-adaptor)
    FIND_PACKAGE(PkgConfig QUIET)
    IF(PKG_CONFIG_FOUND AND CMAKE_HOST_UNIX)
      FOREACH(module dali${DALI_API_MAJOR}-core dali${DALI_API_MAJOR}-adaptor)
        SET(directory_by_itself "")
        EXECUTE_PROCESS(COMMAND ${PKG_CONFIG_EXECUTABLE} ${PKG_CONFIG_ARGN} --variable=pcfiledir ${module}
                        OUTPUT_VARIABLE directory_by_itself OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        PKG_GET_VARIABLE(directory_of_cmake ${module} pcfiledir)
        IF(directory_of_cmake AND NOT "${directory_of_cmake}" STREQUAL "${directory_by_itself}")
          LIST(FIND pkg_config_path "${directory_of_cmake}" place)
          IF(place EQUAL -1)
            # Before a directory that has a file of this package as well:
            # CMake did not take that file, so it looks in this one first.
            SET(place 0)
            FOREACH(directory ${pkg_config_path})
              IF(NOT EXISTS "${directory}/${module}.pc")
                MATH(EXPR place "${place} + 1")
              ELSE()
                BREAK()
              ENDIF()
            ENDFOREACH()
            LIST(LENGTH pkg_config_path length)
            IF(place LESS length)
              LIST(INSERT pkg_config_path ${place} "${directory_of_cmake}")
            ELSE()
              LIST(APPEND pkg_config_path "${directory_of_cmake}")
            ENDIF()
          ENDIF()
        ENDIF()
      ENDFOREACH()
    ENDIF()
  ENDIF()
  STRING(REPLACE ";" ":" pkg_config_path "${pkg_config_path}")
  IF("${pkg_config_path}" STREQUAL "")
    SET(pkg_config_path "$ENV{PKG_CONFIG_PATH}")
  ELSEIF(NOT "$ENV{PKG_CONFIG_PATH}" STREQUAL "")
    SET(pkg_config_path "$ENV{PKG_CONFIG_PATH}:${pkg_config_path}")
  ENDIF()

  # Three things that a check reads are not files that the build can depend
  # on. One is the commit to compare with, which may be another one though no
  # file of the checkout has changed: after a fetch, a rebase or a commit, or
  # when the branch that ABI_TYPE_DESIGN_CHECK_BASE names has moved. Another
  # is the headers that the public headers include, of this repository and of
  # the installed packages: only the check knows which they are, and its
  # stamp file lists them. The last is the compiler flags that pkg-config
  # gives for those packages, which the stamp file has too: with another
  # include directory the check reads other headers, though none of those it
  # read has changed. A step of every build asks the script about the three,
  # and the script writes a file when that commit is another one, when one of
  # those headers has changed since the check, or when the flags are other
  # ones: the checks depend on that file. A script of an older dali-core
  # cannot do that.
  SET(stamp ${CMAKE_CURRENT_BINARY_DIR}${CMAKE_FILES_DIRECTORY}/${target}.stamp)
  SET(base_file "")
  IF(usage MATCHES "--base-file")
    SET(base_file ${CMAKE_CURRENT_BINARY_DIR}${CMAKE_FILES_DIRECTORY}/${target}.base)
    ADD_CUSTOM_TARGET(${target}_base
      COMMAND ${CMAKE_COMMAND} -E env "PKG_CONFIG_PATH=${pkg_config_path}"
              ${Python3_EXECUTABLE} ${script} --repo ${root} ${module_arguments} ${base_arguments} --base-file ${base_file} --stamp ${stamp}
      BYPRODUCTS ${base_file}
      VERBATIM
    )
  ENDIF()

  # Some comparison checks read the source files as text: the property
  # registrations, the enum strings and the names of the signals and the
  # actions. The source files are the .cpp files and the headers beside them:
  # a header can have a table of enum strings too. In a git checkout a step
  # of its own runs these checks: it runs again when a source file has
  # changed, and it needs no clang-query. The script says which checks they
  # are. A script of an older dali-core has one of them, or none.
  SET(only_arguments "")
  SET(skip_arguments "")
  SET(source_stamp "")
  IF(EXISTS ${root}/.git)
    IF(usage MATCHES "--source-checks")
      SET(only_arguments --source-checks only)
      SET(skip_arguments --source-checks skip)
    ELSEIF(checks MATCHES "property-reg-change")
      SET(only_arguments --check property-reg-change)
      SET(skip_arguments --skip-check property-reg-change)
    ENDIF()
    IF(only_arguments)
      SET(modules "")
      FOREACH(directory ${directories})
        GET_FILENAME_COMPONENT(module ${directory} DIRECTORY)
        LIST(APPEND modules ${module})
      ENDFOREACH()
      LIST(REMOVE_DUPLICATES modules)
      SET(sources "")
      FOREACH(module ${modules})
        FILE(GLOB_RECURSE found CONFIGURE_DEPENDS ${module}/*.cpp ${module}/*.h ${module}/*.hpp ${module}/*.inl)
        LIST(APPEND sources ${found})
      ENDFOREACH()
      SET(sources_list ${CMAKE_CURRENT_BINARY_DIR}${CMAKE_FILES_DIRECTORY}/${target}.sources)
      dali_abi_type_design_check_list(${sources_list} ${sources})
      SET(source_stamp ${CMAKE_CURRENT_BINARY_DIR}${CMAKE_FILES_DIRECTORY}/${target}-sources.stamp)
      dali_abi_type_design_check_stamp(source_stamp_arguments ${source_stamp} "${usage}")
      ADD_CUSTOM_COMMAND(
        OUTPUT ${source_stamp}
        COMMAND ${Python3_EXECUTABLE} ${script} --repo ${root} ${only_arguments} ${base_arguments} ${fail_arguments} ${source_stamp_arguments}
        DEPENDS ${script} ${options_file} ${base_file} ${baseline} ${sources_list} ${sources}
        COMMENT "Comparing the registrations and the enum strings of the source files with an earlier commit"
        VERBATIM
      )
    ENDIF()
  ENDIF()

  dali_abi_type_design_check_stamp(stamp_arguments ${stamp} "${usage}")
  ADD_CUSTOM_COMMAND(
    OUTPUT ${stamp}
    COMMAND ${CMAKE_COMMAND} -E env "PKG_CONFIG_PATH=${pkg_config_path}"
            ${Python3_EXECUTABLE} ${script} --repo ${root} --clang-query ${CLANG_QUERY_EXECUTABLE} ${module_arguments} ${base_arguments} ${skip_arguments} ${fail_arguments} ${stamp_arguments}
    DEPENDS ${script} ${options_file} ${base_file} ${baseline} ${headers_list} ${headers}
    COMMENT "Checking the public headers against the ABI-safe type design rules (ENABLE_ABI_TYPE_DESIGN_CHECK=${ENABLE_ABI_TYPE_DESIGN_CHECK})"
    VERBATIM
  )
  ADD_CUSTOM_TARGET(${target} ALL DEPENDS ${stamp} ${source_stamp})
  IF(base_file)
    ADD_DEPENDENCIES(${target} ${target}_base)
  ENDIF()
  IF(fail_arguments)
    MESSAGE(STATUS "ABI type design check: ${script} with ${CLANG_QUERY_EXECUTABLE}; a difference from an earlier commit fails the build for: ${fail_on}")
  ELSE()
    MESSAGE(STATUS "ABI type design check: ${script} with ${CLANG_QUERY_EXECUTABLE}")
  ENDIF()
ENDFUNCTION()
