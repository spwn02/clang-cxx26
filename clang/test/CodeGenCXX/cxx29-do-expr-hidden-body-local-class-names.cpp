// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The body of a do-expression that is not in a function (the initializer of a
// variable at namespace scope, an inline variable, a variable template) is held
// by a function that has the same name for each of them, and what the body
// declares (a local class, a variable with static storage duration of a member
// function of it) is named by that function. The functions are told apart by
// the variable whose initializer has the body (its name is a tag of the name of
// the function) and by the number of the body among those of the variable (the
// first has none, the second has _0), so that two variables that have a local
// class of the same name do not have members of the same name, and what a
// translation unit has before the body does not change the name.
//
// The linkage of what a body declares is the one that it would have in a
// function that is inline when the body is the same code in each translation
// unit (an inline variable, a variable template), and has none in the other
// case: the same as for a function that is not inline.

// Namespace scope, not inline: the names are told apart; internal.
int a = do { struct L { int f() { return 1; } }; do_return L{}.f(); };
int b = do {
  struct L {
    int f() { return 2; }
    static int g() { static int s = 5; return ++s; }
  };
  do_return L{}.f() + L::g();
};

// Another context has its own numbers.
namespace N {
int c = do { struct L { int f() { return 4; } }; do_return L{}.f(); };
}
namespace N {
int d = do { struct L { int f() { return 8; } }; do_return L{}.f(); };
}

// Inline variables and variable templates: the same code in each translation
// unit, one entity for the program.
inline int iv = do { struct L { static int g() { static int s = 100; return ++s; } }; do_return L::g(); };
inline int iw = do { struct L { static int g() { static int s = 200; return ++s; } }; do_return L::g(); };
template <class T> int tv = do { struct L { static int g() { static int s = 300; return ++s; } }; do_return L::g(); };
int use() { return tv<int>; }

// CHECK-DAG: @_ZZZ14__do_expr_bodyB1bvEN1L1gEvE1s = internal global i32 5
// CHECK-DAG: @_ZZZ14__do_expr_bodyB2ivvEN1L1gEvE1s = linkonce_odr {{.*}}global i32 100
// CHECK-DAG: @_ZZZ14__do_expr_bodyB2iwvEN1L1gEvE1s = linkonce_odr {{.*}}global i32 200
// CHECK-DAG: @_ZZZ14__do_expr_bodyB2tvIiEvvEN1L1gEvE1s = linkonce_odr {{.*}}global i32 300

// CHECK-DAG: define internal noundef i32 @_ZZ14__do_expr_bodyB1avEN1L1fEv(
// CHECK-DAG: define internal noundef i32 @_ZZ14__do_expr_bodyB1bvEN1L1fEv(
// CHECK-DAG: define internal noundef i32 @_ZZ14__do_expr_bodyB1bvEN1L1gEv(
// CHECK-DAG: define internal noundef i32 @_ZZN1N14__do_expr_bodyB1cEvEN1L1fEv(
// CHECK-DAG: define internal noundef i32 @_ZZN1N14__do_expr_bodyB1dEvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZZ14__do_expr_bodyB2ivvEN1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZZ14__do_expr_bodyB2iwvEN1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZZ14__do_expr_bodyB2tvIiEvvEN1L1gEv(
