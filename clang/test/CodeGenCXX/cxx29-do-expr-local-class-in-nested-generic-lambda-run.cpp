// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t

// A class that the body of a do-expression declares in a generic lambda that is in
// another generic lambda: it depends on the parameters of the inner one, whose
// template depth is the one that counts.
extern "C" int printf(const char *, ...);
int bad = 0; void eq(int n, int a, int b) { if (a != b) { printf("%d: %d, not %d\n", n, a, b); bad = 1; } }
auto l1 = [](auto p) { return [](auto q) { return do { struct A { decltype(q) m; }; do_return (int)sizeof(A); }; }(p); };
auto l2 = [](auto p) { return [](auto q) { return do { struct A { decltype(q) m; }; A a{q}; do_return a.m; }; }(p); };
auto l3 = [](auto p) { return [&](auto q) { auto v = q; return do { struct A { decltype(v) m; }; do_return A{v}.m; }; }(p); };
auto l4 = [](auto p) { return [](auto q) -> int { return do -> int { struct A { decltype(q) m; decltype(p) n; }; do_return (int)sizeof(A); }; }('c'); };
auto l5 = [](auto p) { return [](auto q) { return [](auto r) { return do { struct A { decltype(r) m[3]; }; do_return (int)sizeof(A); }; }(q); }(p); };
auto l6 = [](auto p) { return [](auto q) { return do { enum E { a = sizeof(q) }; do_return (int)a; }; }(p); };
template <class T> int f(T k) { return [](auto p) { return [](auto q) { return do { struct A { decltype(q) m; }; do_return (int)sizeof(A); }; }(p); }(k); }
int main() {
  eq(1, l1(1), 4); eq(2, l1('c'), 1); eq(3, l2(7), 7); eq(4, l3(8), 8); eq(5, l4(1), 8);
  eq(6, l5(1), 12); eq(7, l5('c'), 3); eq(8, l6(1), 4); eq(9, l6('c'), 1); eq(10, f(1), 4); eq(11, f('c'), 1);
  return bad;
}
