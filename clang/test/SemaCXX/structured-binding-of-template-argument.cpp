// RUN: %clang_cc1 -std=c++17 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -DEXPANSION %s

// A structured binding of what is value-dependent (an array that is a template
// parameter, an array of value-dependent elements) is value-dependent as the
// variable is: its value was looked for where the template is defined, which
// was an assertion.

template <int (&A)[2]> constexpr int condition() {
  auto &[c, d] = A;
  if (d)
    return c + 1;
  return d + 1 ? 2 : 3;
}
constexpr int one[2] = {1, 2};
int both[2];
int use = condition<both>();

template <const int (&A)[2]> constexpr int initializer() {
  auto &[c, d] = A;
  int k = d;
  static_assert(noexcept(c + d));
  return k + c;
}
static_assert(initializer<one>() == 3);

template <int N> constexpr int element() {
  const int(&A)[2] = {N, 2};
  auto &[c, d] = A;
  int k = c;
  return k * d;
}
static_assert(element<4>() == 8);

template <int N> int constant() {
  static constexpr int A[2] = {N, 2};
  auto &[c, d] = A;
  static_assert(c == 1); // expected-error {{static assertion failed due to requirement 'c == 1'}} \
                         // expected-note {{evaluates to '3 == 1'}}
  int array[d];
  return sizeof(array);
}
int g1 = constant<1>();
int g3 = constant<3>(); // expected-note {{in instantiation of function template specialization 'constant<3>' requested here}}

#ifdef EXPANSION
template <const int (&A)[2]> constexpr int expansion() {
  int sum = 0;
  template for (auto w : A) {
    sum = sum * 10 + w;
  }
  template for (auto &w : A) {
    int k = w;
    sum = sum * 10 + k;
  }
  return sum;
}
static_assert(expansion<one>() == 1212);
#endif
