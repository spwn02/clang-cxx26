// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++2c -fsyntax-only -verify %s

// A lambda-expression in a default argument of another one is parsed before the
// call operator of that one is made, in the function around it, and it is
// instantiated in the call operator: the functions around the one were paired
// with the wrong ones around the other.

template <class T> constexpr int parameter(T a) {
  auto l = [](T b, int n = [](T x, auto y) requires (sizeof(x + 1) > 0) {
             return y;
           }(T(1), 2)) { return n; };
  return l(a);
}
static_assert(parameter(1) == 2);
static_assert(parameter(1L) == 2);

template <class T> constexpr int nested(T a) {
  auto l = [](T a, int n = [](T x, auto y) requires (sizeof(x) == sizeof(T)) {
             return y + [](T x, auto y) requires (sizeof(y + 1) > 0) {
               return y;
             }(T(1), 2);
           }(T(1), 2)) { return n; };
  return l(a);
}
static_assert(nested(1) == 4);

// The constraint names a parameter of the lambda that the default argument is
// of, a variable of the function and a parameter of a generic lambda.
template <class T> constexpr int named(T a) {
  T k = a;
  auto l = [&](T b, int n = [](auto y) requires (sizeof(k) == sizeof(T) &&
                                                 sizeof(b) == sizeof(y)) {
             return 3;
           }(T(2))) { return n; };
  return l(a);
}
static_assert(named(1) == 3);
static_assert(named(1L) == 3);

template <class T> constexpr int inGenericLambda(T a) {
  auto o = [&](auto c) {
    auto l = [](T b, int n = [](auto y) requires (sizeof(c) == sizeof(T)) {
               return y;
             }(2)) { return n; };
    return l(a) + c;
  };
  return o(a);
}
static_assert(inGenericLambda(1) == 3);

template <class T> struct Class {
  constexpr int f(T a) {
    auto l = [](T b, int n = [](auto y) requires (sizeof(T) >= sizeof(y)) {
               return y;
             }(2)) { return n; };
    return l(a);
  }
};
static_assert(Class<int>().f(1) == 2);

template <class T> constexpr int unsatisfied(T a) {
  // expected-error@+5 {{no matching function for call to object of type}}
  // expected-note@+4 {{candidate template ignored: constraints not satisfied}}
  // expected-note@+4 {{because 'sizeof (b) == 1' (4 == 1) evaluated to false}}
  // expected-note@+2 {{in instantiation of default function argument expression for 'operator()<int>' required here}}
  auto l = [](T b, int n =
                       [](auto y)
                          requires (sizeof(b) == 1)
                       { return y; }(2)) { return n; };
  return l(a);
}
int use = unsatisfied(1); // expected-note {{in instantiation of function template specialization 'unsatisfied<int>' requested here}}
