// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// The object that holds the subject of a match that is in the subject of another
// match, in that of a case condition or in the range of a loop lives as long as
// the object that holds the latter: it was destroyed at the end of its
// initializer. In constant evaluation, the subject of a condition behind another
// one is alive in the else branch, too.
extern "C" int printf(const char *, ...);
struct S { int v; constexpr S(int v) : v(v) {} S(const S &) = delete; constexpr ~S() { v = 99; } };
constexpr const S &view(const S &s) { return s; }
constexpr int nest() { return match (match (S(1)) -> const S & { case const S &s => s; }) { case const S &t => t.v; }; }
constexpr int nestst() { match (match (S(1)) -> const S & { case const S &s => s; }) { case const S &t => { return t.v; } } }
constexpr int cond() { if (case const S &t = match (S(1)) -> const S & { case const S &s => s; }) return t.v; return 7; }
constexpr int condelse() { const S *k = nullptr; if (case const S &t = match (S(1)) -> const S & { case const S &s => s; } and (k = &t, false)) return 9; else return k->v; }
constexpr int call() { return match (view(match (S(1)) -> const S & { case const S &s => s; })) { case const S &t => t.v; }; }
constexpr int two() { const S *k = nullptr; if (case const S &a = S(1) and case const S &b = S(2) and (k = &b, false)) return 0; else return k->v; }
constexpr int three() { const S *k = nullptr, *l = nullptr; if (case const S &a = S(1) and case const S &b = S(2) and case const S &c = S(3) and (k = &b, l = &c, false)) return 0; else return k->v * 10 + l->v; }
constexpr int choose(bool c) { return match (c ? match (S(1)) -> const S & { case const S &s => s; } : match (S(2)) -> const S & { case const S &s => s; }) { case const S &t => t.v; }; }
constexpr int deep() { return match (match (match (S(1)) -> const S & { case const S &s => s; }) -> const S & { case const S &s => s; }) { case const S &t => t.v; }; }
constexpr int wh() { int r = 0; while (case const S &t = match (S(3)) -> const S & { case const S &s => s; } and r < 9) r += t.v; return r; }
constexpr int prod() { return match (match (S(1)) -> const S & { case const S &s => s; }, 2) { case [const S &t, int i] => t.v + i; }; }
template <class T> constexpr int tnest() { return match (match (T(1)) -> const T & { case const T &s => s; }) { case const T &t => t.v; }; }
template <class T> constexpr int tcond() { const T *k = nullptr; if (case const T &t = match (T(1)) -> const T & { case const T &s => s; } and (k = &t, false)) return t.v; else return k->v; }
struct R { int a[3]; constexpr R(int n) : a{n, n + 1, n + 2} {} constexpr ~R() { a[0] = a[1] = a[2] = 1000; } constexpr const int *begin() const { return a; } constexpr const int *end() const { return a + 3; } };
constexpr int loop() { int r = 0; for (int i : match (R(1)) -> const R & { case const R &x => x; }) r += i; return r; }
template <class T> constexpr int tloop() { int r = 0; for (int i : match (T(1)) -> const T & { case const T &x => x; }) r += i; return r; }
constexpr int once() { int n = 0; struct C { int *p; constexpr C(int *p) : p(p) {} constexpr ~C() { ++*p; } }; { int k = match (match (C(&n)) -> const C & { case const C &s => s; }) { case const C &t => *t.p; }; n += k * 100; } return n; }
#define T(e, v) static_assert(e == v); { int x = e; if (x != v) { printf(#e " = %d, not %d\n", x, v); bad = 1; } }
int main() { int bad = 0;
T(nest(), 1) T(nestst(), 1) T(cond(), 1) T(condelse(), 1) T(call(), 1) T(two(), 2) T(three(), 23) T(choose(true), 1) T(choose(false), 2) T(deep(), 1) T(wh(), 9) T(prod(), 3) T(tnest<S>(), 1) T(tcond<S>(), 1) T(loop(), 6) T(tloop<R>(), 6) T(once(), 1)
return bad; }
