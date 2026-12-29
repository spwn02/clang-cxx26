// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t

// What a default argument or a default member initializer tells of the place where
// it is used is known only there: a match that selects its arm with it is made
// again for each use.
extern "C" int printf(const char *, ...);
int bad = 0; void eq(int n, int a, int b) { if (a != b) { printf("%d: %d, not %d\n", n, a, b); bad = 1; } }
consteval int line(int l = __builtin_LINE()) { return l; }
struct P { int a, b; };
int f1(int l = match (line()) { case int v => v; }) { return l; }
int f2(int l = match (0) { case int v if (line() > 1005) => line(); case _ => 1; }) { return l; }
int f3(int l = match (P{line(), 0}) { case [0, int v] or [int v, 0] => v; case _ => 1; }) { return l; }
int f4(int l = match (0) { case int v => line() + v; }) { return l; }
#line 100
struct A { int m = match (line()) { case int v if (v > 2) => v; case _ => 2; }; };
struct B { int m = match (line()) { case int v if (v > 2) => v; case _ => 2; };
  B() {} };
template <class T> struct C { T m = match (line()) { case T v if (v > 2) => v; case _ => 2; }; };
int main() {
#line 1000
  eq(1, f1(), 1000);
  eq(2, f2(), 1);
  eq(3, f3(), 1002);
  eq(4, f4(), 1003);
  A a{}; B b;
  A c;
  eq(5, f2(), 1006);
  C<int> d{};
  eq(6, a.m, 1004); eq(7, b.m, 102); eq(8, c.m, 100); eq(9, d.m, 1007);
  return bad;
}
