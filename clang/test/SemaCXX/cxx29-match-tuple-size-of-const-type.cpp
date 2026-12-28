// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The number of elements that a pattern compares with is the one that a
// structured binding of the subject has: std::tuple_size<const X> for a const
// subject. It was that of std::tuple_size<X>.

namespace std {
using size_t = decltype(sizeof(0));
template <class T> struct tuple_size;
template <size_t I, class T> struct tuple_element;
} // namespace std

struct X {
  int a = 1, b = 2;
  template <std::size_t I> constexpr int get() const { return I + 10; }
};
template <> struct std::tuple_size<const X> {
  static constexpr size_t value = 3;
};
template <std::size_t I> struct std::tuple_element<I, const X> {
  using type = int;
};

constexpr int constSubject(const X &x) {
  return match (x) { case [int a, int b, int c] => a + b + c; };
}
constexpr int subject(X x) {
  return match (x) { case [int a, int b] => a + b; };
}
constexpr int condition(const X x) {
  if (case auto &&[a, b, c] = x)
    return a + b + c;
  return 0;
}
template <class T> constexpr int pack(T &x) {
  return match (x) { case [auto a, auto... r] => sizeof...(r) * 100 + a; };
}

constexpr X Object;
static_assert(constSubject(Object) == 33);
static_assert(subject(X()) == 3);
static_assert(condition(Object) == 33);
static_assert(pack(Object) == 210);
static_assert([] { X x; return pack(x); }() == 101);
