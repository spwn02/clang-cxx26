// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// The number of elements of a destructuring expansion statement is the
// structured binding size of the type of the range with its cv-qualifiers, the
// type that the structured binding has. It was that of the type without them.

namespace std {
using size_t = decltype(sizeof(0));
template <class T> struct tuple_size;
template <size_t I, class T> struct tuple_element;
}

struct Tuple { // Tuple-like only if it is const.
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

constexpr int in_function() {
  int r = 0;
  template for (auto x : tuple) { r = r * 10 + x; }
  template for (constexpr auto x : tuple) { r = r * 10 + x; }
  Tuple other{5}; // One member.
  template for (auto x : other) { r = r * 10 + x; }
  return r;
}
static_assert(in_function() == 34345);

template <class T> constexpr int in_template(const T &t) {
  int r = 0;
  template for (auto &&x : t) { r = r * 10 + x; }
  return r;
}
static_assert(in_template(tuple) == 34);
