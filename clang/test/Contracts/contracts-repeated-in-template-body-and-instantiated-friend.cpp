// RUN: %clang_cc1 -triple x86_64-linux-gnu -std=c++26 -verify -emit-llvm -o /dev/null %s
// RUN: %clang_cc1 -triple x86_64-linux-gnu -std=c++29 -verify -emit-llvm -o /dev/null %s
// RUN: %clang_cc1 -triple x86_64-linux-gnu -std=c++26 -DNO_ERRORS -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-linux-gnu -std=c++29 -DNO_ERRORS -emit-llvm -o - %s | FileCheck %s

// The contracts that a declaration in a template repeats are compared with those
// of the first declaration when the template is instantiated: the closure type
// of any lambda in a template depends on its arguments. A function has the
// contracts of its first declaration: what was instantiated to be compared with
// them is not part of the function, and nothing of it has a name that is.

template <class F> bool call(F f) { return f(); }

// CHECK-LABEL: define {{.*}} i32 @_Z6inbodyi(
// CHECK: call {{.*}} @_Z4callIZ6inbodyiEUlvE_EbT_(
template <class T> void u() {
  int inbody(int y) pre(call([&] { static int n; return y > n; }));
  inbody(1);
}
template <class T> struct V {
  template <class U> void v() {
    [](auto a) {
      int inbody(int z) pre(call([&] { static int n; return z > n; }));
      return inbody(a);
    }(1);
  }
};
template void u<int>();
template void u<long>();
template void V<int>::v<char>();
int inbody(int y) { return call([&] { return y; }); }

// CHECK-LABEL: define {{.*}} i32 @_Z8byfriendi(
// CHECK: call {{.*}} @_Z4callIZ8byfriendiEUlvE_EbT_(
template <class T> struct A {
  friend int byfriend(int y) pre(call([&] { return y > 0; }));
};
template <class T> struct B {
  friend int byfriend(int z) pre(call([&] { return z > 0; }));
};
A<int> a1;
A<long> a2;
B<int> b;
int byfriend(int y) { return call([&] { return y; }); }

// CHECK-LABEL: define {{.*}} i32 @_Z9outsidefni(
// CHECK: call {{.*}} @"_Z4callI3$_{{[0-9]+}}EbT_"(
int outsidefn(int y) pre([](auto v) { return v > 0; }(y)) pre(call([&] { return y > 0; }));
template <class T> void w() {
  int outsidefn(int x) pre([](auto v) { return v > 0; }(x)) pre(call([&] { return x > 0; }));
  outsidefn(1);
}
template void w<int>();
int outsidefn(int y) { return y; }

// One closure type: one static variable for each of the three functions that
// have one, and nothing that was only compared.
// CHECK-NOT: 107374182

// A lambda in a contract of a function that is declared in a generic lambda
// takes the parameter as an argument: that is not a capture.
void in_generic_lambda() {
  [](auto) {
    int argument(int y) pre([](auto z) { return z > 0; }(y))
                        pre([&](auto z) { return z > y; }(y));
    return argument(1);
  }(1);
}

#ifndef NO_ERRORS
int differs(int x) pre(x > 4); // expected-note 2 {{contract previously specified with a non-equivalent condition}}
template <class T> void now() {
  int differs(int y) pre(y > 5); // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
}
template <class T> void later() {
  int differs(int y) pre([](auto v) { return v; }(y > 5)); // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
}
template void later<int>(); // expected-note {{in instantiation of function template specialization 'later<int>' requested here}}

int size(int x) pre(x > sizeof(int)); // expected-note {{contract previously specified with a non-equivalent condition}}
template <class T> void dependent() {
  int size(int y) pre(y > sizeof(T)); // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
}
template void dependent<int>();
template void dependent<char>(); // expected-note {{in instantiation of function template specialization 'dependent<char>' requested here}}
#endif
