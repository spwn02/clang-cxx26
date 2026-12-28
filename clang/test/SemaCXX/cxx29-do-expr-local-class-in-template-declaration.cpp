// RUN: %clang_cc1 -std=c++29 -fsyntax-only -Wno-undefined-inline -verify %s
// expected-no-diagnostics

// P2806R3: a do-expression in the declaration of a template (the type of an
// alias template, a concept, a requires-clause, a noexcept-specifier, a
// trailing return type, a default template argument, an explicit-specifier, a
// deduction guide) can declare a class or an enumeration that names the
// template parameters. The body is in no function of the program, and the class
// was not a dependent type: its members were laid out and evaluated with the
// template parameters in them, and the compiler crashed or gave the result for
// a member that has no size.

template <int I> struct Sz { char c[I]; };

namespace alias_of_class {
template <class T> struct X { template <class U> using A = Sz<(do { struct M { U t; constexpr int g() const { return sizeof(U) * 10 + 1; } }; do_return M{}.g(); })>; }; static_assert(sizeof(X<int>::A<Sz<3>>) == 31);
}

namespace alias_of_class_both {
template <class T> struct X { template <class U> using A = Sz<(do { struct M { U t; T s; constexpr int g() const { return sizeof(U) * 10 + sizeof(T); } }; do_return M{}.g(); })>; }; static_assert(sizeof(X<Sz<2>>::A<Sz<3>>) == 32);
}

namespace alias_of_class_of_class {
template <class T> struct X { template <class U> struct Y { template <class V> using A = Sz<(do { struct M { T t; U u; V v; constexpr int g() const { return sizeof(T) * 100 + sizeof(U) * 10 + sizeof(V); } }; do_return M{}.g(); })>; }; }; static_assert(sizeof(X<Sz<1>>::Y<Sz<2>>::A<Sz<3>>) == 123);
}

namespace noexcept_of_member {
template <class T> struct X { template <class U> void f() noexcept((do { struct M { U t; T s; constexpr int g() const { return sizeof(U) * 10 + sizeof(T); } }; do_return M{}.g(); }) == 32); }; static_assert(noexcept(X<Sz<2>>().f<Sz<3>>()));
}

namespace trailing_return_of_member {
template <class T> struct X { template <class U> auto f() -> Sz<(do { struct M { U t; T s; constexpr int g() const { return sizeof(U) * 10 + sizeof(T); } }; do_return M{}.g(); })>; }; static_assert(sizeof(X<Sz<2>>().f<Sz<3>>()) == 32);
}

namespace requires_of_member {
template <class T> struct X { template <class U> requires ((do { struct M { U t; T s; constexpr int g() const { return sizeof(U) * 10 + sizeof(T); } }; do_return M{}.g(); }) == 32) int f(); }; static_assert(sizeof(X<Sz<2>>().f<Sz<3>>()) == 4);
}

namespace default_template_argument {
template <class T, int N = (do { struct M { T t; constexpr int g() const { return sizeof(T) * 10 + 1; } }; do_return M{}.g(); })> struct X { static constexpr int v = N; }; static_assert(X<Sz<3>>::v == 31);
}

namespace default_template_argument_in_template {
template <class T, int N = (do { struct M { T t; constexpr int g() const { return sizeof(T) * 10 + 1; } }; do_return M{}.g(); })> struct X { static constexpr int v = N; }; template <class U> constexpr int h() { return X<U>::v; } static_assert(h<Sz<3>>() == 31);
}

namespace alias_in_template {
template <class T> using A = Sz<(do { struct M { T t; constexpr int g() const { return sizeof(T) * 10 + 1; } }; do_return M{}.g(); })>; template <class U> constexpr int h() { return sizeof(A<U>); } static_assert(h<Sz<3>>() == 31 && h<Sz<4>>() == 41);
}

namespace alias_in_function {
template <class T> using A = Sz<(do { struct M { T t; constexpr int g() const { return sizeof(T) * 10 + 1; } }; do_return M{}.g(); })>; int h() { A<Sz<3>> a; A<Sz<4>> b; static_assert(sizeof(a) == 31 && sizeof(b) == 41); return sizeof(a); }
}

namespace concept_in_template {
template <class T> concept C = (do { struct M { T t; constexpr int g() const { return sizeof(T) * 10 + 1; } }; do_return M{}.g(); }) == 31; template <class U> constexpr bool h() { return C<U>; } static_assert(h<Sz<3>>() && !h<Sz<4>>());
}

