// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t

// Immediate invocations in the subject, the patterns, the guards and the handlers
// of a match in a default argument or a default member initializer.
extern "C" int printf(const char *, ...);
int bad = 0; void eq(int n, int a, int b) { if (a != b) { printf("%d: %d, not %d\n", n, a, b); bad = 1; } }
struct P { int a, b; };
int g = 5;
consteval int id(int x) { return x; }
consteval bool is5(int x) { return x == 5; }
int a1(int x = match (g) { case id(5) => 1; case _ => 2; }) { return x; }
int a2(int x = match (g, case id(5)) ? 1 : 2) { return x; }
int a3(int x = match (P{g, 1}) { case [id(1), id(2)] or [id(5), _] => id(3); case _ => 2; }) { return x; }
int a4(int x = match (5) { case is5 => 1; case _ => 2; }) { return x; }
int a5(int x = do -> int { if (case id(5) = g) do_return 1; do_return 2; }) { return x; }
int a6(int x = match (5) { case 5 if (id(1) == 2) => 1; case int v if (v == id(5)) => 6; case _ => 2; }) { return x; }
template <class T> constexpr int a7(T x = match (id(5)) { case 5 => 1; case _ => 2; }) { return x; }
constexpr int c7 = a7<int>();
template <class T> int a8(T a, T x = match (g) { case id(T(5)) => 1; case _ => 2; }) { return x; }
struct S {
  int r = g;
  int a = match (g) { case id(5) => 1; case _ => 2; };
  int b = match (id(5)) { case 5 => 1; case _ => 2; };
  int c = id(match (5) -> int { case int v => id(v); });
  int d = match (this->r) { case int v if (v == id(5)) => id(100); case _ => id(200); };
};
struct D : S { D() {} };
template <class T> struct U {
  int r = g;
  T a = match (g) { case id(T(5)) => 1; case _ => 2; };
  T b = match (id(5)) { case 5 => 1; case _ => 2; };
  T c = match (T(5)) { case T v if (id(3) == 3) => id(1); case _ => 2; };
  T d = match (int i = id(1); i) { case 1 => 1; case _ => 2; };
  T e = id(match (5) -> T { case int v => id(v); });
};
int main() {
  eq(1, a1(), 1); eq(2, a2(), 1); eq(3, a3(), 3); eq(4, a4(), 1); eq(5, a5(), 1); eq(6, a6(), 6); eq(7, a7<int>() + c7, 2); eq(8, a8(1), 1);
  S s; S t{4}; D d;
  eq(10, s.a, 1); eq(11, s.b, 1); eq(12, s.c, 5); eq(13, s.d, 100); eq(14, t.d, 200); eq(15, d.a + d.b + d.c + d.d, 107);
  U<int> u; U<int> v{4};
  eq(20, u.a, 1); eq(21, u.b, 1); eq(22, u.c, 1); eq(23, u.d, 1); eq(24, u.e, 5); eq(25, v.r + v.a + v.b + v.c + v.d + v.e, 13);
  return bad;
}
