// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -Wuninitialized %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -Wuninitialized %s

// What the init-statement of an expansion statement declares belongs to the
// function: it is evaluated once, and lambdas in the body capture it.
struct P { int a, b; };
struct R {
  int d[2] = {1, 2};
  constexpr const int *begin() const { return d; }
  constexpr const int *end() const { return d + 2; }
};

constexpr int by_reference(int a) {
  int s = 0;
  template for (int q = a; auto x : {1, 2}) { auto l = [&] { return ++q; }; s += l() * x; }
  return s;
}
static_assert(by_reference(5) == 6 + 7 * 2);

constexpr int by_copy(int a) {
  int s = 0;
  template for (int q = a; auto x : {1, 2}) { s += [=] { return q + x; }(); q += 10; }
  return s;
}
static_assert(by_copy(5) == 6 + 17);

constexpr int explicitly(int a) {
  int s = 0;
  template for (int q = a, r = q * 2; auto x : {1, 2}) {
    s += [q, &r] { return q + r++; }();
    s += [=](auto y) { return [=] { return q * y; }(); }(x);
  }
  return s;
}
static_assert(explicitly(5) == (5 + 10) + 5 + (5 + 11) + 10);

template <class T> constexpr int in_template(T a) {
  int s = 0;
  template for (T q = a; auto x : {1, 2}) { auto l = [&] { return ++q; }; s += l() * x; }
  template for (int q = a; auto x : {1, 2}) { s += [&] { return q; }(); }
  return s;
}
static_assert(in_template(5) == 20 + 10);

constexpr int in_generic_lambda(int a) {
  return [&](auto b) {
    int s = 0;
    template for (auto q = a + b; auto x : {1, 2}) { s += [&] { return ++q; }() * x; }
    return s;
  }(1);
}
static_assert(in_generic_lambda(4) == 20);

constexpr int nested(int a) {
  int s = 0;
  template for (int q = a; auto x : {1, 2}) {
    template for (int r = q + x; auto y : {10, 20}) { s += [&] { return q * 100 + r + y; }(); }
  }
  return s;
}
static_assert(nested(5) == (506 + 10) + (506 + 20) + (507 + 10) + (507 + 20));

constexpr int structured_binding(P p) {
  int s = 0;
  template for (auto [a, b] = p; auto x : {1, 2}) { s += [&] { return a * 10 + b; }() * x; }
  return s;
}
static_assert(structured_binding({1, 2}) == 36);

constexpr int structured_range(P p, int c) {
  int s = 0;
  template for (int q = c; auto x : p) { s += [&] { return q + x; }(); }
  return s;
}
static_assert(structured_range({1, 2}, 10) == 23);

constexpr int iterable_range(int c) {
  int s = 0;
  template for (int q = c; constexpr auto x : R{}) { s += [&] { return q + x; }(); }
  return s;
}
static_assert(iterable_range(10) == 23);

constexpr int named_in_the_range(int c) {
  int s = 0;
  template for (int q = c; auto x : {q, q + 1}) { s += [&] { return x + q; }(); }
  return s;
}
static_assert(named_in_the_range(10) == 41);

constexpr int lambda_in_it(int a) {
  int s = 0;
  template for (auto l = [&](auto y) { return a + y; }; auto x : {1, 2}) { s += l(x) + [&] { return l(10); }(); }
  template for (auto l = [] { int k = 1; return k; }; auto x : {1, 2}) { s += l() * x; }
  return s;
}
static_assert(lambda_in_it(5) == 6 + 15 + 7 + 15 + 3);

template <class T> constexpr int lambda_in_it_in_template(T a) {
  int s = 0;
  template for (auto l = [&](auto y) { return a + y; }; auto x : {1, 2}) { s += l(x) + [&] { return l(10); }(); }
  return s;
}
static_assert(lambda_in_it_in_template(5) == 6 + 15 + 7 + 15);

constexpr int expression(int a) {
  int s = 0;
  template for (a = 7; auto x : {1, 2}) { s += [&] { return a++; }(); }
  template for (; auto x : {1, 2}) { s += x; }
  template for (using I = int; auto x : {1, 2}) { s += [] { return I(4); }(); }
  template for (struct L { int m = 6; } v; auto x : {1, 2}) { s += [&] { return v.m; }() + L{}.m; }
  return s;
}
static_assert(expression(5) == 15 + 3 + 8 + 24);

constexpr int conditional(bool c) {
  int s = 0;
  template for (int q = c ? 1 : 2; auto x : {c ? 1 : 2, 3}) { s += q * x; }
  return s;
}
static_assert(conditional(true) == 4);
static_assert(conditional(false) == 10);

int uninitialized() {
  int s = 0;
  template for (int q; auto x : {1, 2}) { // expected-note {{initialize the variable 'q' to silence this warning}}
    s += q; // expected-warning {{variable 'q' is uninitialized when used here}}
  }
  return s;
}

int not_after_it() {
  template for (int q = 1; auto x : {1, 2}) { (void)q; }
  return q; // expected-error {{use of undeclared identifier 'q'}}
}

int redeclared() {
  template for (int q = 1; auto x : {1, 2}) { // expected-note {{previous definition is here}}
    int q = 2; // expected-error {{redefinition of 'q'}}
  }
  return 0;
}
