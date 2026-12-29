// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A match in the condition of a statement has a scope of its own, which is not
// the outermost block of the statement.
constexpr int f(int n) {
  if (int q = match (int q = n; q) { case _ => q; }; q > 0)
    return q;
  if (int q = match (n) { case int q => q + 10; })
    return q;
  return 0;
}
static_assert(f(3) == 3 && f(-3) == 7);

template <class T> constexpr int g(T n) {
  while (T q = match (T q = n; q) { case int q if (q > 1) => q; case _ => 5; })
    return q;
  for (int q = match (int q = 1; q + n) { case int k => k; }; match (int q = n; q) { case _ => q > 0; };)
    return q;
  switch (int q = match (int q = n; q) { case _ => q; }) { default: return q; }
}
static_assert(g(3) == 3 && g(1) == 5);

int h(int n) {
  if (int q = n) { // expected-note 2 {{previous definition is here}}
    int q = 1;     // expected-error {{redefinition of 'q'}}
    return match (int q = 1; q) { case _ => q; };
  } else {
    int q = 1;     // expected-error {{redefinition of 'q'}}
  }
  return match (int q = n; q) {
    case _ => do { int q = 1; do_return q; };
  };
}
