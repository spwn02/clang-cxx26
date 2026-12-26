// A match whose pattern variable is used in the predicate of a function
// contract specifier, in a precompiled header: the variable is in the hidden
// function context that the match has where the specifier of a function
// declarator is parsed (there is no function yet), it is read as it was
// written, and the predicate is the one that is evaluated where the function
// is called (for the function template, where it is instantiated). It
// asserted when the header was made.

// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -x c++-header -emit-pch -o %t/h.pch %t/h.h
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -include-pch %t/h.pch -emit-llvm -o - %t/u.cpp | FileCheck %s
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -include-pch %t/h.pch -ast-dump -ast-dump-filter=pos %t/u.cpp | FileCheck %s --check-prefix=AST
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -fpch-instantiate-templates -x c++-header -emit-pch -o %t/h2.pch %t/h.h
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -include-pch %t/h2.pch -emit-llvm -o - %t/u.cpp | FileCheck %s

// The variable is initialized from the subject, compared with 0, and a false
// predicate reaches the violation handler.
// CHECK-LABEL: define linkonce_odr noundef i32 @_Z3posi(
// CHECK: store i32 %{{.*}}, ptr %w
// CHECK: icmp sgt i32 %{{.*}}, 0
// CHECK: br i1 %{{.*}}, label %contract.end, label %contract.violation.handler
// CHECK-LABEL: define linkonce_odr noundef i32 @_Z3resi(
// CHECK: store i32 %{{.*}}, ptr %w
// CHECK: icmp eq i32
// CHECK: label %contract.violation.handler
// CHECK-LABEL: define linkonce_odr noundef i32 @_ZN1S1mEi(
// CHECK: store i32 %{{.*}}, ptr %w
// CHECK: icmp sgt i32 %{{.*}}, 0
// CHECK: label %contract.violation.handler
// CHECK-LABEL: define linkonce_odr noundef i32 @_Z1tIiEiT_(
// CHECK: store i32 %{{.*}}, ptr %w
// CHECK: icmp sgt i32 %{{.*}}, 0
// CHECK: label %contract.violation.handler

// AST-LABEL: Dumping pos:
// AST: ContractStmt {{.*}} pre
// AST: MatchSelectExpr
// AST: VarDecl {{.*}} imported {{.*}}used w 'int' cinit
// AST: DeclRefExpr {{.*}} 'int' lvalue Var {{.*}} 'w' 'int'

//--- h.h
inline int pos(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
inline int res(const int q) post(r : match (r) { case int w => w == q; }) { return q; }
struct S {
  int m(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
};
template <class T> int t(T q) pre(match (q) { case 0 => false; case auto w => w > 0; }) { return q; }
//--- u.cpp
int use() { S s; return pos(1) + res(2) + s.m(3) + t(4); }
