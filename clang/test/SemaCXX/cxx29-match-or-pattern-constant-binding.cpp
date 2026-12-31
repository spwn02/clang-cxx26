// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -verify -DBODY -emit-pch -o %t %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -DBODY -DUSE -include-pch %t %s

// A name that the alternatives of an or-pattern declare with one type is one
// variable in the code that follows the pattern, with the value of the
// alternative that matches: it is not a constant there, in a template as well.

#if !defined(BODY) || !defined(USE)
template <int N> struct S { int v = N; };

template <class T> constexpr int byRef() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => [&] { return m; }();
    case _ => 0;
  };
}
template <class T> constexpr int byCopy() {
  return match (3, 2) {
    case [1, constexpr int m] || [constexpr int m, 2] => [=] { return m; }();
    case _ => 0;
  };
}
template <class T> constexpr int generic() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] =>
      [&](auto z) { return m + z; }(0);
    case _ => 0;
  };
}
template <class T> constexpr int nested() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] =>
      [&] { return [&] { return m; }(); }();
    case _ => 0;
  };
}
template <class T> constexpr int guard() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] if ([&] { return m == 3; }()) =>
      m;
    case _ => 0;
  };
}
template <class T> constexpr int nestedMatch() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => match (m) {
      case 2 || 3 => [&] { return m; }();
      case _ => 0;
    };
    case _ => 0;
  };
}
struct Pair { int a, b; };
template <class T> constexpr int caseCondition() {
  if (case [1, const int m] || [const int m, 2] = Pair{3, 2})
    return [&] { return m; }();
  return 0;
}
// A match constexpr selects one alternative, and the name is a constant.
consteval int immediate(int i) { return i; }
template <class T> constexpr int matchConstexpr() {
  return match constexpr (3, 2) -> int {
    case [1, const int m] || [const int m, 2] if (immediate(m) == 3) =>
      [&] { return m; }();
    case _ => 0;
  };
}
// The copies of the handler have one closure type.
template <class T> constexpr int oneClosureType() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => [=] { return m; };
    case _ => throw 1;
  }();
}
// The name has a value for each alternative if its type depends on the
// alternative or on the template.
template <class T> constexpr int placeholder() {
  return match (3, 2) {
    case [1, const auto m] || [const auto m, 2] => [&] { return S<m>().v; }();
    case _ => 0;
  };
}
// So have the elements of a pack.
struct Triple { int a, b, c; };
template <class T> constexpr int pack() {
  return match (Triple{3, 2, 4}) {
    case [1, const auto ...m] || [const auto ...m, 4] =>
      [&] { return (0 + ... + m); }();
    case _ => 0;
  };
}
constexpr int packOfFunction() {
  return match (Triple{3, 2, 4}) {
    case [1, constexpr auto ...m] || [constexpr auto ...m, 4] =>
      ([&] { return S<m>().v; }() + ...);
    case _ => 0;
  };
}
template <class T> constexpr int dependent() {
  return match (3, 2) {
    case [1, const T m] || [const T m, 2] => [&] { return m; }();
    case _ => 0;
  };
}
template <class T> constexpr int dependentInGeneric() {
  return [](auto z) {
    return match (3, 2) {
      case [1, const T m] || [const T m, 2] => [&] { return m + z; }();
      case _ => 0;
    };
  }(0);
}
#endif

#if !defined(BODY) || defined(USE)
static_assert(byRef<int>() == 3);
static_assert(byCopy<int>() == 3);
static_assert(generic<int>() == 3);
static_assert(nested<int>() == 3);
static_assert(guard<int>() == 3);
static_assert(nestedMatch<int>() == 3);
static_assert(caseCondition<int>() == 3);
static_assert(matchConstexpr<int>() == 3);
static_assert(oneClosureType<int>() == 3);
static_assert(placeholder<int>() == 3);
static_assert(pack<int>() == 5);
static_assert(packOfFunction() == 5);
static_assert(dependent<int>() == 3);
static_assert(dependentInGeneric<int>() == 3);
#endif

#ifndef BODY
int notConstant() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] =>
      S<m>().v; // expected-error {{non-type template argument is not a constant expression}} expected-note {{initializer of 'm' is unknown}}
    case _ => 0;
  }; // expected-note@-3 {{declared here}}
}
template <class T> int localClass() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => do -> int { // expected-note {{'m' declared here}}
      struct L { int f() { return m; } }; // expected-error {{reference to local variable 'm' declared in enclosing function 'localClass<int>'}} expected-note {{in instantiation of member function 'localClass()::L::f' requested here}}
      do_return L().f();
    };
    case _ => 0;
  };
}
template <class T> int enumerator() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => do -> int { // expected-note {{declared here}}
      enum E { e = m }; // expected-error {{constant expression}} expected-note {{initializer of 'm' is unknown}}
      do_return e;
    };
    case _ => 0;
  };
}
int b = enumerator<int>(); // expected-note {{in instantiation of function template specialization 'enumerator<int>' requested here}}
int a = localClass<int>(); // expected-note {{in instantiation of function template specialization 'localClass<int>' requested here}}
#else
// expected-no-diagnostics
#endif