namespace concept_of_parameter {
template <class T> concept C = (do { struct M { T t; constexpr int g() const { return sizeof(T) * 10 + 1; } }; do_return M{}.g(); }) == 31; template <C T> constexpr int h() { return 1; } template <class T> constexpr int h() { return 2; } static_assert(h<Sz<3>>() == 1 && h<Sz<4>>() == 2);
}

namespace variable_partial_specialization {
template <class T, class = void> constexpr int v = 1; template <class T> requires ((do { struct M { T t; constexpr int g() const { return sizeof(T) * 10 + 1; } }; do_return M{}.g(); }) == 31) constexpr int v<T> = 2; static_assert(v<Sz<3>> == 2 && v<Sz<4>> == 1);
}

namespace class_partial_specialization {
template <class T> struct V { static constexpr int v = 1; }; template <class T> requires ((do { struct M { T t; constexpr int g() const { return sizeof(T) * 10 + 1; } }; do_return M{}.g(); }) == 31) struct V<T> { static constexpr int v = 2; }; static_assert(V<Sz<3>>::v == 2 && V<Sz<4>>::v == 1);
}

namespace deduction_guide {
template <class T> struct V { T t; template <class U> V(U) requires ((do { struct M { U t; constexpr int g() const { return sizeof(U) * 10 + 1; } }; do_return M{}.g(); }) == 31); }; template <class U> V(U) -> V<Sz<(do { struct M { U t; constexpr int g() const { return sizeof(U) * 10 + 1; } }; do_return M{}.g(); })>>; static_assert(sizeof(V(Sz<3>{})) == 31);
}

namespace explicit_specifier {
template <class T> struct X { explicit((do { struct M { T t; constexpr int g() const { return sizeof(T) * 10 + 1; } }; do_return M{}.g(); }) == 31) X(T); }; Sz<3> s3; X<Sz<4>> a = Sz<4>{}; X<Sz<3>> c(s3);
}

namespace parameter_type {
template <class T> int f(Sz<(do { struct M { T t; constexpr int g() const { return sizeof(T) * 10 + 1; } }; do_return M{}.g(); })> *) { return 1; } int z() { return f<Sz<3>>((Sz<31> *)nullptr) + f<Sz<4>>((Sz<41> *)nullptr); }
}

namespace substitution_failure {
template <class T> auto f(int) -> Sz<(do { struct M { typename T::X x; }; do_return (int)sizeof(M); })>; template <class T> char f(...); struct Y { using X = Sz<7>; }; static_assert(sizeof(f<Y>(0)) == 7);
}

namespace explicit_specialization {
template <class T> void f() noexcept(true); template <> void f<int>() noexcept((do { struct M { int t; constexpr int g() const { return sizeof(int) * 10 + 1; } }; do_return M{}.g(); }) == 41) {} static_assert(noexcept(f<int>()));
}

namespace no_template {
void f() noexcept((do { struct M { int t; constexpr int g() const { return sizeof(int) * 10 + 1; } }; do_return M{}.g(); }) == 41); static_assert(noexcept(f())); using A = Sz<(do { struct M { int t; constexpr int g() const { return sizeof(int) * 10 + 1; } }; do_return M{}.g(); })>; static_assert(sizeof(A) == 41);
}

namespace default_argument_of_member {
template <class T> using A = Sz<(do { struct M { constexpr int g(int k = sizeof(T) * 10) const { return k + 1; } }; do_return M{}.g(); })>; static_assert(sizeof(A<Sz<3>>) == 31);
}

namespace member_initializer {
template <class T> concept C = (do { struct M { int k = sizeof(T) * 10; int g = k + 1; }; do_return M{}.g; }) == 31; static_assert(C<Sz<3>> && !C<Sz<4>>);
}

namespace nested_class_and_base {
template <class T> concept C = (do { struct M { struct N { T t; constexpr int g() const; }; N n; }; struct K : M::N { }; do_return (int)sizeof(K) * 10 + 1; }) == 31; static_assert(C<Sz<3>> && !C<Sz<4>>);
}

namespace pack {
template <class... T> concept C = (do { struct M { int g = (sizeof(T) + ... + 0); }; do_return M{}.g; }) == 7; static_assert(C<Sz<3>, Sz<4>> && !C<Sz<4>>);
}

