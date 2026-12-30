//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20, c++23, c++26

// Objects that are only constructed on one of the paths through a match, cases
// with an alternative that an earlier case covers, and guards of conditions
// with an operand that has temporaries.

#include <cassert>
#include <expected>
#include <meta>
#include <optional>

#include "test_macros.h"

struct Counts {
  int constructed = 0;
  int destroyed   = 0;
  constexpr bool operator==(const Counts&) const = default;
};

// get<1> returns an object with a destructor by value.
struct Object {
  Counts* counts;
  int value;
  constexpr Object(Counts* c, int v) : counts(c), value(v) { ++counts->constructed; }
  constexpr Object(const Object& o) : counts(o.counts), value(o.value) { ++counts->constructed; }
  constexpr ~Object() { ++counts->destroyed; }
};
struct Is {
  int value;
  friend constexpr bool operator==(const Object& o, Is i) { return o.value == i.value; }
};
struct Subject {
  Counts* counts;
  int index;
  int value;
};
enum class Index { number, object };
template <>
struct std::alternative_traits<Subject> {
  static constexpr alternative_info alternatives[] = {^^int, ^^Object};
  static constexpr bool has_residual_states        = false;
  static constexpr Index index(const Subject& s) noexcept { return Index(s.index); }
  template <Index I>
  static constexpr decltype(auto) get(const Subject& s) {
    if constexpr (I == Index::number)
      return (s.value);
    else
      return Object(s.counts, s.value);
  }
};

constexpr int select(const Subject& s) {
  return match (s) {
    case { .object: Is{2} } => 1;
    case { .object: Is{3} or Is{4} } => 2;
    case _ => 9;
  };
}
constexpr int statement(const Subject& s) {
  match (s) {
    case { .object: Is{2} } => return 1;
    case { .object: Is{3} or Is{4} } => return 2;
    case _ => return 9;
  }
}
constexpr int condition(const Subject& s) {
  if (case { .object: Is{2} } = s)
    return 1;
  if (case { .object: Is{3} or Is{4} } = s)
    return 2;
  return 9;
}
constexpr int byValue(const Subject& s) {
  return match (s) {
    case { .object: auto o } if (o.value == 2) => o.value - 1;
    case { .object: auto o } if (o.value == 3 || o.value == 4) => 2;
    case _ => 9;
  };
}

constexpr void balanced(int (*f)(const Subject&)) {
  for (int index = 0; index != 2; ++index)
    for (int value = 1; value != 6; ++value) {
      Counts counts;
      int expected = index == 0 ? 9 : value == 2 ? 1 : value == 3 || value == 4 ? 2 : 9;
      assert(f({&counts, index, value}) == expected);
      assert(counts.constructed == counts.destroyed);
      assert(index == 1 || counts.constructed == 0);
    }
}

#ifndef TEST_HAS_NO_EXCEPTIONS
struct Throws {
  friend bool operator==(const Object&, Throws) { throw 1; }
};
void exceptions() {
  for (int index = 0; index != 2; ++index) {
    Counts counts;
    Subject s{&counts, index, 1};
    int result = 0;
    try {
      result = match (s) {
        case { .object: Throws{} } => 1;
        case { .number: _ } => throw 2;
        case _ => 3;
      };
    } catch (int e) {
      result = 10 + e;
    }
    assert(result == (index == 1 ? 11 : 12));
    assert(counts.constructed == index && counts.destroyed == index);
  }
}
#endif

// An earlier case covers one alternative of the or-pattern, not the case.
template <class T>
constexpr int coveredAlternative(const T& t) {
  return match (t) {
    case { .value } => 1;
    case ({ .value: 3 } or { .error: _ }) => 2;
    case _ => 0;
  };
}

// The variables of a test that is known on one path are not there on another.
struct Pair {
  std::optional<int> first;
  std::expected<std::expected<int, char>, char> second;
};
constexpr int nested(const Pair& p, bool guard) {
  return match (p) {
    case [_, { .value: { .value: auto&& v } }] if (guard) => v;
    case [{ .value: 1 }, { .value: { .value: auto&& v } }] => v + 5;
    case _ => 0;
  };
}

