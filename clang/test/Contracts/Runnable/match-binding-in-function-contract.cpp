// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t
// RUN: %t

// A match whose pattern variable is used in the predicate of a function
// contract specifier, run: the predicate is evaluated where the function is
// called, once for each specifier, the variable has the value of the subject,
// and a violation is reported by the handler (observe: the evaluation goes on)
// exactly when the predicate is false. The values and the violations are
// computed by hand. What is compiled without a diagnostic is also in
// cxx29-match-binding-in-function-contract.cpp (in the parent directory).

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

// The subject is evaluated once in each evaluation of the specifier.
static int subject_evaluations = 0;
static int subject(int v) {
  ++subject_evaluations;
  return v;
}

// A precondition.
int pre_only(int q) pre(match (subject(q)) { case 0 => false; case int w => w > 0; }) {
  return q * 2;
}
// A postcondition with a result name: the result is the subject.
int post_only(const int q) post(r : match (r) { case 0 => true; case int w => w == q; }) {
  return q > 10 ? 10 : q;
}
// The precondition, the postcondition, in a chain with other operands that are
// not evaluated when the left one is false.
int chain(const int q) pre(q > 0 && match (q) { case int w => w < 100; })
                       post(r : r > 0 && match (r) { case int w => w == q + 1; }) {
  return q + 1;
}
// The same name for the variable of three specifiers, each its own.
int same_names(const int q) pre(match (q) { case int w => w > 0; })
                            pre(match (q) { case int w => w < 9; })
                            post(r : match (r) { case int w => w == q; }) {
  return q;
}
// The first declaration has the specifier, the next one does not.
int declared_later(int q) pre(match (q) { case 0 => false; case int w => w > 0; });
int declared_later(int q) { return q + 1; }
// A pattern that declares more than one variable, a guard, an or-pattern.
struct P { int a, b; };
int decomposed(P p) pre(match (p) { case [int x, int y] => x <= y; }) {
  return p.a * 10 + p.b;
}
int guarded(int q) pre(match (q) { case int w if (w > 3) => true; case _ => false; }) {
  return q;
}
int alternatives(P p) pre(match (p) { case [0, int v] or [int v, 0] => v > 0; case _ => true; }) {
  return p.a + p.b;
}
// The variable is declared in the assertion: it can be modified.
int modified(int q) pre(match (q) { case 0 => false; case int w => ++w > 1; }) {
  return q;
}
// A lambda in a handler captures it.
int lambda_in_handler(int q) pre(match (q) { case 0 => false; case int w => [w] { return w > 2; }(); }) {
  return q;
}
// A contract_assert, in a function that is called as any other.
int in_body(int q) {
  contract_assert(match (q) { case 0 => false; case int w => w > 0; });
  return q;
}
// A function that can be evaluated in a constant expression, and is.
constexpr int constant(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) {
  return q + 1;
}
static_assert(constant(2) == 3);

// Member functions: a constructor, a member that uses a member, a static
// member, an explicit object parameter, a virtual member and its override.
struct S {
  int n;
  S(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) : n(q) {}
  int member(int q) pre(match (q) { case 0 => false; case int w => w > n; }) {
    return q + n;
  }
  static int static_member(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) {
    return q;
  }
  int explicit_object(this const S &self, int q)
      pre(match (q) { case 0 => false; case int w => w > self.n; }) {
    return self.n * q;
  }
};
struct V {
  virtual int v(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) {
    return q;
  }
  virtual ~V() = default;
};
struct W : V {
  int v(int q) override pre(match (q) { case 0 => false; case int w => w > 1; }) {
    return q * 3;
  }
};

// Templates: a function template, a deduced return type with a result name,
// the specifier on the first declaration only, a member of a class template.
template <class T> int function_template(T q) pre(match (q) { case 0 => false; case auto w => w > 0; }) {
  return q;
}
template <class T> auto template_deduced(const T q) post(r : match (r) { case 0 => false; case int w => w > 0; }) {
  return q;
}
template <class T> int template_declared(T q) pre(match (q) { case 0 => false; case auto w => w > 0; });
template <class T> int template_declared(T q) { return q + 1; }
template <class T> struct Box {
  T value;
  int member(T q) pre(match (q) { case 0 => false; case auto w => w > value; }) {
    return q + value;
  }
};

