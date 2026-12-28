// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -DCXX29 %s
// RUN: %clang_cc1 -std=c++26 -emit-llvm -o - %s | FileCheck %s

// A declaration of a function in a block redeclares the function of the
// namespace, and the contract specifier of the function is made again for the
// declaration (the one that is a redeclaration inherits the contract
// specifier). The function scopes of the function that has the block are in
// the stack while that is done: it was an assertion that there are none.

int f(int q) pre(q > 0) post(r : r > 0);
int g(const int q) pre([&] { return q > 0; }());
template <class T> int t(const T q) pre(q > 0);

int use() {
  int f(int q);
  int g(const int q);
  int t(const int q);
  auto l = [](int k) {
    int f(int q);
    return f(k);
  };
  return f(1) + g(1) + t(1) + l(1);
}

int f(int q) { return q; }
int g(const int q) { return q; }
template <class T> int t(const T q) { return q; }

// A block declaration that is the first declaration does not have one to
// inherit, and has the contract specifier it is given.
void first() {
  int h(int q) pre(q > 0);
  h(1);
}
int h(int q) { return q; }

#ifdef CXX29
int w(int q) pre(do { int z = q; do_return z > 0; });
int uses_w() {
  int w(int q);
  return w(1);
}
int w(int q) { return q; }
#endif

// The contract specifier is the one that the function of the namespace has:
// the declaration in the block calls the function with its checks.
// CHECK-LABEL: define {{.*}} @_Z3usev
// CHECK: call {{.*}} @_Z1fi
// CHECK-LABEL: define {{.*}} @_Z1fi
// CHECK: call void @__handle_contract_violation
// expected-no-diagnostics