// The first operand has temporaries, and its pattern several candidates.
struct Two {
  std::expected<int, int> first;
  Subject second;
};
constexpr int guarded(const Two& t, int limit) {
  if (case [{ int: auto v }, { .object: Is{1} }] = t and v < limit)
    return v;
  return -1;
}

// `{int: ...}` selects several alternatives: one of them being useful is enough.
constexpr int eitherValue(const std::expected<int, int>& r) {
  return match (r) {
    case ({ .value: int v } or { int v }) => v;
  };
}
constexpr int notCovered(const std::expected<int, int>& r) {
  return match (r) {
    case { .value: 1 } => 1;
    case { .value: _ } => 2;
    case ({ .error: 3 } or { int: _ }) => 3;
  };
}

// Nothing is read in the alternatives behind one that always matches.
struct Three {
  std::expected<int, int> first;
  int second;
};
template <class T>
constexpr int alwaysMatches(const T& t) {
  return match (t) {
    case [(_ or { .error }), int v] if (v == 7) => 1;
    case [{ .value: auto v }, _] => v;
    case _ => 9;
  };
}
constexpr bool alwaysMatchesTest(const Three& t) {
  return match (t, case [((_ or { .value }) or { int: _ }), 7]);
}

// A test expression that matches before the object is constructed.
constexpr bool testExpression(const Subject& s) { return match (s, case ({ .number } or { Object: _ })); }
constexpr bool testBinding(const Subject& s) { return match (s, case ({ .number: auto&& v } or { Object: auto&& v })); }
constexpr bool isOne(const Object& o) { return o.value == 1; }
constexpr bool testGuard(const Subject& s) {
  return match (s, case ({ .number: auto&& v } or { Object: auto&& v }) if (isOne(Object(s.counts, 1))));
}
constexpr bool testInCondition(const Subject& s) {
  if (match (s, case ({ .number: _ } or { Object: Is{1} })) && s.counts)
    return true;
  return false;
}
constexpr void tests() {
  for (auto f : {testExpression, testBinding, testGuard, testInCondition})
    for (int index = 0; index != 2; ++index) {
      Counts counts;
      assert(f({&counts, index, 1}));
      assert(counts.constructed == counts.destroyed);
    }
}

constexpr bool test() {
  balanced(select);
  balanced(statement);
  balanced(condition);
  balanced(byValue);
  tests();

  assert(coveredAlternative(std::expected<int, int>(5)) == 1);
  assert(coveredAlternative(std::expected<int, int>(std::unexpected(5))) == 2);

  assert(nested({1, 1}, false) == 6);
  assert(nested({1, 1}, true) == 1);
  assert(nested({2, 1}, false) == 0);
  assert(nested({1, std::unexpected('a')}, false) == 0);

  assert(eitherValue(5) == 5 && eitherValue(std::unexpected(6)) == 6);
  assert(notCovered(1) == 1 && notCovered(5) == 2 && notCovered(std::unexpected(6)) == 3);
  assert(alwaysMatches(Three{3, 7}) == 1 && alwaysMatches(Three{3, 5}) == 3);
  assert(alwaysMatches(Three{std::unexpected(3), 5}) == 9);
  assert(alwaysMatchesTest({3, 7}) && !alwaysMatchesTest({std::unexpected(3), 6}));

  for (int index = 0; index != 2; ++index) {
    Counts counts;
    Subject s{&counts, index, 1};
    assert(guarded({4, s}, 5) == (index == 1 ? 4 : -1));
    assert(guarded({std::unexpected(3), s}, 5) == (index == 1 ? 3 : -1));
    assert(guarded({6, s}, 5) == -1);
    assert(counts.constructed == counts.destroyed);
  }
  return true;
}

int main(int, char**) {
  test();
  static_assert(test());
#ifndef TEST_HAS_NO_EXCEPTIONS
  exceptions();
#endif
  return 0;
}
