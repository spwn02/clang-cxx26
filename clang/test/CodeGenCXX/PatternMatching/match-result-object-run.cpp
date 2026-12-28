// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -DIN_TEMPLATE %s -o %t
// RUN: %t

// When the objects in and around a match are destroyed.
// - An object that a match creates is a temporary of the full-expression that
//   the match is in, like the result of a call: it was destroyed in the handler,
//   before the function that it is an argument of was called, and was never
//   destroyed when it was discarded.
// - The temporaries of the full-expression that the match is an operand of are
//   destroyed at the end of it: outside of a template the first handler ended
//   it, and they were destroyed at the end of the block. The subject of the
//   match, and the temporaries in it, belong to that full-expression too.
// - The conditions after `and` and the handler are different full-expressions.

#include <stdio.h>
#include <string.h>

static char Log[512];
static void add(const char *Format, int V) {
  snprintf(Log + strlen(Log), sizeof(Log) - strlen(Log), Format, V);
}

struct P { int a, b; };
struct S {
  int v;
  S(int v) : v(v) { add("+%d ", v); }
  S(const S &o) : v(o.v) { add("c%d ", v); }
  S(S &&o) : v(o.v) { add("m%d ", v); o.v = 0; }
  ~S() { add("-%d ", v); }
  int get() const { return v; }
  P pair() const { return {v, 3}; }
};
int g(int a, int b) { add("g%d", a); add(",%d ", b); return a + b; }
int h(int x) { add("h%d ", x); return x; }
void take(S s) { add("take%d ", s.v); }
void refer(const S &s) { add("refer%d ", s.v); }

#ifdef IN_TEMPLATE
#define TEST(NAME, ...) template <class P> void NAME(P q) { __VA_ARGS__ }
#else
#define TEST(NAME, ...) void NAME(P q) { __VA_ARGS__ }
#endif
#define MAKE match (q) { case [int v, 3] => S{v}; case _ => S{0}; }

TEST(argument, take(MAKE); h(9);)
TEST(argument_or, take(match (q) { case [3, int v] or [int v, 3] => S{v}; case _ => S{0}; }); h(9);)
TEST(reference_argument, refer(MAKE); h(9);)
TEST(discarded, (void)(MAKE); h(9);)
TEST(comma, (MAKE), h(9);)
TEST(member, h((MAKE).get()); h(9);)
TEST(variable, S x = MAKE; h(x.v);)
TEST(extended, const S &x = MAKE; h(x.v);)
TEST(elements, S x[2] = {MAKE, S{8}}; h(x[1].v);)
TEST(conditional, q.a > 1 ? (void)(MAKE) : (void)S{1}; h(9);)
TEST(nested, take(match (q) { case [int v, 3] => match (v) { case 5 => S{v}; case _ => S{1}; }; case _ => S{0}; }); h(9);)
TEST(initialized, auto l = [s = MAKE] { return s.v; }; h(l());)

TEST(in_front, g(S{1}.get(), match (q) { case [int v, 3] => h(v); case _ => h(0); }); h(9);)
TEST(behind, g(match (q) { case [int v, 3] => h(v); case _ => h(0); }, S{1}.get()); h(9);)
TEST(guard, g(S{1}.get(), match (q) { case [int v, 3] if (S{v}.get() > 1) => h(v); case _ => h(0); }); h(9);)
TEST(both, g(S{1}.get(), match (q) { case [int v, 3] => S{v}.get(); case _ => S{0}.get(); }); h(9);)
TEST(two, g(S{1}.get(), 0 + match (q) { case [int v, 3] => 1; case _ => 2; } + match (q) { case [int v, 3] => 1; case _ => 2; }); h(9);)
TEST(condition, if (S{1}.get() == 1 && match (q) { case [int v, 3] => true; case _ => false; }) h(4);)
TEST(loop, for (int i = 0; S{i}.get() < 1 && match (q) { case [int v, 3] => true; case _ => false; }; ++i) h(i);)
TEST(subject, h(match (S{2}.pair()) { case [int v, 3] => h(v); case _ => 0; }); h(9);)
TEST(test, g(S{1}.get(), match (q, case [int v, 3] or [3, int v] if (S{v}.get() > 1))); h(9);)

TEST(after_and, if (case [int v, 3] or [3, int v] = q and S{v}.get() > 1) { h(S{v}.get()); h(9); })
TEST(two_after_and, if (case [int v, 3] or [3, int v] = q and S{v}.get() > 1 and S{8}.get() > 1) { S x{v}; h(9); })
TEST(lambda_after_and, if (case [int v, 3] or [3, int v] = q and [s = S{v}] { return s.v > 1; }()) { h(S{v}.get()); h(9); })
TEST(expansion_after_and, if (case [int v, 3] or [3, int v] = q and S{v}.get() > 1) { template for (auto x : {1, 2}) { h(S{v}.get() * x); } })
TEST(expansion_after_lambda, if (case [int v, 3] or [3, int v] = q and [&] { return v > 1; }()) { template for (auto x : {1, 2}) { h(v * x); } })

static int Failed = 0;
static void expect(const char *Name, const char *Wanted) {
  if (strcmp(Log, Wanted)) {
    ++Failed;
    printf("FAIL %s:\n  got    %s\n  wanted %s\n", Name, Log, Wanted);
  }
  Log[0] = 0;
}
#define EXPECT(NAME, WANTED) NAME(P{5, 3}); expect(#NAME, WANTED)

int main() {
  EXPECT(argument, "+5 take5 -5 h9 ");
  EXPECT(argument_or, "+5 take5 -5 h9 ");
  EXPECT(reference_argument, "+5 refer5 -5 h9 ");
  EXPECT(discarded, "+5 -5 h9 ");
  EXPECT(comma, "+5 h9 -5 ");
  EXPECT(member, "+5 h5 -5 h9 ");
  EXPECT(variable, "+5 h5 -5 ");
  EXPECT(extended, "+5 h5 -5 ");
  EXPECT(elements, "+5 +8 h8 -8 -5 ");
  EXPECT(conditional, "+5 -5 h9 ");
  EXPECT(nested, "+5 take5 -5 h9 ");
  EXPECT(initialized, "+5 h5 -5 ");
  EXPECT(in_front, "+1 h5 g1,5 -1 h9 ");
  EXPECT(behind, "h5 +1 g5,1 -1 h9 ");
  EXPECT(guard, "+1 +5 -5 h5 g1,5 -1 h9 ");
  EXPECT(both, "+1 +5 -5 g1,5 -1 h9 ");
  EXPECT(two, "+1 g1,2 -1 h9 ");
  EXPECT(condition, "+1 -1 h4 ");
  EXPECT(loop, "+0 -0 h0 +1 -1 ");
  EXPECT(subject, "+2 h2 h2 -2 h9 ");
  EXPECT(test, "+1 +5 -5 g1,1 -1 h9 ");
  EXPECT(after_and, "+5 -5 +5 h5 -5 h9 ");
  EXPECT(two_after_and, "+5 +8 -8 -5 +5 h9 -5 ");
  EXPECT(lambda_after_and, "+5 -5 +5 h5 -5 h9 ");
  EXPECT(expansion_after_and, "+5 -5 +5 h5 -5 +5 h10 -5 ");
  EXPECT(expansion_after_lambda, "h5 h10 ");
  return Failed;
}
