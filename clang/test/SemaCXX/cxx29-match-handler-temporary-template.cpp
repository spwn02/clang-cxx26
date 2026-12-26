// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// The handler of a match is converted to the result type of the match, and the
// temporaries of the handler live to the end of that conversion: the value of a
// member of a temporary is read before the temporary is destroyed. In a
// template the handler was a full-expression of its own, so the temporary was
// gone when the conversion read it ("read of object outside its lifetime"),
// while the same match outside a template, or the member of a parenthesized
// temporary, was fine.

struct Tup {
  int n = 2;
  constexpr int get() const { return n; }
};

constexpr int plain(int n) { return match (n) { case _ => Tup{}.n; }; }
static_assert(plain(0) == 2);

template <class T> constexpr int member(int n) {
  return match (n) { case _ => Tup{}.n; };
}
static_assert(member<int>(0) == 2);

template <class T> constexpr int paren(int n) {
  return match (n) { case _ => (Tup{}).n + 0; };
}
static_assert(paren<int>(0) == 2);

// A conversion of the member to another type of the result.
template <class T> constexpr long wide(int n) {
  return match (n) { case _ => Tup{}.n; };
}
static_assert(wide<int>(0) == 2);

template <class T> constexpr T dependent(int n) {
  return match (n) { case _ => Tup{}.n; };
}
static_assert(dependent<long>(0) == 2);

// A deduced result type, an explicit one, several cases, and a guard.
template <class T> constexpr auto deduced(int n) {
  return match (n) { case 0 => Tup{}.n; case _ => 5; };
}
static_assert(deduced<int>(0) == 2);
static_assert(deduced<int>(1) == 5);

template <class T> constexpr int explicit_type(int n) {
  return match (n) -> int { case 0 => Tup{}.n; case _ => 5; };
}
static_assert(explicit_type<int>(0) == 2);

template <class T> constexpr int guarded(int n) {
  return match (n) { case int k if (k < 3) => Tup{}.n + k; case _ => Tup{}.n; };
}
static_assert(guarded<int>(1) == 3);
static_assert(guarded<int>(7) == 2);

// Other reads of a temporary: a call, a subscript, a nested match, a handler
// that is a conditional.
template <class T> constexpr int call(int n) {
  return match (n) { case _ => Tup{}.get(); };
}
static_assert(call<int>(0) == 2);

struct Arr { int a[3] = {4, 5, 6}; };
template <class T> constexpr int subscript(int n) {
  return match (n) { case _ => Arr{}.a[1]; };
}
static_assert(subscript<int>(0) == 5);

template <class T> constexpr int nested(int n) {
  return match (n) { case _ => match (n) { case _ => Tup{}.n; }; };
}
static_assert(nested<int>(0) == 2);

template <class T> constexpr int conditional(int n) {
  return match (n) { case _ => n ? Tup{}.n : 9; };
}
static_assert(conditional<int>(1) == 2);
static_assert(conditional<int>(0) == 9);

// A class-type member is copied while the temporary is alive.
struct Wrap { int v; constexpr Wrap(int x) : v(x) {} };
struct Holder { Wrap w; constexpr Holder(int x) : w(x) {} };
template <class T> constexpr int copied(int n) {
  Wrap w = match (n) { case _ => Holder{n + 4}.w; };
  return w.v;
}
static_assert(copied<int>(1) == 5);

// A generic lambda, and a lambda in a template.
constexpr auto generic = [](auto n) { return match (n) { case _ => Tup{}.n; }; };
static_assert(generic(0) == 2);
template <class T> constexpr int in_lambda(int n) {
  return [](int k) { return match (k) { case _ => Tup{}.n; }; }(n);
}
static_assert(in_lambda<int>(0) == 2);

// A match statement discards the value of its handler.
template <class T> constexpr int statement(int n) {
  int r = 0;
  match (n) { case _ => r = Tup{}.n; }
  return r;
}
static_assert(statement<int>(0) == 2);

// The handler that is a block of a match statement.
template <class T> constexpr int block(int n) {
  int r = 0;
  match (n) { case 0 => { r = Tup{}.n; } case _ => { r = 5; } }
  return r;
}
static_assert(block<int>(0) == 2);
static_assert(block<int>(1) == 5);

// The handler of a case condition.
template <class T> constexpr int condition(int n) {
  if (case int k = n) return Tup{}.n + k;
  return 0;
}
static_assert(condition<int>(1) == 3);
