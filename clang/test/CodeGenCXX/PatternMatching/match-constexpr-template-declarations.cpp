// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// A constexpr match in the initializer of a variable template, in a default
// argument and in a default template argument is selected by the instantiation.

template <class T> constexpr int first_arm = match constexpr (4) { case 4 => 1; case _ => 0; };
template <class T> constexpr int middle_arm = match constexpr (4) { case 3 => 2; case 4 => 10; case _ => 0; };

template <class T> int default_argument(int x = match constexpr (6) { case 6 => 100; case _ => 0; }) {
  return x;
}

template <class T, int N = match constexpr (4) { case 4 => 1000; case _ => 0; }>
struct Argument { static constexpr int value = N; };

// A member template of a class template: the class is instantiated first.
template <class T> struct Outer {
  template <int N = match constexpr (4) { case 4 => 10000; case _ => 0; }>
  static constexpr int value = N;
  template <int N = match constexpr (4) { case 3 => 5; case 4 => 100000; case _ => 0; }>
  int function() const { return N; }
};

// O0-LABEL: define {{.*}} @use(
// O2-LABEL: define {{.*}} @use(
// O2: ret i32 111111
extern "C" int use() {
  return first_arm<int> + middle_arm<int> + default_argument<int>() + Argument<int>::value +
         Outer<int>::value<> + Outer<int>{}.function<>();
}
