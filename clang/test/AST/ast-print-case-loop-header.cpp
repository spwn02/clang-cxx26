// RUN: %clang_cc1 -std=c++2d -ast-print %s | FileCheck %s
// RUN: %clang_cc1 -std=c++2d -ast-print %s > %t.printed.cpp
// RUN: %clang_cc1 -std=c++2d -fsyntax-only %t.printed.cpp
// RUN: %clang_cc1 -std=c++2d -ast-print %t.printed.cpp | FileCheck %s

// A pattern in the heading of a range-based for statement or of an expansion
// statement (`for (case P : range)`) is represented by a hidden variable that
// is bound to each element and an if statement with the case condition as the
// body of the loop. -ast-print prints the heading that was written, which
// parses again; it printed the hidden variable (`for (auto &&__match_element1
// : range) if (case P = __match_element1)`), a name that cannot be written.

struct P { int a, b; };

void ranges(P (&ps)[2]) {
  for (case [0, int v] : ps) { (void)v; }
  for (int i = 0; case [int a, int b] : ps) { (void)a; }
  template for (case [int a, int b] : ps) { (void)a; }
  template for (int i = 0; case [int a, int b] : ps) { (void)a; }
  for (case [0, int v] or [int v, 0] : ps) { (void)v; }
  for (case [int a, int b] : ps)
    (void)b;
}
// CHECK-LABEL: void ranges(P (&ps)[2]) {
// CHECK:      for (case [0, int v] : ps) {
// CHECK-NEXT:   (void)v;
// CHECK-NEXT: }
// CHECK:      for (int i = 0; case [int a, int b] : ps) {
// CHECK-NEXT:   (void)a;
// CHECK-NEXT: }
// CHECK:      template for (case [int a, int b] : ps) {
// CHECK-NEXT:   (void)a;
// CHECK-NEXT: }
// CHECK:      template for (int i = 0; case [int a, int b] : ps) {
// CHECK-NEXT:   (void)a;
// CHECK-NEXT: }
// CHECK:      for (case [0, int v] || [int v, 0] : ps) {
// CHECK-NEXT:   (void)v;
// CHECK-NEXT: }
// CHECK:      for (case [int a, int b] : ps)
// CHECK-NEXT:   (void)b;

template <class R>
void in_template(R &&r) {
  for (case [int a, int b] : r) { (void)a; }
  template for (case [int a, int b] : r) { (void)a; }
}
// CHECK-LABEL: template <class R> void in_template(R &&r) {
// CHECK:      for (case [int a, int b] : r) {
// CHECK-NEXT:   (void)a;
// CHECK-NEXT: }
// CHECK:      template for (case [int a, int b] : r) {
// CHECK-NEXT:   (void)a;
// CHECK-NEXT: }

// The loops that have no pattern are printed as they were.
void plain(P (&ps)[2]) {
  for (auto &&e : ps) { (void)e; }
  template for (auto &&e : ps) { (void)e; }
}
// CHECK-LABEL: void plain(P (&ps)[2]) {
// CHECK:      for (auto &&e : ps) {
// CHECK:      template for (auto &&e : ps) {
