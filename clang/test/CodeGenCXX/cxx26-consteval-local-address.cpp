// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -fcxx-exceptions -fexceptions -O1 -disable-llvm-passes -emit-llvm -o /dev/null %s
// RUN: %clang_cc1 -std=c++23 -triple x86_64-unknown-linux-gnu -DCXX23 -emit-llvm -o /dev/null %s

// A local variable whose constant value refers to a local object is initialized
// at run time. The immediate calls in its initializer were emitted as calls.

consteval int one() { return 1; }
struct Pair { int a, b; };
consteval Pair pair() { return {3, 4}; }

// CHECK-LABEL: define{{.*}} @_Z9referencev(
// CHECK: store i32 1, ptr %ref.tmp
// CHECK: store ptr %ref.tmp, ptr %r
// CHECK-NOT: call
// CHECK: ret i32
int reference() {
  const int &r = one();
  return r;
}

// CHECK-LABEL: define{{.*}} @_Z7bindingv(
// CHECK-NOT: call {{.*}}pair
// CHECK: ret i32
int binding() {
  auto &&[a, b] = pair();
  return a * b;
}

// In braces.
// CHECK-LABEL: define{{.*}} @_Z6bracesv(
// CHECK-NOT: call {{.*}}@_Z{{(3one|4pair)}}
// CHECK: ret i32
int braces() {
  const int &r{one()};
  const int &s = {one() + 1};
  auto &&[a, b]{pair()};
  return r + s + a + b;
}

#ifndef CXX23
consteval int *first(int *p) { return p; }
constexpr int *at(int *p, int i) { return p + i; }
consteval int *make() { return new int(4); }
constexpr int use(int *p) { int v = *p; delete p; return v; }

// CHECK-LABEL: define{{.*}} @_Z7pointerv(
// CHECK: [[E:%.*]] = getelementptr inbounds i8, ptr %a, i64 4
// CHECK: store ptr [[E]], ptr %p
// CHECK: store ptr %a, ptr %q
// CHECK-NOT: call
// CHECK: ret i32
int pointer() {
  int a[3]{4, 5, 6};
  constexpr int *p = at(a, one());
  constexpr int *q = first(a);
  return *p + *q;
}

// The value of a call inside is no constant: only the whole one is.
// CHECK-LABEL: define{{.*}} @_Z9transientv(
// CHECK: store i32 4, ptr %ref.tmp
// CHECK-NOT: call
// CHECK: ret i32
int transient() {
  constexpr const int &r = use(make());
  return r;
}

struct Base { int *p; };
struct Poly { int *p; constexpr Poly(int *p) : p(p) {} virtual int get() const { return *p; } };
struct Whole : Base { int k; int *q[3]; const int &r; union { int *u; int i; }; };
// CHECK-LABEL: define{{.*}} @_Z5wholev(
// CHECK-NOT: call {{.*}}@_Z{{(3one|5first|2at)}}
// CHECK: ret i32
int whole() {
  int a[3]{4, 5, 6};
  constexpr Whole w{{at(a, one())}, one(), {a, nullptr, first(a) + 2}, one() + 6, {first(a)}};
  constexpr Poly poly(first(a));
  return *w.p + w.k + *w.q[2] + w.r + *w.u + poly.get();
}

struct Dtor { int v; constexpr Dtor(int v) : v(v) {} ~Dtor(); };
// CHECK-LABEL: define{{.*}} @_Z10destructorv(
// CHECK: store ptr %ref.tmp, ptr %d
// CHECK: call void @_ZN4DtorD1Ev(ptr {{.*}}%ref.tmp)
// CHECK: ret i32
int destructor() {
  const Dtor &d = Dtor(one());
  return d.v;
}

// CHECK-LABEL: define{{.*}} @_Z10reflectionv(
// CHECK: ret i32
int reflection() {
  int a = 3;
  constexpr const decltype(^^int) &r = ^^char;
  struct S { decltype(^^int) i; int *p; };
  constexpr S s{^^char, &a};
  static_assert(r == s.i);
  return *s.p;
}
#endif
