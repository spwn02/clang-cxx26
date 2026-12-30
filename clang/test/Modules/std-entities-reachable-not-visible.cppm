// The compiler asks for some standard library entities by name: std::tuple_size
// and std::tuple_element (structured bindings), std::type_info (typeid),
// std::source_location::__impl, std::coroutine_traits, std::coroutine_handle
// and std::nothrow (coroutines), and std::meta::token_sequence and
// std::meta::__make_exception (reflection). A declaration of each only needs to
// be reachable, not visible: a translation unit that imports a module which
// itself imports 'std' (without re-exporting it) can use that module's types
// without importing 'std' too.
//
// std::initializer_list is the exception: it has to be visible, which
// clang/test/Modules/pr60775.cppm requires.
//
// A declaration that is hidden and not reachable is not found: the lookup
// first finds the hidden declarations and then has to drop the ones that are not
// reachable, so that the consumer gets the same errors as when 'std' declares
// nothing. That is checked for 'std' entities in a private module fragment and
// in a module implementation partition, each with a control that is reachable.

// RUN: rm -rf %t && mkdir %t && split-file %s %t
//
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -Wno-reserved-module-identifier -emit-module-interface %t/std.cppm -o %t/std.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.pcm -emit-module-interface %t/lib.cppm -o %t/Lib.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -emit-module-interface %t/nostd.cppm -o %t/NoStd.pcm
//
// Every consumer below has no 'import std;'.
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.pcm -fmodule-file=Lib=%t/Lib.pcm -fsyntax-only -verify %t/structured-binding.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.pcm -fmodule-file=Lib=%t/Lib.pcm -fsyntax-only -verify %t/typeid.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.pcm -fmodule-file=Lib=%t/Lib.pcm -fsyntax-only -verify %t/source-location.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.pcm -fmodule-file=Lib=%t/Lib.pcm -fsyntax-only -verify %t/coroutine.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.pcm -fmodule-file=Lib=%t/Lib.pcm -fsyntax-only -verify %t/meta-exception.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.pcm -fmodule-file=Lib=%t/Lib.pcm -fsyntax-only -verify %t/token-sequence.cpp
//
// Control: a consumer that imports 'std' as well.
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.pcm -fmodule-file=Lib=%t/Lib.pcm -fsyntax-only -verify %t/control.cpp
//
// Reduced module interfaces.
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -Wno-reserved-module-identifier -emit-reduced-module-interface %t/std.cppm -o %t/std.reduced.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.reduced.pcm -emit-reduced-module-interface %t/lib.cppm -o %t/Lib.reduced.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.reduced.pcm -fmodule-file=Lib=%t/Lib.reduced.pcm -fsyntax-only -verify %t/structured-binding.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.reduced.pcm -fmodule-file=Lib=%t/Lib.reduced.pcm -fsyntax-only -verify %t/typeid.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.reduced.pcm -fmodule-file=Lib=%t/Lib.reduced.pcm -fsyntax-only -verify %t/source-location.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.reduced.pcm -fmodule-file=Lib=%t/Lib.reduced.pcm -fsyntax-only -verify %t/coroutine.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.reduced.pcm -fmodule-file=Lib=%t/Lib.reduced.pcm -fsyntax-only -verify %t/meta-exception.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.reduced.pcm -fmodule-file=Lib=%t/Lib.reduced.pcm -fsyntax-only -verify %t/token-sequence.cpp
//
// Negative: std::initializer_list stays visible-only, and when 'std' is not
// reachable at all the entities are still not found.
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.pcm -fmodule-file=Lib=%t/Lib.pcm -fsyntax-only -verify %t/initializer-list.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=std=%t/std.reduced.pcm -fmodule-file=Lib=%t/Lib.reduced.pcm -fsyntax-only -verify %t/initializer-list.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=NoStd=%t/NoStd.pcm -fsyntax-only -verify %t/nostd-use.cpp
//
// Negative: hidden and not reachable. The 'std' entities are declared in the
// private module fragment of PrivFrag, which is never reachable
// ([module.reach]), and in the implementation partition ImplPart:Impl, which
// is not reachable from a translation unit that imports ImplPart. Both are
// found when hidden declarations are allowed, and must then be rejected.
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -emit-module-interface %t/private-fragment.cppm -o %t/PrivFrag.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=PrivFrag=%t/PrivFrag.pcm -fsyntax-only -verify %t/unreachable-use.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -emit-reduced-module-interface %t/private-fragment.cppm -o %t/PrivFrag.reduced.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=PrivFrag=%t/PrivFrag.reduced.pcm -fsyntax-only -verify %t/unreachable-use.cpp
//
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -emit-module-interface %t/impl-partition-impl.cppm -o %t/ImplPart-Impl.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -Wno-import-implementation-partition-unit-in-interface-unit -fmodule-file=ImplPart:Impl=%t/ImplPart-Impl.pcm -emit-module-interface %t/impl-partition.cppm -o %t/ImplPart.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=ImplPart:Impl=%t/ImplPart-Impl.pcm -fmodule-file=ImplPart=%t/ImplPart.pcm -fsyntax-only -verify %t/unreachable-partition-use.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -emit-reduced-module-interface %t/impl-partition-impl.cppm -o %t/ImplPart-Impl.reduced.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -Wno-import-implementation-partition-unit-in-interface-unit -fmodule-file=ImplPart:Impl=%t/ImplPart-Impl.reduced.pcm -emit-reduced-module-interface %t/impl-partition.cppm -o %t/ImplPart.reduced.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=ImplPart:Impl=%t/ImplPart-Impl.reduced.pcm -fmodule-file=ImplPart=%t/ImplPart.reduced.pcm -fsyntax-only -verify %t/unreachable-partition-use.cpp
//
// Controls: the same declarations, hidden in the consumer but reachable (in the
// purview of a module interface unit, and in a module interface partition),
// are found.
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -emit-module-interface %t/reachable.cppm -o %t/Reach.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=Reach=%t/Reach.pcm -fsyntax-only -verify %t/reachable-use.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -emit-reduced-module-interface %t/reachable.cppm -o %t/Reach.reduced.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=Reach=%t/Reach.reduced.pcm -fsyntax-only -verify %t/reachable-use.cpp
//
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -emit-module-interface %t/iface-partition-std.cppm -o %t/IfacePart-Std.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=IfacePart:Std=%t/IfacePart-Std.pcm -emit-module-interface %t/iface-partition.cppm -o %t/IfacePart.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=IfacePart:Std=%t/IfacePart-Std.pcm -fmodule-file=IfacePart=%t/IfacePart.pcm -fsyntax-only -verify %t/reachable-partition-use.cpp
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -emit-reduced-module-interface %t/iface-partition-std.cppm -o %t/IfacePart-Std.reduced.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=IfacePart:Std=%t/IfacePart-Std.reduced.pcm -emit-reduced-module-interface %t/iface-partition.cppm -o %t/IfacePart.reduced.pcm
// RUN: %clang_cc1 -std=c++2d -fcxx-exceptions -fexceptions -fmodule-file=IfacePart:Std=%t/IfacePart-Std.reduced.pcm -fmodule-file=IfacePart=%t/IfacePart.reduced.pcm -fsyntax-only -verify %t/reachable-partition-use.cpp

