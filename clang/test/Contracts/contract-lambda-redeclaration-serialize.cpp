// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t
//
// A lambda in the function-contract-specifier-seq of the first declaration of
// a function has a closure type of its own on each declaration that omits the
// specifier: the declaration rebuilds the specifier for its parameters
// ([dcl.contract.func], "the same function-contract-specifier-seq"), and the
// closure type is in the context of that declaration. Two defects:
//
// - The reader took the closure type of the redeclaration for the one of the
//   first declaration (the declarations of a context that is redeclared are
//   numbered one by one, and merged by their number and their canonical
//   context): it reported a one-definition-rule violation in the closure type
//   for a precompiled header with an inline member defined out of its class,
//   and found two lambda definitions of one class when it merged the
//   definition data of a module's.
//
// - Compiling a module interface as an object read the closure types first (a
//   closure type of a named module was handed to the code generator, like any
//   class that is defined in it): the closure type of the redeclaration reads
//   its context, the declaration, which reads the specifier, which reads the
//   closure type, whose class had no definition yet ('faked up lambda
//   definition?' for a function; 'faked up a class definition but never saw
//   the real one' for a member).
//
// A precompiled header, then the module interface (a full one, and a reduced
// one, that has no function that is not inline), compiled as an object, and
// imported.
// RUN: %clang_cc1 -std=c++26 -x c++-header %t/h.h -emit-pch -o %t/h26.pch
// RUN: %clang_cc1 -std=c++26 -include-pch %t/h26.pch %t/use.cpp -emit-llvm -o - | FileCheck %s --check-prefix=PCH
// RUN: %clang_cc1 -std=c++29 -x c++-header %t/h.h -emit-pch -o %t/h29.pch
// RUN: %clang_cc1 -std=c++29 -include-pch %t/h29.pch %t/use.cpp -emit-llvm -o - | FileCheck %s --check-prefix=PCH
//
// RUN: %clang_cc1 -std=c++26 %t/m.cppm -emit-module-interface -o %t/m26.pcm
// RUN: %clang_cc1 -std=c++26 -x pcm %t/m26.pcm -emit-llvm -o - | FileCheck %s --check-prefix=OBJ
// RUN: %clang_cc1 -std=c++26 -fmodule-file=m=%t/m26.pcm %t/use-module.cpp -emit-llvm -o - | FileCheck %s --check-prefix=USE
// RUN: %clang_cc1 -std=c++26 %t/m.cppm -emit-reduced-module-interface -o %t/r26.pcm
// RUN: %clang_cc1 -std=c++26 -x pcm %t/r26.pcm -emit-llvm -o /dev/null
// RUN: %clang_cc1 -std=c++26 -fmodule-file=m=%t/r26.pcm %t/use-module.cpp -emit-llvm -o - | FileCheck %s --check-prefix=USE
// RUN: %clang_cc1 -std=c++29 %t/m.cppm -emit-module-interface -o %t/m29.pcm
// RUN: %clang_cc1 -std=c++29 -x pcm %t/m29.pcm -emit-llvm -o - | FileCheck %s --check-prefix=OBJ
// RUN: %clang_cc1 -std=c++29 -fmodule-file=m=%t/m29.pcm %t/use-module.cpp -emit-llvm -o - | FileCheck %s --check-prefix=USE
// RUN: %clang_cc1 -std=c++29 %t/m.cppm -emit-reduced-module-interface -o %t/r29.pcm
// RUN: %clang_cc1 -std=c++29 -x pcm %t/r29.pcm -emit-llvm -o /dev/null
// RUN: %clang_cc1 -std=c++29 -fmodule-file=m=%t/r29.pcm %t/use-module.cpp -emit-llvm -o - | FileCheck %s --check-prefix=USE

// Each function of the header is called, and defined.
// PCH: define {{.*}} @_Z3usev
// PCH-DAG: define {{.*}} @_Z1fi
// PCH-DAG: define {{.*}} @_ZN1S1mEi
// PCH-DAG: define {{.*}} @_ZN2TSIiE1mEi
// PCH-DAG: define {{.*}} @_Z1gi
// PCH-DAG: define {{.*}} @_Z1hi
// PCH-DAG: define {{.*}} @_Z3geni
// PCH-DAG: define {{.*}} @_Z5postci

// The module is compiled as an object: the functions that are defined in it
// (the others are inline, and are in the code that uses them).
// OBJ-DAG: define {{.*}} @_ZN2nsW1m1gEi
// OBJ-DAG: define {{.*}} @_ZW1m3geni
// OBJ-DAG: define {{.*}} @_ZW1m5postci

// The inline ones, with the call of the closure in the predicate, where they
// are used.
// USE: define {{.*}} @_Z3usev
// USE-DAG: define {{.*}} @_ZW1m1fi
// USE-DAG: define {{.*}} @_ZNW1m1S1mEi
// USE-DAG: define {{.*}} @_ZNW1m2TSIiE1mEi
// USE-DAG: define {{.*}} @_ZZW1m1fiENKUliE_clEi

//--- h.h
// A free function, a redeclaration with the definition.
inline int f(int a) pre([](int x) { return x; }(a) > 0);
inline int f(int a) { return a; }

// A member, defined out of its class.
struct S {
  int m(int x) pre([](int a) { return a; }(x) > 0);
};
inline int S::m(int x) { return x; }

// Declared again, with no definition, in between: the definition has a
// closure type of its own too.
inline int h(int a) pre([](int x) { return x; }(a) > 0);
inline int h(int a);
inline int h(int a) { return a; }

// A member of a class template.
template <class T> struct TS {
  T m(T x) pre([](T a) { return a; }(x) > 0);
};
template <class T> T TS<T>::m(T x) { return x; }

// A closure that captures a parameter: each declaration rebinds it.
inline int g(int a) pre([&] { return a > 0; }());
inline int g(int a) { return a; }

// A generic lambda, a postcondition with a result name.
inline int gen(int a) pre([](auto x) { return x > 0; }(a));
inline int gen(int a) { return a; }
inline int postc(int a) post(r: [](auto x) { return x > 0; }(r));
inline int postc(int a) { return a; }
//--- use.cpp
int use() { return f(1) + S().m(2) + TS<int>().m(3) + g(4) + h(5) + gen(6) + postc(7); }
//--- m.cppm
export module m;
export constexpr int f(int a) pre([](int x) { return x; }(a) > 0);
constexpr int f(int a) { return a; }

export struct S {
  constexpr int m(int x) pre([](int a) { return a; }(x) > 0);
};
constexpr int S::m(int x) { return x; }

export template <class T> struct TS {
  constexpr T m(T x) pre([](T a) { return a; }(x) > 0);
};
template <class T> constexpr T TS<T>::m(T x) { return x; }

export namespace ns {
int g(int a) pre([&] { return a > 0; }());
int g(int a) { return a; }
} // namespace ns

export int gen(int a) pre([](auto x) { return x > 0; }(a));
int gen(int a) { return a; }
export int postc(int a) post(r: [](auto x) { return x > 0; }(r));
int postc(int a) { return a; }
//--- use-module.cpp
import m;
int use() { return f(1) + S().m(2) + TS<int>().m(3) + ns::g(4) + gen(5) + postc(6); }
static_assert(f(1) == 1);
static_assert(S().m(2) == 2);
static_assert(TS<int>().m(3) == 3);
