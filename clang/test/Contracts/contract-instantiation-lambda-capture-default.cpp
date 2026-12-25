// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A generic lambda with a capture default in the contract of a member template
// that is instantiated where no function scope is open (a static_assert, a
// namespace-scope initializer): the lambda was the outermost function scope and
// getStackIndexOfNearestEnclosingCaptureReadyLambda asserted on it.

template <class T> class Box {
public:
  template <class U> constexpr U d(const U u) noexcept
      pre([&](auto x) { return x < u; }(0)) { return u; }
};
static_assert(Box<char>{}.d(2) == 2);

// [=]
template <class T> class Copy {
public:
  template <class U> constexpr U d(const U u) noexcept
      pre([=](auto x) { return x < u; }(0)) { return u; }
};
static_assert(Copy<char>{}.d(2) == 2);

// A result name that is the argument of the lambda call, [&] and [=].
template <class T> class Res {
public:
  template <class U> constexpr U d(const U u) noexcept
      post(r : [&](auto x) { return x <= u; }(r)) { return u; }
  template <class U> constexpr U e(const U u) noexcept
      post(r : [=](auto x) { return x <= u; }(r)) { return u; }
};
static_assert(Res<char>{}.d(2) == 2);
static_assert(Res<char>{}.e(2) == 2);

// A namespace-scope initializer, and a lambda with no capture default.
template <class T> struct Init {
  template <class U> constexpr U d(const U u) noexcept
      pre([](auto x) { return x < 5; }(0)) { return u; }
};
constexpr int g = Init<long>{}.d(3);
static_assert(g == 3);

// From a function body.
constexpr int run() {
  return Box<short>{}.d(2) + Copy<short>{}.d(2) + Res<short>{}.d(2) +
         Res<short>{}.e(2);
}
static_assert(run() == 8);