//--- std.cppm
module;
namespace std {
using size_t = decltype(sizeof(0));

// <tuple>
template <class T> struct tuple_size;
template <size_t I, class T> struct tuple_element;

// <initializer_list>
template <class E> class initializer_list {
  const E *b_;
  size_t n_;

public:
  constexpr initializer_list() : b_(nullptr), n_(0) {}
  constexpr const E *begin() const { return b_; }
  constexpr const E *end() const { return b_ + n_; }
  constexpr size_t size() const { return n_; }
};

// <typeinfo>
class type_info {
public:
  virtual ~type_info();
  const char *nm_;
};

// <source_location>
struct source_location {
  struct __impl {
    const char *_M_file_name;
    const char *_M_function_name;
    unsigned _M_line;
    unsigned _M_column;
  };
  const __impl *_M_impl = nullptr;
  static consteval source_location
  current(const __impl *p = __builtin_source_location()) noexcept {
    source_location s;
    s._M_impl = p;
    return s;
  }
  constexpr unsigned line() const noexcept { return _M_impl->_M_line; }
};

// <coroutine>
template <class R, class... Args> struct coroutine_traits {
  using promise_type = typename R::promise_type;
};
template <class P = void> struct coroutine_handle;
template <> struct coroutine_handle<void> {
  static coroutine_handle from_address(void *a) noexcept {
    coroutine_handle h;
    h.p_ = a;
    return h;
  }
  void *address() const noexcept { return p_; }
  void resume() const {}
  void destroy() const {}
  bool done() const { return false; }
  void *p_ = nullptr;
};
template <class P> struct coroutine_handle : coroutine_handle<void> {
  static coroutine_handle from_address(void *a) noexcept {
    coroutine_handle h;
    h.p_ = a;
    return h;
  }
  static coroutine_handle from_promise(P &p) noexcept {
    coroutine_handle h;
    h.p_ = &p;
    return h;
  }
};
struct suspend_always {
  constexpr bool await_ready() const noexcept { return false; }
  constexpr void await_suspend(coroutine_handle<>) const noexcept {}
  constexpr void await_resume() const noexcept {}
};

// <new>
struct nothrow_t {
  explicit nothrow_t() = default;
};
extern const nothrow_t nothrow;

// <meta>
namespace meta {
using info = decltype(^^int);
struct exception {
  info from;
  const char *what;
};
consteval info __make_exception(info from, const char *what) {
  throw exception{from, what};
}
class token_sequence {
public:
  constexpr token_sequence() noexcept = default;
};
} // namespace meta
} // namespace std
export module std;
export namespace std {
using std::coroutine_handle;
using std::coroutine_traits;
using std::initializer_list;
using std::nothrow;
using std::nothrow_t;
using std::size_t;
using std::source_location;
using std::suspend_always;
using std::tuple_element;
using std::tuple_size;
using std::type_info;
namespace meta {
using std::meta::__make_exception;
using std::meta::exception;
using std::meta::info;
using std::meta::token_sequence;
} // namespace meta
} // namespace std

