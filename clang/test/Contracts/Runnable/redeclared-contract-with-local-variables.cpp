// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t
// RUN: %t

// The predicate of a function contract specifier that declares a variable (a
// do-expression, a match, a lambda), in a declaration that is followed by the
// definition, run: a redeclaration with the same specifier is not an error
// (the variables of the two predicates are the same variables, as the
// parameters are), a definition without the specifier has the specifier of the
// first declaration (rebuilt for the definition, with variables of its own:
// they were the ones of the first declaration, in the scope of another
// function, "reference to local variable declared in enclosing function" for a
// member), and the predicate is evaluated where the function is called. The
// values and the violations (observe: the evaluation goes on) are computed by
// hand. What is diagnosed is in
// cxx29-redeclared-contract-with-local-variables.cpp.

#include <stdio.h>

static int violations = 0;
static int failed = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

#define EXPECT(CALL, VALUE, VIOLATIONS)                                       \
  do {                                                                        \
    int Before = violations;                                                  \
    auto Got = (CALL);                                                        \
    if (!(Got == (VALUE)) || violations - Before != (VIOLATIONS)) {           \
      ++failed;                                                               \
      printf("FAIL line %d: %s: got %g with %d violations, wanted %g with "   \
             "%d\n",                                                          \
             __LINE__, #CALL, (double)Got, violations - Before,               \
             (double)(VALUE), (VIOLATIONS));                                  \
    }                                                                         \
  } while (0)

// The same specifier in the declaration and in the definition.
int with_do(int q) pre(do { int y = q; do_return y > 0; });
int with_do(int q) pre(do { int y = q; do_return y > 0; }) { return q + 1; }

int with_match(int q) pre(match (q) { case 0 => false; case int w => w > 0; });
int with_match(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q + 2; }

int with_lambda(int q) pre([](int a) { int k = a; return k > 0; }(q));
int with_lambda(int q) pre([](int a) { int k = a; return k > 0; }(q)) { return q + 3; }

// The parameter has another name in the redeclaration.
int renamed(int q) pre(do { int y = q; do_return y > 0; });
int renamed(int z) pre(do { int y = z; do_return y > 0; }) { return z + 4; }

// A result name.
int post_do(int q) post(r : do { int y = r; do_return y > 0; });
int post_do(int q) post(r : do { int y = r; do_return y > 0; }) { return q; }
int post_match(int q) post(r : match (r) { case 0 => false; case int w => w > 0; });
int post_match(int q) post(r : match (r) { case 0 => false; case int w => w > 0; }) { return q; }

// Without the specifier in the definition.
int first_do(int q) pre(do { int y = q; do_return y > 0; });
int first_do(int q) { return q + 5; }
int first_match(int q) pre(match (q) { case 0 => false; case int w => w > 0; });
int first_match(int q) { return q + 6; }
int first_lambda(int q) pre([](int a) { int k = a; return k > 0; }(q));
int first_lambda(int q) { return q + 7; }
int first_post(const int q) post(r : match (r) { case int w => w > 0 && w == q; });
int first_post(const int q) { return q; }

namespace N {
int f(int q) pre(match (q) { case 0 => false; case int w => w > 0; });
}
int N::f(int q) { return q + 8; }

// A member: the variable of the specifier is not "declared in the enclosing
// function" A::h, a function that is not the one of the variable.
struct A {
  int h(int q) pre(match (q) { case 0 => false; case int w => w > 0; });
  int k(int q) pre(do { int y = q; do_return y > 0; });
  int l(int q) pre([](int a) { int k = a; return k > 0; }(q));
  static int s(int q) pre(match (q) { case int w => w > 0; });
  int c(int q) const pre(do { int y = q; do_return y > this->base; });
  friend int fr(int q) pre(do { int y = q; do_return y > 0; });
  int base = 10;
};
int A::h(int q) { return q * 10; }
int A::k(int q) { return q * 11; }
int A::l(int q) { return q * 12; }
int A::s(int q) { return q * 13; }
int A::c(int q) const { return q * 14; }
int fr(int q) { return q * 15; }

