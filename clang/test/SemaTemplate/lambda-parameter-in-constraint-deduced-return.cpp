// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A function whose return type is deduced is instantiated when a
// requires-expression names it (the concept is checked before the function is
// called in a constant expression), and the generic lambda that it declares has
// its call operator instantiated in the same synthesis context, while the
// constraint is substituted. The body of the call operator names the
// parameters of the function that it is in: the parameter that a constraint
// instantiates where it is first named (CWG2369) is not the function's own,
// and the body was given that one, a parameter that belongs to no function
// ("Illegal param #" in the constant evaluator, a read of a wrong object at run
// time).

// by reference
template <class A, class P> constexpr auto by_ref(A a, P pred) {
  auto l = [&](auto e) -> bool { return e == pred; };
  return l(a);
}
template <class T> concept ByRef = requires(T n) { by_ref(n, 7); };
static_assert(ByRef<int>);
static_assert(by_ref(7, 7));
static_assert(!by_ref(7, 8));

// by copy, and by default capture
template <class A, class P> constexpr auto by_copy(A a, P pred) {
  auto l = [pred](auto e) { return e + pred; };
  auto m = [=](auto e) { return e * pred; };
  return l(a) + m(a);
}
template <class T> concept ByCopy = requires(T n) { by_copy(n, 7); };
static_assert(ByCopy<int>);
static_assert(by_copy(2, 3) == 11);

// an init-capture that is made of the parameter
template <class A, class P> constexpr auto init_capture(A a, P pred) {
  auto l = [q = pred + 1](auto e) { return e + q; };
  return l(a);
}
template <class T> concept InitCapture = requires(T n) { init_capture(n, 7); };
static_assert(InitCapture<int>);
static_assert(init_capture(2, 3) == 6);

// a pack of parameters
template <class A, class... Ps> constexpr auto with_pack(A a, Ps... ps) {
  auto l = [&](auto e) { return (e + ... + ps); };
  auto m = [=](auto e) { return (ps + ... + e); };
  return l(a) * 10 + m(a);
}
template <class T> concept WithPack = requires(T n) { with_pack(n, 1, 2); };
static_assert(WithPack<int>);
static_assert(with_pack(4, 1, 2) == 77);

// a lambda in a lambda
template <class A, class P> constexpr auto nested(A a, P pred) {
  auto l = [&](auto e) { return [&](auto f) { return e + f + pred; }(a); };
  auto m = [&, pred](auto e) { return l(e) + pred; };
  return m(a);
}
template <class T> concept Nested = requires(T n) { nested(n, 7); };
static_assert(Nested<int>);
static_assert(nested(1, 2) == 6);

// the closure type of a lambda of the function, named in another one
template <class X, class Y> constexpr bool same = false;
template <class X> constexpr bool same<X, X> = true;
template <class A, class P> constexpr auto closure_type(A a, P pred) {
  auto l = [&](auto e) -> bool { return e == pred; };
  auto m = [&](auto e) -> bool {
    using L = decltype(l);
    L copy = l;
    static_assert(same<L, decltype(l)>);
    return copy(e) && sizeof(L) > 0;
  };
  return m(a);
}
template <class T> concept ClosureType = requires(T n) { closure_type(n, 7); };
static_assert(ClosureType<int>);
static_assert(closure_type(7, 7));

// a member function, with a member of the object
struct S {
  int k = 100;
  template <class P> constexpr auto member(P p) const {
    auto l = [&](auto e) { return e + p + k; };
    return l(1);
  }
};
template <class T> concept Member = requires(T n, S s) { s.member(n); };
static_assert(Member<int>);
static_assert(S{}.member(5) == 106);

// a member function of a class template
template <class T> struct W {
  T k;
  template <class A, class P> constexpr auto run(A a, P pred) const {
    auto l = [&](auto e) -> bool { return e == pred && e == k; };
    return l(a);
  }
};
template <class T> concept InClassTemplate = requires(T n, W<int> w) { w.run(n, 7); };
static_assert(InClassTemplate<int>);
static_assert(W<int>{7}.run(7, 7));
static_assert(!W<int>{6}.run(7, 7));

// a structured binding of the function, and a type that names the parameter
struct Pair { int x, y; };
template <class A, class P> constexpr auto binding(A a, P pred) {
  auto [x, y] = Pair{pred, pred + 1};
  auto l = [&](auto e) -> decltype(pred) { return e + x + y; };
  return l(a);
}
template <class T> concept Binding = requires(T n) { binding(n, 7); };
static_assert(Binding<int>);
static_assert(binding(1, 10) == 22);

// the function is itself a generic lambda
inline constexpr auto outer = [](auto a, auto pred) {
  auto l = [&](auto e) -> bool { return e == pred; };
  return l(a);
};
template <class T> concept Outer = requires(T n) { outer(n, 7); };
static_assert(Outer<int>);
static_assert(outer(7, 7));

// the constraint is the requires-clause of another function
template <class A, class P> constexpr auto in_clause(A a, P pred) {
  auto l = [&](auto e) { return e + pred; };
  return l(a);
}
template <class A> requires requires { in_clause(A(), 1); }
constexpr int constrained(A a) { return in_clause(a, 2); }
static_assert(constrained(40) == 42);

#if __cplusplus > 202302L
// a postcondition that has a lambda, and the result name
template <class A, class P>
constexpr auto with_contract(A a, const P pred)
    post(r: [&](auto e) { return r == e && pred == pred; }(r)) {
  auto l = [&](auto e) -> bool { return e == pred; };
  return l(a) ? a : a;
}
template <class T> concept WithContract = requires(T n) { with_contract(n, 7); };
static_assert(WithContract<int>);
static_assert(with_contract(7, 7) == 7);
#endif
