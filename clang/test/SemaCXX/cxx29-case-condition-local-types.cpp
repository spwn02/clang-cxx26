// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// P2688R6 [stmt.pre]: a case condition whose pattern selects between
// alternatives (an or-pattern with bindings) is expanded into one instantiation
// per candidate, and the code of its handler is transformed once for every
// candidate. A class or an enumeration that the handler declares does not
// depend on the candidate: it is declared once, where it is written, and the
// copies of the handler use that declaration (the names that a copy uses for
// its members and enumerators are the ones that were parsed). The
// transformation used to instantiate it for each copy as it would a local class
// of a template, and a class that was not written in a template has the
// implicit members that such an instantiation does not expect: it asserted
// (SubstFunctionType, OldTInfo; or the dependent diagnostics of a context that
// is not dependent), and the members of the copy named the members of the
// class that was parsed ('m' is not a member of class 'const L'). An
// enumeration was a second type next to the first one ('cannot initialize a
// variable of type E with an rvalue of type E').

struct P { int a, b; };

// A local class with a member function.
constexpr int member_function(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    struct L {
      int m;
      constexpr int g() const { return m * 2; }
    };
    L l{v};
    return l.g() + L{1}.g();
  }
  return -1;
}
static_assert(member_function({0, 3}) == 8);
static_assert(member_function({3, 0}) == 8);
static_assert(member_function({1, 1}) == -1);

// Implicit special members: a copy, an assignment, a destructor.
constexpr int implicit_members(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    struct L {
      int m;
      constexpr int g() { return m + 1; }
    };
    L l{v};
    L copy = l;
    copy.m += 10;
    l = copy;
    return l.g();
  }
  return -1;
}
static_assert(implicit_members({0, 3}) == 14);
static_assert(implicit_members({3, 0}) == 14);

// A constructor, a destructor, a static member, a default member initializer.
constexpr int special_members(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    struct L {
      int m;
      int extra = 5;
      constexpr L(int x) : m(x) {}
      constexpr ~L() {}
      static constexpr int twice(int x) { return 2 * x; }
    };
    L l(v);
    return l.m + l.extra + L::twice(v);
  }
  return -1;
}
static_assert(special_members({0, 3}) == 14);
static_assert(special_members({3, 0}) == 14);

// A member function with an or-pattern in a case condition: it is parsed as a
// function of its own and is not part of the handler.
constexpr int member_with_condition(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    struct L {
      constexpr int g(P x) const {
        if (case [1, int w] or [int w, 1] = x)
          return w;
        return -5;
      }
    };
    return L{}.g(q) * 10 + v;
  }
  return -1;
}
static_assert(member_with_condition({0, 3}, {1, 4}) == 43);
static_assert(member_with_condition({3, 0}, {4, 1}) == 43);
static_assert(member_with_condition({3, 0}, {4, 4}) == -50 + 3);
static_assert(member_with_condition({5, 5}, {1, 4}) == -1);

// An enumeration: its type and its enumerators are those that were written.
constexpr int enumeration(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    enum E { A = 3, B };
    enum class F : char { C = 7 };
    E e = B;
    F f = F::C;
    return (int)e * 100 + (int)f * 10 + v + (e == B ? 1000 : 0);
  }
  return -1;
}
static_assert(enumeration({0, 2}) == 1472);
static_assert(enumeration({2, 0}) == 1472);

// A union and a nested class.
constexpr int union_and_nested(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    struct Outer {
      struct Inner { int x; };
      union U { int i; char c; };
      Inner in;
      U u;
    };
    Outer o{{v}, {}};
    o.u.i = 4;
    return o.in.x * 10 + o.u.i;
  }
  return -1;
}
static_assert(union_and_nested({0, 3}) == 34);
static_assert(union_and_nested({3, 0}) == 34);

// A virtual function.
constexpr int virtual_function(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    struct B {
      constexpr virtual int f() const { return 1; }
      constexpr virtual ~B() {}
    };
    struct D : B {
      int m;
      constexpr D(int x) : m(x) {}
      constexpr int f() const override { return m; }
    };
    D d(v);
    const B &b = d;
    return b.f();
  }
  return -1;
}
static_assert(virtual_function({0, 3}) == 3);
static_assert(virtual_function({3, 0}) == 3);

// A local class that a lambda in the handler declares.
constexpr int in_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto k = [&] {
      struct L {
        int m;
        constexpr int g() const { return m * 2; }
      };
      return L{v}.g();
    };
    return k();
  }
  return -1;
}
static_assert(in_lambda({0, 3}) == 6);
static_assert(in_lambda({3, 0}) == 6);

// A local class in a handler that is nested in a handler.
constexpr int nested_handlers(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) {
      struct L {
        int m;
        constexpr int g() const { return m + 1; }
      };
      return L{v * 10 + w}.g();
    }
    return -2;
  }
  return -1;
}
static_assert(nested_handlers({0, 3}, {1, 4}) == 35);
static_assert(nested_handlers({3, 0}, {4, 1}) == 35);
static_assert(nested_handlers({3, 0}, {4, 4}) == -2);
static_assert(nested_handlers({5, 5}, {1, 4}) == -1);

// A local class in a handler in an arm of a match.
constexpr int in_match_arm(P p) {
  match (p) {
    case [0, int v] or [int v, 0] => {
      struct L {
        int m;
        constexpr int g() const { return m * 3; }
      };
      return L{v}.g();
    }
    case _ => return -1;
  }
}
static_assert(in_match_arm({0, 3}) == 9);
static_assert(in_match_arm({3, 0}) == 9);
static_assert(in_match_arm({4, 4}) == -1);

// In a function template the class depends on the template arguments, and
// each copy of the handler has the class of its own.
template <class T>
constexpr int in_template(T p) {
  if (case [0, int v] or [int v, 0] = p) {
    struct L {
      T t;
      constexpr int g() const { return t.a + t.b; }
    };
    L l{p};
    return l.g() + v;
  }
  return -1;
}
static_assert(in_template(P{0, 3}) == 6);
static_assert(in_template(P{3, 0}) == 6);
static_assert(in_template(P{4, 4}) == -1);
