// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A match selection expression and a match test expression are
// primary-expressions ([P2688R6] 5.1), so the postfix operators apply to them,
// as they apply to a do-expression: `match (...) -> V { ... }.v`. The match was
// returned without them, so the member access was read after the initializer
// ('no viable conversion from V', then 'expected ;'). The values are computed by
// hand.

struct V {
  int v;
  int w[2];
  constexpr int get() const { return v; }
  constexpr const V *self() const { return this; }
};

constexpr int member = match (4) -> V { case int q => V{q, {q + 1, q + 2}}; }.v;
static_assert(member == 4);
constexpr int subscript = match (4) -> V { case int q => V{q, {q + 1, q + 2}}; }.w[1];
static_assert(subscript == 6);
constexpr int call = match (7) -> V { case int q => V{q, {}}; }.get();
static_assert(call == 7);
constexpr int arrow = match (8) -> V { case int q => V{q, {}}; }.self()->v;
static_assert(arrow == 8);
constexpr int closure = match (3) { case int q => [q] { return q * 2; }; }();
static_assert(closure == 6);

// In a function, with an operator after the access.
int in_function(int x) {
  return match (x) -> V { case int q => V{q, {}}; }.v + 1;
}

// In a template: the access is part of the dependent expression.
template <class T> constexpr int in_template(T t) {
  return match (t) -> V { case int q => V{q, {}}; case _ => V{0, {}}; }.v;
}
static_assert(in_template(5) == 5);
static_assert(in_template(1.5) == 0);

// The do-expression had it.
constexpr int do_member = do { do_return V{9, {}}; }.v;
static_assert(do_member == 9);
