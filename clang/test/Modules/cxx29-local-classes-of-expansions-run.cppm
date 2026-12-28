// RUN: rm -rf %t
// RUN: mkdir -p %t
// RUN: split-file %s %t
//
// RUN: %clangxx -std=c++29 -fno-modules-reduced-bmi -fmodule-output=%t/M.pcm -c %t/M.cppm -o %t/M.o
// RUN: %clangxx -std=c++29 -fmodule-file=M=%t/M.pcm %t/use.cpp %t/M.o -o %t/full
// RUN: %t/full
//
// RUN: %clangxx -std=c++29 -fmodules-reduced-bmi -fmodule-output=%t/M.pcm -c %t/M.cppm -o %t/M.o
// RUN: %clangxx -std=c++29 -fmodule-file=M=%t/M.pcm %t/use.cpp %t/M.o -o %t/reduced
// RUN: %t/reduced

// Local classes and constrained lambdas in a module interface, of an
// expansion statement, of the handler of a case condition and of a
// do-expression in a declaration: the class that a class is made from is the
// one that has the same place in the same iteration, their members have the
// arguments that the class was made with, and two of them are two classes.

//--- M.cppm
export module M;

export struct P { int a, b; };
export struct Q { long a; int b; };
export template <class T> inline int id(const T &) { static int n; return ++n; }
export template <class L> int apply(L l) { if constexpr (requires { l(1); }) return l(1); else return 7; }
export template <class L> int member(L) { return L::g(); }

// Classes in the iterations of an expansion statement.
export inline int e1() { int s = 0; template for (constexpr int i : {0, 1}) { struct A { int g() { static int n = 0; return ++n; } }; s = s * 10 + A{}.g(); } return s; }
export inline int e2() { int r = 0; template for (auto x : {1, 2}) { struct O { decltype(x) o; }; template for (auto y : {1, 2L}) { struct A : O { decltype(y) q; }; A a{{x}, y}; r = r * 10 + (int)(a.o * a.q) + id(a); } r += id(O{x}); } return r; }
export inline int e3() { int r = 0; template for (auto x : {1, 2}) { template for (auto y : {1, 2}) { struct A { int q; int g() { return q; } }; r = r * 10 + A{y}.g(); } } return r; }
export inline int e4() { template for (int i : {1}) { struct A { int x; virtual int f() { return x; } }; A d{}; d.x = 3; A *a = &d; return a->f(); } return -1; }
export template <class T> auto e5(T a) { template for (constexpr int i : {4}) { struct L { T v; int g() { return v + i; } }; return L{a}; } }
export using E5 = decltype(e5(1));

// Classes and lambdas in the handler of a case condition.
export inline int c1(P p) { int s = 0; template for (constexpr int i : {0, 1}) { s = s * 10 + match (p) { case [0, int v] or [int v, 0] => do -> int { struct A { int g() { static int n = 0; return ++n; } }; do_return A{}.g(); }; case _ => -1; }; } return s; }
export inline int c2(P p) { if (case [0, int v] or [int v, 0] = p) { int r = 0; template for (auto x : {1, 2}) { struct A { int q; int g() { return q; } }; r = r * 10 + A{x}.g(); } return r; } return -1; }
export inline int c3(Q p) { if (case [0, auto v] or [auto v, 0] = p) { auto l = [](auto x) requires (sizeof(v) == 4) { return 1; }; return apply(l); } return -1; }
export template <class T> int c4(T p) { if (case [0, auto v] or [auto v, 0] = p) { struct L { static int g() requires (sizeof(v) == 4) { return 3; } static int g() { return 4; } }; return member(L()); } return -1; }
export inline int c4u() { return c4(Q{0, 3}) * 10 + c4(Q{3, 0}); }
export inline int c5(P p) { if (case [0, auto v] or [auto v, 0] = p) { struct A { int x; bool operator==(const A &) const = default; }; struct D : A { int y; bool operator==(const D &) const = default; }; D a{}, b{}; return a == b; } return -1; }

// Classes of a do-expression in a declaration.
export template <class T> auto d1(T t) -> decltype(do { struct S { T t; int g() requires (sizeof(T) == 4) { return 1; } int g() { return 2; } }; do_return S{}; }) { return {}; }
export using D1I = decltype(d1(1));
export using D1C = decltype(d1('a'));
export template <class T> using D2 = decltype(do { struct S { T t; int g() requires (sizeof(T) == 4) { return 1; } int g() { return 2; } }; do_return S{}; });
export using D2C = D2<char>;
export template <class T, class U = decltype(do { struct S { T t; int g() { return sizeof(T); } int h() { return t; } }; do_return S{5}; })> struct D3 { U u{5}; int h() { return u.g() * 10 + u.h(); } };
export using D3I = D3<int>;
export template <class T> int d4(T t, int n = do { struct S { T t; int g() requires (sizeof(T) == 4) { return 1; } int g() { return 2; } }; do_return S{}.g(); }) { return n; }

//--- use.cpp
import M;

int main() {
  int bad = 0;
  auto is = [&](int got, int want) { bad += got != want; };
  is(e1(), 11), is(e1(), 22);
  is(e2(), 2436), is(e3(), 1212), is(e4(), 3), is(E5{1}.g(), 5);
  is(c1({0, 7}), 11), is(c1({9, 0}), 22), is(c2({0, 7}), 12), is(c2({9, 0}), 12);
  is(c3({0, 3}), 1), is(c3({3, 0}), 7), is(c4u(), 34), is(c4(Q{0, 3}), 3);
  is(c5({0, 1}), 1), is(c5({1, 0}), 1), is(c5({1, 1}), -1);
  is(D1I().g() * 10 + D1C().g(), 12), is(D2<int>().g() * 10 + D2C().g(), 12);
  is(D3I().h(), 45), is(D3<char>().h(), 15), is(d4(1) * 10 + d4('a'), 12);
  return bad;
}
