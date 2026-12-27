// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t
// RUN: %t

// A function contract specifier that is built again, run: for the function
// with a deduced return type, whose postcondition is built again when the type
// is known (the result name has it), and for the lambda whose specifier is
// instantiated. The variables that the predicate declares (a pattern variable
// whose type is a placeholder, the variable of a do-expression, the locals of
// a lambda, a local class) are declared again for the predicate that is built:
// the pattern variable that was `auto` was not deduced again (it asserted in
// the code generation, "Unknown builtin type"), the others were the ones of
// the first predicate, in the context of another function. A lambda that
// captures the result name is not laid out before the type of the result is
// known (it asserted in the layout of the closure type), and the result name of
// the postcondition of a lambda does not hide the entity of the same name that
// the lambda is in. The values and the violations (observe: the evaluation goes
// on) are computed by hand.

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

// A deduced return type: a pattern variable declared with auto.
auto with_auto_pattern(const int q) post(r : match (r) { case 0 => false; case auto w => w > 0; }) { return q; }
// The variable of a do-expression.
auto with_do(const int q) post(r : do { int y = r; do_return y > 0; }) { return q; }
// A lambda with locals.
auto with_lambda(const int q) post(r : [](int a) { int k = a; return k > 0; }(r)) { return q; }
// A lambda that captures the result name.
auto captures_by_copy(const int q) post(r : [r] { return r > 0; }()) { return q; }
auto captures_by_reference(const int q) post(r : [&] { return r > 0; }()) { return q; }
auto captures_in_match(const int q) post(r : match (r) { case int w => [r, w] { return r == w && w > 0; }(); }) { return q; }
// The type that is deduced is not the one of the parameter.
auto deduced_double(const int q) post(r : match (r) { case auto w => w > 1.0; }) { return q * 0.5; }

// The same, for a function template whose return type is deduced.
template <class T>
auto templated(const T q) post(r : match (r) { case 0 => false; case auto w => w > 0; }) { return q; }

// A lambda: its specifier is instantiated, and rebuilt for the deduced return
// type.
int in_lambda(int q) {
  auto l = [](int x) post(r : match (r) { case 0 => false; case auto w => w > 0; }) { return x; };
  return l(q);
}

// The result name of the postcondition of a lambda is not the entity of the
// same name that the lambda is in, which it hides in the postcondition only.
int shadows_parameter(int r) {
  auto l = [](const int x) post(r : r > x) { return x + 1; };
  return l(r) + r;
}
int shadows_local(int q) {
  int r = q;
  auto l = []() post(r : r > 0) { return 1; };
  return l() + r;
}
template <class T>
T shadows_in_template(T q) {
  T r = q;
  auto l = [](const T x) post(r : r > x) { return x + 1; };
  return l(q) + r;
}
// The result name of a function template does not leak to what calls it.
template <class T>
int mem(T q) post(r : r > 0) { return q; }
int caller_of_template(int q) {
  int r = mem(q);
  return r + 1;
}

// A local class in a lambda in the predicate of a member.
struct S {
  int f(int a) pre([] { struct L { int x; int g(int p) { return p; } }; return L{1}.g(2) > 0; }()) { return a; }
};
template <class T>
struct TS {
  T f(T a) pre([] { struct L { int x; int g(int p) { return p; } }; return L{1}.g(2) > 0; }()) { return a; }
};

int main() {
  EXPECT(with_auto_pattern(3), 3, 0);
  EXPECT(with_auto_pattern(0), 0, 1);
  EXPECT(with_auto_pattern(-2), -2, 1);

  EXPECT(with_do(3), 3, 0);
  EXPECT(with_do(-3), -3, 1);

  EXPECT(with_lambda(3), 3, 0);
  EXPECT(with_lambda(-3), -3, 1);

  EXPECT(captures_by_copy(5), 5, 0);
  EXPECT(captures_by_copy(-5), -5, 1);
  EXPECT(captures_by_reference(5), 5, 0);
  EXPECT(captures_by_reference(-5), -5, 1);
  EXPECT(captures_in_match(5), 5, 0);
  EXPECT(captures_in_match(-5), -5, 1);

  // 4 * 0.5 = 2.0 > 1.0, 2 * 0.5 = 1.0 > 1.0 is false.
  EXPECT(deduced_double(4), 2.0, 0);
  EXPECT(deduced_double(2), 1.0, 1);

  EXPECT(templated(3), 3, 0);
  EXPECT(templated(-3L), -3L, 1);
  EXPECT(templated(2.5), 2.5, 0);
  EXPECT(templated(0.0), 0.0, 1);

  EXPECT(in_lambda(3), 3, 0);
  EXPECT(in_lambda(0), 0, 1);

  // l(3) is 4, and 4 > 3; the parameter is 3.
  EXPECT(shadows_parameter(3), 7, 0);
  // l() is 1, and the local is 5.
  EXPECT(shadows_local(5), 6, 0);
  // l(5) is 6 and 6 > 5; the local is 5.
  EXPECT(shadows_in_template(5), 11, 0);
  EXPECT(shadows_in_template(2.5), 6.0, 0);
  EXPECT(caller_of_template(4), 5, 0);
  EXPECT(caller_of_template(-4), -3, 1);

  EXPECT(S().f(4), 4, 0);
  EXPECT(TS<int>().f(4), 4, 0);
  EXPECT(TS<long>().f(4L), 4L, 0);

  if (failed)
    return 1;
  puts("ok");
  return 0;
}
