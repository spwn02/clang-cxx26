// RUN: %clang_analyze_cc1 -analyzer-checker=debug.DumpCallGraph %s -std=c++29 2>&1 | FileCheck %s

// The handler of an if, while or for statement whose case condition selects
// between alternatives (an or-pattern), the rest of its condition after the
// 'and', and the increment of a for statement are in the instantiations of the
// case condition (P2688R6): the statement holds an empty compound statement
// where the handler was written, and a null increment. The call graph has the
// calls they make, once each, as it has the calls of the plain form.

struct P { int a, b; };

bool rest();
void handler();
void other_handler();
void increment();
int in_pattern(int);

void if_handler_expanded(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    handler();
  }
}

void if_handler_plain(P p) {
  if (case [0, int v] = p) {
    handler();
  }
}

void if_rest_expanded(P p) {
  if (case [0, int v] or [int v, 0] = p and rest()) {
    other_handler();
  }
}

void if_rest_plain(P p) {
  if (case [0, int v] = p and rest()) {
    other_handler();
  }
}

void if_else_expanded(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    handler();
  } else {
    other_handler();
  }
}

void while_expanded(P p) {
  while (case [0, int v] or [int v, 0] = p and rest()) {
    handler();
    break;
  }
}

void while_plain(P p) {
  while (case [0, int v] = p and rest()) {
    handler();
    break;
  }
}

void for_expanded(P p) {
  for (int i = 0; case [0, int v] or [int v, 0] = p and rest(); increment()) {
    handler();
  }
}

void for_plain(P p) {
  for (int i = 0; case [0, int v] = p and rest(); increment()) {
    handler();
  }
}

void recursion_expanded(const P &p) {
  if (case [0, int v] or [int v, 0] = p) {
    recursion_expanded(p);
  }
}

void nested_expanded(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    while (case [int w, 0] or [0, int w] = p and rest()) {
      handler();
      break;
    }
  }
}

void lambda_in_handler_expanded(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    [] { handler(); }();
  }
}

// CHECK: --- Call graph Dump ---
// CHECK-DAG: {{Function: if_handler_expanded calls: handler $}}
// CHECK-DAG: {{Function: if_handler_plain calls: handler $}}
// CHECK-DAG: {{Function: if_rest_expanded calls: rest other_handler $}}
// CHECK-DAG: {{Function: if_rest_plain calls: rest other_handler $}}
// CHECK-DAG: {{Function: if_else_expanded calls: handler other_handler $}}
// CHECK-DAG: {{Function: while_expanded calls: rest handler $}}
// CHECK-DAG: {{Function: while_plain calls: rest handler $}}
// CHECK-DAG: {{Function: for_expanded calls: rest increment handler $}}
// CHECK-DAG: {{Function: for_plain calls: rest increment handler $}}
// CHECK-DAG: {{Function: recursion_expanded calls: recursion_expanded $}}
// CHECK-DAG: {{Function: nested_expanded calls: rest handler $}}
// CHECK-DAG: {{Function: lambda_in_handler_expanded calls: lambda_in_handler_expanded\(P\)::\(lambda\)::operator\(\) $}}
// CHECK-DAG: {{Function: lambda_in_handler_expanded\(P\)::\(lambda\)::operator\(\) calls: handler $}}
