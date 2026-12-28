// RUN: %clangxx -std=c++26 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++26 -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++26 -DIN_TEMPLATE %s -o %t
// RUN: %t

// [stmt.expand]p5: a destructuring expansion statement is
//   { init; auto &&[u0, ...] = range; { for-range-declaration = v0; S } ... }
// where v is u for an lvalue range and static_cast<decltype(u) &&>(u)
// otherwise. A range was copied for an expansion variable that is not a
// reference, an rvalue range was not moved from, and an element of a tuple-like
// range was read by a second call of get, or by a function that was never
// instantiated. The expected strings are those of the block written by hand.

#include <stdio.h>
#include <string.h>

static char Log[512];
static void add(const char *Format, int V) {
  snprintf(Log + strlen(Log), sizeof(Log) - strlen(Log), Format, V);
}

struct E {
  int v;
  E(int v) : v(v) { add("+%d ", v); }
  E(const E &o) : v(o.v) { add("c%d ", v); }
  E(E &&o) : v(o.v) { add("m%d ", v); o.v = 0; }
  ~E() { add("-%d ", v); }
};
struct Q { E a, b; };
struct M { // Can only be moved.
  int v;
  M(int v) : v(v) {}
  M(M &&o) : v(o.v) { o.v = 0; }
};
struct U { M a, b; };
struct R { int &r; int v; int b : 5; };

struct T { // Tuple-like.
  int a = 1, b = 2;
  template <size_t I> int &get() & { add("L%d ", (int)I); return I ? b : a; }
  template <size_t I> int &&get() && { add("R%d ", (int)I); return I ? (int &&)b : (int &&)a; }
};
namespace std {
template <class T> struct tuple_size;
template <size_t I, class T> struct tuple_element;
template <> struct tuple_size<T> { static constexpr size_t value = 2; };
template <size_t I> struct tuple_element<I, T> { using type = int; };
}

#ifdef IN_TEMPLATE
#define TEST(NAME, ...) template <class Q, class U, class T> void NAME() { __VA_ARGS__ }
#define RUN(NAME) NAME<::Q, ::U, ::T>()
#else
#define TEST(NAME, ...) void NAME() { __VA_ARGS__ }
#define RUN(NAME) NAME()
#endif

TEST(copy_of_lvalue, Q q{1, 2}; add("| ", 0);
     template for (auto x : q) { add("(%d) ", x.v); } add("| ", 0);)
TEST(sees_changes, Q q{1, 2}; add("| ", 0);
     template for (auto x : q) { q.b.v = 9; add("(%d) ", x.v); } add("| ", 0);)
TEST(reference_to_lvalue, Q q{1, 2};
     template for (auto &x : q) { x.v += 5; } add("%d ", q.a.v); add("%d ", q.b.v);)
TEST(moved_from_prvalue, template for (auto x : Q{1, 2}) { add("(%d) ", x.v); } add("| ", 0);)
TEST(reference_to_prvalue, template for (auto &&x : Q{1, 2}) { add("(%d) ", x.v); } add("| ", 0);)
TEST(const_reference_to_prvalue, template for (const auto &x : Q{1, 2}) { add("(%d) ", x.v); } add("| ", 0);)
TEST(move_only_prvalue, template for (auto x : U{1, 2}) { add("(%d) ", x.v); })
TEST(move_only_xvalue, U u{1, 2};
     template for (auto x : static_cast<U &&>(u)) { add("(%d) ", x.v); } add("%d ", u.a.v); add("%d ", u.b.v);)
TEST(tuple_lvalue, T t; template for (auto x : t) { add("(%d) ", x); })
TEST(tuple_lvalue_reference, T t; template for (auto &x : t) { x += 5; } add("%d ", t.a); add("%d ", t.b);)
TEST(tuple_prvalue, template for (auto x : T{}) { add("(%d) ", x); })
TEST(tuple_prvalue_reference, template for (auto &&x : T{}) { add("(%d) ", x); })
TEST(array, int a[2] = {1, 2}; template for (auto x : a) { a[1] = 50; add("%d ", x); })
TEST(members, int o = 7; template for (auto &&x : R{o, 2, 3}) { x++; add("%d ", x); } add("%d ", o);)
TEST(nested, Q q{1, 2}; add("| ", 0); template for (auto &x : q) { template for (auto y : Q{x.v, 3}) { add("(%d) ", y.v); } } add("| ", 0);)
TEST(leaves_early, template for (auto &&x : Q{1, 2}) { add("(%d) ", x.v); if (x.v == 1) break; } add("| ", 0);)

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
  EXPECT(copy_of_lvalue, "+1 +2 | c1 (1) -1 c2 (2) -2 | -2 -1 ");
  EXPECT(sees_changes, "+1 +2 | c1 (1) -1 c9 (9) -9 | -9 -1 ");
  EXPECT(reference_to_lvalue, "+1 +2 6 7 -7 -6 ");
  EXPECT(moved_from_prvalue, "+1 +2 m1 (1) -1 m2 (2) -2 -0 -0 | ");
  EXPECT(reference_to_prvalue, "+1 +2 (1) (2) -2 -1 | ");
  EXPECT(const_reference_to_prvalue, "+1 +2 (1) (2) -2 -1 | ");
  EXPECT(move_only_prvalue, "(1) (2) ");
  EXPECT(move_only_xvalue, "(1) (2) 0 0 ");
  EXPECT(tuple_lvalue, "L0 L1 (1) (2) ");
  EXPECT(tuple_lvalue_reference, "L0 L1 6 7 ");
  EXPECT(tuple_prvalue, "R0 R1 (1) (2) ");
  EXPECT(tuple_prvalue_reference, "R0 R1 (1) (2) ");
  EXPECT(array, "1 50 ");
  EXPECT(members, "8 3 4 8 ");
  EXPECT(nested, "+1 +2 | +1 +3 m1 (1) -1 m3 (3) -3 -0 -0 +2 +3 m2 (2) -2 m3 (3) -3 -0 -0 | -2 -1 ");
  EXPECT(leaves_early, "+1 +2 (1) -2 -1 | ");
  return Failed;
}
