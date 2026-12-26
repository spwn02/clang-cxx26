// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s --implicit-check-not=__do_expr_body
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s --check-prefix=NOCOLLISION

// A lambda in a match or in a do-expression that is where there is no function
// (the initializer of a variable, a default member initializer, a default
// argument) has the name that a lambda that is written there without the match
// or the do-expression has: the closure type is in the entity that the
// expression initializes. The body of the match or the do-expression has a
// function of its own, which the lambda was in: a lambda of a do-expression
// was not in the variable, the member or the parameter that it initializes (it
// had a number of the translation unit, or none for a variable template, or
// the name of the function without the parameter of a member function), and a
// lambda of a default argument of a function was not the local one that a
// plain lambda is. Each kind (a plain lambda, a match, a do-expression) is
// written for each of the places, and has the same name, with the entity of
// its own.

int rt(int);

// An inline variable.
inline int v2p = [] { return rt(2) + 10; }();
inline int v2m = match (rt(1)) -> int { case int q => [q] { return q * 10; }(); };
inline int v2d = do { int t = rt(1); do_return [t] { return t * 10; }(); };
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK3v2pMUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK3v2mMUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK3v2dMUlvE_clEv

// A variable template.
template <class T> T v3p = [] { return rt(2) + 10; }();
template <class T> T v3m = match (rt(1)) -> int { case int q => [q] { return q * 10; }(); };
template <class T> T v3d = do { int t = rt(1); do_return [t] { return t * 10; }(); };
int use_v3() { return v3p<int> + v3m<int> + v3d<int>; }
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK3v3pIiEMUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK3v3mIiEMUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK3v3dIiEMUlvE_clEv

// A default member initializer.
struct S7 {
  int p = [] { return rt(2) + 10; }();
  int m = match (rt(1)) -> int { case int q => [q] { return q * 10; }(); };
  int d = do { int t = rt(1); do_return [t] { return t * 10; }(); };
};
int use_S7() { S7 s; return s.p + s.m + s.d; }
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK2S71pMUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK2S71mMUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK2S71dMUlvE_clEv

// A default argument of a member function, and of a member function of a class
// template.
struct S8 {
  int fp(int a = [] { return rt(2) + 10; }()) { return a; }
  int fm(int a = match (rt(1)) -> int { case int q => [q] { return q * 10; }(); }) { return a; }
  int fd(int a = do { int t = rt(1); do_return [t] { return t * 10; }(); }) { return a; }
};
int use_S8() { S8 s; return s.fp() + s.fm() + s.fd(); }
// CHECK-DAG: define linkonce_odr noundef i32 @_ZZN2S82fpEiEd_NKUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZZN2S82fmEiEd_NKUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZZN2S82fdEiEd_NKUlvE_clEv
template <class T> struct S10 {
  int fp(int a = [] { return rt(2) + 10; }()) { return a; }
  int fm(int a = match (rt(1)) -> int { case int q => [q] { return q * 10; }(); }) { return a; }
  int fd(int a = do { int t = rt(1); do_return [t] { return t * 10; }(); }) { return a; }
};
int use_S10() { S10<int> s; return s.fp() + s.fm() + s.fd(); }
// CHECK-DAG: define linkonce_odr noundef i32 @_ZZN3S10IiE2fpEiEd_NKUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZZN3S10IiE2fmEiEd_NKUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZZN3S10IiE2fdEiEd_NKUlvE_clEv

// A static inline data member.
struct S13 {
  static inline int sp = [] { return rt(2) + 10; }();
  static inline int sm = match (rt(1)) -> int { case int q => [q] { return q * 10; }(); };
  static inline int sd = do { int t = rt(1); do_return [t] { return t * 10; }(); };
};
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK3S132spMUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK3S132smMUlvE_clEv
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNK3S132sdMUlvE_clEv

// A default argument of a function that is not a member: local to the
// translation unit, as the lambda that is not in a match, nor a do-expression,
// is (six of them). The function that held the body was the one that decided
// that these are not local: an inline function, or one that is exported by a
// module, has the lambdas of its body numbered where they are mangled.
int f4p(int a = [] { return rt(2) + 10; }()) { return a; }
int f4m(int a = match (rt(1)) -> int { case int q => [q] { return q * 10; }(); }) { return a; }
int f4d(int a = do { int t = rt(1); do_return [t] { return t * 10; }(); }) { return a; }
inline int f5p(int a = [] { return rt(2) + 10; }()) { return a; }
inline int f5m(int a = match (rt(1)) -> int { case int q => [q] { return q * 10; }(); }) { return a; }
inline int f5d(int a = do { int t = rt(1); do_return [t] { return t * 10; }(); }) { return a; }
int use_f() { return f4p() + f4m() + f4d() + f5p() + f5m() + f5d(); }
// CHECK-DAG: define internal noundef i32 @"_ZNK3$_{{[0-9]+}}clEv"
// CHECK-DAG: define internal noundef i32 @"_ZNK3$_{{[0-9]+}}clEv"
// CHECK-DAG: define internal noundef i32 @"_ZNK3$_{{[0-9]+}}clEv"
// CHECK-DAG: define internal noundef i32 @"_ZNK3$_{{[0-9]+}}clEv"
// CHECK-DAG: define internal noundef i32 @"_ZNK3$_{{[0-9]+}}clEv"
// CHECK-DAG: define internal noundef i32 @"_ZNK3$_{{[0-9]+}}clEv"

// None of them is the name that each lambda of a variable template had
// ("_ZNKUlvE_clEv": the one of the template, without its name).
// NOCOLLISION-NOT: @_ZNKUlvE
