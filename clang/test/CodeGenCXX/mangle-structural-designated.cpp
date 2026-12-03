// P3861 (R0 design, provisional vendor encoding): the mangling of a designated structural type
// flattens implementation-detail classes marked structural_flatten.
// RUN: %clang_cc1 -std=c++29 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s

template <int I, class T> class [[clang::structural_type, clang::structural_flatten]] leaf {
  T value_;
public:
  constexpr leaf(T v) : value_(v) {}
};
template <class... Ts> struct [[clang::structural_flatten]] impl;
template <class A, class B> struct [[clang::structural_flatten]] impl<A, B> : leaf<0, A>, leaf<1, B> {
  constexpr impl(A a, B b) : leaf<0, A>(a), leaf<1, B>(b) {}
};
template <class A, class B> class [[clang::structural_type]] pair2 {
  impl<A, B> base_;
public:
  constexpr pair2(A a, B b) : base_(a, b) {}
};

template <pair2<int, long> P> void f() {}
void use() { f<pair2<int, long>(1, 2)>(); }

// The leaf and impl classes do not appear: only the pair2 type and the two values.
// CHECK: define {{.*}} @_Z1fIXtl5pair2IilELi1ELl2EEEEvv
