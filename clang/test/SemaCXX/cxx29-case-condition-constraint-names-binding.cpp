// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// P2688R6 [stmt.pre]: the handler of a case condition is made for each
// alternative of the pattern, and a name that the alternatives declare is the
// one of that alternative. The constraints of a lambda, or of a member function
// of a local class, are not transformed with the handler: a constraint that
// names such a name was checked with the name of the first alternative, or the
// result for the copy of one alternative was taken for the others.

struct P { int a;
long b;
};
template <class T> concept Four = sizeof(T) == 4;
template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;
template <class T, class U> concept Same = same<T, U>;

namespace member {
template <class T> constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { struct M {  constexpr int g() const requires (sizeof(a) == 4 && sizeof(T) == 4) { return 1; } constexpr int g() const { return 10; } }; return M{}.g(); } return 0; } static_assert(h<int>({0, 1}) == 10); static_assert(h<int>({1, 0}) == 1);
}

namespace lambda {
constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { auto l = [](auto x) requires (sizeof(a) == 4) { return 1; }; return requires { l(1); } ? 1 : 10; } return 0; } static_assert(h({0, 1}) == 10); static_assert(h({1, 0}) == 1);
}

namespace nested_requirement {
constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { return [](auto x) { if constexpr (requires { requires sizeof(a) == 4; }) return 1; else return 10; }(1); } return 0; } static_assert(h({0, 1}) == 10); static_assert(h({1, 0}) == 1);
}

namespace iteration {
constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { int s = 0; template for (constexpr int i : {1, 2}) { struct M {  constexpr int g() const requires (sizeof(a) == 4 && i == 1) { return 1; } constexpr int g() const { return 10; } }; s += M{}.g(); } return s; } return 0; } static_assert(h({0, 1}) == 20); static_assert(h({1, 0}) == 11);
}

namespace iteration_of_lambda {
constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { int s = 0; template for (constexpr int i : {1, 2}) { auto l = [](auto x) requires (sizeof(a) == 4 && i == 1) { return 1; }; s += requires { l(1); } ? 1 : 10; } return s; } return 0; } static_assert(h({0, 1}) == 20); static_assert(h({1, 0}) == 11);
}

namespace iteration_in_template {
template <class T> constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { int s = 0; template for (constexpr int i : {1, 2}) { struct M {  constexpr int g() const requires (sizeof(a) == 4 && i == 1 && sizeof(T) == 4) { return 1; } constexpr int g() const { return 10; } }; s += M{}.g(); } return s; } return 0; } static_assert(h<int>({0, 1}) == 20); static_assert(h<int>({1, 0}) == 11);
}

namespace concept_of_lambda {
constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { auto l = [](auto x) requires Four<decltype(a)> { return 1; }; return requires { l(1); } ? 1 : 10; } return 0; } static_assert(h({0, 1}) == 10); static_assert(h({1, 0}) == 1);
}

namespace conjunction_of_concepts {
constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { auto l = []<class U>(U x) requires (Four<decltype(a)> && Four<U>) { return 1; }; return requires { l(1); } ? 1 : 10; } return 0; } static_assert(h({0, 1}) == 10); static_assert(h({1, 0}) == 1);
}

namespace constrained_parameter {
constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { auto l = [](Same<decltype(a)> auto x) { return 1; }; return requires { l(1); } ? 1 : 10; } return 0; } static_assert(h({0, 1}) == 10); static_assert(h({1, 0}) == 1);
}

namespace lambda_that_is_not_generic {
template <class T> constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { auto l = [](int x) requires (sizeof(a) == 4) { return 1; }; return requires { l(1); } ? 1 : 10; } return 0; } static_assert(h<int>({0, 1}) == 10); static_assert(h<int>({1, 0}) == 1);
}

namespace fold {
template <class... T> constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { auto l = [](auto... x) requires (... && (sizeof(a) == sizeof(x))) { return 1; }; return requires { l(1, 2); } ? 1 : 10; } return 0; } static_assert(h<int>({0, 1}) == 10); static_assert(h<int>({1, 0}) == 1);
}

namespace nested_handlers {
constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { if (case [0, auto b] or [auto b, 0] = p) { auto l = [](auto x) requires (sizeof(a) == 4 && sizeof(b) == 4) { return 1; }; return requires { l(1); } ? 1 : 10; } } return 0; } static_assert(h({0, 1}) == 10); static_assert(h({1, 0}) == 1);
}

namespace name_declared_before {
constexpr int h(P p) { if (case [0, auto a] or [auto a, 0] = p) { if (case [auto a, _] = p) { (void)a; } auto l = [](auto x) requires (sizeof(a) == 4) { return 1; }; return requires { l(1); } ? 1 : 10; } return 0; } static_assert(h({0, 1}) == 10); static_assert(h({1, 0}) == 1);
}

// The handler of a function that is not a template is no templated entity
// ([temp.pre]), with an or-pattern as without one.
namespace not_templated {
int or_pattern(P p) {
  if (case [0, auto a] or [auto a, 0] = p) {
    struct M { int g() requires(sizeof(a) >= 4) { return 1; } }; // expected-error {{non-templated function cannot have a requires clause}}
    return M{}.g();
  }
  return 0;
}
int one_alternative(P p) {
  if (case [0, auto a] = p) {
    struct M { int g() requires(sizeof(a) >= 4) { return 1; } }; // expected-error {{non-templated function cannot have a requires clause}}
    return M{}.g();
  }
  return 0;
}
}
