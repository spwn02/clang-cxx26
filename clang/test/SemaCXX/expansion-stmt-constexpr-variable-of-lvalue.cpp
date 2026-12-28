// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// The structured binding of a destructuring expansion statement with a
// constexpr variable is `auto &&` too ([stmt.expand]p5). It was that of the
// expansion variable: a range that cannot be copied was copied for one that is
// not a reference, a prvalue was bound to a reference that is not const, and
// what get returns by value was read after its end.

namespace std {
using size_t = decltype(sizeof(0));
template <class T> struct tuple_size;
template <size_t I, class T> struct tuple_element;
}

struct NoCopy {
  int v;
  constexpr NoCopy(int v) : v(v) {}
  NoCopy(const NoCopy &) = delete;
  constexpr operator int() const { return v; }
};
struct Two { NoCopy a, b; };
static constexpr Two two{1, 2};

constexpr int not_copied() {
  int r = 0;
  template for (constexpr int x : two) {
    char size[x];
    r = r * 10 + sizeof(size);
  }
  return r;
}
static_assert(not_copied() == 12);

constexpr bool names_the_element() {
  const NoCopy *wanted[] = {&two.a, &two.b};
  int n = 0;
  bool ok = true;
  template for (constexpr auto &x : two) { ok &= &x == wanted[n++]; }
  return ok && n == 2;
}
static_assert(names_the_element());

struct Tuple { // Returns its elements by value.
  int first;
  template <std::size_t I> constexpr int get() const { return first + (int)I; }
};
template <> struct std::tuple_size<const Tuple> {
  static constexpr size_t value = 2;
};
template <std::size_t I> struct std::tuple_element<I, const Tuple> {
  using type = const int;
};
static constexpr Tuple tuple{3};

constexpr int by_value() {
  int r = 0;
  template for (constexpr auto x : tuple) {
    char size[x];
    r = r * 10 + sizeof(size);
  }
  return r;
}
static_assert(by_value() == 34);

template <class T> constexpr int in_template() {
  int r = 0;
  template for (constexpr T x : tuple) {
    char size[x];
    r = r * 10 + sizeof(size);
  }
  return r;
}
static_assert(in_template<int>() == 34);

struct Aggregate { int a, b; };
int reference_to_prvalue() {
  int r = 0;
  template for (constexpr const auto &x : Aggregate{5, 6}) { r = r * 10 + x; }
  return r;
}
