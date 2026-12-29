// RUN: %clangxx -std=c++20 -w %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t

// The first use of a default argument or a default member initializer of a
// template instantiates it. The immediate invocations in it are evaluated also
// when that use is in the exception specification of a constructor, in the
// initializer of a constexpr variable or in an immediate function.
extern "C" int printf(const char *, ...);
int bad = 0; void eq(int n, int a, int b) { if (a != b) { printf("%d: %d, not %d\n", n, a, b); bad = 1; } }
int g = 5;
consteval int id(int x) { return x; }
template <class T> struct A { int r = g; T m = [] { return id(4); }(); };
template <class T> struct B { T m = [] { return id(5); }(); consteval B() {} constexpr B(int) {} };
constexpr B<int> b;
template <class T> struct C { T m = [] { return id(6); }(); };
constexpr C<int> c;
template <class T> constexpr int f(T x = [] { return id(7); }()) { return x; }
constexpr int f1 = f<int>();
template <class T> constexpr int h(T x = [] { return id(8); }()) { return x; }
consteval int h1() { return h<int>(); }
int main() {
  A<int> a; C<int> c1; B<int> b1(1);
  eq(1, a.m, 4); eq(2, b.m + b1.m, 10); eq(3, c.m + c1.m, 12); eq(4, f1 + f<int>(), 14); eq(5, h1() + h<int>(), 16);
  return bad;
}
