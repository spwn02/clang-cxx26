// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t.ll %s
// RUN: FileCheck %s --input-file=%t.ll
// RUN: grep -o '^define .*@"\?_Z[^ (]*' %t.ll | sed 's/.*@//' | sort | uniq -d | count 0
// RUN: %clang_cc1 -std=c++2d -triple x86_64-windows-msvc -emit-llvm -o - %s | FileCheck %s --check-prefix=MSVC

// A match expression in the signature of a function template is mangled as a
// vendor extended expression whose argument is the ODR hash of the expression
// (see match-expression-mangle.cpp). The hash does not take the body of a
// lambda in the match into account: a lambda is never equivalent to another one
// ([temp.over.link]), and what a lambda is made of is not profiled where the
// expression is reached from a declaration that may be read from a module. Nor
// did it take the attributes of a case. Two templates whose signatures differ
// only in the body of a lambda, or in a [[likely]] or [[unlikely]], were given
// one name and merged at link time.
//
// The closure type of a lambda that the match holds is part of the name, as it
// is for a lambda in a requires-clause, a decltype or an array bound of a
// signature, and gets the next number of the translation unit, so that the
// lambdas of two signatures are told apart. (As for those, the number does not
// tell two translation units apart: lambdas in the signatures of the same
// position of two translation units are mangled the same.)

// Lambdas that differ only in the body, in one translation unit.
template <class T> requires (match (T{}) { case _ => [] { return true; }(); })
int lam(T) { return 1; }
template <class T> requires (match (T{}) { case _ => [] { return false; }(); } || sizeof(T) == 4)
int lam(T, short) { return 2; }
template <class T> requires (match (T{}) { case _ => [] { return true; }(); })
int lam(T, char) { return 3; }
template <class T> requires (match (T{}) { case _ => [] { return true; }(); } && match (T{}) { case _ => [] (int) { return true; }(0); })
int lam(T, long) { return 4; }

// A lambda in a handler of a match nested in the handler of another match.
template <class T> requires (match (T{}) { case _ => match (1) { case _ => [] { return true; }(); }; })
int lam(T, float) { return 5; }

// No lambda: the hash alone, the same name as before for the same expression.
template <class T> requires (match (T{}) { case _ => true; })
int lam(T, double) { return 6; }

// Attributes of the cases.
template <class T> requires (match (T{}) { case _ => true; })
int att(T) { return 1; }
template <class T> requires (match (T{}) { [[likely]] case _ => true; })
int att(T, short) { return 2; }
template <class T> requires (match (T{}) { [[unlikely]] case _ => true; })
int att(T, char) { return 3; }
template <class T> requires (match (T{}) { [[likely]] case 0 => true; case _ => true; })
int att(T, long) { return 4; }
template <class T> requires (match (T{}) { case 0 => true; [[likely]] case _ => true; })
int att(T, int) { return 5; }
template <class T> requires (match (T{}) { case 0 => true; case _ => true; })
int att(T, float) { return 6; }

void use() {
  lam(1);
  lam(1, (short)2);
  lam(1, 'a');
  lam(1, 2L);
  lam(1, 2.0f);
  lam(1, 2.0);
  att(1);
  att(1, (short)2);
  att(1, 'a');
  att(1, 2L);
  att(1, 2);
  att(1, 2.0f);
}

// Every lambda has its own closure type in the name: the first three have the
// same hash (the body is not part of it), and the closure types are told apart.
// CHECK: define linkonce_odr noundef i32 @"_Z3lamIiQu14__match_selectLj[[LAM:[0-9]+]]EL3$_0EEEiT_"(
// CHECK: define linkonce_odr noundef i32 @"_Z3lamIiQoou14__match_selectLj[[LAM]]EL3$_1EEeqstT_Li4EEiS1_s"(
// CHECK: define linkonce_odr noundef i32 @"_Z3lamIiQu14__match_selectLj[[LAM]]EL3$_2EEEiT_c"(
// CHECK: define linkonce_odr noundef i32 @"_Z3lamIiQaau14__match_selectLj[[LAM]]EL3$_3EEu14__match_selectLj{{[0-9]+}}EL3$_4EEEiT_l"(
// CHECK: define linkonce_odr noundef i32 @"_Z3lamIiQu14__match_selectLj{{[0-9]+}}EL3$_5EEEiT_f"(
// CHECK: define linkonce_odr noundef i32 @_Z3lamIiQu14__match_selectLj{{[0-9]+}}EEEiT_d(

// The attributes are part of the hash: six different hashes.
// CHECK: define linkonce_odr noundef i32 @_Z3attIiQu14__match_selectLj[[A1:[0-9]+]]EEEiT_(
// CHECK: define linkonce_odr noundef i32 @_Z3attIiQu14__match_selectLj[[A2:[0-9]+]]EEEiT_s(
// CHECK: define linkonce_odr noundef i32 @_Z3attIiQu14__match_selectLj[[A3:[0-9]+]]EEEiT_c(
// CHECK: define linkonce_odr noundef i32 @_Z3attIiQu14__match_selectLj[[A4:[0-9]+]]EEEiT_l(
// CHECK: define linkonce_odr noundef i32 @_Z3attIiQu14__match_selectLj[[A5:[0-9]+]]EEEiT_i(
// CHECK: define linkonce_odr noundef i32 @_Z3attIiQu14__match_selectLj[[A6:[0-9]+]]EEEiT_f(

// No name is used twice (see the RUN line with uniq).

// The Microsoft mangling of a specialization does not hold its signature.
// MSVC: define linkonce_odr dso_local noundef i32 @"??$lam@H@@YAHH@Z"(
// MSVC: define linkonce_odr dso_local noundef i32 @"??$att@H@@YAHH@Z"(