int main() {
  // A precondition.
  EXPECT(pre_only(3), 6, 0);
  EXPECT(pre_only(0), 0, 1);
  EXPECT(pre_only(-4), -8, 1);
  if (subject_evaluations != 3) {
    ++failed;
    printf("FAIL: the subject was evaluated %d times, wanted 3\n",
           subject_evaluations);
  }

  // A postcondition: the result is 4, 0, 10 (with q = 12), -3.
  EXPECT(post_only(4), 4, 0);
  EXPECT(post_only(0), 0, 0);
  EXPECT(post_only(12), 10, 1);
  EXPECT(post_only(-3), -3, 0);

  // chain(200): the precondition 200 < 100 is false. chain(-2): both are false,
  // the right operands are not evaluated.
  EXPECT(chain(5), 6, 0);
  EXPECT(chain(200), 201, 1);
  EXPECT(chain(-2), -1, 2);

  // same_names(0): the first is false. same_names(12): the second. (-1): the
  // first.
  EXPECT(same_names(5), 5, 0);
  EXPECT(same_names(0), 0, 1);
  EXPECT(same_names(12), 12, 1);
  EXPECT(same_names(-1), -1, 1);

  EXPECT(declared_later(3), 4, 0);
  EXPECT(declared_later(0), 1, 1);

  // decomposed: 1 <= 2, 3 <= 2 is false. guarded: 5 > 3, 3 > 3 is false, 4 > 3.
  EXPECT(decomposed({1, 2}), 12, 0);
  EXPECT(decomposed({3, 2}), 32, 1);
  EXPECT(guarded(5), 5, 0);
  EXPECT(guarded(3), 3, 1);
  EXPECT(guarded(4), 4, 0);
  // alternatives: {0, 7} v = 7; {0, -1} v = -1; {4, 0} v = 4; {-5, 0} v = -5;
  // {3, 3} is not selected by the first pattern; {0, 0} v = 0.
  EXPECT(alternatives({0, 7}), 7, 0);
  EXPECT(alternatives({0, -1}), -1, 1);
  EXPECT(alternatives({4, 0}), 4, 0);
  EXPECT(alternatives({-5, 0}), -5, 1);
  EXPECT(alternatives({3, 3}), 6, 0);
  EXPECT(alternatives({0, 0}), 0, 1);

  // modified: 1 becomes 2 > 1; 0 is selected by the first case; -1 becomes 0.
  EXPECT(modified(1), 1, 0);
  EXPECT(modified(0), 0, 1);
  EXPECT(modified(-1), -1, 1);

  EXPECT(lambda_in_handler(3), 3, 0);
  EXPECT(lambda_in_handler(2), 2, 1);
  EXPECT(lambda_in_handler(0), 0, 1);

  EXPECT(in_body(2), 2, 0);
  EXPECT(in_body(0), 0, 1);

  EXPECT(constant(5), 6, 0);
  EXPECT(constant(0), 1, 1);

  // Members: S(2) is fine, S(0) is not (n is 0). member: 3 > 2, 1 > 2 is
  // false. static_member: 4 > 0, 0 is the first case. explicit_object: 3 > 2,
  // 2 > 2 is false.
  {
    int Before = violations;
    S s(2);
    S bad(0);
    if (violations - Before != 1 || s.n != 2 || bad.n != 0) {
      ++failed;
      printf("FAIL: the constructors: %d violations, wanted 1\n",
             violations - Before);
    }
    EXPECT(s.member(3), 5, 0);
    EXPECT(s.member(1), 3, 1);
    EXPECT(S::static_member(4), 4, 0);
    EXPECT(S::static_member(0), 0, 1);
    EXPECT(s.explicit_object(3), 6, 0);
    EXPECT(s.explicit_object(2), 4, 1);
  }

  // The preconditions of the function that is called by its name are evaluated
  // with those of the one that is called (the override): V::v with q = 1 is
  // fine, W::v is not (1 > 1); with q = 0 both are false; with q = 3 both are
  // fine.
  {
    W w;
    V &v = w;
    EXPECT(v.v(3), 9, 0);
    EXPECT(v.v(1), 3, 1);
    EXPECT(v.v(0), 0, 2);
  }

  // Templates: -4 and 0 are violations; the result of template_deduced is the
  // argument; template_declared adds 1; Box<int>{2}: 3 > 2, 1 > 2 is false;
  // Box<long>{4}: 5 > 4.
  EXPECT(function_template(4), 4, 0);
  EXPECT(function_template(-4), -4, 1);
  EXPECT(function_template(0L), 0, 1);
  EXPECT(template_deduced(3), 3, 0);
  EXPECT(template_deduced(-3), -3, 1);
  EXPECT(template_deduced(0), 0, 1);
  EXPECT(template_declared(3), 4, 0);
  EXPECT(template_declared(0), 1, 1);
  EXPECT((Box<int>{2}.member(3)), 5, 0);
  EXPECT((Box<int>{2}.member(1)), 3, 1);
  EXPECT((Box<long>{4}.member(5)), 9, 0);

  // Lambdas with a specifier: the result is x * 2, so the postcondition holds;
  // for 0 and -2 the precondition does not. A generic lambda: 5 > 1, 1 > 1 is
  // false, 0 is the first case. A lambda with a capture: 5 > 4, 3 > 4 is false.
  auto lambda = [](const int x) pre(match (x) { case 0 => false; case int w => w > 0; })
                                 post(r : match (r) { case int w => w == x * 2; }) {
    return x * 2;
  };
  EXPECT(lambda(3), 6, 0);
  EXPECT(lambda(0), 0, 1);
  EXPECT(lambda(-2), -4, 1);
  auto generic = [](auto x) pre(match (x) { case 0 => false; case auto w => w > 1; }) { return x; };
  EXPECT(generic(5), 5, 0);
  EXPECT(generic(1), 1, 1);
  EXPECT(generic(0L), 0, 1);
  int k = 4;
  auto capture = [k](int x) pre(match (x) { case 0 => false; case int w => w > k; }) { return x + k; };
  EXPECT(capture(5), 9, 0);
  EXPECT(capture(3), 7, 1);

  if (failed)
    printf("%d failed\n", failed);
  return failed != 0;
}
