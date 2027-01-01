// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s

// A constant of a function that is bound to a parameter of a macro by value is
// only read: a lambda does not capture it, and a local class can name it. Bound
// to a reference, it is the variable.

#include <meta>

using std::meta::info;
struct S { int abc = 5; char de = 6; };

__macro lengthOf(info r) {
  auto x = std::meta::extract<info>(constant_of(r));
  return ^^{ ((int)\(identifier_of(x).size())) };
}
__macro memberOf(auto object, info r) {
  auto x = std::meta::extract<info>(constant_of(r));
  return ^^{ (\(object)).[:\(x):] };
}
__macro twice(int v) { return ^^{ (\(v) * 2) }; }
__macro enumerator(int v) { return ^^{ enum { number = \(constant_of(v)) }; }; }
__macro address(const int &v) {
  return ^^{ const int *get() const { return &\(std::meta::as_lvalue(v)); } };
}

constexpr int inExpansionStatement() {
  S o;
  int s = 0;
  template for (constexpr auto r : {^^S::abc, ^^S::de}) {
    s += [&] { return lengthOf!(r); }() + [=] { return lengthOf!(r); }() +
         [] { return lengthOf!(r); }() + [&] { return memberOf!(o, r); }();
  }
  return s;
}
static_assert(inExpansionStatement() == 3 * 5 + 11);

template <class T> constexpr int inTemplate() {
  constexpr auto r = ^^T::abc;
  return [&] { return lengthOf!(r); }();
}
static_assert(inTemplate<S>() == 3);

void sizes() {
  constexpr int k = 3;
  auto byCopy = [=] { return twice!(k); };
  auto none = [] { return twice!(k); };
  static_assert(sizeof(byCopy) == 1 && sizeof(none) == 1);
  static_assert(byCopy() == 6 && none() == 6);
}

template <class T> void localClass() {
  constexpr int k = 3; // expected-note {{'k' declared here}}
  constexpr int a[] = {4, 5};
  constexpr S o{7, 8};
  struct L { enumerator!(k); };
  struct M { enumerator!(a[1]); };
  struct N { enumerator!(o.abc); };
  static_assert(L::number == 3 && M::number == 5 && N::number == 7);
  struct A { address!(k); }; // expected-error {{reference to local variable 'k' declared in enclosing function 'localClass<int>'}} \
                             // expected-warning {{address of stack memory}} \
                             // expected-note {{in instantiation of member class}}
}
template void localClass<int>(); // expected-note {{in instantiation of function template specialization 'localClass<int>' requested here}}
