// RUN: %clang_analyze_cc1 -std=c++29 -analyzer-checker=core,debug.ExprInspection -verify %s

// A range that is a reference to an array is the array: the elements of the
// copy that the statement makes of the range were uninitialized ("Assigned value
// is uninitialized"), because the reference was taken for the array itself. The
// same copy of a reference to an array is made by a structured binding
// declaration that is written by hand and by the capture of the reference in a
// lambda, which the second half of the file has.

void clang_analyzer_eval(bool);

void reference_to_array() {
  int arr[2] = {1, 2};
  auto &r = arr;
  int n = 0;
  template for (auto v : r) { n += v; }
  clang_analyzer_eval(n == 3); // expected-warning {{TRUE}}
}

void reference_parameter(int (&a)[2]) {
  a[0] = 4;
  a[1] = 5;
  int n = 0;
  template for (auto v : a) { n += v; }
  clang_analyzer_eval(n == 9); // expected-warning {{TRUE}}
}

void rows_of_two_dimensional_array() {
  int m[2][2] = {{1, 2}, {3, 4}};
  int n = 0;
  template for (auto &row : m) { template for (auto v : row) { n += v; } }
  clang_analyzer_eval(n == 10); // expected-warning {{TRUE}}
}

void const_reference() {
  int arr[3] = {1, 2, 3};
  const auto &r = arr;
  int n = 0;
  template for (auto v : r) { n += v; }
  clang_analyzer_eval(n == 6); // expected-warning {{TRUE}}
}

// The copies that are written by hand.
void binding_of_reference_to_array() {
  int arr[3] = {1, 2, 3};
  auto &r = arr;
  auto [a, b, c] = r;
  clang_analyzer_eval(a == 1); // expected-warning {{TRUE}}
  clang_analyzer_eval(b == 2); // expected-warning {{TRUE}}
  clang_analyzer_eval(c == 3); // expected-warning {{TRUE}}
}

void binding_of_reference_parameter(int (&a)[2]) {
  a[0] = 4;
  a[1] = 5;
  auto [x, y] = a;
  clang_analyzer_eval(x == 4); // expected-warning {{TRUE}}
  clang_analyzer_eval(y == 5); // expected-warning {{TRUE}}
}

void binding_of_const_reference() {
  int arr[2] = {7, 8};
  const auto &r = arr;
  auto [x, y] = r;
  clang_analyzer_eval(x + y == 15); // expected-warning {{TRUE}}
}

void capture_of_reference_to_array() {
  int arr[2] = {1, 2};
  auto &r = arr;
  auto f = [r] { return r[0] + r[1]; };
  clang_analyzer_eval(f() == 3); // expected-warning {{TRUE}}
}

void rows_of_two_dimensional_array_by_hand() {
  int m[2][2] = {{1, 2}, {3, 4}};
  auto &r = m;
  auto [row0, row1] = r;
  auto [a, b] = row0;
  auto [c, d] = row1;
  clang_analyzer_eval(a + b + c + d == 10); // expected-warning {{TRUE}}
}

// A binding that is a reference to a row of a two-dimensional array: the
// elements of the row are the ones of the row, and the index of a binding that
// the row's own binding names was added to the index of the row.
void rows_by_reference_binding() {
  int m[2][2] = {{1, 2}, {3, 4}};
  auto &&[r0, r1] = m;
  auto &&[p, q] = r0;
  auto &&[x, y] = r1;
  clang_analyzer_eval(p == 1); // expected-warning {{TRUE}}
  clang_analyzer_eval(q == 2); // expected-warning {{TRUE}}
  clang_analyzer_eval(x == 3); // expected-warning {{TRUE}}
  clang_analyzer_eval(y == 4); // expected-warning {{TRUE}}
}

void rows_by_reference_binding_of_reference(int (&m)[2][2]) {
  m[0][0] = 5;
  m[0][1] = 6;
  m[1][0] = 7;
  m[1][1] = 8;
  auto &&[r0, r1] = m;
  auto &&[x, y] = r1;
  clang_analyzer_eval(x == 7); // expected-warning {{TRUE}}
  clang_analyzer_eval(y == 8); // expected-warning {{TRUE}}
}

void rows_by_reference_binding_in_order() {
  int m[2][3] = {{1, 2, 3}, {4, 5, 6}};
  auto &&[r0, r1] = m;
  auto &&[a, b, c] = r1;
  clang_analyzer_eval(a + b + c == 15); // expected-warning {{TRUE}}
  clang_analyzer_eval(c == 6); // expected-warning {{TRUE}}
}

// A reference to an array that is bound by reference.
void reference_binding_of_reference_to_array() {
  int arr[3] = {1, 2, 3};
  auto &r = arr;
  auto &&[a, b, c] = r;
  clang_analyzer_eval(a + b + c == 6); // expected-warning {{TRUE}}
  a = 10;
  clang_analyzer_eval(arr[0] == 10); // expected-warning {{TRUE}}
  clang_analyzer_eval(r[0] == 10); // expected-warning {{TRUE}}
}
