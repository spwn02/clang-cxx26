// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s --implicit-check-not='@_ZZ{{.*}} = {{(dso_local )?}}{{global|internal}}'

// A static variable that the body of a do-expression declares in a default
// argument of a template is one variable for the program: each translation unit
// that uses the argument emits it, with the linkage of a variable of an inline
// function. It was a strong symbol, which two translation units define.

template <class T> int tmpl(T t, int v = do { static int n = 10; do_return ++n; }) { return v; }
int useTmpl() { return tmpl(1); }
// CHECK-DAG: @_ZZ{{.*}}4tmpl{{.*}}1n = linkonce_odr {{(dso_local )?}}global i32 10, comdat

template <class T> struct Member {
  int g(int v = do { static int k = 30; do_return ++k; }) { return v; }
};
int useMember() { return Member<int>().g(); }
// CHECK-DAG: @_ZZ{{.*}}Member{{.*}}1k = linkonce_odr {{(dso_local )?}}global i32 30, comdat

// Two variables of one name in a body are told by their numbers.
template <class T>
int two(T t, int v = do {
  int r = 0;
  { static int n = 40; r += ++n; }
  { static int n = 50; r += ++n; }
  do_return r;
}) { return v; }
int useTwo() { return two(1); }
// CHECK-DAG: @[[A:_ZZ.*3two.*1n]] = linkonce_odr {{(dso_local )?}}global i32 40, comdat
// CHECK-DAG: @[[A]]_0 = linkonce_odr {{(dso_local )?}}global i32 50, comdat

// So are the variables of the iterations of an expansion statement.
template <class T>
int each(T t, int v = do {
  int r = 0;
  template for (constexpr int i : {60, 70}) { static int n = i; r += ++n; }
  do_return r;
}) { return v; }
int useEach() { return each(1); }
// CHECK-DAG: @_ZZ{{.*}}4each{{.*}} = linkonce_odr {{(dso_local )?}}global i32 60, comdat
// CHECK-DAG: @_ZZ{{.*}}4each{{.*}} = linkonce_odr {{(dso_local )?}}global i32 70, comdat
