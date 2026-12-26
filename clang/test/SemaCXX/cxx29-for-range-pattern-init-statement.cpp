// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A range-based for statement and an expansion statement whose heading has an
// init-statement take a pattern as the declaration of the element. The
// variable that holds the element was only made for a heading that starts with
// the pattern: after an init-statement the statement was dropped, and its body
// never ran.

struct Pair { int a; int b; };

constexpr int plain() {
  int a[] = {1, 2, 3};
  int s = 0;
  for (int i = 100; case auto t : a) { s += t * 10 + i; }
  return s;
}
static_assert(plain() == 60 + 300);

// The pattern filters each element.
constexpr int plain_filter() {
  Pair p[] = {{1, 0}, {2, 1}, {3, 0}};
  int s = 0;
  for (int i = 100; case [auto x, 0] : p) { s += x + i; }
  return s;
}
static_assert(plain_filter() == (1 + 100) + (3 + 100));

// The variable of the init-statement is in scope in the range and the body, and
// the body can leave the loop.
constexpr int range_names_init() {
  int a[] = {4, 5, 6};
  int s = 0;
  for (auto &r = a; case auto t : r) { s += t; if (t == 5) break; }
  return s;
}
static_assert(range_names_init() == 9);

constexpr int plain_literal() {
  int a[] = {1, 2, 2};
  int s = 0;
  for (int i = 7; case 2 : a) { s += i; }
  return s;
}
static_assert(plain_literal() == 14);

// An init-statement that is an expression.
constexpr int expression_init() {
  int a[] = {1, 2, 3};
  int s = 0, i;
  for (i = 2; case auto t : a) { s += t * 10 + i; }
  return s;
}
static_assert(expression_init() == 60 + 6);

// The same, as an expansion statement.
constexpr int expansion() {
  int a[] = {1, 2, 3};
  int s = 0;
  template for (int i = 100; case auto t : a) { s += t + i; }
  return s;
}
static_assert(expansion() == (1 + 100) + (2 + 100) + (3 + 100));

constexpr int expansion_filter() {
  Pair p[] = {{1, 0}, {2, 1}, {3, 0}};
  int s = 0;
  template for (int i = 100; case [auto x, 0] : p) { s += x + i; }
  return s;
}
static_assert(expansion_filter() == 1 + 100 + 3 + 100);

constexpr int expansion_list() {
  int s = 0;
  template for (int i = 5; case 2 : {1, 2, 3, 2}) { s += i; }
  return s;
}
static_assert(expansion_list() == 10);

// A template.
template <class T, int N>
constexpr int in_template(T (&a)[N]) {
  int s = 0;
  for (int i = 1; case [auto x, 0] : a) { s += x * 10 + i; }
  template for (int i = 1; case [auto x, 0] : a) { s += x * 1000 + i; }
  return s;
}
constexpr int use_in_template() {
  Pair p[] = {{1, 0}, {2, 1}, {3, 0}};
  return in_template(p);
}
static_assert(use_in_template() == (10 + 1) + (30 + 1) + (1000 + 1) + (3000 + 1));

template <class T>
constexpr int in_generic_lambda(T &a) {
  int r = 0;
  auto l = [&](auto &arr) constexpr {
    for (int i = 1; case [auto q, 0] : arr) { r += q * 10 + i; }
  };
  l(a);
  return r;
}
constexpr int use_in_generic_lambda() {
  Pair p[] = {{1, 0}, {2, 1}, {3, 0}};
  return in_generic_lambda(p);
}
static_assert(use_in_generic_lambda() == (10 + 1) + (30 + 1));

// Elements the pattern cannot apply to are diagnosed, the same way as in a
// heading that starts with the pattern.
void not_applicable() {
  int a[] = {1, 2};
  for (int i = 0; case [auto x, 0] : a) { (void)x; } // expected-error {{cannot bind non-class, non-array type 'int'}} expected-error {{use of undeclared identifier 'x'}}
  template for (int i = 0; case [auto x, 0] : a) { (void)x; } // expected-error {{cannot bind non-class, non-array type 'int'}}  expected-note {{in instantiation of expansion statement requested here}}
}
