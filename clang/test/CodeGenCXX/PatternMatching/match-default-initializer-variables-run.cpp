// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// The variables that a match expression declares (the one that holds the
// subject, the ones of its patterns) are used where a default member
// initializer or a default argument that holds the match is used: the
// expression is parsed as not evaluated, and is marked where it is used (they
// were not, and CodeGen asserted on the use of a declaration that was not
// marked). The expression is one AST that every use emits, in a function more
// than once. The lambda that a handler holds captures the variable of a
// pattern, in a context that is not a function body as well as in one. The
// values are computed by hand. The declarations are checked in
// SemaCXX/cxx2d-match-default-initializer-used.cpp.

#include <stdio.h>

static int failed = 0;
#define EXPECT(NAME, CALL, VALUE)                                             \
  do {                                                                        \
    int Got = (CALL);                                                         \
    if (Got != (VALUE)) {                                                     \
      printf("%s: got %d, expected %d\n", NAME, Got, (VALUE));                \
      failed = 1;                                                             \
    }                                                                         \
  } while (0)

__attribute__((noinline)) int rt(int X) { return X; }
template <class T> T plus100(T V) { return V + 100; }
struct Pair { int a; int b; };
__attribute__((noinline)) Pair mk(int A, int B) { return {A, B}; }

// ---- default member initializers ----------------------------------------------

struct S1 { int m = match (rt(13)) -> int { case int q => q + 1; }; };
struct S2 { int t = (match (rt(1), case int q) ? 1 : 2); };
struct S3 {
  int m = match (rt(7)) -> int { case int q if (q > 5) => q * 2; case _ => 0; };
  S3() = default;
};
// A function template that the subject calls is instantiated.
struct S4 { int m = match (plus100(5)) -> int { case int q => q; }; };
struct S5 { int m = match (mk(3, 4)) -> int { case [int a, int b] => a * 10 + b; }; };
struct S6 { int m = match (rt(2)) -> int { case 1 or 2 => 100; case _ => 0; }; };
// The binding of an or-pattern is what the handler names.
struct S8 {
  int m = match (mk(0, 7)) -> int { case [0, int v] or [int v, 0] => v; case _ => -1; };
};
struct S7 {
  int a = match (rt(1)) -> int { case int q => q; };
  int b = match (rt(2)) -> int { case int q => q; };
};

// An aggregate initialization emits the initializer in the function it is in,
// as many times as there are objects.
void aggregate_twice(int *Out) {
  S1 A{};
  S1 B{};
  S7 C{};
  Out[0] = A.m + B.m;
  Out[1] = C.a * 10 + C.b;
}

// A local class.
int local_class() {
  struct Local { int m = match (rt(21)) -> int { case int q => q * 2; }; };
  Local L;
  return L.m;
}

// ---- default arguments ---------------------------------------------------------

int g1(int A = match (rt(13)) -> int { case int q => q + 1; }) { return A; }
int g2(int A = match (rt(2)) -> int { case int q => q + 1; },
       int B = match (rt(5)) -> int { case int q => q; }) {
  return A * 10 + B;
}
int g3(int A = match (plus100(1)) -> int { case int q => q; }) { return A; }
struct C {
  int f(int A = match (rt(6)) -> int { case int q => q + 1; }) { return A; }
  static int h(int A = match (rt(8)) -> int { case int q => q; }) { return A; }
};

// One default argument, used twice in a function.
int twice() { return g2() + g2(1); }

// A lambda that calls a function with a default argument that holds a match.
int in_a_lambda() {
  auto L = [] { return g1(); };
  return L();
}

// The default argument of a parameter of a lambda: the pattern variable is not
// a variable of the function that the lambda captures.
int lambda_parameter(int K) {
  auto L = [&](int D = match (rt(3)) -> int { case int q => q + 1; }) {
    return D + K;
  };
  return L() + L(100);
}

// ---- a lambda in the handler of a match, in a context that is not a function ---

int lam1 = match (rt(4)) -> int { case int x => [x] { return x * 2; }(); };
int lam2 = match (rt(4)) -> int { case int x => [&x] { return x + 1; }(); };
int lam3 = match (rt(4)) -> int { case int x => [&] { return x * x; }(); };
int lam4 = match (rt(4)) -> int { case int x => [=] { return x - 1; }(); };
int lam5 = match (rt(4)) -> int {
  case int x => [x]() mutable { x += 1; return x; }();
};
int lam6 = match (rt(4)) -> int {
  case int x => [x] { return [x] { return x + 1; }(); }();
};
int lam7 = match (rt(4)) -> int {
  case int x => [y = x * 2] { return y; }();
};
template <class T>
T lam_template = match (rt(5)) -> T { case int x => [x] { return x * 3; }(); };
struct L1 {
  static inline int s = match (rt(6)) -> int { case int x => [x] { return x + x; }(); };
  int n = match (rt(7)) -> int { case int x => [&x] { return x * 10; }(); };
};

// Lambdas of different bodies are different lambdas, wherever they are.
int same1 = match (rt(1)) -> int { case 1 => [] { return 11; }(); case _ => 0; };
int same2 = match (rt(1)) -> int { case 1 => [] { return 22; }(); case _ => 0; };
int same3 = do { do_return [] { return 33; }(); };
int same4 = do { do_return [] { return 44; }(); };
struct Same {
  int a = match (rt(1)) -> int { case int x => [x] { return x + 100; }(); };
  int b = match (rt(1)) -> int { case int x => [x] { return x + 200; }(); };
  int c = do { do_return [] { return 300; }(); };
  int d = do { do_return [] { return 400; }(); };
};
template <class T> struct SameTemplate {
  T a = match (rt(1)) -> T { case int x => [x] { return x + 100; }(); };
  T b = match (rt(1)) -> T { case int x => [x] { return x + 200; }(); };
  T c = do { do_return [] { return 300; }(); };
  T d = do { do_return [] { return 400; }(); };
};
int same_a(int A = match (rt(1)) -> int { case int x => [x] { return x + 1000; }(); }) { return A; }
int same_b(int A = match (rt(1)) -> int { case int x => [x] { return x + 2000; }(); }) { return A; }

