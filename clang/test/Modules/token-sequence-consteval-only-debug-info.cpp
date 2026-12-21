// REQUIRES: x86-registered-target
// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -I %S/../Reflection/Inputs -Wno-undefined-inline -emit-reduced-module-interface %t/macros.cppm -o %t/macros.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -I %S/../Reflection/Inputs -Wno-undefined-inline -fmodule-file=macros=%t/macros.pcm -debug-info-kind=constructor -emit-llvm -o /dev/null -verify %t/use.cpp

// std::meta::token_sequence read from a module is consteval-only because of
// its hidden member. Describing a using-declaration of a macro that takes one
// in the debug information (constructor homing looks at the members of the
// class) reads all the members of the class; reading a member that mentions
// the class itself asks whether it is consteval-only while the members are
// not yet part of the class. That answer, "no", was remembered, and a
// template macro instantiated later (for the constraint of a member template,
// as here) hit "expected an expression of consteval-only type".

//--- macros.cppm
module;
#include "token-sequence.h"
export module macros;

export __macro keep(std::meta::token_sequence t) { return ^^{ (\(t)) }; }

export template <class T> __macro fwd(T &&value) {
  return ^^{ static_cast<T &&>(\(value)) };
}

export template <class T> struct Box {
  template <class Fn>
    requires requires(Fn &&predicate) { fwd!(predicate)(T{}); }
  constexpr bool test(Fn &&) const { return true; }
};

//--- use.cpp
// expected-no-diagnostics
import macros;

using ::keep;

constexpr Box<int> box;
static_assert(box.test([](int) { return true; }));
