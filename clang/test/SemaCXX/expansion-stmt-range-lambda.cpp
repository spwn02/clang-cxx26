// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The range of an expansion statement is evaluated once, in what the statement
// is in, and is not in the scope of the parameter that numbers the
// instantiations. A lambda in it was a dependent one: outside of a template the
// statement was never expanded (the code generator asserted), and a generic
// lambda could not be called.
struct P { int a, b; };
template <class F> constexpr P make(F f) { return {f(1), f(2)}; }

constexpr int plain(int a) {
  int s = 0;
  template for (auto x : make([](int y) { return y; })) { s += x; }
  template for (auto &&x : make([&](int y) { return y * a; })) { s += x; }
  return s;
}
static_assert(plain(5) == 3 + 15);

constexpr int generic(int a) {
  int s = 0;
  template for (auto x : make([](auto y) { return y * 2; })) { s += x; }
  template for (auto x : make([&](auto y) { return y * a; })) { s += [&](auto z) { return x + z; }(1); }
  template for (auto x : make([]<class T>(T y) requires (sizeof(T) == sizeof(int)) { return y; })) { s += x; }
  return s;
}
static_assert(generic(5) == 6 + 17 + 3);

template <class T> constexpr int in_template(T a) {
  int s = 0;
  template for (auto x : make([&](auto y) { return y * a; })) { s += x; }
  template for (auto x : make([&](T y) { return y * a; })) { s += x; }
  return s;
}
static_assert(in_template(5) == 30);

constexpr int in_generic_lambda(int a) {
  return [&](auto b) {
    int s = 0;
    template for (auto x : make([&](auto y) { return y * b; })) { s += x; }
    return s;
  }(a);
}
static_assert(in_generic_lambda(5) == 15);

// The range of an inner statement is a part of the pattern of the outer one.
constexpr int nested(int a) {
  int s = 0;
  template for (auto x : {10, 20}) {
    template for (auto z : make([&](auto y) { return y * x + a; })) { s += z; }
  }
  return s;
}
static_assert(nested(5) == 15 + 25 + 25 + 45);

template <class T> constexpr int nested_in_template(T a) {
  int s = 0;
  template for (auto x : {10, 20}) {
    template for (auto z : make([&](auto y) { return y * x + a; })) { s += z; }
    template for (auto z : make([&](int y) { return y * x + a; })) { s += z; }
    template for (auto l = [&](auto y) { return y * x + a; }; auto z : make(l)) { s += z; }
  }
  return s;
}
static_assert(nested_in_template(5) == 3 * 110);

constexpr int nested_twice(int a) {
  int s = 0;
  template for (auto w : {1, 1}) {
    template for (auto x : {10, 20}) {
      template for (auto z : make([&](auto y) { return y * x + a; })) { s += z * w; }
    }
  }
  return s;
}
static_assert(nested_twice(5) == 220);

// The elements of a braced list are parts of the instantiations.
template <class T> constexpr int braced(T a) {
  int s = 0;
  template for (auto x : {[&](auto y) { return y + a; }, [&](auto y) { return y * 2 + a; }}) { s += x(a); }
  return s;
}
static_assert(braced(5) == 25);

constexpr int nested_braced(int a) {
  int s = 0;
  template for (auto x : {1, 2}) {
    template for (auto z : {[=](auto y) { return y + x; }, [=](auto y) { return y * x; }}) { s += z(a); }
  }
  return s;
}
static_assert(nested_braced(5) == 6 + 5 + 7 + 10);

template <class F> struct Range {
  F f;
  int d[2] = {3, 4};
  constexpr const int *begin() const { return d; }
  constexpr const int *end() const { return d + 2; }
};
template <class F> Range(F) -> Range<F>;
constexpr int iterable(int a) {
  int s = 0;
  template for (constexpr auto x : Range{[](auto y) { return y; }}) { s += x * a; }
  return s;
}
static_assert(iterable(5) == 35);
