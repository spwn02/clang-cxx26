// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// The subject that a template instantiates to is an lvalue or an xvalue, whatever
// the dependent one was taken for: that of a call that returns a reference to a
// constant was an xvalue.
extern "C" int printf(const char *, ...);
constexpr int ci = 1; int g = 1;
struct A { constexpr const int &operator()() const { return ci; } }; struct B { const int &operator()() const { return g; } }; struct X { constexpr const int &&operator()() const { return static_cast<const int &&>(ci); } }; struct P { constexpr int operator()() const { return 1; } };
template <class F> int t(F f) { return match (f()) { case const auto &&x => 1; case _ => 2; }; }
template <class F> int u(F f) { if (case const auto &&x = f()) return 1; return 2; }
template <class T> int w(T &&x) { return match (static_cast<T &&>(x)) { case auto &&y => __is_lvalue_reference(decltype(y)) ? 2 : 1; }; }
template <class T> constexpr int w2(T &&x) { using R = decltype(match (static_cast<T &&>(x)) -> decltype(auto) { case auto &&y => (static_cast<decltype(y)>(y)); }); return __is_lvalue_reference(R) ? 2 : 1; }
struct BF { int b : 4; }; template <class T> int bf(T t) { return match (t.b) { case auto &&y => __is_lvalue_reference(decltype(y)) ? 2 : 1; }; }
int main() { int i = 0; int r[] = {t(A()), t(B()), t(X()), t(P()), w(i), w(1), w2(i), w2(1), u(X())}; int e[] = {2, 2, 1, 1, 2, 1, 2, 1, 1}; int bad = 0; for (int k = 0; k < 9; ++k) if (r[k] != e[k]) { printf("%d: %d not %d\n", k, r[k], e[k]); bad = 1; } return bad; }
