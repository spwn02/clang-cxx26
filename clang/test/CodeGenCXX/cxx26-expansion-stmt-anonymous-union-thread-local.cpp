// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// An anonymous union in the body of an expansion statement: its variable had
// the type of the union that was parsed, which is dependent, in each expansion
// (the code generator asserted). A thread_local variable there has static
// storage duration as in any other block; it was rejected.

constexpr int unions() {
  int t = 0;
  template for (auto u : {1, 2L, 'c'}) {
    union {
      decltype(u) a;
      char c[8];
    };
    a = u;
    t = t * 10 + (int)a % 10 + sizeof(a);
  }
  return t;
}
static_assert(unions() == 610);

template <class T> constexpr int in_template(T v) {
  int t = 0;
  template for (auto u : {1, 2L}) {
    union {
      T a;
      decltype(u) b;
    };
    b = u + v;
    t = t * 100 + (int)b + sizeof(b);
  }
  return t;
}
static_assert(in_template(1) == 611);

// CHECK-DAG: @_ZZ16in_expansion_tlsiE1n = internal thread_local global i32 10
// CHECK-DAG: @_ZZ16in_expansion_tlsiE1n_0 = internal thread_local global i32 20
int in_expansion_tls(int v) {
  int r = 0;
  template for (constexpr int u : {1, 2}) {
    thread_local int n = u * 10;
    r += n += v;
  }
  return r;
}

// CHECK-LABEL: define {{.*}}i32 @_Z11in_functioni
// CHECK: alloca %union.anon
// CHECK: alloca %union.anon
int in_function(int v) {
  int r = 0;
  template for (auto u : {1, 2L}) {
    union {
      decltype(u) a;
      char c;
    };
    a = v;
    r += c;
  }
  return r;
}
int use = unions() + in_template(1);
