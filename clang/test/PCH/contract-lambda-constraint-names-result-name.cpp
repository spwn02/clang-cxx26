// The constraints of the call operator of a lambda-expression in a postcondition
// of a function template name its result name, and are checked where the
// function is instantiated, from a precompiled header. The result names that
// the instantiation maps are the ones of the contract that is read.

// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++26 -x c++-header -emit-pch -o %t/h.pch %t/h.h
// RUN: %clang_cc1 -std=c++26 -include-pch %t/h.pch -fsyntax-only -verify %t/u.cpp
// RUN: %clang_cc1 -std=c++29 -x c++-header -emit-pch -o %t/h-29.pch %t/h.h
// RUN: %clang_cc1 -std=c++29 -include-pch %t/h-29.pch -fsyntax-only -verify %t/u.cpp

//--- h.h
template <class F> void late(F f) { f(1); }
template <class F> bool now(F f) { late(f); return true; }
template <class T> int generic(const T q) post(r : [&](auto x) requires (sizeof(x) > 0 && sizeof(r) > 0) { return x; }(1) > 0) { return q; }
template <class T> int not_generic(const T q) post(r : [&]() requires (sizeof(r) > 0) { return 1; }() > 0) { return q; }
template <class T> auto deduced(const T q) post(r : [&](auto x) requires (sizeof(r) > 0) { return x; }(1) > 0) { return q; }
template <class T> T late_call(T t) post(r : now([&](auto x) requires (sizeof(r) == sizeof(int)) { return x + 1; })) { return t; }
template <class T> struct C {
  T in_class(T t) post(r : [&](auto x) requires (sizeof(r) > 0) { return true; }(1)) { return t; }
  T outside(T t) post(r : [&](auto x) requires (sizeof(r) > 0) { return true; }(1));
};
template <class T> T C<T>::outside(T t) post(r : [&](auto x) requires (sizeof(r) > 0) { return true; }(1)) { return t; }

//--- u.cpp
// expected-no-diagnostics
int uses() {
  return generic(1) + not_generic(1) + deduced(1) + late_call(1) + generic('a') +
         C<int>().in_class(1) + C<int>().outside(1) + C<char>().in_class('a');
}