//--- lib.cppm
export module Lib;
import std;

export namespace lib {
// A tuple-like class whose members cannot be bound as a plain class.
class Pair {
  int a_;
  int b_;

public:
  constexpr Pair(int a, int b) : a_(a), b_(b) {}
  template <std::size_t I> constexpr int get() const { return I == 0 ? a_ : b_; }
};
} // namespace lib
template <> struct std::tuple_size<lib::Pair> {
  static constexpr std::size_t value = 2;
};
template <std::size_t I> struct std::tuple_element<I, lib::Pair> {
  using type = int;
};
export namespace lib {
constexpr Pair make_pair(int a, int b) { return Pair(a, b); }

struct Sink {
  constexpr Sink(std::initializer_list<int>) {}
};

inline const std::type_info &int_type_info() { return typeid(int); }

consteval unsigned here(std::source_location l = std::source_location::current()) {
  return l.line();
}
template <class T> constexpr const void *raw_location() {
  return __builtin_source_location();
}

struct Task {
  struct promise_type {
    Task get_return_object() { return {}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};

// Asking a metafunction about something it rejects throws a std::meta::exception.
consteval bool throws(std::meta::info r) {
  try {
    (void)__metafunction(98, r, ^^Pair, 0u, ^^throws);
  } catch (const std::meta::exception &) {
    return true;
  }
  return false;
}
} // namespace lib

//--- structured-binding.cpp
// expected-no-diagnostics
import Lib;
int f() {
  auto [a, b] = lib::make_pair(1, 2);
  return a + b;
}

//--- initializer-list.cpp
import Lib;
auto list = {1, 2, 3}; // expected-error {{cannot deduce type of initializer list because std::initializer_list was not found}}
int sum() {
  int n = 0;
  for (int x : {1, 2, 3}) // expected-error {{cannot deduce type of initializer list because std::initializer_list was not found}}
    n += x;
  return n;
}

//--- typeid.cpp
// expected-no-diagnostics
import Lib;
const void *f() { return &typeid(int); }

//--- source-location.cpp
// expected-no-diagnostics
import Lib;
const void *p = __builtin_source_location();
const void *q = lib::raw_location<int>();
static_assert(lib::here() > 0);

//--- coroutine.cpp
// expected-no-diagnostics
import Lib;
lib::Task coro() { co_return; }

//--- meta-exception.cpp
// expected-no-diagnostics
import Lib;
static_assert(lib::throws(^^::));

//--- token-sequence.cpp
// expected-no-diagnostics
import Lib;
constexpr auto tokens = ^^{ int x; };
constexpr bool consteval_only = __is_consteval_only(decltype(^^{ x }));

//--- control.cpp
// expected-no-diagnostics
import std;
import Lib;
int f() {
  auto [a, b] = lib::make_pair(1, 2);
  return a + b;
}
auto list = {1, 2, 3};
const void *g() { return &typeid(int); }
static_assert(lib::here() > 0);
lib::Task coro() { co_return; }
static_assert(lib::throws(^^::));
constexpr auto tokens = ^^{ int x; };

//--- nostd.cppm
export module NoStd;
export class Pair {
  int a_;
  int b_;

public:
  constexpr Pair(int a, int b) : a_(a), b_(b) {}
};

//--- nostd-use.cpp
import NoStd;
namespace std {} // 'std' exists, but declares nothing.
int f() {
  auto [a, b] = Pair(1, 2); // expected-error {{cannot bind private member 'a_'}}
                            // expected-note@* {{declared private here}}
  return 0;
}
auto list = {1, 2, 3}; // expected-error {{cannot deduce type of initializer list because std::initializer_list was not found}}
const void *g() { return &typeid(int); } // expected-error {{you need to include <typeinfo> or import std before using the 'typeid' operator}}

// The declarations a module offers to its importers. They do not depend on
// 'std'; the entities the compiler needs from it are declared next to them in
// std-entities.h, where the test wants them.
//--- api.h
export namespace api {
class Pair {
  int a_;
  int b_;

public:
  constexpr Pair(int a, int b) : a_(a), b_(b) {}
  template <unsigned I> constexpr int get() const { return I == 0 ? a_ : b_; }
};
constexpr Pair make_pair(int a, int b) { return Pair(a, b); }

struct Awaiter {
  bool await_ready() const noexcept { return false; }
  void await_suspend(auto) const noexcept {}
  void await_resume() const noexcept {}
};
struct Task {
  struct promise_type {
    Task get_return_object() { return {}; }
    Awaiter initial_suspend() noexcept { return {}; }
    Awaiter final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};
} // namespace api

//--- std-entities.h
namespace std {
using size_t = decltype(sizeof(0));
template <class T> struct tuple_size;
template <size_t I, class T> struct tuple_element;
class type_info {
public:
  virtual ~type_info();
  const char *nm_;
};
struct source_location {
  struct __impl {
    const char *_M_file_name;
    const char *_M_function_name;
    unsigned _M_line;
    unsigned _M_column;
  };
};
template <class R, class... Args> struct coroutine_traits {
  using promise_type = typename R::promise_type;
};
template <class P = void> struct coroutine_handle;
template <> struct coroutine_handle<void> {
  static coroutine_handle from_address(void *a) noexcept {
    coroutine_handle h;
    h.p_ = a;
    return h;
  }
  void *address() const noexcept { return p_; }
  void resume() const {}
  void destroy() const {}
  bool done() const { return false; }
  void *p_ = nullptr;
};
template <class P> struct coroutine_handle : coroutine_handle<void> {
  static coroutine_handle from_address(void *a) noexcept {
    coroutine_handle h;
    h.p_ = a;
    return h;
  }
  static coroutine_handle from_promise(P &p) noexcept {
    coroutine_handle h;
    h.p_ = &p;
    return h;
  }
};
namespace meta {
using info = decltype(^^int);
class token_sequence {
public:
  constexpr token_sequence() noexcept = default;
};
} // namespace meta
} // namespace std

//--- tuple-size-spec.h
template <> struct std::tuple_size<api::Pair> {
  static constexpr std::size_t value = 2;
};
template <std::size_t I> struct std::tuple_element<I, api::Pair> {
  using type = int;
};

//--- private-fragment.cppm
export module PrivFrag;
#include "api.h"
module :private;
#include "std-entities.h"
#include "tuple-size-spec.h"

//--- impl-partition-impl.cppm
module ImplPart:Impl;
#include "std-entities.h"

//--- impl-partition.cppm
export module ImplPart;
import :Impl;
#include "api.h"

//--- reachable.cppm
export module Reach;
#include "api.h"
#include "std-entities.h"
#include "tuple-size-spec.h"

//--- iface-partition-std.cppm
export module IfacePart:Std;
#include "std-entities.h"

//--- iface-partition.cppm
export module IfacePart;
import :Std;
#include "api.h"

// The consumers have no 'import std;'. 'std' exists, but what the module
// declares in it cannot be reached, so every entity is missing: this is
// nostd-use.cpp.
//--- unreachable-use.cpp
import PrivFrag;
namespace std {}
int f() {
  auto [a, b] = api::make_pair(1, 2); // expected-error {{cannot bind private member 'a_'}}
                                      // expected-note@* {{declared private here}}
  return a + b;
}
const void *g() { return &typeid(int); } // expected-error {{you need to include <typeinfo> or import std before using the 'typeid' operator}}
const void *p = __builtin_source_location(); // expected-error {{'std::source_location::__impl' was not found; it must be defined before '__builtin_source_location' is called}}
api::Task coro() { co_return; } // expected-error {{std::coroutine_traits type was not found; include <coroutine> before defining a coroutine}}
constexpr auto tokens = ^^{ int x; }; // expected-error {{a token sequence requires the definition of 'std::meta::token_sequence'; include <meta> or use 'import std;'}}

//--- unreachable-partition-use.cpp
import ImplPart;
namespace std {}
const void *g() { return &typeid(int); } // expected-error {{you need to include <typeinfo> or import std before using the 'typeid' operator}}
const void *p = __builtin_source_location(); // expected-error {{'std::source_location::__impl' was not found; it must be defined before '__builtin_source_location' is called}}
api::Task coro() { co_return; } // expected-error {{std::coroutine_traits type was not found; include <coroutine> before defining a coroutine}}
constexpr auto tokens = ^^{ int x; }; // expected-error {{a token sequence requires the definition of 'std::meta::token_sequence'; include <meta> or use 'import std;'}}

// The same consumers of a module where the entities are reachable.
//--- reachable-use.cpp
// expected-no-diagnostics
import Reach;
namespace std {}
int f() {
  auto [a, b] = api::make_pair(1, 2);
  return a + b;
}
const void *g() { return &typeid(int); }
const void *p = __builtin_source_location();
api::Task coro() { co_return; }
constexpr auto tokens = ^^{ int x; };

//--- reachable-partition-use.cpp
// expected-no-diagnostics
import IfacePart;
namespace std {}
const void *g() { return &typeid(int); }
const void *p = __builtin_source_location();
api::Task coro() { co_return; }
constexpr auto tokens = ^^{ int x; };
