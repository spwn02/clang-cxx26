// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -DIN_TEMPLATE %s -o %t
// RUN: %t

// How long the hidden object lives that holds a prvalue subject:
// - of a match expression, to the end of the full-expression that contains the
//   match: the result can refer to it. It was destroyed at the end of the match,
//   and the result that was passed to a function referred to an object that did
//   not exist any more. (Constant evaluation did it right.)
// - of a match statement, to the end of the statement.
// - of a case condition, to the end of the controlled statement, the else branch
//   included: it was destroyed before the else branch.

#include <stdio.h>
#include <string.h>

static char Log[512];
static void add(const char *Format, int V = 0) {
  snprintf(Log + strlen(Log), sizeof(Log) - strlen(Log), Format, V);
}

struct S {
  int v, w = 0;
  S(int v) : v(v) { add("+%d ", v); }
  S(const S &) = delete;
  ~S() { add("-%d ", v); v = 99; }
  const S &self() const { return *this; }
};
struct T { int v, w; };
int use(const S &s) { add("use%d ", s.v); return s.v; }
bool no(const S &s) { add("no%d ", s.v); return false; }
const T *Kept;
bool keep(const T &t) { Kept = &t; return false; }

#ifdef IN_TEMPLATE
#define TEST(NAME, ...) template <class S> void NAME(int n) { __VA_ARGS__ }
#define RUN(NAME, N) NAME<S>(N)
#else
#define TEST(NAME, ...) void NAME(int n) { __VA_ARGS__ }
#define RUN(NAME, N) NAME(N)
#endif

TEST(argument, use(match (S(n)) -> const S & { case const S &s => s; }); add("next ");)
TEST(or_pattern, use(match (S(n)) -> const S & { case [7, _] or [_, 7] => throw 1; case const S &s => s; }); add("next ");)
TEST(member, int i = match (S(n)) -> const S & { case const S &s => s; }.v; add("next%d ", i);)
TEST(comma, (void)(match (S(n)) -> const S & { case const S &s => s; }, add("comma ")); add("next ");)
TEST(two, use(match (S(n)) -> const S & { case const S &s => s; }) + use(match (S(n + 1)) -> const S & { case const S &s => s; }); add("next ");)
TEST(not_evaluated, n > 5 && use(match (S(n)) -> const S & { case const S &s => s; }); n > 5 ? (void)use(match (S(n)) -> const S & { case const S &s => s; }) : add("other "); add("next ");)
TEST(initializer, use(match (S s(n); s) -> const S & { case const S &s => s; }); add("next ");)
TEST(statement, match (S(n)) { case const S &s => { use(s); } } add("next ");)
TEST(leaves, for (int i = 0; i < 3; ++i) { use(match (S(i)) -> const S & { case [1, _] => continue; case [2, _] => break; case const S &s => s; }); add("body "); } add("next ");)

TEST(else_branch, if (case const S &s = S(n) and no(s)) add("then "); else add("else "); add("next ");)
TEST(else_structured, if (case [1, int w] = S(n)) add("then "); else add("else "); add("next ");)
TEST(else_if, if (case [1, int w] = S(n)) add("then "); else if (case const S &s = S(n + 1) and no(s)) add("then "); else add("else "); add("next ");)
TEST(else_two, if (case const S &s = S(n) and case const S &t = S(n + 1) and no(t)) add("then "); else add("else "); add("next ");)
TEST(else_or_pattern, if (case [int v, 1] or [int v, 0] = S(n) and v > 100) add("then "); else add("else "); add("next ");)
TEST(else_return, if (case const S &s = S(n) and no(s)) add("then "); else { add("else "); return; } add("next ");)
TEST(else_continue, for (int i = 0; i < 2; ++i) { if (case const S &s = S(i) and no(s)) add("then "); else { add("else "); continue; } add("body "); } add("next ");)
TEST(else_label, switch (n) { case 0: if (case const S &s = S(n) and no(s)) { add("then "); } else { case 3: add("else "); } } add("next ");)
TEST(else_do, int i = do { if (case const S &s = S(n) and no(s)) do_return 1; else { add("else "); do_return 2; } }; add("next%d ", i);)
TEST(then_branch, if (case const S &s = S(n) and s.v == n) add("then "); else add("else "); add("next ");)

int trivially_destructible(int n) {
  if (case const T &t = T{n, n} and keep(t))
    return 0;
  else {
    int Other[8] = {n, n, n, n, n, n, n, n};
    asm volatile("" : : "r"(Other) : "memory");
    return Kept->v + Kept->w;
  }
}

static int Failed = 0;
static void expect(const char *Name, const char *Wanted) {
  if (strcmp(Log, Wanted)) {
    ++Failed;
    printf("FAIL %s:\n  got    %s\n  wanted %s\n", Name, Log, Wanted);
  }
  Log[0] = 0;
}
#define EXPECT(NAME, N, WANTED) RUN(NAME, N); expect(#NAME, WANTED)

int main() {
  EXPECT(argument, 3, "+3 use3 -3 next ");
  EXPECT(or_pattern, 3, "+3 use3 -3 next ");
  EXPECT(member, 3, "+3 -3 next3 ");
  EXPECT(comma, 3, "+3 comma -3 next ");
  EXPECT(two, 3, "+3 use3 +4 use4 -4 -3 next ");
  EXPECT(not_evaluated, 3, "other next ");
  EXPECT(not_evaluated, 6, "+6 use6 -6 +6 use6 -6 next ");
  EXPECT(initializer, 3, "+3 use3 -3 next ");
  EXPECT(statement, 3, "+3 use3 -3 next ");
  EXPECT(leaves, 3, "+0 use0 -0 body +1 -1 +2 -2 next ");
  EXPECT(else_branch, 3, "+3 no3 else -3 next ");
  EXPECT(else_structured, 3, "+3 else -3 next ");
  EXPECT(else_if, 3, "+3 +4 no4 else -4 -3 next ");
  EXPECT(else_two, 3, "+3 +4 no4 else -4 -3 next ");
  EXPECT(else_or_pattern, 3, "+3 else -3 next ");
  EXPECT(else_return, 3, "+3 no3 else -3 ");
  EXPECT(else_continue, 3, "+0 no0 else -0 +1 no1 else -1 next ");
  EXPECT(else_label, 0, "+0 no0 else -0 next ");
  EXPECT(else_label, 3, "else next ");
  EXPECT(else_do, 3, "+3 no3 else -3 next2 ");
  EXPECT(then_branch, 3, "+3 then -3 next ");
  if (trivially_destructible(3) != 6) {
    ++Failed;
    printf("FAIL trivially_destructible\n");
  }
  return Failed;
}

// Constant evaluation has the same lifetimes.
struct Counted {
  int &Live, v;
  constexpr Counted(int &Live, int v) : Live(Live), v(v) { ++Live; }
  constexpr ~Counted() { --Live; }
};
constexpr int live(const Counted &c) { return c.Live * 10 + c.v; }
constexpr int constant_argument() {
  int Live = 0;
  int Inside = live(match (Counted(Live, 3)) -> const Counted & { case const Counted &c => c; });
  return Inside * 10 + Live;
}
static_assert(constant_argument() == 130);
constexpr int constant_else() {
  int Live = 0, Inside = 0;
  if (case const Counted &c = Counted(Live, 3) and c.v == 4) return -1;
  else Inside = Live;
  return Inside * 10 + Live;
}
static_assert(constant_else() == 10);
