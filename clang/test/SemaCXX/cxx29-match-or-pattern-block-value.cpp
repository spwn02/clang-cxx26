// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The handler of an or-pattern is instantiated for the alternative that is
// selected. The value of a do-expression or of a statement-expression in it is
// not known before if its body depends on what the pattern declares, also
// outside of a template.

template <int N> struct S { int v = N; };

constexpr int initializer(int a, int b) {
  return match (a, b) {
    case [1, const int m] || [const int m, 2] => do -> int {
      const int z = do -> int { do_return m; };
      do_return z;
    };
    case _ => 0;
  };
}
static_assert(initializer(3, 2) == 3);
static_assert(initializer(1, 5) == 5);

constexpr int subject(int a, int b) {
  return match (a, b) {
    case [1, const auto m] || [const auto m, 2] =>
      match (do -> int { do_return m; }, 1) { case [int k, 1] => k; case _ => 0; };
    case _ => 0;
  };
}
static_assert(subject(3, 2) == 3);
static_assert(subject(1, 5) == 5);

constexpr int constants() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => do -> int {
      constexpr int declaration = do -> int { int q = m; do_return q; };
      constexpr int condition = do -> int { if (m == 3) do_return 1; do_return 0; };
      constexpr int type = do -> int { using T = S<m>; do_return T().v; };
      constexpr int localClass = do -> int {
        struct L { constexpr int f() { return m; } };
        do_return L().f();
      };
      constexpr int enumerator = do -> int { enum E { e = m }; do_return e; };
      constexpr int expansion = do -> int {
        int r = 0;
        template for (constexpr int i : {1, 2}) { r += S<i * m>().v; }
        do_return r;
      };
      constexpr int nested = do -> int { do_return do -> int { do_return m; }; };
      constexpr int statement = ({ S<m>().v; });
      static_assert(S<(do -> int { int q = m; do_return q; })>().v == m);
      do_return declaration + condition + type + localClass + enumerator +
                expansion + nested + statement;
    };
    case _ => 0;
  };
}
static_assert(constants() == 3 + 1 + 3 + 3 + 3 + 9 + 3 + 3);

// The value is known if nothing in the body depends on a name that is not.
struct P { int a, b; };
int known() {
  constexpr int expansion = do -> int {
    int r = 0;
    template for (constexpr int x : {1, 2}) { r += S<x>().v; }
    do_return r;
  };
  constexpr int orPattern = do -> int {
    if (case [1, const int m] || [const int m, 2] = P{3, 2})
      do_return S<m>().v;
    do_return 0;
  };
  constexpr int match = do -> int {
    match (P{3, 2}) {
      case [1, const int m] || [const int m, 2] => { do_return S<m>().v; }
      case _ => { do_return 0; }
    }
  };
  constexpr int generic = do -> int {
    struct L {
      constexpr int f() { return [](auto z) { return z; }(3); }
    };
    do_return L().f();
  };
  constexpr int statement = ({
    template for (constexpr int x : {1, 2}) { (void)S<x>(); }
    3;
  });
  return S<expansion>().v + S<orPattern>().v + S<match>().v + S<generic>().v +
         S<statement>().v;
}
