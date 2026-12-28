// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// [stmt.expand]p5: the variable of a destructuring expansion statement is
// initialized with the name of a structured binding for an lvalue range, and
// with static_cast<decltype(u) &&>(u) otherwise. The initializer was the
// expression that the binding stands for, which has another decltype.

namespace std {
using size_t = decltype(sizeof(0));
template <class T> struct tuple_size;
template <class T>
  requires requires { tuple_size<T>::value; }
struct tuple_size<const T> : tuple_size<T> {};
template <size_t I, class T> struct tuple_element;
template <size_t I, class T> struct tuple_element<I, const T> {
  using type = const typename tuple_element<I, T>::type;
};
}

struct Agg { int a; const int b; };
struct Bits { int a : 5; const int b : 5; };

struct Tuple { // Returns its elements by value.
  int a = 1, b = 2;
  template <std::size_t I> constexpr int get() const { return I ? b : a; }
};
template <> struct std::tuple_size<Tuple> {
  static constexpr size_t value = 2;
};
template <std::size_t I> struct std::tuple_element<I, Tuple> {
  using type = int;
};

template <class A, class B> struct Same {
  static constexpr bool value = false;
};
template <class A> struct Same<A, A> { static constexpr bool value = true; };

// The types of the two variables, for decltype(auto).
template <class First, class Second, class Range>
constexpr bool check(Range &&range) {
  int n = 0;
  bool ok = true;
  template for (decltype(auto) x : static_cast<Range &&>(range)) {
    if (n++ == 0)
      ok &= Same<decltype(x), First>::value;
    else
      ok &= Same<decltype(x), Second>::value;
  }
  return ok && n == 2;
}

constexpr bool lvalues() {
  Agg agg{1, 2};
  Bits bits{1, 2};
  Tuple tuple;
  // decltype of the name of a binding is its referenced type.
  return check<int, const int>(agg) && check<int, const int>(bits) &&
         check<int, int>(tuple);
}
static_assert(lvalues());

constexpr bool xvalues() {
  return check<int &&, const int &&>(Agg{1, 2}) &&
         check<int &&, const int &&>(Bits{1, 2}) &&
         check<int &&, int &&>(Tuple{});
}
static_assert(xvalues());

// Not in a template.
constexpr int values() {
  int r = 0;
  Agg agg{1, 2};
  template for (decltype(auto) x : agg) {
    static_assert(Same<decltype(x), int>::value ||
                  Same<decltype(x), const int>::value);
    r = r * 10 + x;
  }
  template for (decltype(auto) x : Tuple{3, 4}) {
    static_assert(Same<decltype(x), int &&>::value);
    r = r * 10 + x;
  }
  template for (decltype(auto) x : static_cast<const Bits &&>(Bits{5, 6})) {
    static_assert(Same<decltype(x), const int &&>::value);
    r = r * 10 + x;
  }
  return r;
}
static_assert(values() == 123456);

// A copy, and not the element of the range.
constexpr int copies() {
  struct { int a, b; } agg{1, 2};
  template for (decltype(auto) x : agg) { x += 10; }
  return agg.a * 10 + agg.b;
}
static_assert(copies() == 12);
