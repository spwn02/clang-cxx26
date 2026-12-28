// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// An expansion statement whose range is not dependent is expanded where it is
// written. In the handler of a case condition or of an arm, its body can name
// the pack that the pattern declares, which has no elements until the handler
// is made for them: the compiler asserted ("declaration not instantiated in
// this scope"), also outside of templates.

struct None {};
struct Two { int a, b; };
struct Three { int a; long b; char c; };

template <class T> constexpr int case_in_template(T w) {
  if (case [auto... r] = w) {
    int t = 0;
    template for (auto x : {1, 10}) { t += (0 + ... + r) * x; }
    return t;
  }
  return -1;
}
static_assert(case_in_template(Two{1, 2}) == 33);
static_assert(case_in_template(Three{1, 2, 3}) == 66);
static_assert(case_in_template(None{}) == 0);

constexpr int case_in_function(Three w) {
  if (case [auto... r] = w) {
    int t = 0;
    template for (auto x : {1, 10}) { t += (0 + ... + (int)r) * x + (int)sizeof...(r); }
    return t;
  }
  return -1;
}
static_assert(case_in_function({1, 2, 3}) == 72);

template <class T> constexpr int arms(T w) {
  match (w) {
    case [1, auto... r] => {
      int t = 0;
      template for (auto x : {1, 10}) { t += (0 + ... + r) * x; }
      return t;
    }
    case [auto... r] => { return (100 + ... + r); }
  }
  return -1;
}
static_assert(arms(Two{1, 5}) == 55);
static_assert(arms(Two{2, 5}) == 107);

constexpr int in_do_expression(Two w) {
  return match (w) -> int {
    case [auto... r] => do -> int {
      int t = 0;
      template for (constexpr auto x : {1, 2}) { t += (0 + ... + (r * x)); }
      do_return t;
    };
  };
}
static_assert(in_do_expression({3, 4}) == 21);

template <class T> constexpr int in_lambda(T w) {
  if (case [auto... r] = w) {
    return [&] {
      int t = 0;
      template for (auto x : {1, 2}) {
        t += [&](auto... q) { return (0 + ... + (q * x)); }(r...);
      }
      return t;
    }();
  }
  return -1;
}
static_assert(in_lambda(Two{3, 4}) == 21);

constexpr int nested(Two w) {
  if (case [auto... r] = w) {
    int t = 0;
    template for (auto x : {1, 2}) {
      template for (auto y : {1, 3}) { t += (0 + ... + (r * x * y)); }
    }
    return t;
  }
  return -1;
}
static_assert(nested({1, 2}) == 36);

constexpr int by_reference(Two w) {
  if (case [auto &...r] = w) {
    template for (auto x : {1, 2}) { ((r += x), ...); }
  }
  return w.a * 100 + w.b;
}
static_assert(by_reference({1, 2}) == 405);

template <int... Ns> int nothing_expands(Two w) {
  return match (w) -> int {
    case [auto... r] => do -> int {
      int t = 0;
      template for (auto x : {1}) { t += r; } // expected-error {{expression contains unexpanded parameter pack 'r'}}
      do_return t;
    };
  };
}
