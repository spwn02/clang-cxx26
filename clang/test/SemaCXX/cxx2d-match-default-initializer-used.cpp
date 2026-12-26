// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++2d -ast-dump %s | FileCheck %s
// expected-no-diagnostics

// The variables that a match expression declares (the one that holds the
// subject, the ones of its patterns) are used where a default member
// initializer or a default argument that holds the match is used. The
// expression is parsed as not evaluated, and the declarations that it refers to
// are marked where it is used: the match is not made of children that the
// marking visits, so the marking walks its patterns, its guards and its
// handlers, and the variables that CodeGen reaches were not used (and it
// asserted on the use of a declaration that was not marked).
// The run test is CodeGenCXX/PatternMatching/match-default-initializer-variables-run.cpp.

int rt(int);
template <class T> T plus100(T V) { return V + 100; }
// CHECK: FunctionDecl {{.*}} used plus100 'int (int)' implicit_instantiation

// A default member initializer.
struct Member {
  int m = match (rt(13)) -> int { case int member_q => member_q + 1; };
};
Member member_use() { return Member(); }
// CHECK-LABEL: CXXRecordDecl {{.*}} struct Member definition
// CHECK: VarDecl {{.*}} implicit used 'int &&' cinit
// CHECK: VarDecl {{.*}} used member_q 'int' cinit

// The guard and the other patterns of the match are marked too.
struct Guarded {
  int m = match (rt(7)) -> int {
    case int guarded_q if (guarded_q > 5) => guarded_q * 2;
    case _ => 0;
  };
};
Guarded guarded_use() { return Guarded(); }
// CHECK-LABEL: CXXRecordDecl {{.*}} struct Guarded definition
// CHECK: VarDecl {{.*}} used guarded_q 'int' cinit

// A test of a match.
struct Test {
  int t = (match (rt(1), case int test_q) ? 1 : 2);
};
Test test_use() { return Test(); }
// CHECK-LABEL: CXXRecordDecl {{.*}} struct Test definition
// CHECK: VarDecl {{.*}} implicit used 'int &&' cinit

// A decomposition and an or-pattern with a binding.
struct P { int a; int b; };
struct Decomposed {
  int m = match (P{3, 4}) -> int { case [int dec_a, int dec_b] => dec_a * 10 + dec_b; };
  int n = match (P{0, 7}) -> int { case [0, int or_v] or [int or_v, 0] => or_v; case _ => -1; };
};
Decomposed decomposed_use() { return Decomposed(); }
// CHECK-LABEL: CXXRecordDecl {{.*}} struct Decomposed definition
// CHECK: VarDecl {{.*}} used dec_a 'int'
// CHECK: VarDecl {{.*}} used dec_b 'int'
// CHECK: VarDecl {{.*}} used or_v 'int'

// A default argument, used by a call.
int function_default(int a = match (rt(13)) -> int { case int argument_q => argument_q + 1; }) {
  return a;
}
int function_default_use() { return function_default(); }
// CHECK-LABEL: FunctionDecl {{.*}} function_default 'int (int)'
// CHECK: VarDecl {{.*}} implicit used 'int &&' cinit
// CHECK: VarDecl {{.*}} used argument_q 'int' cinit

// What the match calls is used too: the function template is instantiated.
int template_default(int a = match (plus100(1)) -> int { case int template_q => template_q; }) {
  return a;
}
int template_default_use() { return template_default(); }
// CHECK-LABEL: FunctionDecl {{.*}} template_default 'int (int)'
// CHECK: VarDecl {{.*}} used template_q 'int' cinit

// A member function, a static member function.
struct Functions {
  int f(int a = match (rt(6)) -> int { case int member_function_q => member_function_q + 1; }) { return a; }
  static int h(int a = match (rt(8)) -> int { case int static_function_q => static_function_q; }) { return a; }
};
int functions_use() { Functions F; return F.f() + Functions::h(); }
// CHECK-LABEL: CXXRecordDecl {{.*}} struct Functions definition
// CHECK: VarDecl {{.*}} used member_function_q 'int' cinit
// CHECK: VarDecl {{.*}} used static_function_q 'int' cinit

// The default argument of a parameter of a lambda, in a function.
int lambda_parameter(int K) {
  auto L = [&](int D = match (rt(3)) -> int { case int lambda_q => lambda_q + 1; }) {
    return D + K;
  };
  return L();
}
// CHECK-LABEL: FunctionDecl {{.*}} lambda_parameter 'int (int)'
// CHECK: VarDecl {{.*}} used lambda_q 'int' cinit

// A local class.
int local_class() {
  struct Local { int m = match (rt(21)) -> int { case int local_q => local_q * 2; }; };
  Local L;
  return L.m;
}
// CHECK-LABEL: FunctionDecl {{.*}} local_class 'int ()'
// CHECK: VarDecl {{.*}} used local_q 'int' cinit
