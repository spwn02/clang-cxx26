//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03 || c++11 || c++14 || c++17 || c++20 || c++23

// <meta>

// A consteval block of a function template completes a local class with
// define_aggregate: its members are looked up when the template is instantiated.

#include <cassert>
#include <meta>

using namespace std::meta;

struct Source {
  int a;
  long b;
};

template <class T>
constexpr int named(const T& source) {
  struct Opts;
  consteval { define_aggregate(^^Opts, {data_member_spec(^^int, {.name = "v"}), data_member_spec(^^T, {.name = "t"})}); }
  Opts opts{};
  opts.v           = 3;
  Opts* pointer    = &opts;
  pointer->t       = source;
  return opts.v + pointer->t.a + (*pointer).t.b;
}

template <class T>
constexpr int spliced(const T& source) {
  struct Opts;
  consteval {
    std::vector<info> specs;
    for (info member : nonstatic_data_members_of(^^T, access_context::unchecked()))
      specs.push_back(data_member_spec(type_of(member), {.name = identifier_of(member)}));
    define_aggregate(^^Opts, specs);
  }
  Opts opts{};
  template for (constexpr info member :
                std::define_static_array(nonstatic_data_members_of(^^Opts, access_context::unchecked()))) {
    if constexpr (identifier_of(member) == "a")
      opts.[:member:] = source.a;
    else
      opts.[:member:] = 10;
  }
  return opts.a + opts.b;
}

template <class T>
struct Class {
  constexpr auto member(this const Class&, T t) {
    struct Opts;
    consteval { define_aggregate(^^Opts, {data_member_spec(^^T, {.name = "v"})}); }
    return [](Opts opts) { return opts.v; }(Opts{t});
  }
};

// A class can be derived from the completed class.
template <class T>
constexpr int derived(T t) {
  struct Opts;
  consteval { define_aggregate(^^Opts, {data_member_spec(^^T, {.name = "v"})}); }
  struct Derived : Opts {
    constexpr Derived(T value) : Opts{value} {}
    constexpr Derived(const Derived&)            = default;
    constexpr Derived& operator=(const Derived&) = default;
    constexpr virtual ~Derived() {}
    constexpr int get() const { return Opts::v + this->v; }
    using Opts::v;
  };
  struct Second : Derived {
    using Derived::Derived;
    constexpr int get() const { return Derived::get() + Derived::v; }
  };
  struct Member {
    [[no_unique_address]] Opts opts;
  };
  static_assert(sizeof(Member) == sizeof(T));
  Second copy(0);
  copy = Second(t);
  return copy.get();
}

constexpr bool test() {
  assert(named(Source{1, 2}) == 6);
  assert(spliced(Source{1, 2}) == 11);
  assert(Class<long>().member(7) == 7);
  assert(derived(5) == 15);
  return true;
}

int main(int, char**) {
  test();
  static_assert(test());
  return 0;
}
