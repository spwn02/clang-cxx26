// The code-completion point may sit on the token right after a class
// definition. The delayed parts of the class (default arguments, the
// exception-specification, default member initializers) are then parsed from
// token streams saved with that token at their end: it must be restored, not
// treated as an unexpected completion that aborts parsing.
struct DefaultArg { void f(int x = 1); };
struct ExceptionSpec { void f() noexcept(true); };
struct MemberInit { int m = 1; };
struct Everything { void f(int x = 1) noexcept(true); int m = 2; };
// RUN: %clang_cc1 -std=c++20 -fsyntax-only -code-completion-at=%s:6:41 %s | FileCheck %s
// RUN: %clang_cc1 -std=c++20 -fsyntax-only -code-completion-at=%s:7:50 %s | FileCheck %s
// RUN: %clang_cc1 -std=c++20 -fsyntax-only -code-completion-at=%s:8:33 %s | FileCheck %s
// RUN: %clang_cc1 -std=c++20 -fsyntax-only -code-completion-at=%s:9:67 %s | FileCheck %s
// CHECK: COMPLETION:
