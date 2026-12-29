// RUN: %clangxx -std=c++20 -w %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t

// A constrained generic lambda in the trailing return type or the constraint of
// another generic lambda: its constraint names the parameters of the outer one.
extern "C" int printf(const char *, ...);
int bad = 0; void eq(int n, int a, int b) { if (a != b) { printf("%d: %d, not %d\n", n, a, b); bad = 1; } }
struct B { int a[4]; };
template <class T> concept Large = sizeof(T) == 16;
template <class A> int f(A a) { return [](auto x) { return [](auto y) requires (sizeof(y) == 4) { return y; }(1); }(a); }
int main() {
  eq(1, []<class T>(T t) -> decltype([]<class O>(O o) requires (sizeof(T) == 16) { return o; }(1)) { return 1; }(B{}), 1);
  eq(2, [](auto t) -> decltype([]<class O>(O o) requires (sizeof(t) == 16) { return o; }(1)) { return 2; }(B{}), 2);
  eq(3, [](auto t) -> decltype([](auto o) requires (sizeof(o) == 4 && sizeof(t) == 16) { return o; }(1)) { return 3; }(B{}), 3);
  eq(4, []<class... T>(T... t) -> decltype([](auto o) requires (sizeof...(T) == 2) { return o; }(1)) { return 4; }(B{}, 1), 4);
  eq(5, []<class T>(T t) -> decltype([]<class O>(O o) requires Large<T> { return o; }(1)) { return 5; }(B{}), 5);
  eq(6, []<class T>(T t) requires ([]<class O>(O o) requires (sizeof(T) == 16) { return o; }(1) == 1) { return 6; }(B{}), 6);
  eq(7, [](auto x, auto... t) -> decltype([](auto o) requires (sizeof(x) == 1 && sizeof...(t) == 2) { return o; }(1)) { return 7; }(char(), B{}, 1), 7);
  eq(8, f(1), 1);
#if __cplusplus > 202002L
  eq(9, []<class T>(this auto s, T t) -> decltype([]<class O>(O o) requires (sizeof(T) == 16 || sizeof(T) == 4) { return o; }(1)) { if constexpr (sizeof(T) == 16) return s(9); else return t; }(B{}), 9);
#endif
  return bad;
}
