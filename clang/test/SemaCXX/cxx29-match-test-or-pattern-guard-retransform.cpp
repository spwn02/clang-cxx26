// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// P2688R6: a `match (...)` test that is a term of the condition of an if,
// while or for statement, after or before a case condition whose or-pattern
// selects between alternatives, is expanded where it is written when its own
// pattern has an or-pattern with bindings. The expansion of the statement then
// transforms the test that was expanded, once for each candidate of the case
// condition. The test keeps the pattern and the guard of its first candidate
// (a tool that walks it sees the parts of that candidate), and the guard names
// the declarations of the alternative that candidate chose: the transformation
// that started from them kept the guard of the first alternative for every
// candidate, a declaration that the other candidates never declare.
//
// The values are those of the match of the first alternative that matches (a
// guard that fails does not try the next alternative), computed by hand:
//   [0, int v] or [int v, 0]  : a == 0 gives v = b, otherwise b == 0 gives v = a
//   [1, int w] or [int w, 2]  : a == 1 gives w = b, otherwise b == 2 gives w = a
//   [3, int u] or [int u, 4]  : a == 3 gives u = b, otherwise b == 4 gives u = a

struct P { int a, b; };

// The guard names the binding of the test only.
constexpr int own(P p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, int w] or [int w, 2] if (w == 9)))
    return 1000 + v;
  return -1;
}
// The four combinations of the alternative that the case condition takes and
// the one the test takes.
static_assert(own(P{0, 5}, P{1, 9}) == 1005);  // v = 5 (first), w = 9 (first)
static_assert(own(P{0, 5}, P{9, 2}) == 1005);  // v = 5 (first), w = 9 (second)
static_assert(own(P{7, 0}, P{1, 9}) == 1007);  // v = 7 (second), w = 9 (first)
static_assert(own(P{7, 0}, P{9, 2}) == 1007);  // v = 7 (second), w = 9 (second)
// The guard fails: w = 3 through either alternative, and the first alternative
// that matches is the one that is used (w = 2, not the 1 of the second).
static_assert(own(P{0, 5}, P{1, 3}) == -1);
static_assert(own(P{7, 0}, P{3, 2}) == -1);
static_assert(own(P{7, 0}, P{1, 2}) == -1);
static_assert(own(P{3, 4}, P{1, 9}) == -1);  // the case condition fails
static_assert(own(P{0, 5}, P{4, 4}) == -1);  // the test matches no alternative

// The guard names the bindings of the test and of the case condition.
constexpr int both(P p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, int w] or [int w, 2] if (w > v)))
    return 1000 + v;
  return -1;
}
static_assert(both(P{0, 5}, P{1, 6}) == 1005);   // 6 > 5
static_assert(both(P{7, 0}, P{1, 6}) == -1);     // 6 > 7: v is 7, not the 0 of the first
static_assert(both(P{7, 0}, P{6, 2}) == -1);
static_assert(both(P{7, 0}, P{8, 2}) == 1007);   // 8 > 7
static_assert(both(P{0, 5}, P{8, 2}) == 1005);
static_assert(both(P{0, 5}, P{1, 4}) == -1);

// The guard names the binding of the case condition only.
constexpr int outer_only(P p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, int w] or [int w, 2] if (v > 5)))
    return 1000 + v;
  return -1;
}
static_assert(outer_only(P{0, 5}, P{1, 3}) == -1);  // v = 5
static_assert(outer_only(P{7, 0}, P{1, 3}) == 1007);
static_assert(outer_only(P{7, 0}, P{3, 2}) == 1007);
static_assert(outer_only(P{7, 0}, P{4, 4}) == -1);  // no alternative matches

// The guard has a declaration of its own, from a binding of the test.
constexpr int guard_init(P p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, int w] or [int w, 2] if (int k = w * 2 + v; k > 20)))
    return 1000 + v;
  return -1;
}
static_assert(guard_init(P{0, 5}, P{1, 9}) == 1005);  // 9 * 2 + 5
static_assert(guard_init(P{7, 0}, P{9, 2}) == 1007);  // 9 * 2 + 7
static_assert(guard_init(P{0, 5}, P{1, 7}) == -1);    // 7 * 2 + 5 = 19
static_assert(guard_init(P{7, 0}, P{6, 2}) == -1);    // 6 * 2 + 7 = 19

// The test first.
constexpr int first(P p, P q) {
  if (match (q, case [1, int w] or [int w, 2] if (w == 9)) &&
      case [0, int v] or [int v, 0] = p)
    return 1000 + v;
  return -1;
}
static_assert(first(P{0, 5}, P{1, 9}) == 1005);
static_assert(first(P{7, 0}, P{9, 2}) == 1007);
static_assert(first(P{7, 0}, P{1, 3}) == -1);
static_assert(first(P{3, 4}, P{1, 9}) == -1);

// Two tests, after the case condition, and one on each side of it.
constexpr int two(P p, P q, P r) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, int w] or [int w, 2] if (w == 9)) &&
      match (r, case [3, int u] or [int u, 4] if (u > v)))
    return 1000 + v;
  return -1;
}
static_assert(two(P{0, 5}, P{1, 9}, P{3, 6}) == 1005);   // u = 6 > 5
static_assert(two(P{7, 0}, P{9, 2}, P{8, 4}) == 1007);   // u = 8 > 7
static_assert(two(P{7, 0}, P{9, 2}, P{6, 4}) == -1);     // u = 6 > 7 fails
static_assert(two(P{0, 5}, P{9, 2}, P{6, 4}) == 1005);   // the same r: 6 > 5
static_assert(two(P{0, 5}, P{1, 3}, P{3, 6}) == -1);     // the first test fails

constexpr int middle(P p, P q, P r) {
  if (match (q, case [1, int w] or [int w, 2] if (w == 9)) &&
      case [0, int v] or [int v, 0] = p &&
      match (r, case [3, int u] or [int u, 4] if (u > v)))
    return 1000 + v;
  return -1;
}
static_assert(middle(P{0, 5}, P{1, 9}, P{3, 6}) == 1005);
static_assert(middle(P{7, 0}, P{9, 2}, P{6, 4}) == -1);
static_assert(middle(P{7, 0}, P{9, 2}, P{8, 4}) == 1007);
static_assert(middle(P{7, 0}, P{1, 2}, P{8, 4}) == -1);

// An else-if condition.
constexpr int else_if(P p, P q) {
  if (p.a == 99)
    return 99;
  else if (case [0, int v] or [int v, 0] = p &&
           match (q, case [1, int w] or [int w, 2] if (w > v)))
    return 1000 + v;
  else
    return -1;
}
static_assert(else_if(P{99, 0}, P{1, 9}) == 99);
static_assert(else_if(P{0, 5}, P{1, 9}) == 1005);
static_assert(else_if(P{7, 0}, P{1, 9}) == 1007);
static_assert(else_if(P{7, 0}, P{1, 6}) == -1);

// The continuation of a while and of a for statement.
constexpr int while_alt1(P q) {  // v is 0, 1, 2 (the first alternative)
  int n = 0;
  P p{0, 0};
  while (case [0, int v] or [int v, 0] = p &&
         match (q, case [1, int w] or [int w, 2] if (w > v))) {
    n += v;
    ++p.b;
  }
  return n;
}
static_assert(while_alt1(P{1, 3}) == 3);  // 0 + 1 + 2, and 3 > 3 stops it
static_assert(while_alt1(P{3, 2}) == 3);  // w = 3 through the second alternative
static_assert(while_alt1(P{1, 1}) == 0);  // 1 > 0, then 1 > 1 stops it

constexpr int while_alt2(P q) {  // v is 5, 6, 7, 8 (the second alternative)
  int n = 0;
  P p{5, 0};
  while (case [0, int v] or [int v, 0] = p &&
         match (q, case [1, int w] or [int w, 2] if (w > v))) {
    n += v;
    ++p.a;
  }
  return n;
}
static_assert(while_alt2(P{1, 9}) == 26);  // 5 + 6 + 7 + 8
static_assert(while_alt2(P{9, 2}) == 26);
static_assert(while_alt2(P{1, 6}) == 5);

constexpr int for_both(P q) {  // v is 0 (first), 1, 2 (second)
  int n = 0;
  for (int i = 0; case [0, int v] or [int v, 0] = P{i, 0} &&
                  match (q, case [1, int w] or [int w, 2] if (w > v));
       ++i)
    n += v;
  return n;
}
static_assert(for_both(P{1, 3}) == 3);
static_assert(for_both(P{4, 2}) == 6);  // 0 + 1 + 2 + 3
static_assert(for_both(P{1, 0}) == 0);  // w = 0 is not > 0

// A binding that is declared `auto`: the declaration of the alternative that a
// candidate does not choose has no type to compare in the guard.
constexpr int with_auto(P p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, auto w] or [auto w, 2] if (w > v)))
    return 1000 + v;
  return -1;
}
static_assert(with_auto(P{0, 5}, P{1, 6}) == 1005);
static_assert(with_auto(P{7, 0}, P{1, 6}) == -1);
static_assert(with_auto(P{7, 0}, P{8, 2}) == 1007);
static_assert(with_auto(P{0, 5}, P{4, 2}) == -1);

// In a lambda, in the handler of another case condition, and in a template
// (the template is instantiated from the test that the parser did not expand).
constexpr int in_lambda(P p, P q) {
  auto l = [&](P pp) {
    if (case [0, int v] or [int v, 0] = pp &&
        match (q, case [1, int w] or [int w, 2] if (w > v)))
      return 1000 + v;
    return -1;
  };
  return l(p);
}
static_assert(in_lambda(P{0, 5}, P{1, 9}) == 1005);
static_assert(in_lambda(P{7, 0}, P{1, 6}) == -1);
static_assert(in_lambda(P{7, 0}, P{9, 2}) == 1007);

