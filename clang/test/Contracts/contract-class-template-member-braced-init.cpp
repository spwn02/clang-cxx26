// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t
//
// The predicate of a function-contract-specifier of a member of a class
// template that names the class being defined in a braced initialization,
// 'pre(TS<T>{x}.a > 0)': the member access on the prvalue is a materialized
// temporary, which needs cleanups, and the predicate was not finished as a full
// expression while it was dependent: the cleanups were left to the statement
// that ended the contract, which wrapped the ContractStmt in a StmtExpr (with
// cleanups) that the specifier took for the ContractStmt. The expression, once
// the class was instantiated, had no type (an assertion in the constant
// evaluator when the function was called, and in the code generator), the
// dump of the template crashed, and a precompiled header of it was read
// out of step. A non-dependent predicate (or one that does not name the class)
// was fine, as was contract_assert.
//
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %t/ok.cpp
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %t/ok.cpp
// RUN: %clang_cc1 -std=c++26 -emit-llvm -o - %t/ok.cpp | FileCheck %s --check-prefix=IR
// RUN: %clang_cc1 -std=c++29 -emit-llvm -o - %t/ok.cpp | FileCheck %s --check-prefix=IR
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -ast-dump %t/ok.cpp | FileCheck %s --check-prefix=AST
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -ast-dump %t/ok.cpp | FileCheck %s --check-prefix=AST
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %t/violated.cpp
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %t/violated.cpp
//
// The same through a precompiled header and a module interface.
// RUN: %clang_cc1 -std=c++26 -x c++-header %t/h.h -emit-pch -o %t/h26.pch
// RUN: %clang_cc1 -std=c++26 -include-pch %t/h26.pch %t/use.cpp -emit-llvm -o - | FileCheck %s --check-prefix=PCH
// RUN: %clang_cc1 -std=c++29 -x c++-header %t/h.h -emit-pch -o %t/h29.pch
// RUN: %clang_cc1 -std=c++29 -include-pch %t/h29.pch %t/use.cpp -emit-llvm -o - | FileCheck %s --check-prefix=PCH
// RUN: %clang_cc1 -std=c++26 %t/M.cppm -emit-module-interface -o %t/M26.pcm
// RUN: %clang_cc1 -std=c++26 -fmodule-file=M=%t/M26.pcm %t/use-module.cpp -emit-llvm -o - | FileCheck %s --check-prefix=MOD
// RUN: %clang_cc1 -std=c++29 %t/M.cppm -emit-module-interface -o %t/M29.pcm
// RUN: %clang_cc1 -std=c++29 -fmodule-file=M=%t/M29.pcm %t/use-module.cpp -emit-llvm -o - | FileCheck %s --check-prefix=MOD
// RUN: %clang_cc1 -std=c++26 %t/M.cppm -emit-reduced-module-interface -o %t/R26.pcm
// RUN: %clang_cc1 -std=c++26 -fmodule-file=M=%t/R26.pcm %t/use-module.cpp -emit-llvm -o - | FileCheck %s --check-prefix=MOD

// The contracts of the members are in the code of the calls (they are called
// with the values that the cases below compute by hand).
// IR: define {{.*}} @_Z3useR2TSIiE
// IR: call {{.*}} @_ZN2TSIiE1mEi
// IR: call {{.*}} @_ZN2TSIiE1pEi
// IR: call {{.*}} @_ZN2TSIiE1iEi
// IR: call {{.*}} @_ZN2TSIiE1sEi
// IR: call {{.*}} @_ZN2TSIiE1rEi
// IR: call {{.*}} @_ZN2TSIiE1cEi

// The contract of the pattern, and of the instantiation, is a ContractStmt
// that is the child of the ContractSpecifierDecl.
// AST: ClassTemplateDecl {{.*}} TS
// AST: CXXMethodDecl {{.*}} m 'T (T)'
// AST-NEXT: ParmVarDecl
// AST-NEXT: ContractSpecifierDecl
// AST-NEXT: ContractStmt {{.*}} pre
// AST: ClassTemplateSpecializationDecl {{.*}} struct TS definition
// AST: CXXMethodDecl {{.*}} m 'int (int)'
// AST-NEXT: ParmVarDecl
// AST-NEXT: ContractSpecifierDecl
// AST-NEXT: ContractStmt {{.*}} pre

// PCH: define {{.*}} @_Z4use2R2TSIiE
// PCH: call {{.*}} @_Z3useR2TSIiE
// PCH: call {{.*}} @_ZN2TSIiE1mEi
// PCH: define {{.*}} @_Z3useR2TSIiE
// PCH: call {{.*}} @_ZN2TSIiE1mEi
// PCH: call {{.*}} @_ZN2TSIiE1rEi
// PCH-LABEL: define {{.*}} @_ZN2TSIiE1mEi
// PCH: call void @__handle_contract_violation_v3

