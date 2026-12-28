// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx -std=c++29 -c %t/a.cpp -o %t/a.o
// RUN: %clangxx -std=c++29 -c %t/b.cpp -o %t/b.o
// RUN: %clangxx %t/a.o %t/b.o -o %t/exe
// RUN: %t/exe

// Two function templates whose return types are equivalent ([temp.over.link])
// have one canonical return type, which holds the expression of the one that is
// declared first. The name of a function was made of that expression, with what
// makes no difference to the equivalence: it was another one in a translation
// unit where the other template is declared first, and the program did not
// link. What does make a difference ('if constexpr' and 'if', a static variable
// and one that is not) is a part of the type now.

//--- one.h
#define ONE(N, X) template <class T> auto one##N(T t) -> decltype(X)
ONE(1, (match (t) -> bool { case _ => requires (T a) { a + a; }; }));
ONE(2, (do { if (sizeof(T) > 1) do_return 1; else do_return 2; }));
ONE(3, (do { int q = 1; do_return q + sizeof(T); }));
ONE(4, (do { alignas(8) int q = 1; do_return q + sizeof(T); }));
ONE(5, (do { [[maybe_unused]] int q = 1; do_return sizeof(T); }));
ONE(6, (do { [[assume(sizeof(T) > 1)]]; do_return 1; }));
ONE(7, (do { T a[2] = {}; int s = 0; for (auto q : a) s += q; do_return s; }));
ONE(8, (do { const int q = 1; do_return q + sizeof(T); }));
ONE(9, (match (t) { case int x => x; case _ => 0; }));

//--- two.h
#define TWO(N, X) template <class T> auto two##N(T t) -> decltype(X)
TWO(1, (match (t) -> bool { case _ => requires (T b) { b + b; }; }));
TWO(2, (do { if constexpr (sizeof(T) > 1) do_return 1; else do_return 2; }));
TWO(3, (do { static int q = 1; do_return q + sizeof(T); }));
TWO(4, (do { alignas(16) int q = 1; do_return q + sizeof(T); }));
TWO(5, (do { int q = 1; do_return sizeof(T); }));
TWO(6, (do { [[assume(sizeof(T) > 2)]]; do_return 1; }));
TWO(7, (do { T a[2] = {}; int s = 0; for (int q : a) s += q; do_return s; }));
TWO(8, (do { constexpr int q = 1; do_return q + sizeof(T); }));
TWO(9, (match (t) { case int y => y; case _ => 0; }));

//--- a.cpp
#include "one.h"
#include "two.h"
int main() {
  bool ok = one1(1) && one2(1) == 2 && one3(1) == 3 && one4(1) == 4 &&
            one5(1) == 5 && one6(1) == 6 && one7(1) == 7 && one8(1) == 8 &&
            one9(1) == 9 && two1(1) && two2(1) == 12 && two3(1) == 13 &&
            two4(1) == 14 && two5(1) == 15 && two6(1) == 16 && two7(1) == 17 &&
            two8(1) == 18 && two9(1) == 19;
  return ok ? 0 : 1;
}

//--- b.cpp
#include "two.h"
#include "one.h"
ONE(1, (match (t) -> bool { case _ => requires (T a) { a + a; }; })) { return true; }
ONE(2, (do { if (sizeof(T) > 1) do_return 1; else do_return 2; })) { return 2; }
ONE(3, (do { int q = 1; do_return q + sizeof(T); })) { return 3; }
ONE(4, (do { alignas(8) int q = 1; do_return q + sizeof(T); })) { return 4; }
ONE(5, (do { [[maybe_unused]] int q = 1; do_return sizeof(T); })) { return 5; }
ONE(6, (do { [[assume(sizeof(T) > 1)]]; do_return 1; })) { return 6; }
ONE(7, (do { T a[2] = {}; int s = 0; for (auto q : a) s += q; do_return s; })) { return 7; }
ONE(8, (do { const int q = 1; do_return q + sizeof(T); })) { return 8; }
ONE(9, (match (t) { case int x => x; case _ => 0; })) { return 9; }
TWO(1, (match (t) -> bool { case _ => requires (T b) { b + b; }; })) { return true; }
TWO(2, (do { if constexpr (sizeof(T) > 1) do_return 1; else do_return 2; })) { return 12; }
TWO(3, (do { static int q = 1; do_return q + sizeof(T); })) { return 13; }
TWO(4, (do { alignas(16) int q = 1; do_return q + sizeof(T); })) { return 14; }
TWO(5, (do { int q = 1; do_return sizeof(T); })) { return 15; }
TWO(6, (do { [[assume(sizeof(T) > 2)]]; do_return 1; })) { return 16; }
TWO(7, (do { T a[2] = {}; int s = 0; for (int q : a) s += q; do_return s; })) { return 17; }
TWO(8, (do { constexpr int q = 1; do_return q + sizeof(T); })) { return 18; }
TWO(9, (match (t) { case int y => y; case _ => 0; })) { return 19; }
template <class T> void define() {
  one1(T()), one2(T()), one3(T()), one4(T()), one5(T()), one6(T()), one7(T()), one8(T()), one9(T());
  two1(T()), two2(T()), two3(T()), two4(T()), two5(T()), two6(T()), two7(T()), two8(T()), two9(T());
}
template void define<int>();
