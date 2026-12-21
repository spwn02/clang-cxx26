// RUN: %clang_cc1 -fsyntax-only -Wformat -fdiagnostics-print-source-range-info -fno-caret-diagnostics %s 2>&1 | FileCheck %s
int printf(const char *, ...);
void f(void) {
  printf("ab %dcd\n", 1.0);
  printf("ab %d", 1.0);
}
// CHECK: 4:23:{4:23-4:26}{4:14-4:16}: warning: format specifies type 'int' but the argument has type 'double'
// CHECK: 5:19:{5:19-5:22}{5:14-5:16}: warning: format specifies type 'int' but the argument has type 'double'
