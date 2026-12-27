// RUN: %clangxx -std=c++23 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++23 -O2 %s -o %t
// RUN: %t

// A lambda-expression in the declaration of the call operator of a generic
// lambda (its trailing return type) is not dependent in a specialization of it:
// the call operator of a generic lambda is a dependent context however much of
// it is substituted, and the lambda in it was deemed to depend on what was
// substituted already. The type of a call of the generic lambda stayed
// dependent, and code generation asserted ("non-canonical or dependent type in
// IR-generation").

template <class T, class U> inline constexpr bool same = false;
template <class T> inline constexpr bool same<T, T> = true;

template <class T> int two(T t) {
  // Substituted twice: the arguments of the enclosing template, then the ones of
  // the call operator.
  auto l = [](auto x) -> decltype([](auto y) { return y; }(x)) { return x; };
  return int(l(t)) * 2;
}

template <class T> int dependent(T t) {
  // The type depends on the template parameter of the enclosing function.
  auto l = []<class U>(U) -> decltype([] { return T(); }()) { return T(5); };
  return int(l(t));
}

int main() {
  // A template-head of its own, and an invented template parameter.
  auto a = []<class T>(T) -> decltype([] { return 1; }()) { return 1; };
  auto b = [](auto) -> decltype([] { return 2L; }()) { return 2; };
  static_assert(same<decltype(a(1)), int>);
  static_assert(same<decltype(a('c')), int>);
  static_assert(same<decltype(b(1)), long>);
  if (a(1) != 1 || a('c') != 1 || b(1) != 2)
    return 1;

  // The type is that of the call, whatever is passed.
  auto c = [](auto x) -> decltype([](auto y) { return y; }(x)) { return x; };
  static_assert(same<decltype(c(3)), int>);
  static_assert(same<decltype(c('a')), char>);
  static_assert(same<decltype(c(3.5)), double>);
  if (c(3) != 3 || c('a') != 'a' || c(3.5) != 3.5)
    return 2;

  // The closure type of a lambda-expression in the declaration is the type of
  // each specialization (the call operator of a specialization is declared
  // once, with a closure type of its own).
  auto d = [](auto) -> decltype([] {}) { return {}; };
  static_assert(same<decltype(d(1)), decltype(d(2))>);
  static_assert(!same<decltype(d(1)), decltype(d(2L))>);
  d(1);

  // An explicit object parameter, and a capture.
  int cap = 10;
  auto e = [cap](this auto &&self) -> decltype([&] { return cap; }()) {
    return cap;
  };
  static_assert(same<decltype(e()), int>);
  if (e() != 10)
    return 3;

  if (two(4) != 8 || dependent(3) != 5)
    return 4;
  return 0;
}