// In a template, where the match is transformed when it is instantiated.
template <class T> struct Tmpl {
  T m = match (rt(9)) -> T { case int q => [q] { return q + 1; }(); };
  static inline T s = match (rt(2)) -> T { case int q => [&q] { return q * 7; }(); };
};
template <class T>
int tmpl_default(T A = match (rt(6)) -> T { case int q => [q] { return q + 1; }(); }) {
  return A;
}

// The same in a do-expression, where the capture was not made either.
int dv1 = do { int t = rt(2); do_return [t] { return t * 3; }(); };
int dv2 = do {
  int t = rt(2);
  auto L = [&t] { t += 5; return t; };
  int R = L();
  do_return R + t;
};

// ---- a label and a jump in a do-expression in a context that is not a function -

int gt1 = do { int t = rt(1); goto L; t = 100; L: do_return t + 1; };
int gt2 = do {
  int S = 0;
  for (int I = 0; I < 5; ++I) {
    if (I == 3)
      goto done;
    S += I;
  }
done:
  do_return S;
};
struct G1 {
  int m = do { int t = rt(5); goto L; t = 100; L: do_return t * 2; };
};

int main() {
  S1 s1; EXPECT("S1", s1.m, 14);
  S2 s2; EXPECT("S2", s2.t, 1);
  S3 s3; EXPECT("S3", s3.m, 14);
  S4 s4; EXPECT("S4", s4.m, 105);
  S5 s5; EXPECT("S5", s5.m, 34);
  S6 s6; EXPECT("S6", s6.m, 100);
  S8 s8; EXPECT("S8", s8.m, 7);
  S7 s7; EXPECT("S7.a", s7.a, 1); EXPECT("S7.b", s7.b, 2);
  int Out[2] = {};
  aggregate_twice(Out);
  EXPECT("aggregate twice, S1", Out[0], 28);
  EXPECT("aggregate twice, S7", Out[1], 12);
  EXPECT("local class", local_class(), 42);

  EXPECT("g1", g1(), 14);
  EXPECT("g1(5)", g1(5), 5);
  EXPECT("g2", g2(), 35);
  EXPECT("g2(1)", g2(1), 15);
  EXPECT("g3", g3(), 101);
  C Obj;
  EXPECT("C::f", Obj.f(), 7);
  EXPECT("C::h", C::h(), 8);
  EXPECT("twice", twice(), 35 + 15);
  EXPECT("in a lambda", in_a_lambda(), 14);
  EXPECT("lambda parameter", lambda_parameter(10), (4 + 10) + (100 + 10));

  EXPECT("lam1", lam1, 8);
  EXPECT("lam2", lam2, 5);
  EXPECT("lam3", lam3, 16);
  EXPECT("lam4", lam4, 3);
  EXPECT("lam5", lam5, 5);
  EXPECT("lam6", lam6, 5);
  EXPECT("lam7", lam7, 8);
  EXPECT("lam_template", lam_template<int>, 15);
  EXPECT("lam_template<long>", (int)lam_template<long>, 15);
  EXPECT("L1::s", L1::s, 12);
  L1 l1; EXPECT("L1::n", l1.n, 70);

  Tmpl<int> t1; EXPECT("Tmpl<int>::m", t1.m, 10);
  Tmpl<long> t2; EXPECT("Tmpl<long>::m", (int)t2.m, 10);
  EXPECT("Tmpl<long>::s", (int)Tmpl<long>::s, 14);
  EXPECT("tmpl_default", tmpl_default<int>(), 7);
  EXPECT("tmpl_default(1)", tmpl_default<int>(1), 1);

  Same same;
  EXPECT("same1", same1, 11);
  EXPECT("same2", same2, 22);
  EXPECT("same3", same3, 33);
  EXPECT("same4", same4, 44);
  EXPECT("Same::a", same.a, 101);
  EXPECT("Same::b", same.b, 201);
  EXPECT("Same::c", same.c, 300);
  EXPECT("Same::d", same.d, 400);
  SameTemplate<int> same_int;
  SameTemplate<long> same_long;
  EXPECT("SameTemplate<int>::a", same_int.a, 101);
  EXPECT("SameTemplate<int>::b", same_int.b, 201);
  EXPECT("SameTemplate<int>::c", same_int.c, 300);
  EXPECT("SameTemplate<int>::d", same_int.d, 400);
  EXPECT("SameTemplate<long>::a", (int)same_long.a, 101);
  EXPECT("SameTemplate<long>::b", (int)same_long.b, 201);
  EXPECT("SameTemplate<long>::c", (int)same_long.c, 300);
  EXPECT("SameTemplate<long>::d", (int)same_long.d, 400);
  EXPECT("same_a", same_a(), 1001);
  EXPECT("same_b", same_b(), 2001);

  EXPECT("dv1", dv1, 6);
  EXPECT("dv2", dv2, 14);
  EXPECT("gt1", gt1, 2);
  EXPECT("gt2", gt2, 3);
  G1 g; EXPECT("G1", g.m, 10);

  if (!failed)
    printf("ok\n");
  return failed;
}
