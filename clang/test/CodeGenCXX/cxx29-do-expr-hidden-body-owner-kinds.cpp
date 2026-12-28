// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -I %t -emit-llvm -o - %t/one.cpp | FileCheck %s --check-prefix=BOTH
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -I %t -emit-llvm -o - %t/two.cpp | FileCheck %s --check-prefixes=BOTH,TWO

// What a do-expression declares (a local class, its members) is named by the
// declaration whose initializer has the body, and that is enough for every kind
// of declaration that has one: the bodies of two declarations never have the
// name of each other, whatever else the translation unit has before them, and the
// body of a declaration has one name in every translation unit that has it. The
// two translation units have the headers in another order and a body of their
// own before them; each name is that of a body of one translation unit and
// of the other.

//--- body.h
#define BODY(k) do { struct L { int f() { return k; } }; do_return L{}.f(); }

//--- ns.h
#include "body.h"
namespace A { inline int x = BODY(1); }
namespace B { inline int x = BODY(2); }
inline namespace V1 { inline int y = BODY(3); }
namespace C { inline namespace V2 { inline int y = BODY(4); } }
inline int touch_ns() { return A::x + B::x + y + C::y; }

//--- tmpl.h
#include "body.h"
template <class T> inline int vt = BODY(5);
template <class T> inline int vt<T *> = BODY(6);
template <class T> inline int vt<T &> = BODY(7);
template <> inline int vt<char> = BODY(8);
template <class T> inline auto vta = BODY(9);
inline int touch_tmpl() { return vt<int> + vt<long> + vt<int *> + vt<char *> + vt<int &> + vt<char> + vta<int> + vta<long>; }

//--- cls.h
#include "body.h"
struct S1 { static inline int sm = BODY(10); int fld = BODY(11); };
template <class T> struct S2 { static inline int sm = BODY(12); int fld = BODY(13); };
inline int touch_cls() { S1 a; S2<int> b; S2<char> c; return S1::sm + a.fld + S2<int>::sm + b.fld + S2<char>::sm + c.fld; }

//--- misc.h
#include "body.h"
#define LOCAL(k) do { struct Q { int f() { return k; } }; do_return Q{}; }
inline auto lv = LOCAL(14);
inline struct { int v = BODY(15); } un;
inline int n1 = do { struct M { int f() { return 16; } }; do_return BODY(17) + M{}.f(); };
inline int n2 = BODY(18) + BODY(19) + BODY(20);
extern int xe;
inline int xe = BODY(21);
inline int xt [[gnu::abi_tag("tg")]] = BODY(22);
inline int touch_misc() { return lv.f() + un.v + n1 + n2 + xe + xt; }

//--- intern.h
#include "body.h"
auto [pa, pb] = do { struct P { int a, b; }; do_return P{BODY(23), 1}; };
static inline int sx = BODY(24);
namespace { inline int ax = BODY(25); }
inline int touch_intern() { return pa + sx + ax; }

//--- one.cpp
#include "ns.h"
#include "tmpl.h"
#include "cls.h"
#include "misc.h"
#include "intern.h"
int use() { return touch_ns() + touch_tmpl() + touch_cls() + touch_misc() + touch_intern(); }

//--- two.cpp
inline int lead = do { struct L { int f() { return 99; } }; do_return L{}.f(); };
#include "intern.h"
#include "misc.h"
#include "cls.h"
#include "tmpl.h"
#include "ns.h"
int use() { return lead + touch_ns() + touch_tmpl() + touch_cls() + touch_misc() + touch_intern(); }

// A body of a namespace scope, in a namespace, in an inline namespace.
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZN1A14__do_expr_bodyB1xEvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZN1B14__do_expr_bodyB1xEvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZN2V114__do_expr_bodyB1yEvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZN1C2V214__do_expr_bodyB1yEvEN1L1fEv(

// A variable template: the arguments are in the name, and so are the arguments
// of a partial specialization (`vt<int *>` and `vt<int &>` have both `int`, and
// neither is `vt<int>`): the name of the instance of the partial specialization
// is the one that the ABI gives it, so is the name of a specialization that is
// written, and the name of what the body declares has it.
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2vtIiEvvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2vtIlEvvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB12vtP_Z2vtIPiEIiEvvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB12vtP_Z2vtIPcEIcEvvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB12vtP_Z2vtIRiEIiEvvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB11vtX_Z2vtIcEvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB3vtaIiEvvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB3vtaIlEvvEN1L1fEv(

// Static data members and default member initializers of a class and of the
// specializations of a class template.
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZN2S114__do_expr_bodyB2smEvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZN2S114__do_expr_bodyB3fldEvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZN2S2IiE14__do_expr_bodyB2smEvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZN2S2IiE14__do_expr_bodyB3fldEvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZN2S2IcE14__do_expr_bodyB2smEvEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZN2S2IcE14__do_expr_bodyB3fldEvEN1L1fEv(

// A variable of a local class, three bodies of one initializer, a body in a
// body, a redeclaration, a variable that has an ABI tag. (The variable of the
// unnamed class has no linkage: the class is not the one of another unit.)
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2lvvEN1Q1fEv(
// BOTH-DAG: define internal {{.*}} @"_ZZN{{.*}}14__do_expr_bodyB1vEvEN1L1fEv"(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2n1vEN1M1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2n1vEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2n2vEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ16__do_expr_body_0B2n2vEN1L1fE_0v(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ16__do_expr_body_1B2n2vEN1L1fE_1v(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2xevEN1L1fEv(
// BOTH-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2xtvEN1L1fEv(

// What has no name that tells it from the others of the program (a structured
// binding that is not inline), or that is of this translation unit only, is
// internal, as the variable is.
// BOTH-DAG: define internal {{.*}} @_ZZ14__do_expr_bodyB9DC2pa2pbEvEN1L1fEv(
// BOTH-DAG: define internal {{.*}} @_ZZ14__do_expr_bodyB2sxvEN1L1fEv(
// BOTH-DAG: define internal {{.*}} @_ZZN12_GLOBAL__N_114__do_expr_bodyB2axEvEN1L1fEv(

// The body that the second translation unit has before the others.
// TWO-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB4leadvEN1L1fEv(
