// RUN: %clang_cc1 -std=c++29 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s

// A pack in a decomposition pattern is expanded when the match is checked. The
// match does not depend on it then, also if the pattern is in parentheses.

struct A { int a, b; };

constexpr int paren(const A &s) { return match (s) { case ([1, auto&&... r]) => (r + ... + 10); case _ => 2; }; }
constexpr int nested(const A &s) { return match (s) { case (([1, auto&&... r])) => (r + ... + 10); case _ => 2; }; }
constexpr int alternatives(const A &s) { return match (s) { case ([0, auto&&... r] or [1, auto&&... r]) => (r + ... + 10); case _ => 2; }; }
constexpr int wildcards(const A &s) { return match (s) { case ([1, ...]) => 1; case _ => 2; }; }
constexpr bool test(const A &s) { return match (s, case ([1, auto&&... r]) if ((r + ...) == 7)); }
constexpr int condition(const A &s) {
  if (case ([1, auto&&... r]) = s)
    return (r + ... + 10);
  return 2;
}
constexpr int statement(const A &s) {
  match (s) {
    case ([1, auto&&... r]) => return (r + ... + 10);
    case _ => return 2;
  }
}
template <class T> constexpr int dependent(const T &s) { return match (s) { case ([1, auto&&... r]) => (r + ... + 10); case _ => 2; }; }

constexpr bool check() {
  for (int f = 0; f != 2; ++f) {
    A s{f, 7};
    int expected = f ? 17 : 2;
    if (paren(s) != expected || nested(s) != expected || condition(s) != expected || statement(s) != expected || dependent(s) != expected)
      return false;
    if (alternatives(s) != 17 || wildcards(s) != (f ? 1 : 2) || test(s) != (f == 1))
      return false;
  }
  return true;
}
static_assert(check());

// CHECK: define {{.*}} @_Z3runRK1A
int run(const A &s) { return paren(s) + nested(s) + alternatives(s) + wildcards(s) + test(s) + condition(s) + statement(s) + dependent(s); }
// CHECK-DAG: define {{.*}} @_Z5parenRK1A
// CHECK-DAG: define {{.*}} @_Z12alternativesRK1A
// CHECK-DAG: define {{.*}} @_Z4testRK1A
// CHECK-DAG: define {{.*}} @_Z9conditionRK1A
