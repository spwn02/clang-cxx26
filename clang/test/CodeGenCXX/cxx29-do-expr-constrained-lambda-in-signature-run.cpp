// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// A constrained lambda in a do-expression in the declaration of a generic lambda
// whose parameters, or template parameters, the constraint names.
extern "C" int printf(const char *, ...);
int bad = 0; void eq(int n, int a, int b) { if (a != b) { printf("case %d: %d want %d\n", n, a, b); bad = 1; } }
struct Big { int a[4]; };
int main() {
  auto l1 = [](auto t) -> decltype(do { do_return [](auto o) requires (sizeof(o) == 4 && sizeof(t) == 4) { return o; }(1); }) { return 1; };
  eq(1, l1(1), 1);
  auto l2 = [](auto... t) -> decltype(do { do_return [](auto o) requires (sizeof...(t) == 2 && (sizeof(t) + ... + 0) == 5) { return o; }(1); }) { return 2; };
  eq(2, l2(1, 'c'), 2);
  auto l3 = [](auto t) -> decltype(do { auto k = [](auto o) requires (sizeof(t) == 16) { return o; }; do_return k(1); }) { return 3; };
  eq(3, l3(Big{}), 3);
  auto l4 = [k = 'c'](auto t) -> decltype(do { do_return [](auto o) requires (sizeof(k) == 1 && sizeof(t) == 4) { return o; }(1); }) { return 4; };
  eq(4, l4(1), 4);
  auto l5 = [](auto t) -> decltype(do { char q = 1; do_return [](auto o) requires (sizeof(q) == 1) { return o; }(1); }) { return 5; };
  eq(5, l5(1), 5);
  auto l6 = [](auto t) -> decltype(do { do_return [](auto o) requires (sizeof(o) == 4) { return [](auto z) requires (sizeof(z) + sizeof(t) + sizeof(o) == 9) { return z; }('c'); }(1); }) { return 6; };
  eq(6, l6(1), 6);
  auto l7 = [](auto t) noexcept(sizeof(do { do_return [](auto o) requires (sizeof(o) == sizeof(t)) { return o; }(1); }) == 4) { return 7; };
  eq(7, l7(1), 7); static_assert(noexcept(l7(1)));
  auto l8 = [](auto t) requires (sizeof(do { do_return [](auto o) requires (sizeof(o) == sizeof(t)) { return o; }(1); }) == 4) { return 8; };
  eq(8, l8(1), 8);
  auto l9 = [](auto t) -> decltype(do { template for (auto e : {1, 2}) { do_return [](auto o) requires (sizeof(o) == sizeof(e)) { return o; }(e); } do_return 0; }) { return 9; };
  eq(9, l9(1), 9);
  auto l10 = [](auto u) { return [](auto t) -> decltype(do { do_return [](auto o) requires (sizeof(o) + sizeof(u) + sizeof(t) == 9) { return o; }('c'); }) { return 10; }; };
  eq(10, l10(1)(1), 10);
  auto l11 = [](auto t) -> decltype(match (t) { case auto w => [](auto o) requires (sizeof(w) == 4) { return o; }(1); }) { return 11; };
  eq(11, l11(1), 11);
  auto l13 = [](auto t, auto u) -> decltype(do { do_return []<class Q>(Q o) requires (sizeof(o) == sizeof(u)) { return o; }('d'); }) { return 'e'; };
  eq(13, l13(1, 'c'), 'e');
  // The enclosing lambda is a specialization when the constraint is checked.
  auto l14 = [](auto u) { return [](auto t) -> decltype(do { do_return [](auto o) requires (sizeof(o) + sizeof(t) == 5) { return o; }('c'); }) { return 14; }; };
  eq(14, l14(1)(1), 14);
  auto l15 = []<class T>(T t) -> decltype(do { do_return []<class O>(O o) requires (sizeof(T) == 16 && sizeof(O) == 4) { return o; }(1); }) { return 15; };
  eq(15, l15(Big{}), 15);
  auto l16 = []<class... T>(T... t) -> decltype(do { do_return []<class O>(O o) requires (sizeof...(T) == 2 && sizeof(O) == 4) { return o; }(1); }) { return 16; };
  eq(16, l16(Big{}, 1), 16);
  return bad;
}
template <class T> int g(T a) { auto l = [](auto t) -> decltype(do { do_return [](auto o) requires (sizeof(o) == 4 && sizeof(T) == 4 && sizeof(t) == 4) { return o; }(1); }) { return 1; }; return l(a); }
int z = g(1);
struct M { int v = 1; template <class T> int h(T a) const { auto l = [this](auto t) -> decltype(do { do_return [](auto o) requires (sizeof(v) == 4 && sizeof(t) == 4) { return o; }(1); }) { return v; }; return l(a); } };
int z2 = M{}.h(2);
