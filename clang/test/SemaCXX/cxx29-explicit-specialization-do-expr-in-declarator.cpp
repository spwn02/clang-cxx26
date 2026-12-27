// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The name of a declarator that declares a specialization ('f<int>') is a
// template-id that the parser holds an annotation of, until the end of the
// declaration. The statements of a do-expression that is part of the
// declarator (its trailing return type) freed the annotation, as the ones of a
// lambda-expression did, and the declaration was made with the name of
// a function that was not there any more.

template <class T> auto f1(T) -> int;
template <> auto f1<int>(int) -> decltype(do { int x = 1; if (x) { int w = 2; } do_return x; }) { return 1; }

template <class T> auto f2(T) -> int;
template <> auto f2<int>(int) -> decltype(do { int x = 1; if (x) { int w = 2; } do_return x; }) { return 2; }

template <class T> auto f3(T) -> int;
template <> auto f3<int>(int) -> decltype(do { int x = 1; if (x) { int w = 2; } do_return x; }) { return 3; }

template <class T> auto f4(T) -> int;
template <> auto f4<int>(int) -> decltype(do { int x = 1; if (x) { int w = 2; } do_return x; }) { return 4; }

template <class T> auto f5(T) -> int;
template <> auto f5<int>(int) -> decltype(do { int x = 1; if (x) { int w = 2; } do_return x; }) { return 5; }

template <class T> auto f6(T) -> int;
template <> auto f6<int>(int) -> decltype(do { int x = 1; if (x) { int w = 2; } do_return x; }) { return 6; }

int use() { return 0 + f1(1) + f2(1) + f3(1) + f4(1) + f5(1) + f6(1); }
