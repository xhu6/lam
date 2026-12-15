cmake_minimum_required(VERSION 4.5)

project(lam
  VERSION 0.1.0
  DESCRIPTION "Lam language compiler"
  LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile commands for clangd and other language servers.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# CMake 4.5 supports `import std` without an experimental flag. Scanning needs
# a scanning-capable generator, and `import std` currently requires Ninja.
set(CMAKE_CXX_SCAN_FOR_MODULES ON)

if(NOT CMAKE_GENERATOR MATCHES "^Ninja")
  message(FATAL_ERROR
    "C++ modules and 'import std' require Ninja.\n"
    "Reconfigure with: cmake -S . -B build -G Ninja")
endif()

# Default to a release build when the user did not pick a build type.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Every module interface unit lives under src/ and is part of lam_core, so both
# the compiler driver and the tests import the same modules and BMIs.
add_library(lam_core STATIC)

# Skip empty placeholders: CMake rejects a CXX_MODULES file that has no module
# declaration. Reconfigure automatically once the file is filled in.
file(GLOB_RECURSE LAM_MODULE_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cppm"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/*.ixx")

foreach(module IN LISTS LAM_MODULE_SOURCES)
  file(SIZE "${module}" module_size)
  if(module_size EQUAL 0)
    list(REMOVE_ITEM LAM_MODULE_SOURCES "${module}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${module}")
  endif()
endforeach()

if(LAM_MODULE_SOURCES)
  target_sources(lam_core
    PUBLIC
      FILE_SET CXX_MODULES
      BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/src"
      FILES ${LAM_MODULE_SOURCES})
endif()

set(LAM_READBACK_RUNTIME_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/readback_runtime.cpp")
set(LAM_READBACK_RUNTIME_BC "${CMAKE_CURRENT_BINARY_DIR}/readback_runtime.bc")
set(LAM_READBACK_RUNTIME_INC "${CMAKE_CURRENT_BINARY_DIR}/readback_runtime.inc")
set(LAM_EMBED_BITCODE_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/embed_bitcode.cmake")

# The readback runtime is embedded as LLVM bitcode, so it needs clang. Also,
# LLVM cannot read bitcode produced by a newer LLVM version, so the compiler
# must not be newer than the linked LLVM.
set(LAM_BITCODE_COMPILER "${CMAKE_CXX_COMPILER}" CACHE FILEPATH
  "Clang compiler used to emit the readback runtime LLVM bitcode")
execute_process(
  COMMAND "${LAM_BITCODE_COMPILER}" --version
  OUTPUT_VARIABLE LAM_BITCODE_COMPILER_VERSION_OUTPUT
  ERROR_QUIET
  RESULT_VARIABLE LAM_BITCODE_COMPILER_RESULT)
if(NOT LAM_BITCODE_COMPILER_RESULT EQUAL 0)
  message(FATAL_ERROR
    "Cannot execute LAM_BITCODE_COMPILER '${LAM_BITCODE_COMPILER}'.\n"
    "Set it to a Clang++ executable compatible with the linked LLVM version.")
endif()
if(NOT LAM_BITCODE_COMPILER_VERSION_OUTPUT MATCHES "clang version ([0-9]+)")
  message(FATAL_ERROR
    "LAM_BITCODE_COMPILER '${LAM_BITCODE_COMPILER}' is not Clang.\n"
    "The readback runtime must be compiled to LLVM bitcode with Clang; "
    "set LAM_BITCODE_COMPILER to a Clang++ executable compatible with the linked LLVM version.")
endif()
set(LAM_BITCODE_COMPILER_MAJOR "${CMAKE_MATCH_1}")

add_custom_command(
  OUTPUT "${LAM_READBACK_RUNTIME_INC}"
  COMMAND "${LAM_BITCODE_COMPILER}" -std=c++17 -O2 -emit-llvm -c -fPIC -fno-exceptions -fno-rtti
          "${LAM_READBACK_RUNTIME_SOURCE}" -o "${LAM_READBACK_RUNTIME_BC}"
  COMMAND "${CMAKE_COMMAND}" "-DINPUT=${LAM_READBACK_RUNTIME_BC}" "-DOUTPUT=${LAM_READBACK_RUNTIME_INC}"
          -P "${LAM_EMBED_BITCODE_SCRIPT}"
  DEPENDS "${LAM_READBACK_RUNTIME_SOURCE}" "${LAM_EMBED_BITCODE_SCRIPT}" "${LAM_BITCODE_COMPILER}"
  COMMENT "Compiling readback runtime to LLVM bitcode"
  VERBATIM)

add_custom_target(lam_readback_runtime DEPENDS "${LAM_READBACK_RUNTIME_INC}")
add_dependencies(lam_core lam_readback_runtime)
target_sources(lam_core PRIVATE src/runtime/runtime_bitcode.cpp)
target_include_directories(lam_core PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/src/runtime"
  "${CMAKE_CURRENT_BINARY_DIR}")
set_source_files_properties(src/runtime/runtime_bitcode.cpp
  PROPERTIES OBJECT_DEPENDS "${LAM_READBACK_RUNTIME_INC}")

add_executable(lam src/main.cpp)
target_link_libraries(lam PRIVATE lam_core)

# Prefer the CMake package installed by the LLVM development package. Fall back
# to llvm-config for installations that only ship the command line tool.
find_package(LLVM 22 CONFIG QUIET)

if(LLVM_FOUND)
  target_include_directories(lam_core SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS})

  separate_arguments(LLVM_DEFINITIONS_LIST NATIVE_COMMAND "${LLVM_DEFINITIONS}")
  target_compile_definitions(lam_core PRIVATE ${LLVM_DEFINITIONS_LIST})

  # Fedora/Debian package LLVM as one shared library. Fall back to the
  # component libraries when only static archives are available.
  if(LLVM_LINK_LLVM_DYLIB AND TARGET LLVM)
    target_link_libraries(lam_core PRIVATE LLVM)
  else()
    llvm_map_components_to_libnames(LAM_LLVM_LIBS
      core support irreader executionengine mcjit native linker bitreader)
    target_link_libraries(lam_core PRIVATE ${LAM_LLVM_LIBS})
  endif()
else()
  find_program(LLVM_CONFIG_EXECUTABLE
    NAMES llvm-config llvm-config-22 llvm-config-21 llvm-config-20 llvm-config-19 llvm-config-18)

  if(NOT LLVM_CONFIG_EXECUTABLE)
    message(FATAL_ERROR
      "LLVM development files were not found.\n"
      "Install the development package, or pass -DLLVM_DIR=<prefix>/lib64/cmake/llvm\n"
      "or -DLLVM_CONFIG_EXECUTABLE=<path/to/llvm-config>.")
  endif()

  execute_process(COMMAND ${LLVM_CONFIG_EXECUTABLE} --version
    OUTPUT_VARIABLE LLVM_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND ${LLVM_CONFIG_EXECUTABLE} --includedir
    OUTPUT_VARIABLE LLVM_INCLUDEDIR OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND ${LLVM_CONFIG_EXECUTABLE} --libdir
    OUTPUT_VARIABLE LLVM_LIBDIR OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND ${LLVM_CONFIG_EXECUTABLE} --cxxflags
    OUTPUT_VARIABLE LLVM_CXXFLAGS OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND ${LLVM_CONFIG_EXECUTABLE} --link-shared --libs
    OUTPUT_VARIABLE LLVM_LIBS OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND ${LLVM_CONFIG_EXECUTABLE} --link-shared --system-libs
    OUTPUT_VARIABLE LLVM_SYSTEM_LIBS OUTPUT_STRIP_TRAILING_WHITESPACE)

  separate_arguments(LLVM_CXXFLAGS_LIST UNIX_COMMAND "${LLVM_CXXFLAGS}")
  separate_arguments(LLVM_LIBS_LIST UNIX_COMMAND "${LLVM_LIBS} ${LLVM_SYSTEM_LIBS}")

  # llvm-config also reports -std=c++17; drop it so CMAKE_CXX_STANDARD (and the
  # standard library BMI) stay on C++23.
  list(FILTER LLVM_CXXFLAGS_LIST EXCLUDE REGEX "^-std=")

  target_include_directories(lam_core SYSTEM PRIVATE ${LLVM_INCLUDEDIR})
  target_compile_options(lam_core PRIVATE ${LLVM_CXXFLAGS_LIST})
  target_link_directories(lam_core PRIVATE ${LLVM_LIBDIR})
  target_link_libraries(lam_core PRIVATE ${LLVM_LIBS_LIST})
endif()

string(REGEX MATCH "^([0-9]+)" LAM_LLVM_MAJOR "${LLVM_VERSION}")
if(NOT "${LAM_LLVM_MAJOR}" STREQUAL "" AND ${LAM_BITCODE_COMPILER_MAJOR} GREATER ${LAM_LLVM_MAJOR})
  message(FATAL_ERROR
    "LAM_BITCODE_COMPILER is Clang ${LAM_BITCODE_COMPILER_MAJOR}, but the linked LLVM is ${LLVM_VERSION}.\n"
    "LLVM ${LAM_LLVM_MAJOR} cannot read bitcode produced by newer Clang ${LAM_BITCODE_COMPILER_MAJOR}.\n"
    "Set LAM_BITCODE_COMPILER to a Clang++ executable whose major version is <= ${LAM_LLVM_MAJOR}.")
endif()

install(TARGETS lam RUNTIME DESTINATION bin)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
