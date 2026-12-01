// RUN: c-index-test -index-file %s -std=c++26 | FileCheck %s

// The expression a splice scope splices refers to declarations of its own:
// those references are indexed (they were skipped with the scope).
struct P { static constexpr int v = 1; };
constexpr auto pinfo = ^^P;
template <int N> struct S { static constexpr int w = [:pinfo:]::v + N; };
template <int N> auto g() -> decltype([:pinfo:]::v + N) { return 0; }

// CHECK: [indexEntityReference]: kind: variable | name: pinfo {{.*}}| loc: 7:{{[0-9]+}} |
// CHECK: [indexEntityReference]: kind: variable | name: pinfo {{.*}}| loc: 8:{{[0-9]+}} |
