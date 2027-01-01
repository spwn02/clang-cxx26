// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The subject of a match constexpr, and the one of an if constexpr, is a
// constant, also if it is a part of a temporary that is not const.

struct P { int x, y; };
template <int N> struct S { static constexpr int value = N; };
constexpr P make() { return {3, 4}; }
constexpr int value() {
  if consteval { return 3; }
  return 4;
}

template <class T> int guard() {
  return match constexpr (P{3, 4}.x) {
    case const auto m if (m == 3) => S<m>::value;
    case _ => 0;
  };
}
template <class T> int elementOfTemporary() {
  return match constexpr (T{5, 6}.y) { case constexpr int m => S<m>::value; };
}
template <class T> int ifConstexpr() {
  if constexpr (case const auto m = P{3, 4}.x)
    return S<m>::value;
  else
    return 0;
}
template <class T> int ifConstexprCall() {
  if constexpr (case const auto m = make().y)
    return S<m>::value;
  else
    return 0;
}

// CHECK-LABEL: define {{.*}}@_Z9functionsv(
// CHECK: {{store|ret}} i32 3
int functions() {
  return match constexpr (P{3, 4}.x) {
    case const auto m if (m == 3) => S<m>::value;
    case _ => 0;
  };
}

// The value is the one of the constant evaluation.
// CHECK-LABEL: define {{.*}}@_Z11valueOfCallv(
// CHECK-NOT: call {{.*}}@_Z5valuev(
// CHECK: store i32 3, ptr %m
// CHECK-NOT: call {{.*}}@_Z5valuev(
// CHECK: }
int valueOfCall() {
  if constexpr (case int m = value())
    return m;
  else
    return 0;
}
// CHECK-LABEL: define {{.*}}@_Z13runTimeOfCallv(
// CHECK: call {{.*}}@_Z5valuev(
// CHECK: }
int runTimeOfCall() {
  if (case int m = value())
    return m;
  return 0;
}

// CHECK-LABEL: define {{.*}}@_Z19valueOfCallTemplateIiEiv(
// CHECK-NOT: call {{.*}}@_Z5valuev(
// CHECK: store i32 3, ptr %m
// CHECK: store i32 3, ptr %k
// CHECK-NOT: call {{.*}}@_Z5valuev(
// CHECK: }
template <class T> int valueOfCallTemplate() {
  if constexpr (case int m = value() && m == 3 && case int k = value())
    return m + k;
  else
    return 0;
}
template int valueOfCallTemplate<int>();

// A bit-field as well.
struct B { int a : 4; };
// CHECK-LABEL: define {{.*}}@_Z8bitFieldv(
// CHECK: {{store|ret}} i32 3
int bitField() {
  return match constexpr (B{3}.a) {
    case const auto m if (m == 3) => S<m>::value;
    case _ => 0;
  };
}
// (A reference to const binds to a const temporary.)
// CHECK-LABEL: define {{.*}}@_Z19bitFieldByReferencev(
// CHECK: {{store|ret}} i32 3
int bitFieldByReference() {
  return match constexpr (B{3}.a) {
    case const int &m if (m == 3) => S<m>::value;
    case _ => 0;
  };
}
template <class T> int bitFieldTemplate() {
  if constexpr (case const auto m = T{3}.a)
    return S<m>::value;
  else
    return 0;
}

int all() {
  return bitFieldTemplate<B>() + guard<int>() + elementOfTemporary<P>() + ifConstexpr<int>() +
         ifConstexprCall<int>();
}
