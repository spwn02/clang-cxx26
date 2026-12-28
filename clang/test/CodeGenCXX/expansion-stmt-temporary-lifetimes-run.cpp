// RUN: %clangxx -std=c++26 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++26 -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++26 -DIN_TEMPLATE %s -o %t
// RUN: %t

// [class.temporary]p8, p9: the temporaries of the range of an expansion
// statement live as long as the reference that it initializes, which is as long
// as the statement, and those of an element of an expansion-init-list as long
// as the variable of that element. They were destroyed in front of the body.

#include <stdio.h>
#include <string.h>

static char Log[256];
static void add(const char *Format, int V) {
  snprintf(Log + strlen(Log), sizeof(Log) - strlen(Log), Format, V);
}

struct Temp {
  int v;
  Temp(int v) : v(v) { add("+%d ", v); }
  Temp(const Temp &) = delete;
  ~Temp() { add("-%d ", v); v = 9; }
};
struct View { const int &a; int b; };
static View view(const Temp &t) { return {t.v, 2}; }
static View by_default(const Temp &t = Temp(1)) { return view(t); }
struct Whole {
  Temp t;
  View w;
  Whole(int v) : t(v), w{t.v, 2} {}
  const View &ref() const { return w; }
};
struct Range {
  Temp t;
  Range(int v) : t(v) {}
  constexpr const int *begin() const { return elements; }
  constexpr const int *end() const { return elements + 2; }
  const Range &self() const { return *this; }
  static constexpr int elements[] = {1, 2};
};
static const int &ref(const Temp &t) { return t.v; }

#ifdef IN_TEMPLATE
#define TEST(NAME, ...)                                                        \
  template <class Temp, class Whole, class Range> void NAME() { __VA_ARGS__ }
#define RUN(NAME) NAME<::Temp, ::Whole, ::Range>()
#else
#define TEST(NAME, ...) void NAME() { __VA_ARGS__ }
#define RUN(NAME) NAME()
#endif

TEST(argument, template for (auto x : view(Temp(1))) { add("(%d) ", x); } add("| ", 0);)
TEST(reference, template for (const auto &x : view(Temp(1))) { add("(%d) ", x); } add("| ", 0);)
TEST(member, template for (auto x : Whole(1).ref()) { add("(%d) ", x); } add("| ", 0);)
TEST(comma, template for (auto x : (Temp(7), view(Temp(1)))) { add("(%d) ", x); } add("| ", 0);)
TEST(conditional, template for (auto x : Log[0] ? view(Temp(3)) : view(Temp(1))) { add("(%d) ", x); } add("| ", 0);)
TEST(default_argument, template for (auto x : by_default()) { add("(%d) ", x); } add("| ", 0);)
TEST(lambda, [](auto one) { template for (auto x : view(Temp(one))) { add("(%d) ", x); } add("| ", 0); }(1);)
TEST(nested, template for (auto x : view(Temp(1))) { template for (auto y : view(Temp(x + 2))) { add("(%d) ", y); } } add("| ", 0);)
TEST(leaves_early, template for (auto x : view(Temp(1))) { add("(%d) ", x); if (x == 1) break; } add("| ", 0);)
TEST(returns, template for (auto x : view(Temp(1))) { add("(%d) ", x); return; })
TEST(iterating, template for (auto x : Range(5).self()) { add("(%d) ", x); } add("| ", 0);)
TEST(enumerating, template for (const auto &x : {ref(Temp(1)), ref(Temp(2))}) { add("(%d) ", x); } add("| ", 0);)

static int Failed = 0;
static void expect(const char *Name, const char *Wanted) {
  if (strcmp(Log, Wanted)) {
    ++Failed;
    printf("FAIL %s:\n  got    %s\n  wanted %s\n", Name, Log, Wanted);
  }
  Log[0] = 0;
}
#define EXPECT(NAME, WANTED) RUN(NAME); expect(#NAME, WANTED)

int main() {
  EXPECT(argument, "+1 (1) (2) -1 | ");
  EXPECT(reference, "+1 (1) (2) -1 | ");
  EXPECT(member, "+1 (1) (2) -1 | ");
  EXPECT(comma, "+7 +1 (1) (2) -1 -7 | ");
  EXPECT(conditional, "+1 (1) (2) -1 | ");
  EXPECT(default_argument, "+1 (1) (2) -1 | ");
  EXPECT(lambda, "+1 (1) (2) -1 | ");
  EXPECT(nested, "+1 +3 (3) (2) -3 +4 (4) (2) -4 -1 | ");
  EXPECT(leaves_early, "+1 (1) -1 | ");
  EXPECT(returns, "+1 (1) -1 ");
  EXPECT(iterating, "+5 (1) (2) -5 | ");
  EXPECT(enumerating, "+1 (1) -1 +2 (2) -2 | ");
  return Failed;
}
