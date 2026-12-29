// RUN: %clangxx -std=c++20 -w %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t

// A call of a generic lambda in a parameter of another generic lambda, in the
// declaration or the body of a template: the template parameters of the lambda
// that has the parameter are not substituted when the parameter is.
extern "C" int printf(const char *, ...);
int bad = 0; void eq(int n, int a, int b) { if (a != b) { printf("%d: %d, not %d\n", n, a, b); bad = 1; } }
template <class A> auto f1(A a) -> decltype([](auto b, decltype([](auto c) { return c; }(1)) e) { return b; }(1, 1)) { return 1; }
template <class A> auto f2(A a) -> decltype([](auto b, decltype([](auto c) { return c; }(A())) e) { return b; }(1, a)) { return 2; }
template <class A> auto f3(A a) requires (sizeof([](auto b, decltype([](auto c) { return c; }(1)) e) { return e; }('c', 1)) == 4) { return 3; }
template <class A> auto f4(A a) { return [](auto b, int e = [](auto c) { return c + 3; }(1)) { return e; }(a); }
template <class A> auto f5(A a) { return [](auto b, decltype([](auto c) { return [](auto d) { return d; }(c); }('c')) e) { return sizeof(e) + sizeof(b); }(a, 1); }
template <class A> auto f6(A a) { return []<class T>(T b, decltype([]<class U>(U c) { return c; }(1)) e) { return sizeof(e) + sizeof(b); }(a, 1); }
template <class A> auto f7(A a) { return [](auto... b) { return [](auto q, decltype([](auto... c) { return sizeof...(c); }(1, 2)) e) { return e; }(1, 7) + sizeof...(b); }(a, a); }
template <class A> auto f8(A a) { return [](auto b, int (&&e)[([](auto c) { return c; }(2))]) { return e[1]; }(a, {3, 8}); }
template <class A> struct S { template <class B> auto m(B b) -> decltype([](auto x, decltype([](auto y) { return y; }(1)) e) { return x; }(1, 1)) { return 9; } int n = [](auto x, decltype([](auto y) { return y; }(1)) e) { return x; }(10, 1); };
int main() {
  eq(1, f1(1), 1); eq(2, f2(1), 2); eq(3, f3(1), 3); eq(4, f4(1), 4); eq(5, f5('c'), 2); eq(6, f6('c'), 5); eq(7, f7(1), 9); eq(8, f8(1), 8); eq(9, S<int>().m(1), 9); eq(10, S<int>().n, 10);
  eq(11, [](auto a, decltype([](auto b, decltype([](auto c) { return c; }(1)) e) { return b; }(1, 1)) g) { return a; }(11, 1), 11);
  return bad; }
