// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// P2688R6 [stmt.pre], [stmt.dcl]: the handler of a case condition is one
// statement, and a variable with static storage duration that it declares is
// one variable, however many copies of the handler the expansion makes for the
// alternatives of an or-pattern. The variable was one for each copy when the
// declaration was in the initializer of a variable (a do-expression, a
// condition variable), when it was a structured binding, when it was in the
// body of an expansion statement (an iteration has a variable of its own, and
// the copies of the handler in an iteration share it), in a function template,
// and when it was of a local class of a function template or of an expansion
// statement.

extern "C" int printf(const char *, ...);
struct P { int a, b; };

template <class T> int in_function_template(T p) {
  if (case [0, int v] or [int v, 0] = p) {
    int r = 0;
    template for (auto x : {1, 2}) { static int n = 0; r += ++n * x; }
    return r;
  }
  return -1;
}

int in_do_expression_initializer(P p) {
  if (case [0, int v] or [int v, 0] = p) { int r = do { static int n = 0; do_return ++n; }; return r; }
  return -1;
}

int in_do_expression_condition(P p) {
  if (case [0, int v] or [int v, 0] = p) { if (int r = do { static int n = 0; do_return ++n; }) return r; }
  return -1;
}

int structured_binding(P p) {
  if (case [0, int v] or [int v, 0] = p) { static auto [x, y] = P{0, 0}; return ++x; }
  return -1;
}

int in_expansion_statement(P p) {
  template for (auto u : {1}) {
    if (case [0, int v] or [int v, 0] = p) { static int n = 0; return ++n; }
  }
  return -1;
}

int in_handler_of_expansion_statement(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    int r = 0;
    template for (auto x : {1, 2}) { static int n = 0; r += ++n * x; }
    return r;
  }
  return -1;
}

template <class T> int of_local_class(T p) {
  if (case [0, int v] or [int v, 0] = p) { struct L { int x; }; static L l{0}; return ++l.x; }
  return -1;
}

int local_class_in_expansion_statement(P p) {
  template for (auto u : {1}) {
    if (case [0, int v] or [int v, 0] = p) {
      struct S { int m; int g() { static int c = 0; return ++c + m; } };
      static S s{0};
      s.m += v;
      return s.g() + s.m;
    }
  }
  return -1;
}

template <class T> int id(T) { static int n = 0; return ++n; }
template <class T> int local_class_in_lambda_capture(T p) {
  if (case [0, int v] or [int v, 0] = p) { struct L { int x; }; return id([l = L{v}] { return l.x; }); }
  return -1;
}

// The alternatives bind an int and a long: the copies declare a variable each
// for the two types, and the copies of one type are one variable.
struct PL { int x; long y; };
long of_each_type(PL p) {
  if (case [auto a, 0] or [0, auto a] = p) { static decltype(a) n = 0; return (long)sizeof(n) * 100 + ++n; }
  return -1;
}

#define RUN(F) printf("%d %d %d\n", F(P{0, 5}), F(P{5, 0}), F(P{0, 5}))
int main() {
  RUN(in_function_template);
  // CHECK: 3 6 9
  RUN(in_do_expression_initializer);
  // CHECK-NEXT: 1 2 3
  RUN(in_do_expression_condition);
  // CHECK-NEXT: 1 2 3
  RUN(structured_binding);
  // CHECK-NEXT: 1 2 3
  RUN(in_expansion_statement);
  // CHECK-NEXT: 1 2 3
  RUN(in_handler_of_expansion_statement);
  // CHECK-NEXT: 3 6 9
  RUN(of_local_class);
  // CHECK-NEXT: 1 2 3
  RUN(local_class_in_lambda_capture);
  // CHECK-NEXT: 1 2 3
  RUN(local_class_in_expansion_statement);
  // CHECK-NEXT: 11 22 33
  long r1 = of_each_type({5, 0}), r2 = of_each_type({5, 0});
  long r3 = of_each_type({0, 7}), r4 = of_each_type({0, 7});
  printf("%ld %ld %ld %ld\n", r1, r2, r3, r4);
  // CHECK-NEXT: 401 402 801 802
}
