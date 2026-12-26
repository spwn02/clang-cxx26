// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// P2688R6 [expr.or.pattern]: the alternatives of an or-pattern declare the same
// names. A name that an alternative declares with a placeholder (`auto v`) has
// the type that is deduced from the part of the subject that the alternative
// projects, so the code that follows the pattern is checked once the
// alternative is known, for each candidate. The pattern is first checked
// without the subject, and the declarations that stand for the names of the
// whole pattern (the interface of the or-pattern) kept the undeduced placeholder
// as their type, a type that is not dependent: the code that used one of them
// failed ('cannot initialize a variable of type int with an lvalue of type
// auto', 'no matching function for call to h' with an argument of type
// 'auto', an assertion in the size of an undeduced type). The type of the
// interface is unknown until then, and dependent, as it is when the
// alternatives declare the names with types that differ.

struct P { int a, b; };
struct Q { int a; long b; };

constexpr int h(int x) { return x + 100; }
constexpr int h(long x) { return x + 200; }

// The name is used in the handler as what it is deduced as.
constexpr int returns(P p) {
  if (case [0, auto v] or [auto v, 0] = p)
    return v;
  return -1;
}
static_assert(returns({0, 3}) == 3);
static_assert(returns({3, 0}) == 3);
static_assert(returns({1, 1}) == -1);

constexpr int initializes(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    int x = v;
    auto y = v;
    decltype(v) z = v;
    return x + y + z;
  }
  return -1;
}
static_assert(initializes({0, 3}) == 9);
static_assert(initializes({3, 0}) == 9);

constexpr int calls(P p) {
  if (case [0, auto v] or [auto v, 0] = p)
    return h(v);
  return -1;
}
static_assert(calls({0, 3}) == 103);
static_assert(calls({3, 0}) == 103);

constexpr int size(P p) {
  if (case [0, auto v] or [auto v, 0] = p)
    return sizeof(v);
  return -1;
}
static_assert(size({0, 3}) == sizeof(int));

// References, and a qualified placeholder.
constexpr int references(P p) {
  if (case [0, auto &&v] or [auto &&v, 0] = p) {
    v += 1;
    return v;
  }
  return -1;
}
static_assert(references({0, 3}) == 4);
static_assert(references({3, 0}) == 4);

constexpr int qualified(P p) {
  if (case [0, const auto &v] or [const auto &v, 0] = p)
    return h(v);
  return -1;
}
static_assert(qualified({0, 3}) == 103);
static_assert(qualified({3, 0}) == 103);

// Alternatives that deduce different types: each candidate has its own.
constexpr int different_types(Q q) {
  if (case [0, auto v] or [auto v, 0] = q)
    return sizeof(v) * 1000 + h(v);
  return -1;
}
static_assert(different_types({0, 3}) == sizeof(long) * 1000 + 203);
static_assert(different_types({3, 0}) == sizeof(int) * 1000 + 103);
static_assert(different_types({1, 1}) == -1);

// A placeholder next to a name with a written type, and in nested patterns.
constexpr int mixed(P p, P q) {
  if (case [0, auto v] or [auto v, 0] = p)
    if (case [1, int w] or [int w, 1] = q)
      return h(v) * 1000 + h(w);
  return -1;
}
static_assert(mixed({0, 3}, {1, 4}) == 103 * 1000 + 104);
static_assert(mixed({3, 0}, {4, 1}) == 103 * 1000 + 104);

// In a loop and in a match.
constexpr int in_while(P p) {
  int n = 0;
  P s{0, p.b};
  while (case [0, auto v] or [auto v, 0] = s) {
    n += h(v);
    if (++s.a > 1)
      break;
  }
  return n;
}
static_assert(in_while({9, 0}) == 100 + 101);
static_assert(in_while({9, 5}) == 105);

constexpr int in_match(P p) {
  return match (p) {
    case [0, auto v] or [auto v, 0] => h(v);
    case _ => -1;
  };
}
static_assert(in_match({0, 3}) == 103);
static_assert(in_match({3, 0}) == 103);
static_assert(in_match({4, 4}) == -1);

// In a function template, where the subject depends on the template argument,
// and where it does not.
template <class T>
constexpr int dependent(T p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    int x = v;
    return h(v) + x + sizeof(v);
  }
  return -1;
}
static_assert(dependent(P{0, 3}) == 103 + 3 + sizeof(int));
static_assert(dependent(P{3, 0}) == 103 + 3 + sizeof(int));
static_assert(dependent(Q{0, 3}) == 203 + 3 + sizeof(long));
static_assert(dependent(Q{3, 0}) == 103 + 3 + sizeof(int));
static_assert(dependent(P{1, 1}) == -1);

template <class T>
constexpr int not_dependent(P p, T t) {
  if (case [0, auto v] or [auto v, 0] = p) {
    int x = v;
    return h(v) + x + t;
  }
  return -1;
}
static_assert(not_dependent(P{0, 3}, 1) == 103 + 3 + 1);
static_assert(not_dependent(P{3, 0}, 2) == 103 + 3 + 2);
