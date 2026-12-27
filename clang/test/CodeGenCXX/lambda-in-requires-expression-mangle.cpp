// RUN: %clang_cc1 -std=c++20 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++20 -triple x86_64-windows-msvc -emit-llvm -o - %s | FileCheck %s --check-prefix=MSVC

// A lambda in the body of a requires-expression that a function template's
// requires-clause holds: the closure type is the one of a lambda in a
// requires-clause, and is mangled with the context of the template, as the
// body of a requires-expression is not a named entity. The mangler took the
// body of the requires-expression for a named declaration and asserted
// (cast<NamedDecl>) when it mangled the closure type that is declared in it.

template <class S>
int plain(S &&)
  requires requires { [] {}; }
{
  return 1;
}

// A local class of the lambda, and a nested lambda.
template <class S>
int local(S &&)
  requires requires {
    [] {
      struct L { int f() { return 1; } };
      return [] { return L{}.f(); }();
    };
  }
{
  return 2;
}

// More than one lambda: the closure types are told apart by their numbers.
template <class S>
int two(S &&)
  requires requires { [] {}; [](int) {}; }
{
  return 3;
}

int use() {
  int x = 0;
  return plain(x) + local(x) + two(x);
}

// The numbers are those of the order in which the names are mangled.
// CHECK: define linkonce_odr noundef i32 @"_Z5plainIRiEiOT_QrqXL3$_{{[0-9]+}}EE"(
// CHECK: define linkonce_odr noundef i32 @"_Z5localIRiEiOT_QrqXL3$_{{[0-9]+}}EE"(
// CHECK: define linkonce_odr noundef i32 @"_Z3twoIRiEiOT_QrqXL3$_{{[0-9]+}}EXL3$_{{[0-9]+}}EE"(

// The Microsoft mangling of a specialization does not hold its constraints.
// MSVC: define linkonce_odr dso_local noundef i32 @"??$plain@AEAH@@YAHAEAH@Z"(
// MSVC: define linkonce_odr dso_local noundef i32 @"??$local@AEAH@@YAHAEAH@Z"(
// MSVC: define linkonce_odr dso_local noundef i32 @"??$two@AEAH@@YAHAEAH@Z"(
