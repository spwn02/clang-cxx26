// RUN: %clangxx -std=c++26 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++26 -O2 %s -o %t
// RUN: %t
// RUN: %clang_cc1 -std=c++26 -emit-pch -x c++-header -o %t.pch %s
// RUN: %clang_cc1 -std=c++26 -include-pch %t.pch -fsyntax-only -verify %s

// [stmt.expand]p5: `auto begin = begin-expr;` is in front of the instantiations
// of an iterating expansion statement. Each instantiation called begin again.

#ifndef HEADER
#define HEADER
inline int Calls = 0;

// Only the instantiation of a member defines what it calls.
template <class T> constexpr T one() { return 1; }
template <class T> struct Iterator {
  T i;
  constexpr Iterator operator+(long n) const { return {T(i + n)}; }
  constexpr long operator-(Iterator o) const { return i - o.i; }
  constexpr T operator*() const { return i; }
  constexpr Iterator &operator++() {
    ++i;
    return *this;
  }
  constexpr bool operator==(const Iterator &) const = default;
};
template <class T, int N> struct Range {
  constexpr Iterator<T> begin() const {
    if !consteval {
      ++Calls;
    }
    return {one<T>()};
  }
  constexpr Iterator<T> end() const { return {1 + N}; }
};

inline int in_function() {
  int r = 0;
  template for (auto x : Range<int, 3>()) { r = r * 10 + x; }
  return r;
}
template <class T> int in_template() {
  int r = 0;
  template for (auto x : Range<T, 3>()) { r = r * 10 + x; }
  return r;
}
inline int no_element() {
  Range<long, 0> range;
  int r = 0;
  template for (auto x : range) { r = 1; }
  return r;
}
inline int nested() {
  int r = 0;
  template for (auto x : Range<int, 2>()) {
    template for (auto y : Range<short, 2>()) { r = r * 10 + x * y; }
  }
  return r;
}

extern "C" int printf(const char *, ...);
static int Failed = 0;
static void expect(const char *Name, int Got, int Wanted, int WantedCalls) {
  if (Got != Wanted || Calls != WantedCalls) {
    ++Failed;
    printf("FAIL %s: got %d, %d calls\n", Name, Got, Calls);
  }
  Calls = 0;
}
int main() {
  expect("in_function", in_function(), 123, 1);
  expect("in_template", in_template<int>(), 123, 1);
  expect("no_element", no_element(), 0, 1);
  expect("nested", nested(), 1224, 3);
  return Failed;
}
#else
// expected-no-diagnostics
template int in_template<short>();
constexpr int constant() {
  int r = 0;
  template for (auto x : Range<int, 3>()) { r = r * 10 + x; }
  return r;
}
static_assert(constant() == 123);
#endif
