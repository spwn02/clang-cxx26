// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s --check-prefix=ITANIUM
// RUN: %clang_cc1 -std=c++2d -triple x86_64-windows-msvc -emit-llvm -o - %s | FileCheck %s --check-prefix=MSVC

// A match expression in the signature of a function template (a requires-clause,
// the type of a decltype, a template parameter) used to reach the assertion of
// the Itanium mangler that has no case for it. P2688 has no ABI: the Itanium
// mangling is a vendor extended expression (u <source-name> <template-arg>* E)
// that keeps the match from aliasing another expression, and its argument is the
// ODR hash of the whole expression, which holds no pointer: the same match is
// mangled the same in every translation unit, and two different matches are
// mangled differently. The Microsoft mangler does not mangle expressions and
// has nothing to do for these.

// Two templates that differ only in the match of the requires-clause.
template <class T> requires (match (0) { case _ => true; })
int req(T) { return 1; }
template <class T> requires (match (0) { case 0 => true; case _ => true; })
int req(T, short) { return 2; }
template <class T> requires (match (0) { case _ => true; })
int req(T, long) { return 3; }
template <class T> requires (match (1) { case 1 => true; case _ => true; })
int req(T, char) { return 4; }

// The match is part of the type of the declaration: a decltype in the return
// type, in the type of a parameter, and in the type of a template parameter.
template <class T> auto ret(T t) -> decltype(match (t) { case _ => t; }) {
  return t;
}
template <class T> auto ret(T t, int) -> decltype(match (t) { case int x if (x > 0) => x; case _ => 0; }) {
  return 0;
}
template <class T> auto ret(T t, long) -> decltype(match (t) { case _ => t; }) {
  return t;
}
template <class T> void param(decltype(match (T{}) { case _ => 0; }) *) {}
template <class T, decltype(match (T{}) { case _ => 0; }) N> void nttp() {}

// A match test (a condition that is a pattern), the other expression of the
// two.
template <class T> requires (match (1, case int x if (x > 0)))
int test(T) { return 1; }
template <class T> requires (match (1, case int x if (x >= 1)))
int test(T, int) { return 2; }
template <class T> auto test(T v, long) -> decltype(match (v, case int x)) {
  return true;
}

// Nested matches and lambdas of the handler.
template <class T> requires (match (1) { case _ => match (2) { case int z => z == 2; }; })
int nested(T) { return 1; }
template <class T> requires (match (1) { case _ => []() { return true; }(); })
int in_lambda(T) { return 1; }

void use() {
  req(1);
  req(1, (short)2);
  req(1, 2L);
  req(1, 'a');
  ret(1);
  ret(1, 2);
  ret(1, 2L);
  param<int>(nullptr);
  nttp<int, 0>();
  test(1);
  test(1, 2);
  test(1, 2L);
  nested(1);
  in_lambda(1);
}

// The requires-clause: an identical match gets the identity it had, and a
// different one gets another.
// ITANIUM: define linkonce_odr noundef i32 @_Z3reqIiQu14__match_selectLj[[SAME:[0-9]+]]EEEiT_(
// ITANIUM-NOT: @_Z3reqIiQu14__match_selectLj[[SAME]]EEEiT_s(
// ITANIUM: define linkonce_odr noundef i32 @_Z3reqIiQu14__match_selectLj{{[0-9]+}}EEEiT_s(
// ITANIUM: define linkonce_odr noundef i32 @_Z3reqIiQu14__match_selectLj[[SAME]]EEEiT_l(
// ITANIUM-NOT: @_Z3reqIiQu14__match_selectLj[[SAME]]EEEiT_c(
// ITANIUM: define linkonce_odr noundef i32 @_Z3reqIiQu14__match_selectLj{{[0-9]+}}EEEiT_c(

// The type of the declaration.
// ITANIUM: define linkonce_odr noundef i32 @_Z3retIiEDTu14__match_selectLj[[RET:[0-9]+]]EEET_(
// ITANIUM-NOT: @_Z3retIiEDTu14__match_selectLj[[RET]]EEET_i(
// ITANIUM: define linkonce_odr noundef i32 @_Z3retIiEDTu14__match_selectLj{{[0-9]+}}EEET_i(
// ITANIUM: define linkonce_odr noundef i32 @_Z3retIiEDTu14__match_selectLj[[RET]]EEET_l(
// ITANIUM: define linkonce_odr void @_Z5paramIiEvPDTu14__match_selectLj{{[0-9]+}}EEE(
// ITANIUM: define linkonce_odr void @_Z4nttpIiTnDTu14__match_selectLj{{[0-9]+}}EEELi0EEvv(

// The match test.
// ITANIUM: define linkonce_odr noundef i32 @_Z4testIiQu12__match_testLj[[TEST:[0-9]+]]EEEiT_(
// ITANIUM-NOT: @_Z4testIiQu12__match_testLj[[TEST]]EEEiT_i(
// ITANIUM: define linkonce_odr noundef i32 @_Z4testIiQu12__match_testLj{{[0-9]+}}EEEiT_i(
// ITANIUM: define linkonce_odr noundef zeroext i1 @_Z4testIiEDTu12__match_testLj{{[0-9]+}}EEET_l(

// ITANIUM: define linkonce_odr noundef i32 @_Z6nestedIiQu14__match_selectLj{{[0-9]+}}EEEiT_(
// The code of the lambda in a handler is part of the hash, not its closure type
// (see match-expression-mangle-lambda-attribute.cpp).
// ITANIUM: define linkonce_odr noundef i32 @_Z9in_lambdaIiQu14__match_selectLj{{[0-9]+}}EEEiT_(

// The Microsoft mangling of a specialization does not hold its signature.
// MSVC: define linkonce_odr dso_local noundef i32 @"??$req@H@@YAHH@Z"(
// MSVC: define linkonce_odr dso_local noundef i32 @"??$req@H@@YAHHF@Z"(
// MSVC: define linkonce_odr dso_local noundef i32 @"??$req@H@@YAHHJ@Z"(
// MSVC: define linkonce_odr dso_local noundef i32 @"??$req@H@@YAHHD@Z"(
// MSVC: define linkonce_odr dso_local noundef i32 @"??$ret@H@@YAHH@Z"(
// MSVC: define linkonce_odr dso_local void @"??$param@H@@YAXPEAH@Z"(
// MSVC: define linkonce_odr dso_local void @"??$nttp@H$0A@@@YAXXZ"(
