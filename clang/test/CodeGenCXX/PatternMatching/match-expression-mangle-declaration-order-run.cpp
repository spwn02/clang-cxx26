// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx -std=c++29 -O0 -c %t/a.cpp -o %t/a.o
// RUN: %clangxx -std=c++29 -O0 -c %t/b.cpp -o %t/b.o
// RUN: %clangxx %t/a.o %t/b.o -o %t/exe
// RUN: %t/exe | FileCheck %s

// The mangled name of a function template whose signature holds a match is made
// from the hash of the match, and the hash must be the one of the declaration
// alone: what is declared before it in the translation unit must not be in it.
// The return types of 't1' and 't2' have the same structure ('case int q' and
// 'case int a' differ in the name of a binding): the profile that makes the
// canonical type of a decltype took the two for one type, which holds the match
// of the declaration that came first, so the name of each depended on which of
// the two was declared first in the translation unit, and the two translation
// units here (the one that calls the templates, the one that defines them, in
// the opposite order) named the same function with two names: a link error.

// CHECK: 11 22

//--- a.cpp
template <class T> auto t1(T t) -> decltype(match (t) -> int { case int q => q; case _ => 0; });
template <class T> auto t2(T t) -> decltype(match (t) -> int { case int a => a; case _ => 0; });
extern "C" int printf(const char *, ...);
int main() { printf("%d %d\n", t1(10), t2(20)); }

//--- b.cpp
template <class T> auto t2(T t) -> decltype(match (t) -> int { case int a => a; case _ => 0; }) { return t + 2; }
template <class T> auto t1(T t) -> decltype(match (t) -> int { case int q => q; case _ => 0; }) { return t + 1; }
template int t1<int>(int);
template int t2<int>(int);
