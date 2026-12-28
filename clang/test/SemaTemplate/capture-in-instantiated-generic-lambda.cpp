// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -DEXPANSION -fsyntax-only -verify %s
// expected-no-diagnostics

// The body of a generic lambda that names a variable around it, or a parameter
// of its own in a local class, is instantiated where the lambda is called: in
// the body of another generic lambda, or in an iteration of an expansion
// statement. The walk from the use to the declaration of the variable lost the
// scopes of the lambdas (an assertion failed, or the compiler crashed).

template <class T> constexpr int local_class(T p) {
  return [&](auto z) -> int {
    return [&](auto q) {
      struct L { decltype(q) m; constexpr int g() { return sizeof(m); } };
      return L{q}.g();
    }(3);
  }(1);
}
static_assert(local_class(1) == sizeof(int));

template <class T> constexpr int size_of_reference(T p) {
  auto &k = p;
  return [&](auto z) -> int {
    return [&](auto q) {
      struct L { decltype(q) m; constexpr int g() { return sizeof(k) + m; } };
      return L{q}.g();
    }(3);
  }(1);
}
static_assert(size_of_reference('a') == 4);

#ifdef EXPANSION
constexpr int nested(int k) {
  int s = 0;
  template for (auto w : {5, 6}) {
    s += [&](auto q) { return [&](auto r) { return sizeof(k) + q + r + w; }(1); }(2);
  }
  return s;
}
static_assert(nested(0) == 25);

constexpr int copies(int k) {
  int s = 0;
  template for (auto w : {5, 6L}) {
    s = s * 100 + [=](auto q) { return [=](auto r) { return k + q + sizeof(w); }(1); }(2);
  }
  return s;
}
static_assert(copies(1) == 711);

constexpr int statement_in_lambda(int k) {
  int s = 0;
  [&](auto q) {
    template for (auto a : {1, 2}) {
      s += [&](auto b) { return sizeof(k) + a; }(1);
    }
  }(2);
  return s;
}
static_assert(statement_in_lambda(0) == 11);

constexpr int requirement(int k) {
  int s = 0;
  template for (auto w : {5}) {
    s += [&](auto q) { return requires { requires sizeof(k) == sizeof(q); }; }(3);
  }
  return s;
}
static_assert(requirement(0) == 1);
#endif
