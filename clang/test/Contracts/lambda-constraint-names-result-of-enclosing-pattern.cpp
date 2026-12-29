// RUN: %clang_cc1 -std=c++26 -verify %s
// RUN: %clang_cc1 -std=c++29 -verify %s
// expected-no-diagnostics

// The constraint of a lambda in a postcondition is not substituted before it is
// checked: it names the result of the first pattern. A generic lambda in a
// function template, or in another generic lambda, is instantiated more than
// once, and each of its patterns has a result name of its own.

template <class T> constexpr auto twice(const T limit) {
  return [limit](const auto x)
      post(r : [&](auto z) requires (sizeof(r) == sizeof(z)) { return r > z; }(limit)) {
    return x;
  };
}
static_assert(twice(3)(4) == 4);

template <class T> constexpr auto thrice(const T t) {
  return [](const auto y) {
    return [](const auto x)
        pre(x > 0)
        post(q : q > 1)
        post(r : [&](auto z) requires (sizeof(r) == sizeof(z)) { return r >= z; }(x)) {
      return x;
    }(y);
  }(t);
}
static_assert(thrice(4) == 4);
static_assert(thrice(4LL) == 4);

template <class T> struct Member {
  template <class U> static constexpr auto get(const U x)
      post(r : [&](auto z) requires (sizeof(r) == sizeof(z)) { return r >= z; }(x)) {
    return [](const auto y)
        post(s : [&](auto z) requires (sizeof(s) == sizeof(z)) { return s >= z; }(y)) {
      return y;
    }(x);
  }
};
static_assert(Member<char>::get(4) == 4);
