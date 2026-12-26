// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The name of a variable that a lambda with an explicit object parameter
// captures by copy is a dependent expression in the compound-statement of the
// lambda ([temp.dep.expr]p3): there it is a member of the closure type. In the
// declaration of the call operator it names the variable, and a decltype formed
// from it there is not dependent. Substituting into the declaration when the
// call operator is first used made the shared name dependent after the decltype
// had been formed, and a type that is not dependent had an operand that is: its
// size, asked for by the comparison of a call, never ended.

template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

int copy() {
  int cap = 10;
  auto l = [cap](this auto &&self) -> decltype(cap) { return cap; };
  auto x = l();
  static_assert(same<decltype(x), int>);
  static_assert(same<decltype(l()), int>);
  const auto c = l;
  static_assert(same<decltype(c()), int>);
  return l() == 10 && x == 10;
}

int copy_default() {
  int cap = 10;
  auto l = [=](this auto &&self) -> decltype(cap) { return cap; };
  auto x = l();
  static_assert(same<decltype(x), int>);
  return l() == 10 && x == 10;
}

int by_reference() {
  int cap = 10;
  auto l = [&cap](this auto &&self) -> decltype(cap) { return cap; };
  auto x = l();
  static_assert(same<decltype(x), int>);
  return l() == 10 && x == 10;
}

// The other declaration parts of the call operator.
int other_parts() {
  int cap = 10;
  auto a = [cap](this auto &&self) noexcept(noexcept(decltype(cap){})) { return cap; };
  auto b = [cap](this auto &&self) -> decltype(cap + 1) { return cap; };
  auto c = [cap](this auto &&self) -> decltype(sizeof(cap)) { return cap; };
  auto d = [cap](this auto &&self) -> decltype((cap)) { return cap; };
  static_assert(noexcept(a()));
  static_assert(same<decltype(b()), int>);
  static_assert(same<decltype(c()), decltype(sizeof(0))>);
  static_assert(same<decltype(d()), int &>);
  return a() == 10 && b() == 10 && c() == 10 && d() == 10;
}

// In a template, where the lambda is substituted too.
template <class T> int in_template(T t) {
  auto l = [t](this auto &&self) -> decltype(t) { return t; };
  auto x = l();
  static_assert(same<decltype(x), T>);
  return l() == t && x == t;
}
int use_template() { return in_template(10) + in_template(10L); }

// A lambda in the body of a lambda that captures the same variable.
int nested() {
  int cap = 10;
  auto outer = [cap](this auto &&self) {
    auto inner = [cap](this auto &&s) -> decltype(cap) { return cap; };
    auto x = inner();
    static_assert(same<decltype(x), int>);
    return inner() == cap && x == 10;
  };
  return outer();
}
