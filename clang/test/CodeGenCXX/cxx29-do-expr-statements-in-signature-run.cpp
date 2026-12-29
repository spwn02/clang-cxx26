// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// Where a block ends in a do-expression in the declaration of a template, and the
// declarations that the code makes (the variable of a handler, a function), are
// part of what the template is: two templates that differ in the first were one,
// and a member that was defined with the same code was another one.
extern "C" int printf(const char *, ...);
int bad = 0; void eq(int n, int a, int b) { if (a != b) { printf("case %d: %d want %d\n", n, a, b); bad = 1; } }
int g(int); int g(int, int);
struct Ar { int a[2] = {1, 2}; constexpr const int *begin() const { return a; } constexpr const int *end() const { return a + 2; } };
#define TWO(N, X, Y) template <class T> int N(T t) requires (sizeof(T) == 4 && do { int s = 0; X do_return s == 1; }) { return 1; } template <class T> int N(T t) requires (sizeof(T) == 4 && do { int s = 0; Y do_return s == 1; }) { return 2; }
struct Gd { int &r; constexpr ~Gd() { r = 1; } };
TWO(a1, { Gd g{s}; } s *= 1; , { Gd g{s}; s *= 1; } s = 0; )
TWO(a2, for (int i : Ar{}) { s += i; } s = 1; , for (int i : Ar{}) { s += i; s = 2; } )
TWO(a3, template for (constexpr int i : {1, 2}) { s += i; } s = 1; , template for (constexpr int i : {1, 2}) { s = i; s += 1; } )
TWO(a4, switch (1) { case 1: { s = 1; } break; default: s = 3; } , switch (1) { case 1: { s = 1; break; } default: s = 3; } s = 4; )
TWO(a5, if (s == 0) { s = 1; } s *= 1; , if (s == 0) { s = 1; s *= 2; } )
TWO(a6, while (s == 0) { s = 1; } , while (s == 0) { s = 1; s += 1; } )
template <class T> struct S {
  int m1() noexcept(do -> bool { try { do_return true; } catch (int e) { do_return e == 1; } });
  int m2() noexcept(do -> bool { int h(int z); do_return sizeof(h(1)) == 4; });
  int m3() noexcept(do -> bool { try { do_return true; } catch (int &e) { do_return e == 1; } catch (...) { do_return false; } });
  int m4() noexcept(do -> bool { extern int ex; do_return sizeof(ex) == 4; });
  int m5(T p) noexcept(do -> bool { int h(T z, int); do_return noexcept(h(p, 1)) || sizeof(p) == 4; });
  int m6() noexcept([] { for (int i = 0; i < 2; ++i) { } return true; }());
};
template <class T> int S<T>::m1() noexcept(do -> bool { try { do_return true; } catch (int e) { do_return e == 1; } }) { return 1; }
template <class T> int S<T>::m2() noexcept(do -> bool { int h(int z); do_return sizeof(h(1)) == 4; }) { return 2; }
template <class T> int S<T>::m3() noexcept(do -> bool { try { do_return true; } catch (int &e) { do_return e == 1; } catch (...) { do_return false; } }) { return 3; }
template <class T> int S<T>::m4() noexcept(do -> bool { extern int ex; do_return sizeof(ex) == 4; }) { return 4; }
template <class T> int S<T>::m5(T p) noexcept(do -> bool { int h(T z, int); do_return noexcept(h(p, 1)) || sizeof(p) == 4; }) { return 5; }
template <class T> auto r1(T t) -> decltype(do { int h(int z); do_return h(1) + t; });
template <class T> auto r1(T t) -> decltype(do { int h(int z); do_return h(1) + t; }) { return t; }
template <class T> auto r2(T t) -> decltype(do { try { } catch (int e) { do_return e; } do_return 1; });
template <class T> auto r2(T t) -> decltype(do { try { } catch (int e) { do_return e; } do_return 1; }) { return t; }
int main() {
  eq(1, a1(1), 1); eq(2, a2(1), 1); eq(3, a3(1), 1); eq(4, a4(1), 1); eq(5, a5(1), 1); eq(6, a6(1), 1);
  S<int> s; eq(7, s.m1() + s.m2() + s.m3() + s.m4() + s.m5(1), 15); static_assert(noexcept(s.m1()) && noexcept(s.m2()) && noexcept(s.m3()) && noexcept(s.m4()) && noexcept(s.m5(1)));
  eq(8, r1(3), 3); eq(9, r2(4), 4); return bad;
}