namespace generic_lambda_in_template {
template <class T> constexpr int h() { auto l = []<class U>(U a) -> Sz<(do { struct M { U t; T s; constexpr int g() const { return sizeof(U) * 10 + sizeof(T); } }; do_return M{}.g(); })> { return {}; }; return sizeof(l(1)); } static_assert(h<Sz<3>>() == 43);
}

namespace requires_of_generic_lambda {
constexpr int h() { auto l = [](auto a) requires ((do { struct M { decltype(a) t; constexpr int g() const { return sizeof(M); } }; do_return M{}.g(); }) == 4) { return 1; }; return l(1); } static_assert(h() == 1);
}

namespace noexcept_of_generic_lambda {
constexpr int h() { auto l = [](auto a) noexcept((do { struct M { decltype(a) t; constexpr int g() const { return sizeof(M); } }; do_return M{}.g(); }) == 4) { return 1; }; return noexcept(l(1)) + 2 * noexcept(l(1L)); } static_assert(h() == 1);
}

namespace trailing_return_of_lambda_in_template {
template <class T> constexpr int h() { auto l = [](auto a) -> Sz<(do { struct M { T t; constexpr int g() const { return sizeof(T) * 10 + 1; } }; do_return M{}.g(); })> { return {}; }; return sizeof(l(1)); } static_assert(h<Sz<3>>() == 31);
}

namespace trailing_return_of_lambda {
constexpr int h() { auto l = [](auto a) -> Sz<(do { struct M { decltype(a) t; constexpr int g() const { return sizeof(decltype(a)) * 10 + 1; } }; do_return M{}.g(); })> { return {}; }; return sizeof(l(1)); } static_assert(h() == 41);
}

namespace expansion_statement_in_noexcept {
template <class T> constexpr int h() noexcept((do { int s = 0; template for (constexpr int i : {1, 2}) { struct M { T t; char c[i]; }; s += sizeof(M); } do_return s; }) == 9) { return 1; } static_assert(noexcept(h<Sz<3>>()) && !noexcept(h<Sz<4>>()));
}

namespace expansion_statement_in_alias {
template <class T> using A = Sz<(do { int s = 0; template for (constexpr int i : {1, 2}) { struct M { T t; char c[i]; constexpr int g() const { return sizeof(T) + i; } }; s += M{}.g(); } do_return s; })>; static_assert(sizeof(A<Sz<3>>) == 9);
}

namespace static_members {
template <class T> concept C = (do { struct M { static constexpr int g() { return h(); } static constexpr int h() { return sizeof(T); } }; do_return M::g(); }) == 3; static_assert(C<Sz<3>> && !C<Sz<4>>);
}

namespace template_template_parameter {
template <template <class> class X, class T = Sz<(do { struct M { X<char> t; }; do_return (int)sizeof(M); })>> struct K { T t; }; template <class T> struct V { T a, b; }; static_assert(sizeof(K<V>) == 2);
}

namespace constraint_of_member {
template <class T> concept C = (do { struct M { constexpr int g() const requires (sizeof(T) == 3) { return 1; } constexpr int g() const { return 2; } }; do_return M{}.g(); }) == 1; static_assert(C<Sz<3>> && !C<Sz<4>>);
}

namespace constraint_of_lambda_in_member {
template <class T> using A = Sz<(do { struct M { constexpr int g() const { return [](auto x) requires (sizeof(x) + 2 == sizeof(T)) { return 5; }(char()); } }; do_return M{}.g(); })>; static_assert(sizeof(A<Sz<3>>) == 5);
}

namespace constraint_of_member_two_levels {
template <class T> struct X { template <class U> using A = Sz<(do { struct M { constexpr int g() const requires (sizeof(T) == 2 && sizeof(U) == 3) { return 7; } constexpr int g() const { return 8; } }; do_return M{}.g(); })>; }; static_assert(sizeof(X<Sz<2>>::A<Sz<3>>) == 7 && sizeof(X<Sz<3>>::A<Sz<2>>) == 8);
}

namespace constraint_of_lambda_two_levels {
template <class T> struct X { template <class U> using A = Sz<(do { struct M { constexpr int g() const { return [](auto x) requires (sizeof(x) == 1 && sizeof(T) == 2 && sizeof(U) == 3) { return 5; }(char()); } }; do_return M{}.g(); })>; }; static_assert(sizeof(X<Sz<2>>::A<Sz<3>>) == 5);
}

