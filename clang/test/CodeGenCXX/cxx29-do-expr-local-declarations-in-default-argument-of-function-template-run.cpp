// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// What the body of a do-expression declares in a default argument of a function
// template (an enumeration, a class that has a member of the type of the
// parameter, a member function with a lambda that captures, a member variable
// template of a class template) is declared again for each specialization of
// the function: the enumerators, the sizes and the types are those of the
// arguments of the specialization, as the body of the function is. The default
// argument is parsed where the function is not made yet, in the namespace.

extern "C" int printf(const char *, ...);

// An enumeration: the enumerators have the size of the argument.
template <class T> int f1(int x = do { enum E { a = sizeof(T) * 10 + 1 }; do_return (int)a; }) { return x; }
template <class T> int f1s(int x = do { enum class E : T { a = 7 }; do_return sizeof(T) * 100 + (int)E::a; }) { return x; }

// A class with a member of the type of the parameter.
template <class T> int f2(int x = do { struct M { T t; }; do_return (int)sizeof(M); }) { return x; }
template <class T, int N> int f2n(int x = do { struct M { T t[N]; }; do_return (int)sizeof(M); }) { return x; }

// A member function with a lambda that captures, in the default argument of a
// function that is named by a parameter of the function.
template <class T> int f3(T, int x = do { struct L { int g() { int z = 14; return [z] { return z + sizeof(T); }(); } }; do_return L{}.g(); }) { return x; }

// A member variable template of a class template.
template <class U> struct C {
  template <class T> static inline int f = do { struct M { T t; int g() { return sizeof(T) * 10 + sizeof(U); } }; do_return M{}.g(); };
};

// A local class with a static variable: one for each specialization.
template <class T> int f4(int x = do { struct S { static int n() { static int c = 0; return ++c; } }; do_return sizeof(T) * 100 + S::n(); }) { return x; }

int main() {
  printf("%d %d\n", f1<char>(), f1<int>());
  printf("%d %d\n", f1s<char>(), f1s<long>());
  printf("%d %d %d\n", f2<char>(), f2<int>(), f2<long>());
  printf("%d %d\n", f2n<char, 3>(), f2n<int, 3>());
  printf("%d %d\n", f3(1), f3('c'));
  printf("%d %d %d\n", C<long>::f<char>, C<long>::f<int>, C<char>::f<int>);
  printf("%d %d %d %d\n", f4<char>(), f4<char>(), f4<int>(), f4<char>());
}

// CHECK: 11 41
// CHECK-NEXT: 107 807
// CHECK-NEXT: 1 4 8
// CHECK-NEXT: 3 12
// CHECK-NEXT: 18 15
// CHECK-NEXT: 18 48 41
// CHECK-NEXT: 101 102 401 103
