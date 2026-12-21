cmake_minimum_required(VERSION 3.24)
project(cxx29_macro_examples CXX)

# The examples need the fork's clang in C++29 mode with its libc++.
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "The macro examples need the fork's clang, not ${CMAKE_CXX_COMPILER_ID}")
endif()
include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_FLAGS "-std=c++29 -stdlib=libc++")
check_cxx_source_compiles("
#include <meta>
__macro one() { return ^^{ 1 }; }
int main() { return one!() - 1; }
" CXX29_MACROS_SUPPORTED)
unset(CMAKE_REQUIRED_FLAGS)
if(NOT CXX29_MACROS_SUPPORTED)
  message(FATAL_ERROR "${CMAKE_CXX_COMPILER} does not accept -std=c++29 expression macros")
endif()

# <toolchain>/bin/clang++ -> <toolchain>
get_filename_component(MACRO_TOOLCHAIN_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
get_filename_component(MACRO_TOOLCHAIN "${MACRO_TOOLCHAIN_BIN}" DIRECTORY)

add_compile_options(-std=c++29 -stdlib=libc++)
add_link_options(-stdlib=libc++
                 "-Wl,-rpath,${MACRO_TOOLCHAIN}/lib/x86_64-unknown-linux-gnu")
include_directories(include)

# Lyra (command-line parsing) is made available here and linked by the
# examples that use it. Nothing third-party is committed.
include(FetchContent)
FetchContent_Declare(lyra
  GIT_REPOSITORY https://github.com/bfgroup/Lyra
  GIT_TAG 4186a07f52392aaac31726c64c574d3496cdc13a)
FetchContent_MakeAvailable(lyra)

enable_testing()

# add_macro_example(<name>): demo/<name>.cpp -> demo_<name>, run by CTest.
function(add_macro_example name)
  add_executable(demo_${name} demo/${name}.cpp)
  add_test(NAME ${name} COMMAND demo_${name})
endfunction()

add_macro_example(hello_kit)
add_macro_example(bitflags)
add_macro_example(qty)
add_macro_example(json)
add_macro_example(html)
add_macro_example(format)
add_macro_example(tex)
add_macro_example(sql)
add_macro_example(regex)
add_macro_example(grammar)
add_macro_example(tr)
add_macro_example(closure)

# args! is built on Lyra: its demo and its run cases link it.
add_macro_example(args)
target_link_libraries(demo_args PRIVATE bfg::lyra)
add_executable(args_test test/args_test.cpp)
target_link_libraries(args_test PRIVATE bfg::lyra)
add_test(NAME args_test COMMAND args_test)
