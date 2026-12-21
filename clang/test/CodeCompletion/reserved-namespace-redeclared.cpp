// RUN: rm -rf %t
// RUN: mkdir -p %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -fsyntax-only -std=c++20 -I %t -code-completion-at=%t/use.cpp:8:3 %t/use.cpp | FileCheck %s --implicit-check-not="COMPLETION: __impl"

// A namespace with an implementation-reserved name that a system header
// declares is not offered even if the declaration found is a later one in a
// file of the user: the module of the standard library re-opens the namespaces
// of the library in files that are not system headers.

//--- lib.h
#pragma clang system_header
namespace lib {
inline namespace __impl {
struct info {};
} // namespace __impl
} // namespace lib

//--- use.cpp
#include "lib.h"
namespace lib {
inline namespace __impl {}
namespace __mine {}
} // namespace lib
using namespace lib;
void f() {
  
  // CHECK: COMPLETION: __mine : __mine::
  // CHECK: COMPLETION: info : info
}
