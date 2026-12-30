// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The states of a type can be constants. The example of a missing case has the
// name of the constant, or its value.

namespace std {
template <class T> struct alternative_traits;
struct alternative_info {
  decltype(^^int) info = {};
  bool empty = false;
  consteval alternative_info(decltype(^^int) info = {}, bool empty = false) : info(info), empty(empty) {}
};
}

namespace n {
struct Order {
  int v;
  static const Order less, equal;
  friend constexpr bool operator==(Order, Order) = default;
};
inline constexpr Order Order::less{-1};
inline constexpr Order Order::equal{0};
}
template <> struct std::alternative_traits<n::Order> {
  static constexpr alternative_info alternatives[] = {^^n::Order::less, ^^n::Order::equal};
  static constexpr bool has_residual_states = false;
  static constexpr unsigned index(n::Order o) noexcept { return o.v + 1; }
};

int missing_equal(n::Order o) { return match (o) { case n::Order::less => 1; }; } // expected-error {{missing case: n::Order::equal}}
int missing_less(n::Order o) { return match (o) { case n::Order::equal => 1; }; } // expected-error {{missing case: n::Order::less}}
int complete(n::Order o) { return match (o) { case n::Order::less => 1; case n::Order::equal => 2; }; }
struct Pair { n::Order a; bool b; };
int member(const Pair &p) { return match (p) { case [n::Order::less, _] => 1; case [_, true] => 2; }; } // expected-error {{missing case: [n::Order::equal, false]}}
