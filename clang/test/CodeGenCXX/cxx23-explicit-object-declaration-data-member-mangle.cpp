// RUN: %clang_cc1 -std=c++23 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The name of a data member of the current class is a class member access of
// '*this' ([expr.prim.id.general]p2), and is mangled as one ('dtdefpT <name>')
// also in the declaration of an explicit object member function, which has no
// 'this' to write. It was mangled as the name of the member alone, or, where
// the type of it does not depend on a template parameter, as the value of the
// 'sizeof': GCC, and Clang before, have the names here.

struct Base { int inherited; };
template <class T> struct Class : Base {
  int value;
  T dependent;
  int constrained(this Class &) requires (sizeof(value) > 0) { return 1; }
  int on_dependent(this Class &) requires (sizeof(dependent) > 0) { return 1; }
  int on_inherited(this Class &) requires (sizeof(inherited) > 0) { return 1; }
  template <class U> auto returns(this Class &, U u) -> decltype(u + value) { return u; }
  template <class U> int outside(this Class &, U u) requires (sizeof(u + value) > 0);
  int with_this() requires (sizeof(value) > 0) { return 1; }
};
template <class T>
template <class U>
int Class<T>::outside(this Class &, U u) requires (sizeof(u + value) > 0) { return 1; }

struct NotATemplate {
  int value;
  template <class U> auto returns(this NotATemplate &, U u) -> decltype(u + value) { return u; }
};

void use(Class<int> c, NotATemplate n) {
  c.constrained();
  c.on_dependent();
  c.on_inherited();
  c.returns(1);
  c.outside(1);
  c.with_this();
  n.returns(1);
}
// CHECK: call {{.*}} @_ZNH5ClassIiE11constrainedERS0_QgtszdtdefpT5valueLi0E(
// CHECK: call {{.*}} @_ZNH5ClassIiE12on_dependentERS0_QgtszdtdefpT9dependentLi0E(
// CHECK: call {{.*}} @_ZNH5ClassIiE12on_inheritedERS0_QgtszdtdefpT9inheritedLi0E(
// CHECK: call {{.*}} @_ZNH5ClassIiE7returnsIiEEDTplfp0_dtdefpT5valueERS0_T_(
// CHECK: call {{.*}} @_ZNH5ClassIiE7outsideIiEEiRS0_T_Q{{.*}}dtdefpT5valueLi0E(
// CHECK: call {{.*}} @_ZN5ClassIiE9with_thisEvQgtszdtdefpT5valueLi0E(
// CHECK: call {{.*}} @_ZNH12NotATemplate7returnsIiEEDTplfp0_dtdefpT5valueERS_T_(