constexpr int in_generic_lambda(P p, P q) {
  auto l = [&](auto pp) {
    if (case [0, int v] or [int v, 0] = pp &&
        match (q, case [1, int w] or [int w, 2] if (w > v)))
      return 1000 + v;
    return -1;
  };
  return l(p);
}
static_assert(in_generic_lambda(P{0, 5}, P{1, 9}) == 1005);
static_assert(in_generic_lambda(P{7, 0}, P{1, 6}) == -1);
static_assert(in_generic_lambda(P{7, 0}, P{9, 2}) == 1007);

constexpr int in_handler(P p, P q, P r) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&](P pp) {
      if (case [1, int x] or [int x, 1] = pp &&
          match (q, case [1, int w] or [int w, 2] if (w > v)))
        return x * 100 + v;
      return -1;
    };
    return l(r);
  }
  return -2;
}
static_assert(in_handler(P{0, 5}, P{1, 9}, P{1, 3}) == 305);   // x = 3
static_assert(in_handler(P{7, 0}, P{1, 9}, P{4, 1}) == 407);   // x = 4 (second)
static_assert(in_handler(P{7, 0}, P{1, 6}, P{1, 3}) == -1);    // 6 > 7 fails
static_assert(in_handler(P{3, 4}, P{1, 9}, P{1, 3}) == -2);

template <class T>
constexpr int in_template(T p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, int w] or [int w, 2] if (w > v)))
    return 1000 + v;
  return -1;
}
static_assert(in_template(P{0, 5}, P{1, 9}) == 1005);
static_assert(in_template(P{7, 0}, P{1, 6}) == -1);
static_assert(in_template(P{7, 0}, P{9, 2}) == 1007);

// A generic lambda of a template: the test is instantiated twice, the second
// time from the instantiation of the first.
template <class T>
constexpr int in_template_lambda(T t, P q) {
  auto l = [&](auto pp) {
    if (case [0, int v] or [int v, 0] = pp &&
        match (q, case [1, int w] or [int w, 2] if (w > v)))
      return 1000 + v;
    return -1;
  };
  return l(t);
}
static_assert(in_template_lambda(P{0, 5}, P{1, 9}) == 1005);
static_assert(in_template_lambda(P{7, 0}, P{1, 6}) == -1);
static_assert(in_template_lambda(P{7, 0}, P{9, 2}) == 1007);
static_assert(in_template_lambda(P{0, 5}, P{4, 2}) == -1);

// Two bindings of the test, and an or-pattern inside a decomposition next to a
// binding that has no alternative.
struct T { int a, b, c; };
struct R { int a; P p; };
//   [0, int s, int u] or [int s, int u, 0]  : a == 0 gives (b, c), else c == 0 gives (a, b)
//   [int a, [1, int b] or [int b, 2]]       : the member p is [1, b] or [b, 2]

constexpr int two_names(P p, T t) {
  if (case [0, int v] or [int v, 0] = p &&
      match (t, case [0, int s, int u] or [int s, int u, 0] if (s * 10 + u > v)))
    return 1000 + v;
  return -1;
}
static_assert(two_names(P{0, 5}, T{0, 6, 0}) == 1005);   // 60 > 5, (s, u) = (6, 0)
static_assert(two_names(P{0, 5}, T{4, 9, 0}) == 1005);   // 49 > 5, second alternative
static_assert(two_names(P{7, 0}, T{0, 0, 3}) == -1);     // 3 > 7 fails, first alternative
static_assert(two_names(P{7, 0}, T{0, 1, 0}) == 1007);   // 10 > 7
static_assert(two_names(P{7, 0}, T{1, 2, 3}) == -1);     // no alternative matches

constexpr int nested_or(P p, R r) {
  if (case [0, int v] or [int v, 0] = p &&
      match (r, case [int a, [1, int b] or [int b, 2]] if (a + b > v)))
    return 1000 + v;
  return -1;
}
static_assert(nested_or(P{0, 5}, R{1, P{1, 6}}) == 1005);  // 1 + 6 > 5
static_assert(nested_or(P{0, 5}, R{1, P{6, 2}}) == 1005);  // 1 + 6 > 5, second
static_assert(nested_or(P{7, 0}, R{1, P{1, 6}}) == -1);    // 1 + 6 > 7 fails
static_assert(nested_or(P{7, 0}, R{2, P{1, 6}}) == 1007);  // 2 + 6 > 7
static_assert(nested_or(P{7, 0}, R{2, P{5, 5}}) == -1);    // no alternative matches
