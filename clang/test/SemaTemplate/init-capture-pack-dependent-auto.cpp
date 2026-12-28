// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// The type of an init-capture pack is the placeholder type of a pack. It was
// one type with that of a variable whose initializer is dependent, whichever
// of them was needed first: a lambda that declares such a variable was deemed
// to contain an unexpanded pack that nothing in it names, and the compiler
// asserted ("Unable to find unexpanded parameter packs").

template <class... T> constexpr int sum(T... x) { return (0 + ... + x); }

template <class... T> constexpr int in_generic_lambda(T... w) {
  return [... c = w] {
    return [](auto q) {
      auto z = q;
      return z;
    }(sum(c...));
  }();
}
static_assert(in_generic_lambda(1, 2) == 3);
static_assert(in_generic_lambda() == 0);

template <class... T> constexpr int named(T... w) {
  auto outer = [... c = w](auto r) {
    auto inner = [=](auto q) {
      auto z = q * r;
      auto &y = z;
      return y + sum(c...);
    };
    return inner(2);
  };
  return outer(3);
}
static_assert(named(1, 2) == 9);

// The other way around: the placeholder of the variable first.
template <class T> constexpr int variable_first(T w) {
  return [](auto q) {
    auto z = q;
    return z;
  }(w);
}
template <class... T> constexpr int pack_second(T... w) {
  return sum([... c = w](auto q) { return sum(c...) + q; }(w)...);
}
static_assert(variable_first(4) == 4);
static_assert(pack_second(1, 2) == 9);

#if __cplusplus >= 202400L
template <class... T> constexpr int in_expansion_statement(T... w) {
  return [... c = w] {
    int t = 0;
    template for (auto x : {1, 2}) { t += (0 + ... + c) * x; }
    return t;
  }();
}
static_assert(in_expansion_statement(1, 2) == 9);
template <class... T> constexpr int over_the_pack(T... w) {
  return [... c = w] {
    int t = 0;
    template for (auto x : {c...}) { t = t * 10 + x; }
    return t;
  }();
}
static_assert(over_the_pack(1, 2) == 12);
#endif
