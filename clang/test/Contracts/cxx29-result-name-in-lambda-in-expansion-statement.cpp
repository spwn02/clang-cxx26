// RUN: %clang_cc1 -std=c++29 -triple x86_64-unknown-linux-gnu -fcontract-evaluation-semantic=enforce -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify=constant -DCONSTANT %s

// A lambda in the body of a do-expression in a postcondition captures the
// result name, in the pattern of an expansion statement too: the name was not
// taken for a captured one there, and the code of the lambda read another
// address.

int f(const int q) post(r : do {
  template for (auto e : {1}) {
    if (![&] { return r > e; }())
      do_return false;
  }
  do_return true;
}) {
  return q;
}

// (The function is not inline, and the lambda is in no function: it is one of
// the translation unit. It had a name that the lambdas of another one have.)
// CHECK: define internal {{.*}} i1 @"_ZNK3$_0clEv"(
// CHECK: getelementptr inbounds nuw %class.anon{{.*}}, i32 0, i32 0
// CHECK: getelementptr inbounds nuw %class.anon{{.*}}, i32 0, i32 1
// CHECK: ret i1

constexpr int g(const int q) post(r : do { // constant-error {{contract failed during execution of constexpr function}}
  template for (auto e : {1}) {
    if (![&] { return r > e; }())
      do_return false;
  }
  do_return true;
}) {
  return q;
}
static_assert(g(2) == 2);
#ifdef CONSTANT
static_assert(g(1) == 1);
// constant-error@-1 {{static assertion expression is not an integral constant expression}}
// constant-note@-2 {{in call to 'g(1)'}}
#endif
