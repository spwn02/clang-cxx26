// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A do-expression in a default member initializer or a default argument is
// evaluated in whichever frame uses it. Its variables are declared in the
// synthetic function Sema builds for the body (the body is not in a function
// of the program), and no frame has that function as its callee: a lookup that
// went by the callee found nothing outside the one case where the constant
// evaluator starts a frame for the body itself -- aggregate initialization at
// namespace scope, `S{}` -- and rejected the others with "read of non-const
// variable 'k'" (https://github.com/spwn02/clang-cxx26/issues/614).

namespace default_initialization {
  struct S { int a = do { int k = 2; do_return k; }; };

  constexpr S s2;
  static_assert(s2.a == 2);
  constexpr S s3{};
  static_assert(s3.a == 2);
  constexpr S s4 = S();
  static_assert(s4.a == 2);
}

namespace in_a_constexpr_function {
  struct S { int a = do { int k = 2; do_return k; }; };

  constexpr int default_init() { S s; return s.a; }
  static_assert(default_init() == 2);
  constexpr int value_init() { S s{}; return s.a; }
  static_assert(value_init() == 2);
  constexpr int copy_init() { S s = S(); return s.a; }
  static_assert(copy_init() == 2);
}

namespace class_template {
  template <class T> struct S { T a = do { T k = T(2); do_return k; }; };

  constexpr S<int> s1;
  static_assert(s1.a == 2);
  constexpr S<long> s2{};
  static_assert(s2.a == 2L);
}

namespace static_constexpr_member {
  struct S { int a = do { int k = 2; do_return k; }; };
  struct Holder {
    static constexpr S member;
    static constexpr S braced{};
  };
  static_assert(Holder::member.a == 2);
  static_assert(Holder::braced.a == 2);
}

namespace user_provided_constructor {
  struct S {
    int a = do { int k = 2; do_return k; };
    int b;
    constexpr S() : b(do { int j = 3; do_return j; }) {}
  };
  constexpr S s;
  static_assert(s.a == 2 && s.b == 3);
}

namespace derived_and_member {
  struct Base { int a = do { int k = 4; do_return k; }; };
  struct Derived : Base { int b = 1; };
  struct Holder { Base base; };
  constexpr Derived d;
  constexpr Holder h;
  static_assert(d.a == 4 && d.b == 1);
  static_assert(h.base.a == 4);
}

namespace default_argument {
  constexpr int h(int v = do { int k = 9; do_return k; }) { return v; }
  constexpr int through_a_function() { return h(); }
  static_assert(h() == 9);
  static_assert(through_a_function() == 9);

  struct S {
    static constexpr int f(int v = do { int k = 8; do_return k; }) { return v; }
  };
  constexpr int through_a_member() { return S::f(); }
  static_assert(through_a_member() == 8);
}