namespace enumerations {
template <class T> using Unscoped = Sz<(do { enum { v = sizeof(T) }; do_return v; })>;
static_assert(sizeof(Unscoped<Sz<3>>) == 3 && sizeof(Unscoped<Sz<4>>) == 4);
template <class T> using Scoped = Sz<(do { enum class E { a = sizeof(T), b }; do_return (int)E::b; })>;
static_assert(sizeof(Scoped<Sz<3>>) == 4 && sizeof(Scoped<Sz<4>>) == 5);
template <class T> concept Fixed = (do { enum E : T { a }; do_return sizeof(E); }) == 1;
static_assert(Fixed<char> && !Fixed<int>);
}

namespace match_arms {
template <class T> using A = Sz<(match (sizeof(T)) -> int { case 3 => do { struct M { T t; }; do_return (int)sizeof(M) + 1; }; case auto n => (int)n * 2; })>;
static_assert(sizeof(A<Sz<3>>) == 4 && sizeof(A<Sz<4>>) == 8);
}

// What follows the parameters of an abbreviated function template has the
// parameters in scope, and no template parameter.
namespace abbreviated {
namespace precondition {
int f(const auto q) pre(do { struct L { decltype(q) v; constexpr int g() const { return sizeof(v); } }; L l{q}; do_return l.g() > 0; }) { return q; }
int z() { return f(1); }
}
namespace postcondition {
int f(const auto q) post(do { struct L { decltype(q) v; constexpr int g() const { return sizeof(v); } }; L l{q}; do_return l.g() > 0; }) { return q; }
int z() { return f(1); }
}
namespace postcondition_result {
auto f(const auto q) post(r : do { struct L { decltype(q) v; decltype(r) w; bool g() const { return v == w; } }; do_return L{q, r}.g(); }) { return q; }
int z() { return f(1); }
}
namespace trailing_return_type {
auto f(const auto q) -> Sz<(do { struct L { decltype(q) v; constexpr int g() const { return sizeof(v); } }; do_return L{}.g(); })> { return {}; }
static_assert(sizeof(f(1)) == 4);
}
namespace noexcept_specifier {
int f(const auto q) noexcept((do { struct L { decltype(q) v; constexpr int g() const { return sizeof(v); } }; do_return L{}.g(); }) == 4) { return q; }
static_assert(noexcept(f(1)) && !noexcept(f(1L)));
}
namespace requires_clause {
int f(const auto q) requires ((do { struct L { decltype(q) v; constexpr int g() const { return sizeof(v); } }; do_return L{}.g(); }) == 4) { return q; }
int f(...); int z() { return f(1); }
}
namespace enumeration {
int f(const auto q) pre(do { enum { v = sizeof(q) }; do_return v == 4; }) { return q; }
int z() { return f(1); }
}
namespace constrained_placeholder {
template <class T> concept C = true; int f(const C auto q) pre(do { struct L { decltype(q) v; constexpr int g() const { return sizeof(v); } }; L l{q}; do_return l.g() > 0; }) { return q; }
int z() { return f(1); }
}
namespace declared_first {
int f(const auto q) pre(do { struct L { decltype(q) v; constexpr int g() const { return sizeof(v); } }; L l{q}; do_return l.g() > 0; }); int z() { return f(1); }
int f(const auto q) pre(do { struct L { decltype(q) v; constexpr int g() const { return sizeof(v); } }; L l{q}; do_return l.g() > 0; }) { return q; }
}
namespace member {
struct X { int f(const auto q) pre(do { struct L { decltype(q) v; constexpr int g() const { return sizeof(v); } }; L l{q}; do_return l.g() > 0; }) { return q; } }; int z() { return X().f(1); }
}
namespace member_of_class_template {
template <class T> struct X { int f(const auto q) pre(do { struct L { decltype(q) v; T t; constexpr int g() const { return sizeof(L); } }; do_return L{q, 1}.g() == 8; }) { return q; } }; int z() { return X<int>().f(1); }
}
namespace generic_lambda {
int z() { return [](const auto q) pre(do { struct L { decltype(q) v; constexpr int g() const { return sizeof(v); } }; L l{q}; do_return l.g() > 0; }) { return q; }(1); }
}
namespace parameter_pack {
int f(const auto... q) pre(do { struct L { int n = (sizeof(q) + ... + 0); }; do_return L{}.n > 0; }) { return 0; }
int z() { return f(1, 2L); }
}
namespace alias {
int f(const auto q) pre(do { using X = decltype(q); X x = q; do_return x > 0; }) { return q; }
int z() { return f(1); }
}
}
