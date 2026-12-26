// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A pattern in the heading of an expansion statement, `template for (case P :
// range) body`, filters the body as it does that of a range-based for
// statement: the body of an expansion runs when its element matches the
// pattern, and the variables the pattern declares are in scope in it. The
// heading used to assert in Sema::ActOnIfStmt ("If statement: missing
// condition"): the filter was built for the pattern, but its condition only for
// a range-based for statement.

struct Pair { int a; int b; };

// ---- the heading that asserted ---------------------------------------------

void issue_621() {
  int a[] = {1, 2};
  template for (case auto t : a) { (void)t; }
}

// ---- each kind of range, with the pattern's variable in the body ------------

// Destructurable: an array, and an aggregate or tuple-like class.
constexpr int array_binding() {
  int a[] = {1, 2, 3};
  int sum = 0;
  template for (case auto t : a) { sum += t; }
  return sum;
}
static_assert(array_binding() == 6);

constexpr int array_filter() {
  Pair ps[] = {{1, 0}, {2, 1}, {3, 0}, {4, 0}};
  int sum = 0;
  template for (case [auto x, 0] : ps) { sum += x; }
  return sum;
}
static_assert(array_filter() == 8);

constexpr int aggregate_filter() {
  struct H { int a; long b; char c; } h{6, 7, 6};
  int count = 0;
  template for (case 6 : h) { ++count; }
  return count;
}
static_assert(aggregate_filter() == 2);

// Iterable: a class with begin and end.
struct Range {
  int values[4] = {1, 2, 3, 4};
  constexpr const int *begin() const { return values; }
  constexpr const int *end() const { return values + 4; }
};

constexpr int iterable_filter() {
  Range r;
  int sum = 0;
  template for (case 3 : r) { sum += 100; }
  template for (case auto x : r) { sum += x; }
  return sum;
}
static_assert(iterable_filter() == 110);

// A braced list.
constexpr int list_binding() {
  int sum = 0;
  template for (case int x : {1, 2, 3}) { sum += x; }
  return sum;
}
static_assert(list_binding() == 6);

constexpr int list_filter() {
  int sum = 0;
  template for (case 2 : {1, 2, 3, 2}) { sum += 10; }
  return sum;
}
static_assert(list_filter() == 20);

// A pattern that matches no element runs the body for none.
constexpr int never_matches() {
  int a[] = {1, 2, 3};
  int sum = 0;
  template for (case 7 : a) { sum += 1; }
  return sum;
}
static_assert(never_matches() == 0);

// A structured pattern over the elements of a list.
constexpr int list_of_pairs() {
  int sum = 0;
  template for (case [auto x, auto y] : {Pair{1, 2}, Pair{3, 4}}) {
    sum += x * 10 + y;
  }
  return sum;
}
static_assert(list_of_pairs() == 46);

// ---- break and continue -----------------------------------------------------

constexpr int break_and_continue() {
  int a[] = {1, 2, 3, 4, 5};
  int sum = 0;
  template for (case auto x : a) {
    if (x == 2)
      continue;
    if (x == 4)
      break;
    sum += x;
  }
  return sum;
}
static_assert(break_and_continue() == 4);

constexpr int filtered_break() {
  Pair ps[] = {{1, 0}, {2, 1}, {3, 0}, {4, 0}};
  int sum = 0;
  template for (case [auto x, 0] : ps) {
    if (x == 4)
      break;
    sum += x;
  }
  return sum;
}
static_assert(filtered_break() == 4);

// ---- a braced alternative pattern -------------------------------------------

// The pointers that are not null.
constexpr int pointer_alternatives() {
  int x = 5, y = 7;
  int *null = nullptr;
  int sum = 0;
  template for (case {int &v} : {&x, null, &y}) { sum += v; }
  return sum;
}
static_assert(pointer_alternatives() == 12);

template <class... Ts>
constexpr int pointer_alternatives_pack(Ts... ps) {
  int sum = 0;
  template for (case {auto &v} : {ps...}) { sum += v; }
  return sum;
}
constexpr int use_pointer_alternatives_pack() {
  int x = 5, y = 7;
  int *null = nullptr;
  return pointer_alternatives_pack(&x, null, &y);
}
static_assert(use_pointer_alternatives_pack() == 12);

// ---- a heterogeneous range --------------------------------------------------

// The pattern is checked against the type of each element, and its variable
// takes that type.
constexpr int heterogeneous() {
  struct H { int a; long b; char c; } h{1, 2, 3};
  int sum = 0;
  template for (case auto x : h) { sum += x; }
  return sum;
}
static_assert(heterogeneous() == 6);

// The pattern of a declaration is as applicable to the type of an element as it
// is to the subject of `if (case ...)`: `int x` is not to a `long`.
constexpr int declaration_not_applicable() {
  struct H { int a; long b; } h{1, 2};
  int sum = 0;
  template for (case int x : h) { sum += x; } // expected-error {{declaration pattern of type 'int' is not applicable to subject of type 'long'}} expected-note {{in instantiation of expansion statement requested here}}
  return sum;
}

// An element the pattern does not apply to is diagnosed as well, as in
// `if (case ...)`.
struct Mixed { Pair p; Pair q; int i; };
constexpr int not_applicable() {
  Mixed m{{1, 2}, {3, 4}, 6};
  int sum = 0;
  template for (case [auto a, auto b] : m) { sum += a + b; } // expected-error {{cannot bind non-class, non-array type 'int'}} expected-note {{in instantiation of expansion statement requested here}}
  return sum;
}

