// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// A variable that a lambda in an unevaluated operand names is not captured by the
// generic lambda that the operand is in: "variable 'p' cannot be implicitly
// captured in a lambda with no capture-default specified".
extern "C" int printf(const char *, ...);
int bad = 0; void eq(int n, int a, int b) { if (a != b) { printf("case %d: %d want %d\n", n, a, b); bad = 1; } }
int f1(int p) { auto l = [](auto t) -> decltype([z = p] { return z; }()) { return t; }; return l(1); }
int f2(int p) { auto l = [p](auto t) -> decltype(match (1) -> int { case int w if (w > 0) => [z = p] { return z; }(); case _ => 0; }) { return p + t; }; return l(1); }
int f3(int p) { auto l = [](auto t) { return sizeof([z = p] { return z; }()) + t; }; return l(1); }
int f4(int p) { auto l = [=](auto t) { return sizeof([z = p] { return z; }()) + t; }; static_assert(sizeof(l) == 1); return l(1); }
int f5(int p) { auto l = [=](auto t) { return (int)sizeof(do { do_return [z = p, t] { return z + t; }(); }) + p; }; return l(1); }
int f6(int p) { auto l = [=](auto t) { return noexcept(do { if (t > 0) do_return [z = p] { return z; }(); do_return 1; }) + p + t; }; return l(1); }
int f7(int p) { auto l = [&](auto t) { decltype(do { int k = [z = p + t] { return z; }(); do_return k; }) q = p; q += t; return q; }; return l(1); }
int f8(int p) { auto l = [=](auto t) { auto m = [=](auto u) { return sizeof([z = p] { return z; }()) + p + t + u; }; return m(1); }; return l(1); }
int f9(int p) { auto l = [&](auto t) { return p + sizeof([z = p] { return z; }()) + t; }; return l(1); }
struct S { int v; int g() { auto l = [](auto t) { return sizeof([q = 1] { return q; }()) + t; }; return l(1); }
  int h() { auto l = [this](auto t) { return sizeof([q = v] { return q; }()) + v + t; }; return l(1); }
  int i() { auto l = [=, this](auto t) -> decltype(do { do_return [q = v] { return q; }(); }) { return v + t; }; return l(1); } };
int main() {
  eq(1, f1(5), 1); eq(2, f2(5), 6); eq(3, f3(5), 5); eq(4, f4(5), 5); eq(5, f5(5), 9); eq(6, f6(5), 6); eq(7, f7(5), 6); eq(8, f8(5), 11); eq(9, f9(5), 10);
  eq(10, S{3}.g(), 5); eq(11, S{3}.h(), 8); eq(12, S{3}.i(), 4); return bad;
}
