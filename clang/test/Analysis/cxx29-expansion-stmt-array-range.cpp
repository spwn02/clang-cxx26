// RUN: %clang_analyze_cc1 -std=c++29 -analyzer-checker=core,debug.ExprInspection -verify %s

// The range of an expansion statement ('template for') that is an array is
// copied into the decomposition that the statement makes, and so is the array
// that a hand-written structured binding or a lambda capture copies: the array
// is an lvalue that can be made of anything (a member of the object that `this`
// or a pointer points to, a member of a nested or an anonymous record, one of
// the sides of a conditional, a reference to an array, the result of a call, a
// cast, the dereference of an address), and the analyzer took it for a variable
// or a member of a variable, and aborted for the others ("cast<DeclRefExpr>").
// The copy has the value of the array that the expression names. (A reference
// to an array is in cxx29-expansion-stmt-reference-to-array.cpp.)

void clang_analyzer_eval(bool);
void clang_analyzer_warnIfReached();

struct S { int arr[2]; };
struct Out { S in; };
struct M {
  int arr[2];
  void f();
  void g();
};
struct U { union { int arr[2]; char c; }; };

// A member of the object that `this` points to.
void M::f() {
  arr[0] = 5;
  arr[1] = 6;
  int n = 0;
  template for (auto v : arr) {
    clang_analyzer_eval(v == 5 || v == 6); // expected-warning {{TRUE}}
    n += v;
  }
  clang_analyzer_eval(n == 11); // expected-warning {{TRUE}}
}

// The same with a structured binding that is written (it aborted before the
// expansion statements, in plain C++17).
void M::g() {
  arr[0] = 7;
  arr[1] = 8;
  auto [a, b] = arr;
  clang_analyzer_eval(a == 7); // expected-warning {{TRUE}}
  clang_analyzer_eval(b == 8); // expected-warning {{TRUE}}
}

void through_pointer(S *p) {
  p->arr[0] = 1;
  p->arr[1] = 2;
  int n = 0;
  template for (auto v : p->arr) { n += v; }
  clang_analyzer_eval(n == 3); // expected-warning {{TRUE}}
}

void nested_member(Out &o) {
  o.in.arr[0] = 3;
  o.in.arr[1] = 4;
  int n = 0;
  template for (auto v : o.in.arr) { n += v; }
  clang_analyzer_eval(n == 7); // expected-warning {{TRUE}}
}

// One of the two arrays, whichever the condition chooses: each is possible.
void conditional(bool c, S &s, S &t) {
  s.arr[0] = 1;
  s.arr[1] = 1;
  t.arr[0] = 2;
  t.arr[1] = 2;
  int n = 0;
  template for (auto v : (c ? s : t).arr) { n += v; }
  clang_analyzer_eval(n == 2 || n == 4); // expected-warning {{TRUE}}
  clang_analyzer_eval(n == 2); // expected-warning {{TRUE}} expected-warning {{FALSE}}
}

// A member of an anonymous union: both elements are visited.
void anonymous_union(U &u) {
  int visited = 0;
  template for (auto v : u.arr) { ++visited; }
  clang_analyzer_eval(visited == 2); // expected-warning {{TRUE}}
}

void names_an_array_binding() {
  int a[2] = {1, 2};
  auto &[x, y] = a;
  (void)x;
  (void)y;
  int n = 0;
  template for (auto v : a) { n += v; }
  clang_analyzer_eval(n == 3); // expected-warning {{TRUE}}
}

int (&identity(int (&a)[2]))[2] { return a; }

void returned_by_reference() {
  int a[2] = {4, 5};
  int n = 0;
  template for (auto v : identity(a)) { n += v; }
  clang_analyzer_eval(n == 9); // expected-warning {{TRUE}}
}

void cast() {
  int a[2] = {6, 7};
  int n = 0;
  template for (auto v : static_cast<int (&)[2]>(a)) { n += v; }
  clang_analyzer_eval(n == 13); // expected-warning {{TRUE}}
}

void dereference_of_address() {
  int a[2] = {2, 3};
  int n = 0;
  template for (auto v : *&a) { n += v; }
  clang_analyzer_eval(n == 5); // expected-warning {{TRUE}}
}

// What was handled before is unchanged: the copy of an object that has an
// array, a lambda that captures an array, a structured binding of an array.
namespace std { template <class T> T &&move(T &t) { return static_cast<T &&>(t); } }

void lambda_capture() {
  int arr[2] = {1, 2};
  auto l = [arr] { return arr[1]; };
  clang_analyzer_eval(l() == 2); // expected-warning {{TRUE}}
}

void copy_constructor() {
  S a{{1, 2}};
  S b = a;
  clang_analyzer_eval(b.arr[1] == 2); // expected-warning {{TRUE}}
}

void move_constructor() {
  S a{{1, 2}};
  S b = std::move(a);
  clang_analyzer_eval(b.arr[1] == 2); // expected-warning {{TRUE}}
}

void copy_of_pointee(S *p) {
  p->arr[0] = 3;
  p->arr[1] = 4;
  S b = *p;
  clang_analyzer_eval(b.arr[1] == 4); // expected-warning {{TRUE}}
}

void structured_binding_of_two_dimensional_array() {
  int m[2][2] = {{1, 2}, {3, 4}};
  auto [r, s] = m;
  clang_analyzer_eval(s[1] == 4); // expected-warning {{TRUE}}
}

// More hand-written structured bindings: a reference member of the object that
// `this` points to, an element of a binding that is an array, and a pointer to
// an array (the last two did not abort, and the third gave no value).
struct Ref {
  int (&ref)[2];
  void f();
};

void Ref::f() {
  ref[0] = 1;
  ref[1] = 2;
  auto [a, b] = ref;
  clang_analyzer_eval(a == 1); // expected-warning {{TRUE}}
  clang_analyzer_eval(b == 2); // expected-warning {{TRUE}}
}

void binding_of_a_binding(int (&m)[2][2]) {
  m[0][0] = 1;
  m[0][1] = 2;
  m[1][0] = 3;
  m[1][1] = 4;
  auto [r0, r1] = m;
  auto [a, b] = r1;
  clang_analyzer_eval(a == 3); // expected-warning {{TRUE}}
  clang_analyzer_eval(b == 4); // expected-warning {{TRUE}}
}

void binding_through_pointer_to_array(int (*p)[2]) {
  (*p)[0] = 4;
  (*p)[1] = 5;
  auto [x, y] = *p;
  clang_analyzer_eval(y == 5); // expected-warning {{TRUE}}
}
