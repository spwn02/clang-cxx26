// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm -o /dev/null \
// RUN:   -DCODEGEN %s

// The contracts of a function whose return type is deduced are built again
// when it is known, and what a predicate declares is declared again. The
// constraints of a lambda-expression keep naming the declarations that were
// parsed: they are mapped to the ones that the lambda was built again with.

// The result name, with a declaration that is not the definition.
template <class T>
constexpr auto declared(const T q)
    post(r : [&](auto x) requires (sizeof(r) == sizeof(T)) { return r > x; }(0));
template <class T>
constexpr auto declared(const T q)
    post(r : [&](auto x) requires (sizeof(r) == sizeof(T)) { return r > x; }(0)) {
  return q;
}
static_assert(declared(1) == 1);
static_assert(declared(1L) == 1);

template <class T> struct Member {
  template <class U>
  constexpr auto get(const U q)
      post(r : [&](auto x) requires (sizeof(r) == sizeof(U)) { return r > x; }(q - 1));
};
template <class T>
template <class U>
constexpr auto Member<T>::get(const U q)
    post(r : [&](auto x) requires (sizeof(r) == sizeof(U)) { return r > x; }(q - 1)) {
  return q > 100 ? q - 5 : q;
}
static_assert(Member<int>().get(1) == 1);
static_assert(Member<int>().get(7L) == 7);

// A constraint of a lambda that is in a generic lambda.
template <class T>
constexpr auto nested(const T q)
    post(r : [&](auto x) {
      return [&](auto y) requires (sizeof(r) == sizeof(y)) { return r > y; }(x);
    }(q - 1)) {
  return q;
}
static_assert(nested(1) == 1);
static_assert(nested(1L) == 1);

// The only use of the result name is in the constraint.
template <class T>
constexpr auto onlyInConstraint(const T q)
    post(r : [&](auto x) {
      return [&](auto y) requires (sizeof(r) == sizeof(T)) { return y == x; }(x);
    }(q)) {
  return q;
}
static_assert(onlyInConstraint(1) == 1);

// A variable of a do-expression, a parameter and an init-capture.
template <class T>
constexpr auto variable(const T q)
    post(r : do {
      auto k = r;
      do_return [&](auto z) requires (sizeof(k) == sizeof(z)) { return k > z; }(q - 1);
    }) {
  return q;
}
static_assert(variable(1) == 1);
static_assert(variable(1L) == 1);

template <class T>
constexpr auto initCapture(const T q)
    post(r : [&k = r](auto z) requires (sizeof(k) == sizeof(z)) {
      return k > z;
    }(q - 1)) {
  return q;
}
static_assert(initCapture(1) == 1);

// The constraint selects the overload with the type that is deduced.
template <class... F> struct Overloads : F... {
  using F::operator()...;
};
template <class... F> Overloads(F...) -> Overloads<F...>;
template <class T>
constexpr auto selects(const T q)
    post(r : do {
      auto k = r;
      do_return Overloads{
          [&](auto) requires (sizeof(k) == 1) { return false; },
          [&](auto) requires (sizeof(k) == sizeof(T)) { return true; }}(0);
    }) {
  return q;
}
static_assert(selects(1) == 1);
static_assert(selects(1LL) == 1);

#ifndef CODEGEN
template <class T>
constexpr auto unsatisfied(const T q)
    post(r : do {
      auto k = r; // expected-note@+3 {{candidate template ignored: constraints not satisfied}}
      // expected-note@+2 {{because 'sizeof (k) == 1' (4 == 1) evaluated to false}}
      // expected-error@+1 {{no matching function for call to object of type}}
      do_return [&](auto) requires (sizeof(k) == 1) { return true; }(0);
    }) {
  return q;
}
int use = unsatisfied(1); // expected-note {{in instantiation of function template specialization 'unsatisfied<int>' requested here}}
#endif

int main() {
  return declared(1) + Member<int>().get(1) + nested(1) + onlyInConstraint(1) +
         variable(1) + initCapture(1) + selects(1);
}
