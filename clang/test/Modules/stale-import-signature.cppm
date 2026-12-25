// Stale named-module graphs that the declaration-kind checks of the reader do
// not cover (#486): importers that name a namespace or an inline-namespace
// member of the rebuilt module. A named-module import records the signature of
// what it imports, so every shape is refused up front with the same error.
//
// RUN: rm -rf %t && mkdir -p %t && split-file %s %t
// RUN: %clang_cc1 -std=c++20 -emit-reduced-module-interface %t/a1.cppm -o %t/a.pcm
// RUN: %clang_cc1 -std=c++20 -fmodule-file=A=%t/a.pcm -emit-reduced-module-interface %t/b.cppm -o %t/b.pcm
// RUN: %clang_cc1 -std=c++20 -fmodule-file=A=%t/a.pcm -fmodule-file=B=%t/b.pcm -fsyntax-only %t/u.cpp
// RUN: %clang_cc1 -std=c++20 -emit-reduced-module-interface %t/a2.cppm -o %t/a.pcm
// RUN: not %clang_cc1 -std=c++20 -fmodule-file=A=%t/a.pcm -fmodule-file=B=%t/b.pcm -fsyntax-only %t/u.cpp 2>&1 | FileCheck %s
//
// An unchanged dependency still loads: rebuilding A from the same source gives
// the same signature.
// RUN: %clang_cc1 -std=c++20 -emit-reduced-module-interface %t/a1.cppm -o %t/a.pcm
// RUN: %clang_cc1 -std=c++20 -fmodule-file=A=%t/a.pcm -fmodule-file=B=%t/b.pcm -fsyntax-only %t/u.cpp
//
// CHECK: error: module file '{{.*}}a.pcm' is out of date and needs to be rebuilt: signature mismatch
// CHECK-NOT: Assertion
// CHECK-NOT: Stack dump

//--- a1.cppm
export module A;
export namespace ns { namespace inner { template <class T> inline constexpr bool v = true; } }
export template <class T> concept C = ns::inner::v<T>;

//--- a2.cppm
export module A;
typedef int t1; typedef int t2; typedef int t3; typedef int t4; typedef int t5; using t6 = int;
export namespace ns { namespace inner { template <class T> inline constexpr bool v = true; } }
export template <class T> concept C = ns::inner::v<T>;
export typedef int tt;

//--- b.cppm
export module B;
import A;
namespace ns { export int x = 1; }

//--- u.cpp
import B;
int f() { return ns::x; }
