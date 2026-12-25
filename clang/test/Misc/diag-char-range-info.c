// RUN: %clang_cc1 -fsyntax-only -Wformat -fdiagnostics-print-source-range-info -fno-caret-diagnostics %s 2>&1 | FileCheck %s
int printf(const char *, ...);
void f(void) {
  printf("ab %dcd\n", 1.0);
  printf("ab %d", 1.0);
}
#define FMT "ab %d"
#define P(f, x) printf(f, x)
void g(void) {
  printf(FMT, 1.0);
  P("ab %d", 1.0);
}
// CHECK: 4:23:{4:23-4:26}{4:14-4:16}: warning: format specifies type 'int' but the argument has type 'double'
// CHECK: 5:19:{5:19-5:22}{5:14-5:16}: warning: format specifies type 'int' but the argument has type 'double'
// A char range that ends in a macro keeps the length of the expansion's last
// token: its exact end inside the macro is not a location in this file.
// CHECK: 10:15:{10:15-10:18}{10:10-10:13}: warning: format specifies type 'int' but the argument has type 'double'
// CHECK: 11:14:{11:3-11:18}{11:3-11:18}: warning: format specifies type 'int' but the argument has type 'double'