// ---- dependent ranges -------------------------------------------------------

template <class T, int N>
constexpr int sum_all(T (&arr)[N]) {
  int sum = 0;
  template for (case auto x : arr) { sum += x; }
  return sum;
}

template <class T, int N>
constexpr int sum_zero_second(T (&arr)[N]) {
  int sum = 0;
  template for (case [auto x, 0] : arr) { sum += x; }
  return sum;
}

constexpr int use_dependent_arrays() {
  int a[] = {1, 2, 3};
  Pair ps[] = {{1, 0}, {2, 5}, {3, 0}};
  return sum_all(a) * 100 + sum_zero_second(ps);
}
static_assert(use_dependent_arrays() == 604);

template <class... Ts>
constexpr int sum_pack(Ts... ts) {
  int sum = 0;
  template for (case int x : {ts...}) { sum += x; }
  return sum;
}
static_assert(sum_pack(1, 2, 3) == 6);

template <class... Ts>
constexpr int count_equal_to_two(Ts... ts) {
  int count = 0;
  template for (case 2 : {ts...}) { ++count; }
  return count;
}
static_assert(count_equal_to_two(1, 2, 3, 2) == 2);

template <class R>
constexpr int sum_range(const R &r) {
  int sum = 0;
  template for (case auto x : r) { sum += x; }
  template for (case 3 : r) { sum += 100; }
  return sum;
}
static_assert(sum_range(Range{}) == 110);

template <class T>
struct Holder {
  T v[3];
  constexpr int count(T needle) const {
    int n = 0;
    template for (case auto x : v) {
      if (x == needle)
        ++n;
    }
    return n;
  }
};
static_assert(Holder<int>{{1, 2, 1}}.count(1) == 2);

// A pattern of the template for the type of the range.
template <class T, int N>
constexpr int sum_typed(T (&arr)[N]) {
  int sum = 0;
  template for (case T x : arr) { sum += x; }
  return sum;
}
constexpr int use_typed() {
  long a[] = {1, 2, 3};
  return sum_typed(a);
}
static_assert(use_typed() == 6);

// A dependent break.
template <class T, int N>
constexpr int sum_until_four(T (&arr)[N]) {
  int sum = 0;
  template for (case auto x : arr) {
    if (x == 4)
      break;
    sum += x;
  }
  return sum;
}
constexpr int use_until_four() {
  int a[] = {1, 2, 4, 5};
  return sum_until_four(a);
}
static_assert(use_until_four() == 3);

// An element of a dependent range the pattern does not apply to.
template <class T>
constexpr int not_applicable_dependent(T &t) {
  int sum = 0;
  template for (case [auto a, auto b] : t) { sum += a + b; } // expected-error {{cannot bind non-class, non-array type 'int'}} expected-note {{in instantiation of expansion statement requested here}}
  return sum;
}
constexpr int use_not_applicable_dependent() {
  Mixed m{{1, 2}, {3, 4}, 6};
  return not_applicable_dependent(m); // expected-note {{in instantiation of function template specialization 'not_applicable_dependent<Mixed>' requested here}}
}

// ---- expansion statements within one another and in a lambda ----------------

constexpr int nested() {
  Pair ps[] = {{1, 0}, {2, 1}, {3, 0}};
  int sum = 0;
  template for (case [auto x, 0] : ps) {
    template for (case auto y : {10, 20}) { sum += x * y; }
  }
  return sum;
}
static_assert(nested() == 120);

template <class T, int N>
constexpr int nested_dependent(T (&arr)[N]) {
  int sum = 0;
  template for (case [auto x, 0] : arr) {
    template for (case auto y : {10, 20}) { sum += x * y; }
  }
  return sum;
}
constexpr int use_nested_dependent() {
  Pair ps[] = {{1, 0}, {2, 1}, {3, 0}};
  return nested_dependent(ps);
}
static_assert(use_nested_dependent() == 120);

template <class T>
constexpr int in_generic_lambda(T seed) {
  auto l = [](auto &arr) constexpr {
    int sum = 0;
    template for (case [auto x, 0] : arr) { sum += x; }
    return sum;
  };
  Pair ps[] = {{1, 0}, {2, 1}, {3, 0}};
  return l(ps) + seed;
}
static_assert(in_generic_lambda(10) == 14);

// A case condition in the body of a generic lambda in a template: its body was
// lost when the lambda's body was instantiated a second time.
template <class T>
constexpr int case_condition_in_generic_lambda(T seed) {
  auto l = [](auto x) constexpr {
    int r = 0;
    if (case int y = x) { r = y + 1; }
    return r;
  };
  return l(seed);
}
static_assert(case_condition_in_generic_lambda(5) == 6);

// ---- invalid headings -------------------------------------------------------

void bad_range() {
  template for (case auto t : nope) { } // expected-error {{use of undeclared identifier 'nope'}}
}

void range_names_the_binding() {
  template for (case auto t : t) { } // expected-error {{use of undeclared identifier 't'}}
}

void not_a_range() {
  template for (case auto t : 42) { } // expected-error {{cannot bind non-class, non-array type 'int'}}
}

template <class T>
void bad_range_in_template(T) {
  template for (case auto t : nope) { } // expected-error {{use of undeclared identifier 'nope'}}
}
