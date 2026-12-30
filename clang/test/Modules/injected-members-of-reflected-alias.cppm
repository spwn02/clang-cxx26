// The type of an injected member can be a reflected alias that a template
// argument provides. Its locations have to agree with the type, or it cannot be
// written to a module.

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cc1 -std=c++29 -I %S/../Reflection -Wno-undefined-inline -emit-module-interface -o fields.pcm fields.cppm
// RUN: %clang_cc1 -std=c++29 -fmodule-file=fields=fields.pcm -emit-module-interface -o chained.pcm chained.cppm
// RUN: %clang_cc1 -std=c++29 -fmodule-file=fields=fields.pcm -fmodule-file=chained=chained.pcm -fsyntax-only -verify use.cpp
// RUN: %clang_cc1 -std=c++29 -fmodule-file=fields=fields.pcm -fmodule-file=chained=chained.pcm -triple x86_64-linux-gnu -emit-llvm -o - use.cpp | FileCheck use.cpp
// RUN: %clang_cc1 -std=c++29 -fmodule-file=fields=fields.pcm -fmodule-file=chained=chained.pcm -ast-dump-all use.cpp > /dev/null
// RUN: %clang_cc1 -std=c++29 -I %S/../Reflection -Wno-undefined-inline -emit-reduced-module-interface -o fields.pcm fields.cppm
// RUN: %clang_cc1 -std=c++29 -fmodule-file=fields=fields.pcm -emit-module-interface -o chained.pcm chained.cppm
// RUN: %clang_cc1 -std=c++29 -fmodule-file=fields=fields.pcm -fmodule-file=chained=chained.pcm -fsyntax-only -verify use.cpp
// RUN: %clang_cc1 -std=c++29 -I %S/../Reflection -Wno-undefined-inline -x c++-header -emit-pch -o header.pch fields.h
// RUN: %clang_cc1 -std=c++29 -include-pch header.pch -Wno-undefined-inline -fsyntax-only -verify use.cpp

//--- fields.h
#define PCH
#include "Inputs/token-sequence.h"
namespace std::meta {
using info = decltype(^^::);
consteval auto queue_injection(token_sequence) -> void;
}
#ifndef EXPORT
#define EXPORT
#endif
#include "declarations.h"

//--- fields.cppm
module;
#include "Inputs/token-sequence.h"
namespace std::meta {
using info = decltype(^^::);
consteval auto queue_injection(token_sequence) -> void;
}
export module fields;
#define EXPORT export
#include "declarations.h"

//--- declarations.h
EXPORT struct User { int a; using inner = long; };
template <class T> struct Field {
  using type = T;
  using constant = const T;
  using pointer = T *;
  using reference = T &;
  struct nested { using type = T; template <class U> struct rebind { using type = U; }; };
  static constexpr auto reflected = ^^T;
};
using std::meta::queue_injection;

template <class F> consteval auto members() {
  auto t = ^^typename F::type;
  return ^^{ \(t) width; };
}
EXPORT struct Record { consteval { queue_injection(members<Field<int>>()); } };
EXPORT struct UserRecord { consteval { queue_injection(members<Field<User>>()); } };

template <class T> consteval auto direct() {
  auto t = ^^T;
  return ^^{ \(t) width; };
}
EXPORT struct Direct { consteval { queue_injection(direct<int>()); } };
template <class F> consteval auto fromMember() {
  auto t = F::reflected;
  return ^^{ \(t) width; };
}
EXPORT struct FromMember { consteval { queue_injection(fromMember<Field<int>>()); } };

template <class F> consteval auto kinds() {
  auto c = ^^typename F::constant;
  auto p = ^^typename F::pointer;
  auto r = ^^typename F::reference;
  auto n = ^^typename F::nested::type;
  auto b = ^^typename F::nested::template rebind<char>::type;
  auto i = ^^typename F::type::inner;
  return ^^{ \(c) c; \(p) p; \(r) r; \(n) n; \(b) b; \(i) i;
             const \(c) *pc; \(n) array[2]; auto f(\(p) x) const -> \(p) { return x; }
             static constexpr \(i) s = 7; using alias = \(n); };
}
EXPORT struct Kinds { consteval { queue_injection(kinds<Field<User>>()); } };

// Several fields from a pack, and a class template.
template <int N> struct Name;
template <class F, class... Rest> consteval auto all() {
  auto t = ^^typename F::type;
  if constexpr (sizeof...(Rest) == 0)
    return ^^{ \(t) last; };
  else
    return ^^{ \(t) \(std::meta::id("field", sizeof...(Rest))); } + all<Rest...>();
}
EXPORT template <class... Ts> struct Product {
  consteval { queue_injection(all<Field<Ts>...>()); }
};
EXPORT using Instantiated = Product<int, User, char>;
EXPORT constexpr Instantiated instantiated{1, {2}, 'c'};

//--- chained.cppm
export module chained;
export import fields;
export struct Derived : Record { Product<short, Kinds *> more; };

//--- use.cpp
// expected-no-diagnostics
#ifndef PCH
import chained;
static_assert(Derived{{1}, {2, nullptr}}.more.field1 == 2);
#endif
template <class T, class U> constexpr bool same = __is_same(T, U);

static_assert(Record{42}.width == 42 && same<decltype(Record::width), int>);
static_assert(UserRecord{{3}}.width.a == 3 && same<decltype(UserRecord::width), User>);
static_assert(Direct{4}.width == 4 && FromMember{5}.width == 5);

static_assert(same<decltype(Kinds::c), const User> && same<decltype(Kinds::p), User *>);
static_assert(same<decltype(Kinds::r), User &> && same<decltype(Kinds::n), User>);
static_assert(same<decltype(Kinds::b), char> && same<decltype(Kinds::i), long>);
static_assert(same<decltype(Kinds::pc), const User *> && same<decltype(Kinds::array), User[2]>);
static_assert(same<decltype(&Kinds::f), User *(Kinds::*)(User *) const>);
static_assert(Kinds::s == 7 && same<Kinds::alias, User>);

static_assert(instantiated.field2 == 1 && instantiated.field1.a == 2 && instantiated.last == 'c');
// Instantiated here for the first time.
static_assert(Product<long, User>{8, {9}}.last.a == 9 && same<decltype(Product<User *>::last), User *>);

int use(Record r, Kinds &k, Product<double, int> p) { return r.width + k.r.a + k.f(k.p)->a + p.last; }
// CHECK: define dso_local noundef i32 @_Z3useW6fields6Record
