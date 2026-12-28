// RUN: %clang_cc1 -std=c++29 -emit-pch -o %t.1.ast %S/Inputs/handlers.cpp
// RUN: %clang_cc1 -std=c++29 -ast-merge %t.1.ast -fsyntax-only -verify %s

// The local class or enumeration of the handler of a case condition that names
// what an alternative of the pattern declares with a placeholder is imported
// into another AST with the handler: the classes of the copies are made from it
// when the members that the other AST uses are.

// expected-no-diagnostics
static_assert(object({5, 0}) == 405 && object({0, 7}) == 807 && object({1, 1}) == -1);
static_assert(memberfunction({5, 0}) == 405 && memberfunction({0, 7}) == 807);
static_assert(memberbody({5, 0}) == 404 && memberbody({0, 7}) == 808);
static_assert(constructor({5, 0}) == 501 && constructor({0, 7}) == 941);
static_assert(operators({5, 0}) == 410 && operators({0, 7}) == 814);
static_assert(enumeration({5, 0}) == 432 && enumeration({0, 7}) == 832);
static_assert(enumbound({5, 0}) == 416 && enumbound({0, 7}) == 832);
static_assert(nested({5, 0}) == 405 && nested({0, 7}) == 807);
static_assert(baseclass({5, 0}) == 856 && baseclass({0, 7}) == 1678);
static_assert(plain({5, 0}) == 604 && plain({0, 7}) == 608);
