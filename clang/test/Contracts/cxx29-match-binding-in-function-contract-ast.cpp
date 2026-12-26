// RUN: %clang_cc1 -std=c++2d -ast-print %s | FileCheck %s --check-prefix=PRINT
// RUN: %clang_cc1 -std=c++2d -ast-dump %s | FileCheck %s --check-prefix=DUMP
// RUN: %clang_cc1 -std=c++2d -ast-print %s -o %t.cpp
// RUN: %clang_cc1 -std=c++2d -fsyntax-only %t.cpp

// The match in a function contract specifier: the pattern variable is the one
// of the match (a variable of the assertion: not const), what the assertion
// reads from outside it is (the parameter, the subject that holds it), the
// result name is the subject of the postcondition, and what is printed is
// parsed again.

int pre_post(const int q) pre(match (q) { case 0 => false; case int w => w > 0; })
                          post(r : match (r) { case int v => v == q; }) {
  return q;
}
int modified(int q) pre(match (q) { case 0 => false; case int w => ++w > 0; }) { return q; }

// PRINT: int pre_post(const int q) pre(match (q) {
// PRINT-NEXT: case 0 => false;
// PRINT-NEXT: case int w => w > 0;
// PRINT-NEXT: }) post(r: match (r) {
// PRINT-NEXT: case int v => v == q;
// PRINT-NEXT: }) {
// PRINT: int modified(int q) pre(match (q) {
// PRINT-NEXT: case 0 => false;
// PRINT-NEXT: case int w => ++w > 0;
// PRINT-NEXT: }) {

// DUMP-LABEL: FunctionDecl {{.*}} pre_post 'int (const int)'
// DUMP: ContractStmt {{.*}} pre enforce
// DUMP: MatchSelectExpr {{.*}} 'bool'
// DUMP: DeclRefExpr {{.*}} 'const int' lvalue ParmVar {{.*}} 'q' 'const int' in-contract
// DUMP: DeclarationPattern
// DUMP: VarDecl {{.*}} used w 'int' cinit
// DUMP: DeclRefExpr {{.*}} 'int' lvalue Var {{.*}} 'w' 'int'
// DUMP: ContractStmt {{.*}} post enforce
// DUMP: ResultNameDecl {{.*}} r 'int'
// DUMP: MatchSelectExpr {{.*}} 'bool'
// DUMP: DeclRefExpr {{.*}} 'const int' lvalue ResultName {{.*}} 'r' 'int'
// DUMP: VarDecl {{.*}} used v 'int' cinit
// DUMP-LABEL: FunctionDecl {{.*}} modified 'int (int)'
// DUMP: UnaryOperator {{.*}} 'int' lvalue prefix '++'
// DUMP-NEXT: DeclRefExpr {{.*}} 'int' lvalue Var {{.*}} 'w' 'int'
