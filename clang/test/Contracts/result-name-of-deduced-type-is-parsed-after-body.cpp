// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The type of the result name of a function with a deduced return type is known
// after the body: the specifier is parsed then, once. (It was parsed with a
// placeholder and made again, and what had been specialized for the closure
// type of a lambda in it was the one for the first type.)

template <class F> constexpr bool call(F f) { return f(); }
template <class F> struct Enumerator {
  enum { size = sizeof(F) };
};
template <class F> struct Function {
  static constexpr int get() { return sizeof(F); }
};
template <class F> constexpr int Variable = sizeof(F);
template <class F> struct Friend {
  F f;
  friend constexpr bool test(const Friend &w) { return w.f(); }
};

constexpr auto enumerator(const int q) post(r : [&] {
  auto l = [&] { return r; };
  return Enumerator<decltype(l)>::size == sizeof(l) && l() > 0;
}()) {
  return q;
}
static_assert(enumerator(1) == 1);

constexpr auto function(const int q) post(r : [&] {
  auto l = [&] { return r; };
  return Function<decltype(l)>::get() == sizeof(l) && l() > 0;
}()) {
  return q;
}
static_assert(function(1) == 1);

constexpr auto variable(const int q) post(r : [&] {
  auto l = [&] { return r; };
  return Variable<decltype(l)> == sizeof(l) && l() > 0;
}()) {
  return q;
}
static_assert(variable(1) == 1);

constexpr auto friendOfClass(const int q)
    post(r : test(Friend{[&] { return r > 0; }})) {
  return q;
}
static_assert(friendOfClass(1) == 1);

// The order of the contracts, and each of the ways to write such a function.
struct S {
  int m = 0;
  constexpr auto member(const int q) const
      pre(q > m) post(r : r > m && call([&] { return r > m; })) {
    return q;
  }
  constexpr auto &reference() post(r : &r == &m) { return m; }
  friend constexpr auto friendFunction(const S s, const int q)
      post(r : r > s.m) {
    return q;
  }
};
static_assert(S().member(1) == 1 && friendFunction(S(), 1) == 1);
constexpr auto lambda = [](const int q) post(r : r > 0) { return q; };
static_assert(lambda(1) == 1);
constexpr auto handled(const int q) pre(q > -5) post(r : r > 0) try {
  return q;
} catch (...) {
  return 1;
}
static_assert(handled(1) == 1);
template <class T> constexpr auto inTemplate(const T q)
    post(r : call([&] { return r > 0; })) {
  return q;
}
static_assert(inTemplate(1) == 1 && inTemplate(1L) == 1);

// The names of the body are not declared in the specifier.
auto bodyName(int) post(r : x > 0) { // expected-error {{use of undeclared identifier 'x'}}
  int x = 1;
  return x;
}

// An error in the specifier is told once.
auto wrongMember(const int q) post(r : r.foo) { // expected-error {{member reference base type 'const int' is not a structure or union}}
  return q;
}
auto noCapture(const int q) {
  int c = 0;
  return [](const int q) post(r : r > c) { return q; }(q) + c;
  // expected-error@-1 {{variable 'c' cannot be implicitly captured in a lambda with no capture-default specified}}
  // expected-note@-3 {{'c' declared here}}
  // expected-note@-3 {{lambda expression begins here}}
  // expected-note@-4 2 {{capture 'c' by}}
  // expected-note@-5 2 {{default capture by}}
}
auto nothing(int) post(r : true) {} // expected-error {{result name 'r' cannot be used with a void return type}}
auto declared(const int q) post(r : r > 0);
// expected-error@-1 {{postcondition with result name 'r' cannot appear on a function declaration with deduced return type unless it is a definition}}
// expected-note@-2 {{function return type declared here}}
