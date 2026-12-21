// A consumer that imports a module whose types have a std::alternative_traits
// specialization can match on them without importing 'std' itself: the
// primary template is reachable (not visible) through the module that imports
// 'std' privately.

// RUN: rm -rf %t && mkdir %t && split-file %s %t
//
// RUN: %clang_cc1 -std=c++2d -Wno-reserved-module-identifier -emit-module-interface %t/std.cppm -o %t/std.pcm
// RUN: %clang_cc1 -std=c++2d -fmodule-file=std=%t/std.pcm -emit-module-interface %t/miracle.cppm -o %t/Miracle.pcm
// RUN: %clang_cc1 -std=c++2d -fmodule-file=std=%t/std.pcm -emit-module-interface %t/plain.cppm -o %t/Plain.pcm
// RUN: %clang_cc1 -std=c++2d -emit-module-interface %t/nostd.cppm -o %t/NoStd.pcm
//
// The consumer has no 'import std;'.
// RUN: %clang_cc1 -std=c++2d -fmodule-file=std=%t/std.pcm -fmodule-file=Miracle=%t/Miracle.pcm -fsyntax-only -verify %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -fmodule-file=std=%t/std.pcm -fmodule-file=Miracle=%t/Miracle.pcm -emit-llvm -o - %t/use.cpp | FileCheck %s
//
// Control: the consumer imports 'std' as well.
// RUN: %clang_cc1 -std=c++2d -fmodule-file=std=%t/std.pcm -fmodule-file=Miracle=%t/Miracle.pcm -fsyntax-only -verify %t/control.cpp
//
// Reduced module interfaces.
// RUN: %clang_cc1 -std=c++2d -Wno-reserved-module-identifier -emit-reduced-module-interface %t/std.cppm -o %t/std.reduced.pcm
// RUN: %clang_cc1 -std=c++2d -fmodule-file=std=%t/std.reduced.pcm -emit-reduced-module-interface %t/miracle.cppm -o %t/Miracle.reduced.pcm
// RUN: %clang_cc1 -std=c++2d -fmodule-file=std=%t/std.reduced.pcm -fmodule-file=Miracle=%t/Miracle.reduced.pcm -fsyntax-only -verify %t/use.cpp
//
// Negative: 'std' is reachable but the type has no specialization (the trait
// is found and is incomplete for the type), and 'std' is not reachable at all
// (the trait is not found).
// RUN: %clang_cc1 -std=c++2d -fmodule-file=std=%t/std.pcm -fmodule-file=Plain=%t/Plain.pcm -fsyntax-only -verify %t/plain-use.cpp
// RUN: %clang_cc1 -std=c++2d -fmodule-file=NoStd=%t/NoStd.pcm -fsyntax-only -verify %t/nostd-use.cpp

// CHECK: define {{.*}} @_Z3usev

//--- std.cppm
module;
namespace std {
template <class T> struct alternative_traits;
struct alternative_info {
  decltype(^^int) info = {};
  bool empty = false;
  consteval alternative_info(decltype(^^int) info = {}, bool empty = false)
      : info(info), empty(empty) {}
};
} // namespace std
export module std;
export namespace std {
using std::alternative_info;
using std::alternative_traits;
} // namespace std

//--- miracle.cppm
export module Miracle;
import std;

export namespace miracle {
struct None_t final {};
constexpr inline None_t None{};

template <class T> class Option final {
public:
  constexpr Option() noexcept = default;
  constexpr Option(T value) noexcept : value_(value), has_value_(true) {}
  constexpr Option(None_t) noexcept {}
  constexpr bool is_some() const noexcept { return has_value_; }
  constexpr T unwrap() const { return value_; }

private:
  T value_{};
  bool has_value_{};
};
} // namespace miracle

using namespace miracle;

template <class T> struct std::alternative_traits<Option<T>> {
  static constexpr std::alternative_info alternatives[2] = {
      std::alternative_info{^^None, true},
      ^^T,
  };
  static constexpr bool has_residual_states{};
  enum class state : bool { none = false, some = true };
  static constexpr state index(const Option<T> &opt) noexcept {
    return opt.is_some() ? state::some : state::none;
  }
  template <state S, class Self>
  static constexpr decltype(auto) get(Self &&self) noexcept {
    return static_cast<Self &&>(self).unwrap();
  }
};

//--- use.cpp
// expected-no-diagnostics
import Miracle;
using namespace miracle;

constexpr int bind(const Option<unsigned> &o) {
  return match (o) {
    case {unsigned v} => (int)v;
    case {} => -1;
  };
}
static_assert(bind(Option<unsigned>{5u}) == 5);
static_assert(bind(Option<unsigned>{None}) == -1);

constexpr int value_pattern(const Option<int> &o) {
  return match (o) {
    case None => 0;
    case {int v} => v;
  };
}
static_assert(value_pattern(Option<int>{None}) == 0);
static_assert(value_pattern(Option<int>{7}) == 7);

int use() { return bind(Option<unsigned>{2u}) + value_pattern(Option<int>{3}); }

//--- control.cpp
// expected-no-diagnostics
import std;
import Miracle;
using namespace miracle;

constexpr int bind(const Option<unsigned> &o) {
  return match (o) {
    case {unsigned v} => (int)v;
    case {} => -1;
  };
}
static_assert(bind(Option<unsigned>{5u}) == 5);
static_assert(bind(Option<unsigned>{None}) == -1);

//--- plain.cppm
export module Plain;
import std;
export struct Plain { int value; };

//--- plain-use.cpp
import Plain;
int use(Plain p) {
  return match (p) {
    case {int v} => v; // expected-error {{implicit instantiation of undefined template 'std::alternative_traits<Plain>'}}
    // expected-note@* {{template is declared here}}
    case _ => 0;
  };
}

//--- nostd.cppm
export module NoStd;
export struct NoStd { int value; };

//--- nostd-use.cpp
import NoStd;
int use(NoStd p) {
  return match (p) {
    case {int v} => v; // expected-error {{type NoStd does not provide a usable 'std::alternative_traits' specialization}}
    case _ => 0;
  };
}
