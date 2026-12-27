// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s --implicit-check-not=__do_expr_body

// The body of a match, or of a do-expression, that is not in a function is in a
// function of its own that has no name that can be told from that of another
// body. The closure type of a lambda in such a body is a closure type of what
// the body is in, as that of a lambda in the initializer of a variable, a
// default member initializer or a default argument is: lambdas of two bodies
// have two names.

int rt(int);

int a = match (rt(1)) -> int { case 1 => [] { return 1; }(); case _ => 0; };
int b = match (rt(1)) -> int { case 1 => [] { return 2; }(); case _ => 0; };
int c = do { do_return [] { return 3; }(); };
int d = match (rt(1)) -> int { case int x => [x] { return x + 4; }(); };

struct S {
  int x = match (rt(1)) -> int { case int q => [q] { return q + 5; }(); };
  int y = match (rt(1)) -> int { case int q => [q] { return q + 6; }(); };
  int z = do { do_return [] { return 7; }(); };
};
int use_members() { S s; return s.x + s.y + s.z; }

template <class T> T variable = match (rt(1)) -> T { case int q => [q] { return q + 8; }(); };
int use_variable() { return variable<int>; }

template <class T> struct Template {
  T m = match (rt(1)) -> T { case int q => [q] { return q + 9; }(); };
};
int use_template() { return Template<int>().m; }

int default_argument(int A = match (rt(1)) -> int { case int q => [q] { return q + 10; }(); }) {
  return A;
}
int use_default_argument() { return default_argument(); }

// CHECK-DAG: define internal noundef i32 @"_ZNK3$_0clEv"
// CHECK-DAG: define internal noundef i32 @"_ZNK3$_1clEv"
// CHECK-DAG: define internal noundef i32 @"_ZNK3$_2clEv"
// CHECK-DAG: define internal noundef i32 @"_ZNK3$_3clEv"
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK1S1xMUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK1S1yMUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK8variableIiEMUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK8TemplateIiEUlvE_clEv
