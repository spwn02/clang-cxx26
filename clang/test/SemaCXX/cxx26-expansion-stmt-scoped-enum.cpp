// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// A scoped enumeration in the body of an expansion statement of a function
// template is one of a function, and not of a class: its enumerators are
// instantiated with it (CWG1484).

template <class T> constexpr int f() { int s = 0; template for (constexpr int i : {1, 2}) { enum class E : T { a = i }; s += (int)E::a; } return s; }
static_assert(f<int>() == 3 && f<char>() == 3);
template <class T> constexpr int g() { int s = 0; template for (constexpr int i : {1, 2}) { enum class E { a = sizeof(T) + i, b }; s += (int)E::b; } return s; }
static_assert(g<int>() == 13 && g<char>() == 7);
template <class T> constexpr int h() { int s = 0; template for (constexpr int i : {1, 2}) { struct M { enum class E { a = sizeof(T) + i, b }; }; s += (int)M::E::b; } return s; }
static_assert(h<int>() == 13 && h<char>() == 7);
constexpr int k() { int s = 0; template for (constexpr int i : {1, 2}) { enum class E { a = i, b }; s += (int)E::b; } return s; }
static_assert(k() == 5);
template <class T> constexpr int m() { int s = 0; template for (constexpr int i : {1, 2}) { enum class E : T; enum class E : T { a = i, b }; s += (int)E::b; } return s; }
static_assert(m<int>() == 5);
template <class T> int runtime(T t) {
  template for (auto u : {t, t}) {
    enum class E : decltype(u) { a, b = sizeof(u) };
    E e = E::a;
    switch (e) { case E::a: return (int)E::b; case E::b: break; }
  }
  return 0;
}
int use = runtime(1) + runtime('a');

// One that is declared before it is defined, in a function as well.
template <class T> constexpr int unscoped() { enum E : T; enum E : T { a = 1, b }; return b; }
static_assert(unscoped<int>() == 2);
template <class T> constexpr int unscoped_in_body() {
  int s = 0;
  template for (constexpr int i : {1, 2}) { enum E : int; E early{}; enum E : int { a = i, b }; s += b + early; }
  return s;
}
static_assert(unscoped_in_body<int>() == 5);
template <class T> struct Member { enum E : T; enum E : T { a = sizeof(T), b }; enum class S : T; enum class S : T { a = sizeof(T), b }; };
static_assert(Member<int>::b == 5 && (int)Member<int>::S::b == 5);
template <class T> constexpr int used_first() { enum E : T; constexpr int n = sizeof(E); enum E : T { a = n, b }; E e = b; return e; }
static_assert(used_first<char>() == 2 && used_first<int>() == 5);
