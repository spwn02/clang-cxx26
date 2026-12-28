// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The types of the elements of the range of an expansion statement:
// `auto &&[u0, ...] = range` for a destructured range, whose elements are
// static_cast<decltype(u) &&>(u) unless the range is an lvalue, and
// `decltype(auto) range = (range)` for an iterable one ([stmt.expand]p5).

template <class T, class U> constexpr bool is_same = false;
template <class T> constexpr bool is_same<T, T> = true;
template <class T> T &&declval();

struct Q { int a; const int b; };
struct R { int &r; int &&x; int f : 4; };
struct MoveOnly { int v; constexpr MoveOnly(int v) : v(v) {} constexpr MoveOnly(MoveOnly &&) = default; }; // expected-note {{copy constructor is implicitly deleted}}
struct U { MoveOnly a, b; };

constexpr int types() {
  Q q{1, 2};
  int n = 0;
  template for (auto &&x : q) { static_assert(is_same<decltype(x), int &> || is_same<decltype(x), const int &>); ++n; }
  template for (auto &&x : Q{1, 2}) { static_assert(is_same<decltype(x), int &&> || is_same<decltype(x), const int &&>); ++n; }
  template for (auto &&x : static_cast<Q &&>(q)) { static_assert(is_same<decltype(x), int &&> || is_same<decltype(x), const int &&>); ++n; }
  template for (const auto &x : Q{1, 2}) { static_assert(is_same<decltype(x), const int &>); ++n; }
  template for (auto x : Q{1, 2}) { static_assert(is_same<decltype(x), int>); ++n; }
  const Q c{1, 2};
  template for (auto &x : c) { static_assert(is_same<decltype(x), const int &>); ++n; }
  return n;
}
static_assert(types() == 12);

constexpr int reference_members() {
  int o = 1, p = 2, n = 0;
  template for (auto &&x : R{o, static_cast<int &&>(p), 3}) {
    // The member that is an lvalue reference names an lvalue, the others are
    // xvalues.
    n = n * 10 + (is_same<decltype(x), int &> ? 1 : is_same<decltype(x), int &&> ? 2 : 3);
    x += 5;
  }
  return n * 100 + o * 10 + p;
}
static_assert(reference_members() == 12200 + 60 + 7);

constexpr int move_only() {
  int s = 0;
  template for (auto x : U{1, 2}) { s = s * 10 + x.v; }
  U u{3, 4};
  template for (auto &x : u) { s = s * 10 + x.v; }
  template for (const auto &x : u) { s = s * 10 + x.v; }
  template for (auto x : static_cast<U &&>(u)) { s = s * 10 + x.v; }
  return s;
}
static_assert(move_only() == 12343434);

template <class T> constexpr int in_template() {
  int s = 0;
  template for (auto x : T{1, 2}) { s = s * 10 + x.v; }
  template for (const auto &x : T{3, 4}) { s = s * 10 + [&] { return x.v; }(); }
  return s;
}
static_assert(in_template<U>() == 1234);
static_assert([](auto t) { int s = 0; template for (auto &&x : static_cast<decltype(t) &&>(t)) { s = s * 10 + x.v; } return s; }(U{5, 6}) == 56);

void errors() {
  Q q{1, 2};
  U u{1, 2};
  template for (auto &x : U{1, 2}) {} // expected-error {{non-const lvalue reference to type 'MoveOnly' cannot bind to a temporary of type 'MoveOnly'}} expected-note {{in instantiation}}
  template for (auto x : u) {} // expected-error {{call to implicitly-deleted copy constructor}} expected-note {{in instantiation}}
}

// The object that a prvalue initializes is not const.
struct Iterable {
  int d[2] = {3, 4};
  constexpr int *begin() { return d; }
  constexpr int *end() { return d + 2; }
};
struct Overloaded {
  int d[2] = {3, 4};
  constexpr int *begin() { return d; }
  constexpr int *end() { return d + 2; }
  constexpr const int *begin() const { return d; }
  constexpr const int *end() const { return d + 2; }
};
constexpr int iterable() {
  int s = 0;
  template for (auto x : Iterable{}) { s = s * 10 + x; }
  template for (auto &x : Overloaded{}) { static_assert(is_same<decltype(x), int &>); ++x; s = s * 10 + x; }
  const Overloaded c{};
  template for (auto &x : c) { static_assert(is_same<decltype(x), const int &>); s = s * 10 + x; }
  template for (constexpr auto x : Overloaded{}) { static_assert(x > 2); s = s * 10 + x; }
  return s;
}
static_assert(iterable() == 34453434);
