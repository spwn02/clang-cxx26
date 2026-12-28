// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The names are those that GCC and later versions of Clang have:
// https://github.com/itanium-cxx-abi/cxx-abi/issues/175. A pack indexing type
// was mangled as the pack, without the index, and the two functions 'swapped'
// had one name; an expression was not mangled at all ("unexpected statement
// kind").

struct A {};
struct B {};

template <class... T> int swapped(T...[0], T...[1]) { return 1; }
template <class... T> int swapped(T...[1], T...[0]) { return 2; }
int swap() { return swapped<A, B>(A{}, B{}) + swapped<A, B>(B{}, A{}); }
// CHECK: define {{.*}} @_Z7swappedIJ1A1BEEiDyT_Li0EDyS2_Li1E(
// CHECK: define {{.*}} @_Z7swappedIJ1A1BEEiDyT_Li1EDyS2_Li0E(

template <int I, class... T> T...[I] type() { return {}; }
template <int I, int... V> decltype(V...[I]) constant() { return V...[I]; }
template <int I, class... T> auto parameter(T... t) -> decltype(t...[I]) {
  return t...[I];
}
template <class... T> T...[sizeof...(T) - 1] last(T... t) {
  return t...[sizeof...(T) - 1];
}
int use() {
  return type<0, int>() + constant<2, 0, 1, 42>() + parameter<0>(1, 2) +
         last(1, 2);
}
// CHECK: define {{.*}} @_Z4typeILi0EJiEEDyT0_T_v(
// CHECK: define {{.*}} @_Z8constantILi2EJLi0ELi1ELi42EEEDTsyT0_T_Ev(
// CHECK: define {{.*}} @_Z9parameterILi0EJiiEEDTsyfp_T_EDpT0_(
// CHECK: define {{.*}} @_Z4lastIJiiEEDyT_misZT_Li1EDpS0_(

// The pack is known, and the index is not.
template <class... T> struct S {
  template <int I> static int type(T...[I] *) { return I; }
};
template <int... V> struct C {
  template <int I> static decltype(V...[I]) constant() { return V...[I]; }
};
int members() {
  return S<int, int>::type<0>(nullptr) + S<int, int>::type<1>(nullptr) +
         C<4, 5>::constant<1>();
}
// CHECK: define {{.*}} @_ZN1SIJiiEE4typeILi0EEEiPDyJiiET_(
// CHECK: define {{.*}} @_ZN1SIJiiEE4typeILi1EEEiPDyJiiET_(
// CHECK: define {{.*}} @_ZN1CIJLi4ELi5EEE8constantILi1EEEDTsyJLi4ELi5EET_Ev(
