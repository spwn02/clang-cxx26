// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// [class.temporary]p8, p9: the temporaries of the range of an expansion
// statement live as long as the reference that it initializes, and those of an
// element of an expansion-init-list as long as the variable. They were
// destroyed in front of the body, which is not a constant expression.

struct Temp {
  int v;
  constexpr Temp(int v) : v(v) {}
  constexpr ~Temp() { v = 9; }
};
struct View { const int &a; int b; };
constexpr View view(const Temp &t) { return {t.v, 2}; }
struct Whole {
  Temp t;
  View w;
  constexpr Whole(int v) : t(v), w{t.v, 2} {}
  constexpr const View &ref() const { return w; }
};

struct Iterator { // Returns a reference to its own member.
  int i;
  constexpr Iterator(int i) : i(i) {}
  constexpr ~Iterator() { i = 9; }
  constexpr Iterator operator+(long n) const { return i + (int)n; }
  constexpr long operator-(const Iterator &o) const { return i - o.i; }
  constexpr const int &operator*() const { return i; }
  constexpr Iterator &operator++() {
    ++i;
    return *this;
  }
  constexpr bool operator==(const Iterator &o) const { return i == o.i; }
};
struct Range {
  Temp t;
  constexpr Range(int v) : t(v) {}
  constexpr Iterator begin() const { return 1; }
  constexpr Iterator end() const { return 3; }
  constexpr const Range &self() const { return *this; }
};
constexpr int value(const Temp &t) { return t.v; }
constexpr const int &ref(const Temp &t) { return t.v; }

constexpr int destructuring() {
  int r = 0;
  template for (auto x : view(Temp(1))) { r = r * 10 + x; }
  template for (const auto &x : Whole(3).ref()) { r = r * 10 + x; }
  template for (auto &&x : (Temp(7), true ? view(Temp(4)) : view(Temp(5)))) {
    r = r * 10 + x;
  }
  return r;
}
static_assert(destructuring() == 123242);

template <class T> constexpr int in_template(T one) {
  int r = 0;
  template for (auto x : view(T(one))) { r = r * 10 + x; }
  template for (auto x : view(Temp(3))) { // Not dependent.
    r = r * 10 + x;
  }
  [&](auto four) {
    template for (auto x : view(T(four))) { r = r * 10 + x; }
  }(4);
  return r;
}
static_assert(in_template(Temp(1)) == 123242);

constexpr int nested() {
  int r = 0;
  template for (auto x : view(Temp(1))) {
    template for (auto y : view(Temp(x + 2))) { r = r * 10 + x * y; }
  }
  return r;
}
static_assert(nested() == 3284);

constexpr int iterating() {
  int r = 0;
  template for (const auto &x : Range(1).self()) { r = r * 10 + x; }
  return r;
}
static_assert(iterating() == 12);

// The iterators that the number of elements is computed from have a
// destructor.
template <class T> constexpr int size_in_template() {
  int r = 0;
  template for (auto x : Range(1)) { r = r * 10 + x; }
  return r;
}
static_assert(size_in_template<int>() == 12);

constexpr int enumerating() {
  int r = 0;
  template for (const auto &x : {ref(Temp(1)), value(Temp(2)), Temp(3).v}) {
    r = r * 10 + x;
  }
  return r;
}
static_assert(enumerating() == 123);
