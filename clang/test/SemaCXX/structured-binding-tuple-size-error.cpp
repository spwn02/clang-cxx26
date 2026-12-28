// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// After an error in std::tuple_size<X>, 'value' is an expression with an error
// in it: it was evaluated (an assertion).

namespace std {
template <class T> struct tuple_size; // expected-note {{template is declared here}}
template <class T>
struct tuple_size<const T> {
  static constexpr unsigned long value = tuple_size<T>::value; // expected-error {{implicit instantiation of undefined template 'std::tuple_size<Aggregate>'}}
};
} // namespace std

struct Aggregate { int a, b; };
constexpr Aggregate Object{3, 4};

int f() {
  constexpr auto &[a, b] = Object; // expected-note {{in instantiation of static data member 'std::tuple_size<const Aggregate>::value' requested here}}
  constexpr int x = a;
  return x + sizeof(char[b]);
}
