// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// The default template argument of a template-id whose arguments depend on
// another template depends on it as well. The closure type of a lambda in it did
// not, and the call was evaluated where the other template is defined, which was
// an assertion.

template <class T, int N = [] { return (int)sizeof(T); }()> struct Size {
  static constexpr int value = N;
};
template <class T> struct Member {
  Size<T> member;
  static constexpr int value = Size<T>::value;
};
static_assert(Member<int>::value == sizeof(int) && Member<char>::value == 1 &&
              Size<long>::value == sizeof(long));
static_assert(__is_same(decltype(Member<int>::member), Size<int, sizeof(int)>));

template <class T, int N = [](auto x) { return (int)(sizeof(T) + x); }(1)>
struct Generic {
  static constexpr int value = N;
};
template <class T, int N = [] { struct L { T t; }; return (int)sizeof(L); }()>
constexpr int local = N;
template <class T, bool B = [] { return requires(T t) { t.missing; }; }()>
constexpr bool has = B;
template <class T> constexpr int all() {
  Generic<T> g;
  return g.value * 100 + local<T> * 10 + has<T>;
}
struct M {
  char missing;
};
static_assert(all<char>() == 210 && all<M>() == 211);

template <class T, int N = [] { return (int)T::missing; }()> // expected-error {{type 'int' cannot be used prior to '::' because it has no members}}
struct Error { // expected-note@-1 {{while substituting into a lambda expression here}}
  static constexpr int value = N;
};
template <class T> constexpr int in_error = Error<T>::value; // expected-note {{in instantiation of default argument for 'Error<int>' required here}}
int e = in_error<int>; // expected-note {{requested here}}
