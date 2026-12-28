// RUN: %clang_cc1 -std=c++29 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The name of what a match or a do-expression declares in a default argument of
// a member of a class template, of a constructor, of a friend function that is
// defined in the class template, of a function template, and of a lambda in
// one, has the function that the default argument is instantiated in: it is a
// local entity of the function, one for each specialization. Without it the
// name was one for all of them (and linkonce_odr).

// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZN1AIiE2sfEiE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZN1AIcE2sfEiE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZN1AIsEC1EiE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZN1AIlEC1EiE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZ2fr1AIlEiE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZ2icIiEiT_iE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZ2icIcEiT_iE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZZ2flIiEiT_ENKUliE_clEiE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZZ2flIcEiT_ENKUliE_clEiE14__do_expr_bodyvENK1L1gEv(

template <class T> struct A {
  static int sf(int x = match (1) -> int { case int q => do { struct L { int g() const { return sizeof(T); } }; do_return L{}.g(); }; }) { return x; }
  int v;
  A(int x = match (1) -> int { case int q => do { struct L { int g() const { return sizeof(T); } }; do_return L{}.g(); }; }) : v(x) {}
  friend int fr(A, int x = match (1) -> int { case int q => do { struct L { int g() const { return sizeof(T); } }; do_return L{}.g(); }; }) { return x; }
};
template <class T> int fl(T) { return [](int x = match (1) -> int { case int q => do { struct L { int g() const { return sizeof(T); } }; do_return L{}.g(); }; }) { return x; }(); }
template <class T> int ic(T, int x = do { if (case int q = 1) { struct L { int g() const { return sizeof(T); } }; do_return L{}.g(); } do_return 0; }) { return x; }
int main() { return A<int>::sf() + A<char>::sf() + A<short>{}.v + fr(A<long>{}) + fl(1) + fl('c') + ic(1) + ic('c'); }