// MOD: define {{.*}} @_Z4use2RW1M2TSIiE
// MOD: call {{.*}} @_ZW1M3useRS_2TSIiE
// MOD: call {{.*}} @_ZNW1M2TSIiE1mEi
// MOD: define {{.*}} @_ZW1M3useRS_2TSIiE
// MOD: call {{.*}} @_ZNW1M2TSIiE1mEi
// MOD: call {{.*}} @_ZNW1M2TSIiE1rEi
// MOD-LABEL: define {{.*}} @_ZNW1M2TSIiE1mEi
// MOD: call void @__handle_contract_violation_v3

//--- ok.cpp
// expected-no-diagnostics
template <class T> struct TS {
  T a;
  constexpr T m(T x) pre(TS<T>{x}.a > 0) { return x; }
  constexpr T p(T x) pre(TS<T>(x).a > 0) { return x; }
  constexpr T i(T x) pre(TS{x}.a > 0) { return x; }
  constexpr static T s(T x) pre(TS<T>{x}.a > 0) { return x; }
  constexpr T r(T x) post(r: TS<T>{r}.a > 0) { return x; }
  constexpr T c(T x) { contract_assert(TS<T>{x}.a > 0); return x; }
  // A designated initializer, a call on the temporary.
  constexpr bool ok(T x) const { return x > 0; }
  constexpr T d(T x) pre(TS{.a = x}.a > 0) { return x; }
  constexpr T o(T x) pre(TS{x}.ok(x)) { return x; }
  // Defined out of the class: the definition takes the specifier of the
  // declaration, and the cleanups that its predicate had (the declaration
  // asserted that it was not in a contract scope already).
  constexpr T q(T x) pre(TS<T>{x}.a > 0);
};
template <class T> constexpr T TS<T>::q(T x) { return x; }

// Each is satisfied: the object has the value of the argument, which is
// positive, and the function returns it.
static_assert(TS<int>{}.m(3) == 3);
static_assert(TS<int>{}.p(4) == 4);
static_assert(TS<int>{}.i(5) == 5);
static_assert(TS<int>::s(6) == 6);
static_assert(TS<int>{}.r(7) == 7);
static_assert(TS<int>{}.c(8) == 8);
static_assert(TS<int>{}.d(9) == 9);
static_assert(TS<int>{}.o(10) == 10);
static_assert(TS<long>{}.m(11L) == 11L);
static_assert(TS<int>{}.q(12) == 12);

int use(TS<int> &t) {
  return t.m(3) + t.p(3) + t.i(3) + TS<int>::s(3) + t.r(3) + t.c(3);
}
//--- violated.cpp
template <class T> struct TS {
  T a;
  constexpr T m(T x) pre(TS<T>{x}.a > 0) { return x; } // expected-error {{contract failed during execution of constexpr function}}
  constexpr T r(T x) post(r: TS<T>{r}.a > 0) { return x; } // expected-error {{contract failed during execution of constexpr function}}
  constexpr T q(T x) pre(TS<T>{x}.a > 0); // expected-error {{contract failed during execution of constexpr function}}
};
template <class T> constexpr T TS<T>::q(T x) { return x; }

// A negative argument: the object holds it, it is not positive.
constexpr int b1 = TS<int>{}.m(-2); // expected-error {{constexpr variable 'b1' must be initialized by a constant expression}} expected-note {{in call to}}
constexpr int b2 = TS<int>{}.r(0);  // expected-error {{constexpr variable 'b2' must be initialized by a constant expression}} expected-note {{in call to}}
constexpr int b3 = TS<int>{}.q(-1); // expected-error {{constexpr variable 'b3' must be initialized by a constant expression}} expected-note {{in call to}}
//--- h.h
template <class T> struct TS {
  T a;
  constexpr T m(T x) pre(TS<T>{x}.a > 0) { return x; }
  constexpr T r(T x) post(r: TS<T>{r}.a > 0) { return x; }
};
inline int use(TS<int> &t) { return t.m(3) + t.r(4); }
//--- use.cpp
int use2(TS<int> &t) { return use(t) + t.m(5); }
//--- M.cppm
export module M;
export template <class T> struct TS {
  T a;
  constexpr T m(T x) pre(TS<T>{x}.a > 0) { return x; }
  constexpr T r(T x) post(r: TS<T>{r}.a > 0) { return x; }
};
export inline int use(TS<int> &t) { return t.m(3) + t.r(4); }
//--- use-module.cpp
import M;
int use2(TS<int> &t) { return use(t) + t.m(5); }
