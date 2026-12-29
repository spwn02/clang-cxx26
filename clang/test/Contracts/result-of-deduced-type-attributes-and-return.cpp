// RUN: %clang_cc1 -std=c++29 -fsyntax-only -fcxx-exceptions -verify %s

// The contracts that follow the body of a function are found behind the
// attributes too.
auto attribute(int X) post(R : R > 0) __attribute__((annotate("a"))) { return X; }
auto attributes(int X) post(R : R > 0) __attribute__((annotate("a"))) __attribute__((annotate("a(b)"))) { return X; }
// (Not a definition.)
auto unfinished(int X) post(R : R > 0) __attribute__; // expected-error {{expected '(' after 'attribute'}} \
    // expected-error {{postcondition with result name 'R' cannot appear on a function declaration}} expected-note {{declared here}}

// They are not in the body, although they are parsed in its scope.
auto returns(const bool X)
    post(R : do -> bool { if (X) return false; do_return R; }) // expected-error {{'return' cannot be used outside a function}}
{ return X; }
struct S {
  int inMember(const bool X) pre(do -> bool { if (X) return 1; do_return true; }) { return 1; } // expected-error {{'return' cannot be used outside a function}}
};
int inBody(bool X) {
  auto L = [](bool X) pre(do -> bool { if (X) return 1; do_return true; }) { return 1; }; // expected-error {{'return' cannot be used outside a function}}
  contract_assert(do -> bool { if (X) return 2; do_return true; });
  return L(X);
}
// A lambda in the contract is a function.
auto lambda(int X) post(R : [&] { return R > 0; }()) { return X; }
