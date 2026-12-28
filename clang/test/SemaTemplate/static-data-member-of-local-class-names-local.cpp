// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A local class has no static data members ([class.local]p3). After the error,
// the initializer of one that is instantiated names the variables of the
// function as the rest of the class does: it was looked up without them, and
// the program that is evaluated had an expression that depends on a template
// (an assertion for the handler of an or-pattern, "not a constant" otherwise).

template <class T> constexpr int in_template(T v) {
  struct A {
    static constexpr int K = sizeof(v); // expected-error {{static data member 'K' not allowed in local struct 'A'}}
    int m = K;
  };
  return A{}.m;
}
static_assert(in_template(1) == sizeof(int));

#if __cplusplus > 202400L
struct P { int a; char b; };
constexpr int in_handler(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    struct A {
      static constexpr int K = sizeof(v); // expected-error {{static data member 'K' not allowed in local struct 'A'}}
      int m = K;
      constexpr int g() { return K; }
    };
    return A{}.m * 10 + A{}.g();
  }
  return -1;
}
static_assert(in_handler({0, 7}) == 11);
static_assert(in_handler({7, 0}) == 10 * sizeof(int) + sizeof(int));
static_assert(in_handler({1, 1}) == -1);
#endif
