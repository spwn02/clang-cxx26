// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The name of a declarator that declares a specialization ('f<int>') is a
// template-id that the parser holds an annotation of, until the end of the
// declaration: the declaration is made after the whole declarator is parsed.
// The statement of a lambda-expression that is part of the declarator (its
// trailing return type, its exception specification) freed all the annotations
// that were made until then, among them the one of the name that the function
// was declared with after the lambda-expression: the location of the name was
// not one ('Invalid SLocOffset'), or the name of the template was not one.

template <class T, class U> struct Same { static constexpr bool value = false; };
template <class T> struct Same<T, T> { static constexpr bool value = true; };

template <class T> auto f(T) -> int;
template <> auto f<int>(int) -> decltype([] { return 1; }()) { return 2; }
static_assert(Same<decltype(f(1)), int>::value);

// A lambda-expression whose statements declare variables and a class.
template <class T> auto g(T) -> int;
template <> auto g<int>(int)
    -> decltype([] { int x = 1; int y = 2; return x + y; }()) { return 3; }
template <class T> auto h(T) -> int;
template <> auto h<int>(int) -> decltype([] {
  struct L {
    int v = 1;
    int g() const { return v; }
  };
  return L{}.g();
}()) { return 4; }

// The exception specification.
template <class T> auto n(T) noexcept(noexcept([] { int x = 1; return x; }())) -> int;
template <> auto n<int>(int) noexcept(noexcept([] { int x = 1; return x; }())) -> int { return 5; }
template <class T> auto n2(T) noexcept(noexcept([] { int x = 1; return x; }())) -> int;
template <> auto n2<int>(int) noexcept(noexcept([] { int x = 1; return x; }())) -> int;

// A declaration that is not a definition, and an explicit instantiation.
template <class T> auto p(T) -> int;
template <> auto p<int>(int) -> decltype([] { int x = 1; return x; }());
template <class T> auto q(T) -> decltype([] { int x = 1; return x; }()) { return 1; }
template auto q<int>(int) -> decltype([] { int x = 1; return x; }());

// A lambda-expression in a lambda-expression, and the statement of a nested
// one.
template <class T> auto r(T) -> int;
template <> auto r<int>(int) -> decltype([] { return [] { int z = 1; return z; }(); }()) { return 6; }

// An operator, and a member function of a class.
struct S {
  template <class T> auto operator()(T) const -> int;
  template <class T> auto m(T) const -> int;
};
template <> auto S::operator()<int>(int) const -> decltype([] { int x = 1; return x; }()) { return 7; }
template <> auto S::m<int>(int) const -> decltype([] { int x = 1; return x; }()) { return 8; }

// A function template that is declared in a class and a specialization of it
// in the class.
struct A {
  template <class T> auto f(T) -> int;
  template <> auto f<int>(int) -> decltype([] { int x = 1; return x; }()) { return 9; }
};

// The bodies of the member functions of a class are parsed when the class is
// complete, and the lambdas in them are parsed as the ones in a function at
// namespace scope are.
struct LateParsed {
  template <class T> static int f(T);
  template <class T> int g(T);
  int m1() { auto l = [] { int a = 1; int b = a; return b; }; return l(); }
  int m2() {
    struct L {
      int k() { int p = 1; int q = p; return q; }
    };
    return L{}.k();
  }
  int m3(int d = []() -> decltype([] { int e = 1; return e; }()) { return 1; }()) { return d; }
  template <class T> auto h() -> decltype([] { int a = 1; int b = a; return b; }());
};
template <> int LateParsed::f<int>(int) {
  int a = 1;
  int b = a;
  return [] { int x = 1; int y = x; return y; }() + b;
}
template <> int LateParsed::g<int>(int) { return [] { int x = 1; int y = x; return y; }(); }
template <> auto LateParsed::h<int>() -> decltype([] { int a = 1; int b = a; return b; }()) {
  int c = [] { int x = 1; int y = x; return y; }();
  return c;
}

int use() {
  return f(1) + g(1) + h(1) + n(1) + p(1) + q(1) + r(1) + S{}(1) + S{}.m(1) +
         A{}.f(1);
}
