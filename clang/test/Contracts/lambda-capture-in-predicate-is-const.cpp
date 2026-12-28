// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -DCXX29 %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm-only -DNO_ERRORS %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm-only -DNO_ERRORS -DCXX29 %s

// [expr.prim.id.unqual]: a variable that is declared outside of a contract
// assertion is const where the predicate names it, in a lambda in the predicate
// as well, and nowhere else.
// - A lambda in the predicate that captures the variable with '[&]' had a
//   capture that was not const in every instantiation of a template: the
//   predicate chose the other overload.
// - A lambda that holds the assertion had a const capture where the predicate
//   was the first to name the variable, and '++p' after it was an error.
// - A variable of a do-expression in the predicate was const.

constexpr bool nc(int &) { return false; }
constexpr bool nc(const int &) { return true; }

// In the predicate: const.
template <class T> constexpr int pre1(T p) pre([&] { return nc(p); }()) { return ++p; }
template <class T> constexpr int pre2(T p) pre([&] { return __is_same(decltype((p)), const T &); }()) { return ++p; }
template <class T> constexpr int pre3(T p) pre([&](auto) { return nc(p); }(1)) { return ++p; }
template <class T> constexpr int pre4(T p) pre([&]() mutable { return nc(p); }()) { return ++p; }
template <class T> constexpr int pre5(T p) pre([&] { return [&] { return nc(p); }(); }()) { return ++p; }
template <class T> constexpr int pre6(T &p) pre([&] { return nc(p); }()) { return ++p; }
template <class... T> constexpr int pre7(T... p) pre([&] { return (nc(p) && ...); }()) { return (++p + ...); }
constexpr int pre8(auto p) pre([&] { return nc(p); }()) { return ++p; }
template <class T> constexpr int body1(T p) { contract_assert([&] { return nc(p); }()); return ++p; }
template <class T> constexpr int body2(T p) { T q = p; contract_assert([&] { return nc(q); }()); return ++q; }
template <class T> constexpr int body3(T p) { T a[2] = {p, p}; auto &[x, y] = a; contract_assert([&] { return nc(x) && nc(y); }()); return ++x; }
template <class T> struct S {
  T m;
  constexpr int f(T p) pre([&] { return nc(p) && nc(m); }()) { return ++p + ++m; }
  constexpr int g(T p) pre([&] { return nc(p); }());
  template <class U> constexpr int h(T p, U q) pre([&] { return nc(p) && nc(q); }());
};
template <class T> constexpr int S<T>::g(T z) { return ++z; }
template <class T> template <class U> constexpr int S<T>::h(T y, U z) { return ++y + ++z; }

void use(int v) {
  pre1(1); pre2(1); pre3(1); pre4(1); pre5(1); pre6(v); pre7(1, 2); pre8(1);
  body1(1); body2(1); body3(1); S<int>{1}.f(1); S<int>{1}.g(1); S<int>{1}.h(1, 2);
}
static_assert(pre1(1) == 2 && pre2(1) == 2 && pre3(1) == 2 && pre4(1) == 2);
static_assert(pre5(1) == 2 && pre7(1, 2) == 5 && pre8(1) == 2);
static_assert(body1(1) == 2 && body2(1) == 2 && body3(1) == 2);
static_assert(S<int>{1}.f(1) == 4 && S<int>{1}.g(1) == 2 && S<int>{1}.h(1, 2) == 5);

// Outside of the predicate, in the lambda that holds the assertion: as it is
// declared, whether the predicate names it first or not.
constexpr int out1(int p) { [&] { contract_assert(nc(p)); ++p; }(); return p; }
constexpr int out2(int p) { [&] { contract_assert([&] { return nc(p); }()); ++p; }(); return p; }
constexpr int out3(int p) { [&] { [&] { contract_assert(nc(p)); ++p; }(); ++p; }(); return p; }
constexpr int out4(int p) { [&] { ++p; contract_assert(nc(p)); ++p; }(); return p; }
constexpr int out5(int p) {
  auto l = [&](int x) pre(nc(p) && nc(x)) pre([&] { return nc(p) && nc(x); }()) { return ++p + ++x; };
  return l(1);
}
constexpr int out6(int p) { contract_assert([&] { return nc(p); }()); [&] { ++p; }(); return p; }
template <class T> constexpr int tout1(T p) { [&] { contract_assert(nc(p)); ++p; }(); return p; }
template <class T> constexpr int tout2(T p) { [&] { contract_assert([&] { return nc(p); }()); ++p; }(); return p; }
template <class T> constexpr int tout3(T p) {
  auto l = [&](auto x) pre(nc(p) && nc(x)) pre([&] { return nc(p) && nc(x); }()) { return ++p + ++x; };
  return l(1);
}
template <class... T> constexpr int tout4(T... p) { [&] { contract_assert((nc(p) && ...)); (++p, ...); }(); return (p + ...); }
static_assert(out1(1) == 2 && out2(1) == 2 && out3(1) == 3 && out4(1) == 3 && out5(1) == 4 && out6(1) == 2);
static_assert(tout1(1) == 2 && tout2(1) == 2 && tout3(1) == 4 && tout4(1, 2) == 5);

// The specifier of a function in a linkage specification.
namespace N {
extern "C" {
int c1(int p) pre([&] { return nc(p); }()) pre([&p] { return nc(p); }());
}
}
int N::c1(int q) { return ++q; }

// What the predicate declares is not const.
template <class T> constexpr int in1(T p) pre([&](T q) { return !nc(q) && [&] { return !nc(q); }(); }(p)) { return 1; }
template <class T> constexpr int in2(T p) pre([&] { T q = p; return !nc(q) && [&] { return !nc(q); }(); }()) { return 1; }
static_assert(in1(1) == 1);
static_assert(in2(1) == 1);
#ifdef CXX29
constexpr int in3(int p) { contract_assert(do { int q = p; do_return [&] { return !nc(q); }(); }); return 1; }
template <class T> constexpr int in4(T p) { contract_assert(do { T q = p; do_return [&] { return !nc(q); }(); }); return 1; }
static_assert(in3(1) == 1);
static_assert(in4(1) == 1);
#endif

#ifndef NO_ERRORS
int e1(int p) { [&] { contract_assert([&] { ++p; return true; }()); ++p; }(); return p; }
// expected-error@-1 {{cannot assign to a variable captured by}}
template <class T> int e2(T p) pre([&] { ++p; return true; }()) { return p; } // #e2
// expected-error@#e2 1+{{cannot assign to a variable captured by}}
// expected-note@#e2 0+{{while substituting into a lambda expression here}}
int e3() { return e2(1); } // expected-note 0+{{in instantiation of}}
int e4(int p) { [&] { contract_assert(p > 0); }(); return p; }
// expected-error@-1 {{implicit capture of local entity 'p' is not allowed when used exclusively in contract assertions}}
// expected-note@-2 {{capture of local entity 'p' is required here}}
// expected-note@-3 {{within contract context introduced here}}
#endif
