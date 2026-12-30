//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03 || c++11 || c++14 || c++17 || c++20 || c++23

// <meta>

// [meta.reflection.member.queries]
//
// consteval vector<info> enumerators_of(info type_enum);
//
// Returns the enumerators of the enumeration represented by dealias(type_enum), in
// the order in which they are declared.

#include <meta>
#include <type_traits>
#include <vector>

using namespace std::meta;

// Several enumerators have the same value: they are told apart by their identity.
enum class State { First = 1, Second = 1, Third = 2 };
enum Unscoped { u0, u1 = 0, u2 };
enum class Empty {};
enum class Redeclared : int;
enum class Redeclared : int { x, y };
enum class Redeclared : int;
struct Outer {
  enum class Nested { n0, n1 };
  using Alias = Nested;
};

using A = State;
using B = A;
typedef B C;
typedef Unscoped UnscopedAlias;
using EmptyAlias      = Empty;
using RedeclaredAlias = Redeclared;
using ConstAlias      = const State;
template <class T>
using Identity = T;
template <class T>
struct Holder {
  using type = T;
  enum class Member { m0 = sizeof(T), m1 = 1 };
  using MemberAlias = Member;
};
extern State object;

consteval bool same(info alias, std::vector<info> expected) { return enumerators_of(alias) == expected; }

consteval std::vector<info> state() { return {^^State::First, ^^State::Second, ^^State::Third}; }

static_assert(same(^^State, state()));
static_assert(^^State::First != ^^State::Second);
static_assert(same(^^A, state()) && same(^^B, state()) && same(^^C, state()));
static_assert(same(^^ConstAlias, state()) && same(^^const State, state()));
static_assert(same(^^Identity<State>, state()) && same(^^Identity<C>, state()));
static_assert(same(^^Holder<B>::type, state()) && same(^^std::type_identity_t<C>, state()));
static_assert(same(^^decltype(object), state()));
static_assert(same(dealias(^^C), state()));

static_assert(same(^^Unscoped, {^^u0, ^^u1, ^^u2}) && same(^^UnscopedAlias, {^^u0, ^^u1, ^^u2}));
static_assert(same(^^Empty, {}) && same(^^EmptyAlias, {}));
static_assert(same(^^RedeclaredAlias, {^^Redeclared::x, ^^Redeclared::y}));
static_assert(same(^^Outer::Alias, {^^Outer::Nested::n0, ^^Outer::Nested::n1}));

// Dependent aliases. The definition of the member enumeration is instantiated.
template <class T>
struct Dependent {
  using Alias  = T;
  using Member = Holder<T>::MemberAlias;
  static consteval bool test() {
    return same(^^Alias, state()) && same(^^T, state()) && enumerators_of(^^Member).size() == 2 &&
           enumerators_of(^^Member)[0] == ^^Holder<T>::Member::m0;
  }
};
static_assert(Dependent<State>::test() && Dependent<C>::test());

// A member enumeration that is defined outside of its class template is instantiated.
template <class T>
struct Later {
  enum class E : int;
  enum class Never : int;
  using Alias = E;
};
template <class T>
enum class Later<T>::E : int { size = sizeof(T), other };
template <>
enum class Later<long>::E : int { special };
static_assert(is_enumerable_type(^^Later<int>::Alias) && enumerators_of(^^Later<int>::Alias).size() == 2);
static_assert(enumerators_of(^^Later<char>::E).size() == 2 && enumerators_of(^^Later<long>::Alias).size() == 1);
static_assert(extract<Later<char>::E>(enumerators_of(^^Later<char>::E)[0]) == Later<char>::E(1));
static_assert(!is_enumerable_type(^^Later<int>::Never));

// Neither an alias of another type nor an enumeration that is not defined is one that
// has enumerators.
enum class Undefined : int;
using UndefinedAlias = Undefined;
using IntAlias       = int;
using ClassAlias     = Outer;
using ReferenceAlias = State&;

consteval bool throws(info r) {
  try {
    (void)enumerators_of(r);
  } catch (const exception&) {
    return true;
  }
  return false;
}
static_assert(throws(^^Undefined) && throws(^^UndefinedAlias));
static_assert(throws(^^int) && throws(^^IntAlias) && throws(^^ClassAlias) && throws(^^ReferenceAlias));
static_assert(throws(^^::) && throws(^^State::First) && throws(^^object) && throws(info{}));

int main(int, char**) { return 0; }
