// RUN: %clang_cc1 -std=c++29 -fsyntax-only -Wno-unused-value -verify %s

// A match test and a match selection are primary-expressions, also behind a
// comma.

struct A { int a; };
constexpr int calls(int, int b) { return b; }
constexpr int test(const A &s) { return (void(), match (s, case [1])); }
constexpr int selection(const A &s) { return (void(), match (s) { case [1] => 1; case _ => 0; }); }
constexpr int three(const A &s) { return (void(), match (s, case [2]), match (s, case [1])); }
constexpr int argument(const A &s) { return calls(0, (void(), match (s, case [1]))); }
constexpr int loop(A s) {
  int n = 0;
  for (int i = 0; i < 3; ++i, match (s, case [1]) ? ++n : n)
    ;
  for (int i = 0; ++s.a, match (s, case [2]); ++i, void(), match (s) { case _ => ++n; })
    ;
  return n;
}
static_assert(test({1}) == 1 && test({2}) == 0);
static_assert(selection({1}) == 1 && selection({2}) == 0);
static_assert(three({1}) == 1 && argument({1}) == 1 && argument({2}) == 0);
static_assert(loop({1}) == 4);
template <class T> constexpr int dependent(const T &s) { return (void(), match (s, case [1])); }
static_assert(dependent(A{1}) == 1);

// What is no match keeps its diagnostics.
int missing() { return 1, } // expected-error {{expected ';' after return statement}}
struct match_like {};
int declaration() { return 1, int(2); }
namespace function {
int match(const A &, int);
int call(const A &s) { return (void(), match(s, 1)); }
}
