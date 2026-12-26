// The contract specifier of a function that is made again for its definition
// (a definition that redeclares the function without contracts, a function with
// a deduced return type) holds lambdas that are made again with it, and the
// lambdas have contract specifiers of their own with result names
// (Contracts/contract-lambda-rebuilt-contracts.cpp). They are part of the AST
// that a precompiled header holds, and read back after the round trip: the
// lambda still checks its postcondition, one that is called and one that is
// only named in the contract of the function.
//
// The call of the lambda in the contract of the function is read with the
// function (its contract specifier is read, unlike its body, when the function
// is), while the call operator of the lambda is the one that is being read: the
// declaration of the call operator is not known yet, not even its name, and
// the record of a reference to it was written for the kind of its name (an
// operator): the reader took the kind from the name of the declaration, found
// none, and asserted (ASTReaderStmt.cpp, "Invalid deserialization of
// statement"), when a second lambda with a result name was read first.

// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++26 -x c++-header -emit-pch -o %t/h.pch %t/h.h
// RUN: %clang_cc1 -std=c++26 -include-pch %t/h.pch -fsyntax-only -verify %t/u.cpp
// RUN: %clang_cc1 -std=c++29 -x c++-header -emit-pch -o %t/h29.pch %t/h.h
// RUN: %clang_cc1 -std=c++29 -include-pch %t/h29.pch -fsyntax-only -verify %t/u.cpp
// Also with templates instantiated while building the PCH.
// RUN: %clang_cc1 -std=c++26 -fpch-instantiate-templates -x c++-header -emit-pch -o %t/h2.pch %t/h.h
// RUN: %clang_cc1 -std=c++26 -include-pch %t/h2.pch -fsyntax-only -verify %t/u.cpp
// Run: the violations that the handler counts are the ones of a build without
// the precompiled header.
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -x c++-header %t/h.h -o %t/h3.pch
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -include-pch %t/h3.pch %t/run.cpp -o %t/with-pch
// RUN: %t/with-pch
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -include %t/h.h %t/run.cpp -o %t/without-pch
// RUN: %t/without-pch

//--- h.h
// A function that is redeclared by its definition without contracts, and a
// second function with a lambda that has a result name.
inline constexpr int f(int x) pre([](const int a) post(r: r > 10) { return a; }(x) > 0);
inline constexpr int f(int x) { return x; }
inline constexpr int gen(int v) { return [](int a) post(r: r > 0) { return a; }(v); }

// The call operator named in the contract (the reference is a member access
// whose name is an operator).
inline constexpr int via_member(int x) pre([](int a) post(r: r > 7) { return a; }.operator()(x) > 0);
inline constexpr int via_member(int x) { return x; }

// A member function, and a function with a deduced return type.
struct S {
  constexpr int m(int x) pre([](int a) post(r: r > 5) { return a; }(x) > 0);
};
constexpr int S::m(int x) { return x; }
inline constexpr auto deduced(int x)
    pre([](int a) post(r: r > 20) { return a; }(x) > 0) post(q: q > 0) { return x; }

//--- u.cpp
// expected-error@* 5 {{contract failed during execution of constexpr function}}
// expected-note@* 10 {{in call to}}
static_assert(gen(1) == 1);
static_assert(f(11) == 11);
static_assert(S().m(6) == 6);
static_assert(deduced(21) == 21);
static_assert(via_member(8) == 8);
constexpr int bad_gen = gen(-1); // expected-error {{must be initialized by a constant expression}}
constexpr int bad_f = f(5); // expected-error {{must be initialized by a constant expression}}
constexpr int bad_m = S().m(2); // expected-error {{must be initialized by a constant expression}}
constexpr int bad_member = via_member(2); // expected-error {{must be initialized by a constant expression}}
constexpr int bad_deduced = deduced(3); // expected-error {{must be initialized by a constant expression}}

//--- run.cpp
#include <stdio.h>

static int violations = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

static int failed = 0;
static void expect(const char *what, int got, int want) {
  if (got != want) {
    printf("%s: %d violations, expected %d\n", what, got, want);
    ++failed;
  }
}

int main() {
  volatile int one = 1, minus_one = -1, eleven = 11, five = 5, six = 6,
               two = 2, twenty_one = 21, three = 3, eight = 8;
  int before = violations;
  gen(one);
  expect("gen(1)", violations - before, 0);
  before = violations;
  gen(minus_one);
  expect("gen(-1)", violations - before, 1);
  before = violations;
  f(eleven);
  expect("f(11)", violations - before, 0);
  before = violations;
  f(five);
  expect("f(5)", violations - before, 1);
  before = violations;
  via_member(eight);
  expect("via_member(8)", violations - before, 0);
  before = violations;
  via_member(two);
  expect("via_member(2)", violations - before, 1);
  before = violations;
  S().m(six);
  expect("S().m(6)", violations - before, 0);
  before = violations;
  S().m(two);
  expect("S().m(2)", violations - before, 1);
  before = violations;
  deduced(twenty_one);
  expect("deduced(21)", violations - before, 0);
  before = violations;
  deduced(three);
  expect("deduced(3)", violations - before, 1);
  return failed;
}
