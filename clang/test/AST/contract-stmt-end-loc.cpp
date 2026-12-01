// A contract ends at its closing parenthesis (it used to end at its condition,
// so the statements that contain it ended before the parenthesis). The location
// survives a PCH round trip.
//
// RUN: %clang_cc1 -std=c++26 -ast-dump %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -emit-pch -o %t.pch %s
// RUN: echo > %t.empty.cpp
// RUN: %clang_cc1 -std=c++26 -include-pch %t.pch -ast-dump-all -ast-dump-filter=assertion_in_if %t.empty.cpp | FileCheck %s --check-prefix=PCH-IF
// RUN: %clang_cc1 -std=c++26 -include-pch %t.pch -ast-dump-all -ast-dump-filter=with_contracts %t.empty.cpp | FileCheck %s --check-prefix=PCH-FN

void assertion_in_if(int x) { if (x) contract_assert(x > 1); }
int with_contracts(int x) pre(x > 0) post(r: r > 0) { return x; }

// CHECK: IfStmt {{.*}} <col:31, col:59>
// CHECK: ContractStmt {{.*}} <col:38, col:59> contract_assert
// CHECK: ContractStmt {{.*}} <col:27, col:36> pre
// CHECK: ContractStmt {{.*}} <col:38, col:51> post

// PCH-IF: IfStmt {{.*}} <col:31, col:59>
// PCH-IF: ContractStmt {{.*}} <col:38, col:59> contract_assert
// PCH-FN: ContractStmt {{.*}} <col:27, col:36> pre
// PCH-FN: ContractStmt {{.*}} <col:38, col:51> post
