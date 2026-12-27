// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t.ll %s
// RUN: FileCheck %s --input-file=%t.ll
// RUN: grep -o '^define .*@"\?_Z[^ (]*' %t.ll | sed 's/.*@//' | sort | uniq -d | count 0
// RUN: %clang_cc1 -std=c++2d -triple x86_64-windows-msvc -emit-llvm -o - %s | FileCheck %s --check-prefix=MSVC

// A match expression in the signature of a function template is mangled as a
// vendor extended expression whose argument is the ODR hash of the expression
// (see match-expression-mangle.cpp). The hash takes the code of a lambda in the
// match into account, by what the lambda is made of (its captures, its
// parameters and its body) and not by a pointer or by the number of its closure
// type: a lambda is never equivalent to another one ([temp.over.link]), so two
// templates whose signatures differ only in the body of a lambda are two
// templates, and were given one name and merged at link time when the hash left
// it out. Nor did it take the attributes of a case, or the declarations that a
// pattern makes. The closure type is not part of the name: its number is the
// position of the lambda among those of the translation unit, so it made the
// name of a template of a header depend on what precedes it (see
// match-expression-mangle-lambda-body.cpp for the translation units that
// differ).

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

// A lambda of the same code is the same hash (the first, the third and the
// first of the fourth), and the code of the others differs.
// CHECK: define linkonce_odr noundef i32 @_Z3lamIiQu14__match_selectLj[[LAM:[0-9]+]]EEEiT_(
// CHECK: define linkonce_odr noundef i32 @_Z3lamIiQoou14__match_selectLj{{[0-9]+}}EEeqstT_Li4EEiS0_s(
// CHECK: define linkonce_odr noundef i32 @_Z3lamIiQu14__match_selectLj[[LAM]]EEEiT_c(
// CHECK: define linkonce_odr noundef i32 @_Z3lamIiQaau14__match_selectLj[[LAM]]EEu14__match_selectLj{{[0-9]+}}EEEiT_l(
// CHECK: define linkonce_odr noundef i32 @_Z3lamIiQu14__match_selectLj{{[0-9]+}}EEEiT_f(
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
