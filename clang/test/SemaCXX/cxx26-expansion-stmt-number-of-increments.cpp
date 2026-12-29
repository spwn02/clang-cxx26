// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// [stmt.expand]p5: the number of expansions of an iterating expansion statement
// is how often an iterator is incremented until it equals the end, not the
// difference of the two, and the iterator of an expansion is
// `begin + decltype(begin - begin){i}`, where i is a std::ptrdiff_t.

using ptrdiff_t = __PTRDIFF_TYPE__;

template <class I, class S> struct Range {
  I b;
  S e;
  constexpr I begin() const { return b; }
  constexpr S end() const { return e; }
};
template <class R> constexpr int digits() {
  static constexpr R r{{1}, {4}};
  int result = 0;
  template for (constexpr int x : r) { result = result * 10 + x; }
  template for (auto x : r) { result = result * 10 + x; }
  return result;
}

// A sentinel that nothing can be subtracted from.
struct Sentinel { int n; };
struct Iterator {
  int i;
  constexpr int operator*() const { return i; }
  constexpr Iterator &operator++() { ++i; return *this; }
  constexpr bool operator==(Sentinel s) const { return i == s.n; }
  friend constexpr ptrdiff_t operator-(Iterator a, Iterator b) { return a.i - b.i; }
  friend constexpr Iterator operator+(Iterator a, ptrdiff_t n) { return {int(a.i + n)}; }
};
static_assert(digits<Range<Iterator, Sentinel>>() == 123123);

// An increment by more than one.
struct Even {
  int i;
  constexpr int operator*() const { return i; }
  constexpr Even &operator++() { i += 2; return *this; }
  constexpr bool operator==(const Even &) const = default;
  friend constexpr ptrdiff_t operator-(Even a, Even b) { return a.i - b.i; }
  friend constexpr Even operator+(Even a, ptrdiff_t n) { return {int(a.i + 2 * n)}; }
};
constexpr int even() {
  static constexpr Range<Even, Even> r{{0}, {6}};
  int result = 1;
  template for (constexpr int x : r) { result = result * 10 + x; }
  return result;
}
static_assert(even() == 1024);

// A difference type of its own; one that is no std::ptrdiff_t.
struct Distance { ptrdiff_t n; };
template <class D> struct With {
  int i;
  constexpr int operator*() const { return i; }
  constexpr With &operator++() { ++i; return *this; }
  constexpr bool operator==(const With &) const = default;
  friend constexpr D operator-(With a, With b) { return D(a.i - b.i); }
  friend constexpr With operator+(With a, D n) {
    if constexpr (requires { n.n; })
      return {int(a.i + n.n)};
    else
      return {int(a.i + n)};
  }
};
static_assert(digits<Range<With<Distance>, With<Distance>>>() == 123123);
template <class T> struct NoOtherIndex : With<int> {
  constexpr NoOtherIndex(int i) : With<int>{i} {}
  friend constexpr int operator-(NoOtherIndex a, NoOtherIndex b) { return a.i - b.i; }
  friend constexpr NoOtherIndex operator+(NoOtherIndex a, int n) { return a.i + n; }
  friend constexpr NoOtherIndex operator+(NoOtherIndex a, ptrdiff_t n) = delete;
};
static_assert(digits<Range<NoOtherIndex<int>, NoOtherIndex<int>>>() == 123123);

// Iterators with a destructor, and consteval begin() and end().
struct Owner {
  int *p;
  constexpr Owner(int n) : p(new int(n)) {}
  constexpr Owner(const Owner &o) : p(new int(*o.p)) {}
  constexpr ~Owner() { delete p; }
  constexpr int operator*() const { return *p; }
  constexpr Owner &operator++() { ++*p; return *this; }
  constexpr bool operator==(const Owner &o) const { return *p == *o.p; }
  friend constexpr ptrdiff_t operator-(const Owner &a, const Owner &b) { return *a.p - *b.p; }
  friend constexpr Owner operator+(const Owner &a, ptrdiff_t n) { return Owner(int(*a.p + n)); }
};
struct Owners {
  int b, e;
  consteval Owner begin() const { return b; }
  consteval Owner end() const { return e; }
};
static_assert(digits<Owners>() == 123123);

// The size depends on a template parameter.
template <int B, int E> constexpr int count() {
  static constexpr Range<Iterator, Sentinel> r{{B}, {E}};
  int result = 0;
  template for (constexpr int x : r) { ++result; }
  return [=](auto n) {
    static constexpr Range<Iterator, Sentinel> r{{B}, {E}};
    int inner = 0;
    template for (constexpr int x : r) { template for (auto y : r) { inner += n; } }
    return inner * 10;
  }(1) + result;
}
static_assert(count<3, 7>() == 164 && count<3, 3>() == 0);

struct NoIncrement {
  int i;
  constexpr int operator*() const;
  constexpr bool operator==(const NoIncrement &) const = default;
  friend constexpr ptrdiff_t operator-(NoIncrement, NoIncrement);
  friend constexpr NoIncrement operator+(NoIncrement, ptrdiff_t);
};
struct NoDifference { // expected-note 0+ {{candidate}}
  int i;
  constexpr int operator*() const;
  constexpr NoDifference &operator++();
  constexpr bool operator==(const NoDifference &) const = default;
  friend constexpr NoDifference operator+(NoDifference, ptrdiff_t);
};
void errors() {
  static constexpr Range<NoIncrement, NoIncrement> i{{1}, {2}};
  template for (constexpr int x : i) {} // expected-error {{cannot increment value of type 'NoIncrement'}} expected-error {{could not compute size of expansion}}
  static constexpr Range<NoDifference, NoDifference> d{{1}, {2}};
  template for (constexpr int x : d) {} // expected-error {{invalid operands to binary expression ('NoDifference' and 'NoDifference')}}
}
