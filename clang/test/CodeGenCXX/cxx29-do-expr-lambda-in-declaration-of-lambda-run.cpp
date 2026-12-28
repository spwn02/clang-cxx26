// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=quick_enforce -O0 %s -o %t0
// RUN: %t0
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=quick_enforce -O2 %s -o %t2
// RUN: %t2

// A lambda in the body of a do-expression in the declaration of a lambda (or of
// a function template) captures the parameters of it, wherever the declaration
// has the do-expression. The closure type holds them (a generic lambda with a
// capture-default had no member for one), and it depends on the template that
// the declaration is of until that is instantiated: a call of a generic lambda
// was resolved before, and deduced nothing for its own parameters.

#define SIZE(CAPTURE, PARAMETERS)                                              \
  do {                                                                         \
    auto k = CAPTURE PARAMETERS { return a + 1L; };                            \
    do_return (char (*)[sizeof(k)]) nullptr;                                   \
  }
#define EXPAND(CAPTURE)                                                        \
  do {                                                                         \
    template for (auto e : {1, 2}) {                                           \
      do_return CAPTURE(auto y) { return a + y; }(1L);                         \
    }                                                                          \
    do_return 0L;                                                              \
  }
#define CALL(CAPTURE)                                                          \
  do {                                                                         \
    auto k = CAPTURE(auto y) { return a + y; };                                \
    do_return k(1L);                                                           \
  }

template <class T> auto t1(T a) -> decltype(SIZE([=], (auto y))) { return nullptr; }
template <class T> auto t2(T a) -> decltype(SIZE([&], ())) { return nullptr; }
template <class T> auto t3(T a) noexcept(sizeof(EXPAND([=])) == 8) -> long { return a; }
template <class T> auto t4(T a) -> long pre(sizeof(EXPAND([a])) == 8) { return a; }
template <class T> auto t5(T a) -> long requires(sizeof(EXPAND([&a])) == 8) { return a; }
auto f1(int a) -> decltype(SIZE([=], (auto y))) { return nullptr; }
auto f2(auto a) -> long pre(sizeof(EXPAND([=])) == 8) { return a; }

struct S {
  int v;
  template <class T> auto m(T a) const noexcept(sizeof(EXPAND([=])) == 8) -> long { return a; }
  template <class T> auto r(T a) const -> long requires(sizeof(do {
    template for (auto e : {1, 2}) {
      auto k = [this, a](auto y) { return v + a + y; };
      do_return k(1L);
    }
    do_return 0L;
  }) == 8) { return a + v; }
};
template <class T> struct C {
  auto s(T a) -> decltype(SIZE([=], (auto y))) { return nullptr; }
  template <class U> auto m(U a) -> decltype(EXPAND([a])) { return a; }
};

template <class T> int in_template(T p) {
  auto l1 = [](auto a) -> decltype(EXPAND([&a])) { return a; };
  auto l2 = [](auto a) noexcept(sizeof(CALL([a])) == 8) -> long { return a; };
  auto l3 = [](auto a) -> long pre(sizeof(CALL([&a])) == 8) { return a; };
  auto l4 = [](auto a) -> long requires(sizeof(CALL([a])) == 8) { return a; };
  auto l5 = [](auto o) {
    return [](auto a) -> long pre(sizeof(EXPAND([&])) == 8) { return a; };
  };
  static_assert(__is_same(decltype(l1(p)), long) && noexcept(l2(p)));
  return l1(p) + l2(p) + l3(p) + l4(p) + l5(1)(p);
}
template <class T> auto nested(T t) -> decltype(do {
  auto l = [t](auto a) -> long requires(sizeof(CALL([a])) == 8) { return a; };
  do_return l(t);
}) {
  return t;
}

int main() {
  static_assert(sizeof(*t1(1)) == sizeof(int) && sizeof(*t1('a')) == 1);
  static_assert(sizeof(*t2('a')) == sizeof(void *));
  static_assert(sizeof(*f1(1)) == sizeof(int));
  static_assert(sizeof(*C<char>().s('a')) == 1);
  static_assert(noexcept(t3(1)) && noexcept(S().m(1)));
  static_assert(__is_same(decltype(C<int>().m(1)), long));
  static_assert(__is_same(decltype(nested(1)), long));
  if (t3(1) + t4(2) + t5(3) + f2(4) != 10)
    return 1;
  if (S{5}.m(1) != 1 || S{5}.r(1) != 6 || C<int>().m(7) != 7)
    return 2;
  if (in_template(3) != 15 || nested(4) != 4)
    return 3;
}
