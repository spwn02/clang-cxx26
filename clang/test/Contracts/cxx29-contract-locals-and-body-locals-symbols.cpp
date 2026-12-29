// RUN: %clang_cc1 -std=c++29 -triple x86_64-unknown-linux-gnu -fcontract-evaluation-semantic=enforce -verify -emit-llvm %s -o - | FileCheck %s

// What the contracts of a function template declare is numbered with what its
// body declares: two local classes of one name had one symbol, and one of them
// ran the code of the other.

// expected-no-diagnostics

template <class T> bool call(T t) { return t.get(); }

// CHECK-DAG: define {{.*}} i32 @_ZZ8contractIiEiT_EN1S3getEv(
// CHECK-DAG: define {{.*}} i32 @_ZZ8contractIiEiT_EN1S3getE_0v(
template <class T>
int contract(const T q) pre(do {
  struct S {
    static int get() { return 1; }
  };
  do_return S::get();
} == 1) {
  struct S {
    static int get() { return 2; }
  };
  return S::get();
}
int useContract = contract(1);

// CHECK-DAG: define {{.*}} @_ZZ3twoIiEiT_EN1S3getEv(
// CHECK-DAG: define {{.*}} @_ZZ3twoIiEiT_EN1S3getE_0v(
// CHECK-DAG: define {{.*}} @_ZZ3twoIiEiT_EN1S3getE_1v(
template <class T>
int two(const T q) pre(do {
  struct S {
    static int get() { return 1; }
  };
  do_return S::get();
} == 1) pre(do {
  struct S {
    static int get() { return 2; }
  };
  do_return S::get();
} == 2) post(do {
  struct S {
    static int get() { return 3; }
  };
  do_return S::get();
} == 3) {
  return q;
}
int useTwo = two(1);

// The definition of a member repeats the contracts, and the class is
// instantiated explicitly.
// CHECK-DAG: define {{.*}} @_Z4callIZN8RepeatedIiE1fEiE1SEbT_(
// CHECK-DAG: define {{.*}} @_Z4callIZN8RepeatedIiE1fEiE1S_0EbT_(
template <class T> struct Repeated {
  int f(const T q) pre(do {
    struct S {
      T v;
      bool get() { return v > 0; }
    };
    do_return call(S{q});
  }) post(do {
    struct S {
      T v;
      bool get() { return v > 1; }
    };
    do_return call(S{q});
  });
};
template <class T> int Repeated<T>::f(const T q) pre(do {
  struct S {
    T v;
    bool get() { return v > 0; }
  };
  do_return call(S{q});
}) post(do {
  struct S {
    T v;
    bool get() { return v > 1; }
  };
  do_return call(S{q});
}) {
  return q;
}
template struct Repeated<int>;

// The handler of an or-pattern is made for each of the alternatives.
struct P {
  int a;
  long b;
};
// CHECK-DAG: define {{.*}} @_Z4callIZ7handlerI1PEiT_E1SEbS2_(
// CHECK-DAG: define {{.*}} @_Z4callIZ7handlerI1PEiT_E1S_0EbS2_(
// CHECK-DAG: define {{.*}} @_Z4callIZ7handlerI1PEiT_E1S_1EbS2_(
template <class T>
int handler(const T p) pre(match (p) -> bool {
  case [0, auto v] or [auto v, 0] => do {
    struct S {
      decltype(v) m;
      bool get() { return m > 0; }
    };
    do_return call(S{v});
  };
  case _ => false;
}) {
  struct S {
    bool get() { return true; }
  };
  return call(S{});
}
template int handler<P>(const P);
