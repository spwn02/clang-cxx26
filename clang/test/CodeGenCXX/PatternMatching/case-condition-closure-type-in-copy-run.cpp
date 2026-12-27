// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// P2688R6 [stmt.pre]: the handler of an expanded case condition is written once
// and transformed once for each candidate, and a lambda in it with it: each
// copy has a closure type of its own. What names the closure type of the
// original is made again for the copy: the specialization of a function
// template (also in the guard of an arm of a match), a class template that has
// the closure type as an argument and what it has (the members, the classes
// that it declares, the friends that those define).
// The values are computed by hand.

#include <stdio.h>

static int failed = 0;
#define EXPECT(NAME, CALL, VALUE)                                             \
  do {                                                                        \
    int Got = (CALL);                                                         \
    if (Got != (VALUE)) {                                                     \
      printf("%s: got %d, expected %d\n", NAME, Got, (int)(VALUE));           \
      failed = 1;                                                             \
    }                                                                         \
  } while (0)

struct P { int a, b; };

template <class F> bool byval(F f) { return f(); }
template <class F> F retlam(F f) { return f; }

template <class T> struct Box {
  T t;
  Box(const T &x) : t(x) {}
  T get() const { return t; }
  int call() { return t(); }
};

template <class... Ts> struct overloaded : Ts... { using Ts::operator()...; };
template <class... Ts> overloaded(Ts...) -> overloaded<Ts...>;
template <class F> int apply_int(F f) { return f(2); }
template <class F> int apply_double(F f) { return f(2.5); }

// A view of the kind that <ranges> has: the iterator is a member template, and
// the comparison of two of them a friend that the iterator defines.
template <class F> struct View {
  F f;
  template <bool Const> struct Iter {
    int i;
    const F *f;
    friend bool operator==(const Iter &a, const Iter &b) { return a.i == b.i; }
    int operator*() const { return (*f)(i); }
    Iter &operator++() { ++i; return *this; }
  };
  Iter<false> begin() { return {0, &f}; }
  Iter<false> end() { return {3, &f}; }
};
template <class F> View<F> view(F f) { return View<F>{f}; }

// A view whose iterator is a class of the view.
template <class F> struct Plain {
  F f;
  struct It {
    int i;
    const F *f;
    bool operator!=(const It &o) const { return i != o.i; }
    int operator*() const { return (*f)(i); }
    It &operator++() { ++i; return *this; }
  };
  It begin() { return {0, &f}; }
  It end() { return {3, &f}; }
};
template <class F> Plain<F> plain(F f) { return Plain<F>{f}; }

// The guard of an arm of a match is transformed for each candidate: {0, 5} and
// {5, 0} bind 5, which is above 3; {0, 2} and {0, 0} do not pass the guard.
int guard(P p) {
  return match (p) {
    case [0, int v] or [int v, 0] if (byval([&] { return v > 3; })) => 1;
    case _ => 0;
  };
}

int returned(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = retlam([&] { return v > 3; });
    return byval(g);
  }
  return -1;
}

int copied_type(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] { return v; };
    decltype(l) m = l;
    return m();
  }
  return -1;
}

int boxed(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] { return v; };
    Box<decltype(l)> b(l);
    return b.call();
  }
  return -1;
}

int boxed_get(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] { return v; };
    Box<decltype(l)> b(l);
    return b.get()();
  }
  return -1;
}

int boxed_deduced(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] { return v; };
    Box b(l);
    return b.call();
  }
  return -1;
}

int overload_int(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return apply_int(overloaded{[&](int i) { return i + v; },
                                [&](double d) { return (int)d * v; }});
  return -1;
}

int overload_double(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return apply_double(overloaded{[&](int i) { return i + v; },
                                   [&](double d) { return (int)d * v; }});
  return -1;
}

int iterated_template(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    int s = 0;
    for (int x : view([&](int i) { return i + v; }))
      s += x;
    return s;
  }
  return -1;
}

int iterated_class(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    int s = 0;
    for (int x : plain([&](int i) { return i + v; }))
      s += x;
    return s;
  }
  return -1;
}

int main() {
  EXPECT("guard {0,5}", guard({0, 5}), 1);
  EXPECT("guard {5,0}", guard({5, 0}), 1);
  EXPECT("guard {0,2}", guard({0, 2}), 0);
  EXPECT("guard {0,0}", guard({0, 0}), 0);
  EXPECT("guard {1,1}", guard({1, 1}), 0);

  EXPECT("returned {0,5}", returned({0, 5}), 1);
  EXPECT("returned {7,0}", returned({7, 0}), 1);
  EXPECT("returned {0,2}", returned({0, 2}), 0);
  EXPECT("returned {1,1}", returned({1, 1}), -1);

  EXPECT("copied_type {0,5}", copied_type({0, 5}), 5);
  EXPECT("copied_type {7,0}", copied_type({7, 0}), 7);
  EXPECT("copied_type {1,1}", copied_type({1, 1}), -1);

  EXPECT("boxed {0,5}", boxed({0, 5}), 5);
  EXPECT("boxed {7,0}", boxed({7, 0}), 7);
  EXPECT("boxed {1,1}", boxed({1, 1}), -1);
  EXPECT("boxed_get {0,5}", boxed_get({0, 5}), 5);
  EXPECT("boxed_get {7,0}", boxed_get({7, 0}), 7);
  EXPECT("boxed_deduced {0,5}", boxed_deduced({0, 5}), 5);
  EXPECT("boxed_deduced {7,0}", boxed_deduced({7, 0}), 7);

  // f(2) selects the overload for int: 2 + v.
  EXPECT("overload_int {0,5}", overload_int({0, 5}), 7);
  EXPECT("overload_int {4,0}", overload_int({4, 0}), 6);
  EXPECT("overload_int {1,1}", overload_int({1, 1}), -1);
  // f(2.5) selects the overload for double: 2 * v.
  EXPECT("overload_double {0,5}", overload_double({0, 5}), 10);
  EXPECT("overload_double {4,0}", overload_double({4, 0}), 8);

  // (0 + v) + (1 + v) + (2 + v) = 3 + 3v.
  EXPECT("iterated_template {0,5}", iterated_template({0, 5}), 18);
  EXPECT("iterated_template {7,0}", iterated_template({7, 0}), 24);
  EXPECT("iterated_template {1,1}", iterated_template({1, 1}), -1);
  EXPECT("iterated_class {0,5}", iterated_class({0, 5}), 18);
  EXPECT("iterated_class {7,0}", iterated_class({7, 0}), 24);

  if (failed)
    return 1;
  puts("ok");
  return 0;
}
