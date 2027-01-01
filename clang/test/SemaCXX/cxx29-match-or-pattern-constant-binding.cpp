// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -verify -DBODY -emit-pch -o %t %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -DBODY -DUSE -include-pch %t %s

// The code that follows an or-pattern is instantiated for the alternative that is
// selected: a name that each of them declares as a constant is a constant there,
// with the value of that alternative, in a template and outside of one.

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
// The copies of the handler have one closure type if the name is no constant.
template <class T> constexpr int oneClosureType() {
  return match (3, 2) {
    case [1, int m] || [int m, 2] => [=] { return m; };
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
constexpr int argument() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => S<m>().v;
    case _ => 0;
  };
}
template <class T> constexpr int argumentInTemplate() {
  return match (3, 2) {
    case [1, constexpr int m] || [constexpr int m, 2] => S<m>().v;
    case _ => 0;
  };
}
constexpr int localClass() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => do -> int {
      struct L { constexpr int f() { return m; } };
      do_return L().f();
    };
    case _ => 0;
  };
}
template <class T> constexpr int localClassInTemplate() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => do -> int {
      struct L { constexpr int f() { return m; } };
      do_return L().f();
    };
    case _ => 0;
  };
}
constexpr int enumerator() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => do -> int {
      enum E { e = m };
      int a[m] = {1, 1};
      do_return e + sizeof(a) / sizeof(int) - 3;
    };
    case _ => 0;
  };
}
template <class T> constexpr int enumeratorInTemplate() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => do -> int {
      enum E { e = m };
      int a[m] = {1, 1};
      do_return e + sizeof(a) / sizeof(int) - 3;
    };
    case _ => 0;
  };
}
constexpr int label() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => do -> int {
      switch (3) {
      case m: do_return m;
      default: do_return -1;
      }
    };
    case _ => 0;
  };
}
static_assert(label() == 3);
static_assert(argument() == 3);
static_assert(argumentInTemplate<int>() == 3);
static_assert(localClass() == 3);
static_assert(localClassInTemplate<int>() == 3);
static_assert(enumerator() == 3);
static_assert(enumeratorInTemplate<int>() == 3);

// A subject of the inner match has no known type before the alternative of the
// outer one is selected.
constexpr int typeOfInnerSubject(int a, int b) {
  return match (a, b) {
    case [1, const int m] || [const int m, 2] => match (-m, 7) {
      case [-3, int k] => k;
      case _ => 9;
    };
    case _ => 0;
  };
}
static_assert(typeOfInnerSubject(3, 2) == 7);
static_assert(typeOfInnerSubject(1, 5) == 9);
constexpr int constantOfInnerMatch() {
  return match (3, 2) {
    case [1, const auto m] || [const auto m, 2] => match (m + 1, 7) {
      case [4, const int k] => S<k>().v + S<m>().v;
      case _ => 9;
    };
    case _ => 0;
  };
}
static_assert(constantOfInnerMatch() == 10);

// In a template the constant that a pattern declares is known when the match is
// instantiated, without an or-pattern as well.
template <class T> constexpr int severalSubjects() {
  return match (3, 2) {
    case [const int m, 2] => S<m>().v;
    case _ => 0;
  } + match (4, 2) {
    case [constexpr int m, _] => S<m>().v;
  };
}
static_assert(severalSubjects<int>() == 7);

constexpr int identity(int i) { return i; }
// A name that is a reference is no constant, in a guard as well.
constexpr int reference(int a) {
  return match (a, 2) {
    case [1, const int &m] || [const int &m, 2] if (identity(m) == 3) => m;
    case _ => 0;
  };
}
static_assert(reference(3) == 3);

// A value that is not known is no constant.
int notConstant(int x) {
  return match (x, 2) {
    case [1, const int m] || [const int m, 2] => // expected-note {{declared here}}
      S<m>().v; // expected-error {{non-type template argument is not a constant expression}} expected-note {{initializer of 'm' is not a constant expression}}
    case _ => 0;
  };
}
#else
// expected-no-diagnostics
#endif