// A member, with the specifier in the definition too.
struct B {
  int h(int q) pre(match (q) { case 0 => false; case int w => w > 0; });
};
int B::h(int z) pre(match (z) { case 0 => false; case int w => w > 0; }) { return z * 16; }

// A class template: the declaration, the definition outside of the class.
template <class T>
struct TA {
  T h(T q) pre(match (q) { case 0 => false; case T w => w > 0; });
  T k(T q) pre(do { T y = q; do_return y > 0; });
};
template <class T>
T TA<T>::h(T q) { return q * 17; }
template <class T>
T TA<T>::k(T q) { return q * 18; }

// A function template.
template <class T>
T ft(T q) pre(match (q) { case 0 => false; case T w => w > 0; });
template <class T>
T ft(T q) pre(match (q) { case 0 => false; case T w => w > 0; }) { return q * 19; }
template <class T>
T ft2(T q) pre(do { T y = q; do_return y > 0; });
template <class T>
T ft2(T q) { return q * 20; }

int main() {
  EXPECT(with_do(5), 6, 0);
  EXPECT(with_do(-2), -1, 1);
  EXPECT(with_do(0), 1, 1);

  EXPECT(with_match(5), 7, 0);
  EXPECT(with_match(0), 2, 1);
  EXPECT(with_match(-4), -2, 1);

  EXPECT(with_lambda(5), 8, 0);
  EXPECT(with_lambda(-5), -2, 1);

  EXPECT(renamed(5), 9, 0);
  EXPECT(renamed(-5), -1, 1);

  EXPECT(post_do(3), 3, 0);
  EXPECT(post_do(-3), -3, 1);
  EXPECT(post_match(3), 3, 0);
  EXPECT(post_match(0), 0, 1);

  EXPECT(first_do(5), 10, 0);
  EXPECT(first_do(-5), 0, 1);
  EXPECT(first_match(5), 11, 0);
  EXPECT(first_match(0), 6, 1);
  EXPECT(first_lambda(5), 12, 0);
  EXPECT(first_lambda(-5), 2, 1);
  // The result is q, which is w: w == q holds, w > 0 for 4 and not for -4.
  EXPECT(first_post(4), 4, 0);
  EXPECT(first_post(-4), -4, 1);

  EXPECT(N::f(2), 10, 0);
  EXPECT(N::f(-2), 6, 1);

  A a;
  EXPECT(a.h(3), 30, 0);
  EXPECT(a.h(0), 0, 1);
  EXPECT(a.k(2), 22, 0);
  EXPECT(a.k(-1), -11, 1);
  EXPECT(a.l(2), 24, 0);
  EXPECT(a.l(-1), -12, 1);
  EXPECT(A::s(4), 52, 0);
  EXPECT(A::s(-4), -52, 1);
  // q > base: 11 > 10 holds, 10 > 10 does not.
  EXPECT(a.c(11), 154, 0);
  EXPECT(a.c(10), 140, 1);
  EXPECT(fr(3), 45, 0);
  EXPECT(fr(-3), -45, 1);

  EXPECT(B().h(3), 48, 0);
  EXPECT(B().h(-3), -48, 1);

  EXPECT(TA<int>().h(3), 51, 0);
  EXPECT(TA<int>().h(0), 0, 1);
  EXPECT(TA<long>().h(2L), 34L, 0);
  EXPECT(TA<int>().k(3), 54, 0);
  EXPECT(TA<int>().k(-3), -54, 1);
  EXPECT(TA<long>().k(-1L), -18L, 1);

  EXPECT(ft(3), 57, 0);
  EXPECT(ft(-3), -57, 1);
  EXPECT(ft(0L), 0L, 1);
  EXPECT(ft2(3), 60, 0);
  EXPECT(ft2(-3), -60, 1);
  EXPECT(ft2(2.5), 50.0, 0);

  if (failed)
    return 1;
  puts("ok");
  return 0;
}
