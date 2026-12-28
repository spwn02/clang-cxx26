// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A default argument or a default member initializer that calls a consteval
// function is made again where it is used. The match in it was not: the arms
// were left as they are written (a call in them was not evaluated, or an
// assertion failed), or the temporaries of an arm were destroyed twice.

#include <stdio.h>

int Live = 0;
struct S {
  int v;
  S(int v) : v(v) { ++Live; }
  S(const S &o) : v(o.v) { ++Live; }
  ~S() { v = -99; --Live; }
  int get() const { return v; }
};
struct P { int a, b; };
P Global{5, 3}, Other{3, 6};
consteval int id(int x) { return x; }
consteval P pair(int a, int b) { return {a, b}; }

struct Aggregate {
  int arm = match (Global) -> int { case [int v, int w] => v + id(7); };
  int or_pattern = match (Other) -> int { case [int v, 3] or [3, int v] => v + id(1); case _ => 90; };
  int pack = match (Global) -> int { case [auto... v] => (v + ...) + id(2); };
  int subject = match (P{id(5), Global.b}) -> int { case [int v, int w] => v * w; };
  int constant_subject = match (pair(5, 3)) -> int { case [int v, int w] => v * w + id(1); };
  int temporary = match (Global) -> int { case [int v, _] => S{v}.get() + id(1); };
  int nested = match (Global) -> int { case [int v, _] => match (v) { case int y => y + id(3); }; };
  int lambda = match (Global) -> int { case [int v, _] => [&] { return v + id(1); }(); };
  int body = match (Global) -> int { case [int v, _] => do { int z = v; do_return z + id(2); }; };
  int argument = id(1) + match (Global) -> int { case [int v, _] => v + id(4); };
  int test = match (Global, case [5, _]) ? id(1) : id(2);
  int condition = do -> int { if (case [int v, 3] = Global) do_return v + id(6); do_return 90; };
  S object = match (Global) -> S { case [int v, _] => S{v + id(1)}; };
};
struct Constructor {
  int a = match (Global) -> int { case [int v, _] => S{v}.get() + id(1); };
  S s = match (Other) -> S { case [int v, 3] or [3, int v] => S{v + id(1)}; case _ => S{90}; };
  Constructor() {}
  Constructor(int) {}
};
template <class T> struct Template {
  T a = match (Global) -> T { case [int v, _] => T(S{v}.get() + id(1)); };
};
int argument(int n = match (Global) -> int { case [int v, _] => S{v}.get() + id(1); }) { return n; }
template <class T>
T template_argument(T n = match (Other) -> T { case [int v, 3] or [3, int v] => T(S{v}.get() + id(1)); case _ => T(90); }) { return n; }

static int Failed = 0;
#define EXPECT(EXPR, WANTED)                                                   \
  if (int Got = (EXPR); Got != WANTED || Live) {                               \
    ++Failed;                                                                  \
    printf("FAIL %s: %d, %d live\n", #EXPR, Got, Live);                        \
    Live = 0;                                                                  \
  }

int main() {
  // Twice: each use has a copy of its own.
  for (int i = 0; i < 2; ++i) {
    EXPECT(Aggregate{}.arm, 12);
    EXPECT(Aggregate{}.or_pattern, 7);
    EXPECT(Aggregate{}.pack, 10);
    EXPECT(Aggregate{}.subject, 15);
    EXPECT(Aggregate{}.constant_subject, 16);
    EXPECT(Aggregate{}.temporary, 6);
    EXPECT(Aggregate{}.nested, 8);
    EXPECT(Aggregate{}.lambda, 6);
    EXPECT(Aggregate{}.body, 7);
    EXPECT(Aggregate{}.argument, 10);
    EXPECT(Aggregate{}.test, 1);
    EXPECT(Aggregate{}.condition, 11);
    EXPECT(Aggregate{}.object.get(), 6);
    EXPECT(Aggregate().object.get(), 6);
    EXPECT(Constructor().a + Constructor(1).a, 12);
    EXPECT(Constructor().s.get() + Constructor(1).s.get(), 14);
    EXPECT(Template<int>{}.a + Template<long>().a, 12);
    EXPECT(argument() + argument(), 12);
    EXPECT(template_argument<int>() + template_argument<long>(), 14);
  }
  return Failed;
}
