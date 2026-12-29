// RUN: %clang_cc1 -std=c++29 -fsyntax-only -fcxx-exceptions -verify %s

// The contracts of a lambda in a template: the nested requirements in them are
// evaluated, as the ones in its body are.
template <class T> concept Int = sizeof(T) == 4;
template <class T, class U> concept Same = __is_same(T, U);
template <class T> constexpr int inLambda(T V) {
  return [](T A) pre(requires { requires sizeof(T) == 4; })
      post(R : requires { requires Same<decltype(R), int>; { A + 1 } -> Int; }) {
    return 3;
  }(V);
}
static_assert(inLambda(3) == 3);
template <class T> constexpr int notSatisfied(T V) {
  return [](T A) pre(requires { requires sizeof(T) == 1; }) { return 3; }(V); // expected-error {{contract failed}} expected-note {{in call to}}
}
static_assert(notSatisfied('a') == 3);
static_assert(notSatisfied(3) == 3); // expected-error {{static assertion expression is not an integral constant expression}} expected-note {{in call to}}

// The body of a requires-expression is no block: a lambda in it is not local,
// also where there is no function around it.
int captures(int A) pre(requires { [&] { return A; }(); }); // expected-error {{non-local lambda expression cannot have a capture-default}}
