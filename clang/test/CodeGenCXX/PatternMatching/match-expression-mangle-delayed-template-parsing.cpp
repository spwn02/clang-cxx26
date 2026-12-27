// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t.normal.ll %s
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -fdelayed-template-parsing -emit-llvm -o %t.delayed.ll %s
// RUN: grep -o '@_Z[A-Za-z0-9_]*match_select[A-Za-z0-9_]*' %t.normal.ll | sort -u > %t.normal.names
// RUN: grep -o '@_Z[A-Za-z0-9_]*match_select[A-Za-z0-9_]*' %t.delayed.ll | sort -u > %t.delayed.names
// RUN: FileCheck %s --input-file=%t.delayed.names
// RUN: diff %t.normal.names %t.delayed.names
// RUN: grep -o '@_Z2s1[A-Za-z0-9_]*' %t.delayed.names | grep -o 'Lj[0-9]*' > %t.s1
// RUN: grep -o '@_Z2s2[A-Za-z0-9_]*' %t.delayed.names | grep -o 'Lj[0-9]*' > %t.s2
// RUN: grep -o '@_Z2s3[A-Za-z0-9_]*' %t.delayed.names | grep -o 'Lj[0-9]*' > %t.s3
// RUN: grep -o '@_Z2s4[A-Za-z0-9_]*' %t.delayed.names | grep -o 'Lj[0-9]*' > %t.s4
// RUN: not diff %t.s1 %t.s2
// RUN: not diff %t.s1 %t.s3
// RUN: not diff %t.s1 %t.s4
// RUN: not diff %t.s3 %t.s4

// The name of a function template whose signature holds a lambda-expression is
// made from the code of the lambda (see match-expression-mangle-lambda-signature.cpp),
// the code of the members of a local class that it defines included. With
// -fdelayed-template-parsing the body of a member function in a template is
// parsed at the end of the translation unit, once the template is used, and
// what the name is made from is not there when the name is asked for. The
// members of a class that is local to a function of a template are parsed with
// the function (what they name is what is local to it), as the members of one
// that is local to a function template are, and the lambda that holds the class
// has the call operator of a function that is not a template for the function.

template <class T> auto s1(T) -> decltype(match (T{}) { case _ => [] { struct L { bool f() { return true; } }; return L{}.f(); }(); }) { return {}; }
template <class T> auto s2(T) -> decltype(match (T{}) { case _ => [] { struct L { bool f() { return !false; } }; return L{}.f(); }(); }) { return {}; }
template <class T> auto s3(T) -> decltype(match (T{}) { case _ => [] { struct L { static bool f() { return true; } }; return L::f(); }(); }) { return {}; }
template <class T> auto s4(T) -> decltype(match (T{}) { case _ => [] { struct L { bool b; L() : b(true) {} }; return L{}.b; }(); }) { return {}; }

void entry() { s1(1); s2(1); s3(1); s4(1); }

// CHECK-COUNT-4: @_Z2s{{[0-9]}}IiEDTu14__match_selectLj{{[0-9]+}}EEET_
