// RUN: %clang_cc1 -std=c++29 -fcontract-evaluation-semantic=enforce -emit-llvm-only -verify %s

// As omitted-contract-is-the-first-declarations.cpp, with a do-expression, a
// match expression and a pattern in the predicate.

// expected-no-diagnostics

template <class F> constexpr bool call(F f) { return f(); }
struct P {
  int a;
  long b;
};

constexpr int leavesDo(const int q)
    pre(call(do { do_return [&] { return q > 0; }; }));
constexpr int leavesDo(const int q) { return q; }

constexpr int leavesMatch(const int q)
    pre(call(match (q) { case int x => [x] { return x > 0; }; }));
constexpr int leavesMatch(const int q) { return q; }

// The alternatives of an or-pattern bind variables of different types: the
// handler is made once for each of them.
constexpr int orPattern(const P p) pre(match (p) -> bool {
  case [0, auto v] or [auto v, 0] => v > 0;
  case _ => false;
});
constexpr int orPattern(const P p) { return 1; }

constexpr int ifCase(const P p) pre([&] {
  if (case [0, auto v] or [auto v, 0] = p) {
    return v > 0;
  }
  return false;
}());
constexpr int ifCase(const P p) { return 1; }

template <class T> constexpr int handlerClass(const T p) pre(match (p) -> bool {
  case [0, auto v] or [auto v, 0] => do {
    struct S {
      decltype(v) m;
    };
    do_return S{v}.m > 0;
  };
  case _ => false;
});
template <class T> constexpr int handlerClass(const T p) { return 1; }

template <int> struct Int;
template <auto F, auto... Args>
constexpr bool Evaluates = requires { typename Int<F(Args...)>; };

static_assert(Evaluates<leavesDo, 1> && !Evaluates<leavesDo, -1>);
static_assert(Evaluates<leavesMatch, 1> && !Evaluates<leavesMatch, -1>);
static_assert(Evaluates<orPattern, P{0, 1}> && Evaluates<orPattern, P{1, 0}> &&
              !Evaluates<orPattern, P{1, 1}>);
static_assert(Evaluates<ifCase, P{0, 1}> && Evaluates<ifCase, P{1, 0}> &&
              !Evaluates<ifCase, P{1, 1}>);
static_assert(Evaluates<handlerClass<P>, P{0, 1}> &&
              Evaluates<handlerClass<P>, P{1, 0}> &&
              !Evaluates<handlerClass<P>, P{1, 1}>);
