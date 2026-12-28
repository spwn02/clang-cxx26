// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// An expansion statement over a range with a tuple-like interface is a constant
// expression as the block that [stmt.expand] describes is: the variables that
// hold the elements are declared once, in front of the instantiations.

namespace std {
using size_t = decltype(sizeof(0));
template <class T> struct tuple_size;
template <class T> struct tuple_size<const T> : tuple_size<T> {};
template <size_t I, class T> struct tuple_element;
template <size_t I, class T> struct tuple_element<I, const T> {
  using type = const typename tuple_element<I, T>::type;
};
} // namespace std

template <class A, class B> struct Pair {
  A a;
  B b;
  template <std::size_t I> constexpr auto &get() & {
    if constexpr (I == 0) return a; else return b;
  }
  template <std::size_t I> constexpr auto &get() const & {
    if constexpr (I == 0) return a; else return b;
  }
  template <std::size_t I> constexpr auto &&get() && {
    if constexpr (I == 0) return static_cast<A &&>(a);
    else return static_cast<B &&>(b);
  }
};
template <class A, class B> struct std::tuple_size<Pair<A, B>> {
  static constexpr std::size_t value = 2;
};
template <class A, class B> struct std::tuple_element<0, Pair<A, B>> {
  using type = A;
};
template <class A, class B> struct std::tuple_element<1, Pair<A, B>> {
  using type = B;
};

namespace references {
constexpr long sum(const Pair<int, long> &p) {
  long s = 0;
  template for (const auto &x : p) { s = s * 10 + x; }
  return s;
}
static_assert(sum({1, 2}) == 12);

constexpr int by_value() {
  Pair<int, int> p{1, 2};
  template for (auto x : p) { x += 10; }
  return p.a * 100 + p.b;
}
static_assert(by_value() == 102);

constexpr int written() {
  Pair<int, int> p{1, 2};
  template for (auto &x : p) { x += 10; }
  return p.a * 100 + p.b;
}
static_assert(written() == 1112);

constexpr int prvalue() {
  int s = 0;
  template for (auto &&x : Pair<int, int>{3, 4}) { s = s * 10 + ++x; }
  return s;
}
static_assert(prvalue() == 45);
} // namespace references

namespace control_flow {
constexpr int leave(const Pair<int, int> &p, int how) {
  int s = 0;
  template for (const auto &x : p) {
    if (how == 1) return x;
    if (how == 2) break;
    if (how == 3) continue;
    s = s * 10 + x;
  }
  return s;
}
static_assert(leave({7, 8}, 0) == 78);
static_assert(leave({7, 8}, 1) == 7);
static_assert(leave({7, 8}, 2) == 0);
static_assert(leave({7, 8}, 3) == 0);

constexpr int in_loop() {
  int s = 0;
  for (int i = 1; i != 4; ++i) {
    Pair<int, int> p{i, 2 * i};
    template for (auto &x : p) { s += x; }
  }
  return s;
}
static_assert(in_loop() == 18);
} // namespace control_flow

// Rules that hold rules: the function that is called for an element has an
// expansion statement of its own.
namespace nested {
struct Positive {
  consteval bool check(int v) const { return v > 0; }
};
struct Even {
  consteval bool check(int v) const { return v % 2 == 0; }
};
template <class T> concept Rule = requires(const T &rule) { rule.check(1); };
template <Rule A, Rule B> struct All {
  Pair<A, B> children;
  consteval bool check(int v) const {
    template for (const Rule auto &rule : children) {
      const bool result = rule.check(v);
      if (!result)
        return [&] { return rule.check(v); }();
    }
    return true;
  }
};
constexpr All<All<Positive, Even>, Even> rules{};
static_assert(rules.check(4));
static_assert(!rules.check(3));
static_assert(!rules.check(-4));

constexpr int twice(const Pair<Pair<int, int>, Pair<int, int>> &p) {
  int s = 0;
  template for (const auto &inner : p) {
    template for (const auto &x : inner) { s = s * 10 + x; }
  }
  return s;
}
static_assert(twice({{1, 2}, {3, 4}}) == 1234);
} // namespace nested

// 'get' that returns an object: it is called once for each element, and the
// objects live until the end of the statement.
namespace lifetime {
struct Log { int calls = 0, live = 0; };
struct Object {
  Log &log;
  int value;
  constexpr Object(Log &log, int value) : log(log), value(value) { ++log.live; }
  Object(const Object &) = delete;
  constexpr ~Object() { --log.live; }
};
struct Maker {
  Log &log;
  template <std::size_t I> constexpr Object get() const {
    ++log.calls;
    return Object(log, I + 1);
  }
};
} // namespace lifetime
template <> struct std::tuple_size<lifetime::Maker> {
  static constexpr std::size_t value = 3;
};
template <std::size_t I> struct std::tuple_element<I, lifetime::Maker> {
  using type = lifetime::Object;
};
namespace lifetime {
constexpr int f() {
  Log log;
  int s = 0;
  template for (const auto &x : Maker{log}) {
    s = s * 10 + x.value;
    if (log.live != 3 || log.calls != 3)
      return -1;
  }
  return log.live == 0 && log.calls == 3 ? s : -2;
}
static_assert(f() == 123);

constexpr int returned(Log &log) {
  template for (const auto &x : Maker{log}) {
    if (x.value == 2)
      return x.value;
  }
  return 0;
}
constexpr bool g() {
  Log log;
  return returned(log) == 2 && log.live == 0;
}
static_assert(g());

// So does what the init-statement declares, however the statement is left.
constexpr int left(Log &log, int how) {
  template for (Object o(log, 5); auto x : {1, 2}) {
    if (how == 1) return x + o.value;
    if (how == 2) break;
    if (how == 3) continue;
  }
  return log.live;
}
constexpr int h(int how) {
  Log log;
  const int result = left(log, how);
  return result * 10 + log.live;
}
static_assert(h(0) == 0);
static_assert(h(1) == 60);
static_assert(h(2) == 0);
static_assert(h(3) == 0);
} // namespace lifetime

// A range that is not constant is what the message is about.
namespace not_constant {
struct Partly {
  int a;
  template <std::size_t I> constexpr const int &get() const {
    if (I == 1)
      throw 1; // expected-note {{exception thrown here was not caught within the constant expression}}
    return a;
  }
};
} // namespace not_constant
template <> struct std::tuple_size<not_constant::Partly> {
  static constexpr std::size_t value = 2;
};
template <std::size_t I> struct std::tuple_element<I, not_constant::Partly> {
  using type = const int;
};
namespace not_constant {
constexpr int h() {
  template for (const auto &x : Partly{5}) { return x; } // expected-note {{in call to}}
  return 0;
}
static_assert(h() == 5); // expected-error {{static assertion expression is not an integral constant expression}} \
                         // expected-note {{in call to 'h()'}}
} // namespace not_constant
