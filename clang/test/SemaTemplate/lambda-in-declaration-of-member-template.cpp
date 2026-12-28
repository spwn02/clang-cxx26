// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The declaration of a member template is transformed when the class template
// it is in is instantiated, and a generic lambda in it is in a template that is
// not substituted yet: a call of it that depends on nothing else was resolved
// at once, with template parameters of a depth that nothing is deduced for.

template <class T, class U> inline constexpr bool same = false;
template <class T> inline constexpr bool same<T, T> = true;

template <class K> struct A {
  template <class T> constexpr auto returns(T x) -> decltype([](auto y) { return y; }(K{})) { return x; }
  template <class T> constexpr auto returns_long(T x) -> decltype([](auto y) { return y; }(1L)) { return x; }
  template <class T> constexpr auto with_template_head(T x) -> decltype([]<class V>(V y) { return y; }(1L)) { return x; }
  template <class T> constexpr auto nested(T x) -> decltype([](auto y) { return [](auto z) { return z; }(y); }(1L)) { return x; }
  template <class T> constexpr int parameter(T x, decltype([](auto y) { return y; }(K{})) z) { return x + sizeof(z); }
  template <class T, class U = decltype([](auto y) { return y; }(1L))> constexpr U default_type(T x) { return x; }
  template <class T, int N = [](auto y) { return y; }(3)> constexpr int default_value(T x) { return N; }
  template <class T> static constexpr decltype([](auto y) { return y; }(1L)) variable = 3;
  template <class T> friend constexpr auto befriended(A, T x) -> decltype([](auto y) { return y; }(K{})) { return x; }
  template <class M> struct B {
    template <class T>
    constexpr auto member(T x, decltype([](auto y) { return y; }(K{})) p) -> decltype([](auto y) { return y; }(M{})) {
      return x + p;
    }
  };

  // The template parameters that an 'auto' makes.
  constexpr auto abbreviated(auto x) -> decltype([](auto y) { return y; }(K{})) { return x; }
  constexpr int abbreviated_parameter(auto x, decltype([](auto y) { return y; }(1L)) z) { return sizeof(z); }
  constexpr int abbreviated_constraint(auto x) requires (sizeof([](auto y) { return y; }(K{})) == 8) { return x; }

  // Not a template: nothing is left to substitute.
  constexpr auto not_a_template(int x) -> decltype([](auto y) { return y; }(K{})) { return x; }
};

static_assert(same<decltype(A<long long>{}.returns(1)), long long> && same<decltype(A<char>{}.returns(1)), char>);
static_assert(same<decltype(A<int>{}.returns_long(1)), long>);
static_assert(same<decltype(A<int>{}.with_template_head(1)), long>);
static_assert(same<decltype(A<int>{}.nested(1)), long>);
static_assert(A<char>{}.parameter(1, 2) == 2 && A<long long>{}.parameter(1, 2) == 9);
static_assert(same<decltype(A<int>{}.default_type(1)), long>);
static_assert(A<int>{}.default_value(1) == 3);
static_assert(same<decltype(A<int>::variable<char>), const long>);
static_assert(same<decltype(befriended(A<long>{}, 3)), long>);
static_assert(same<decltype(A<int>::B<long>{}.member(1, 2)), long> && A<int>::B<char>{}.member(1, 2) == 3);
static_assert(same<decltype(A<char>{}.abbreviated(1)), char>);
static_assert(A<int>{}.abbreviated_parameter(1, 2) == sizeof(long));
static_assert(A<long long>{}.abbreviated_constraint(1) == 1);
static_assert(same<decltype(A<char>{}.not_a_template(1)), char>);

// A definition out of the class, an explicit specialization of the member and
// an explicit instantiation.
template <class K> struct Outer {
  template <class T> constexpr auto f(T x) -> decltype([](auto y) { return y; }(1L)) { return x; }
};
template struct Outer<int>;
static_assert(same<decltype(Outer<int>{}.f(1)), long>);
