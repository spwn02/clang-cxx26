// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A local class of a template that is declared and not defined yet has no
// members to look up: this is an error in the template, not a crash.

template <class T> int forwardDeclared(T V) {
  struct B; // expected-note 4 {{forward declaration of 'B'}}
  B *Q = nullptr;
  int R = Q->X; // expected-error {{member access into incomplete type 'B'}}
  R += (*Q).f(); // expected-error {{member access into incomplete type 'B'}}
  R += Q->template g<int>(); // expected-error {{member access into incomplete type 'B'}} expected-error {{'template' keyword not permitted here}}
  R += Q->operator int(); // expected-error {{member access into incomplete type 'B'}}
  struct B { int X; int f() { return X; } };
  B C{V};
  Q = &C;
  return Q->X + Q->f() + R;
}

template <class T> int nested(T V) {
  struct A {
    struct B; // expected-note {{forward declaration of 'B'}}
    B *Q;
    A *Self() { return this; }
    int f() { return Self()->g(); }
    int g();
  };
  A O{nullptr};
  return O.f() + O.Q->X; // expected-error {{member access into incomplete type 'B'}}
}

// While the class is defined, its members are found.
template <class T> int beingDefined(T V) {
  struct B {
    int X;
    decltype(static_cast<B *>(nullptr)->X) Y;
    int f(B *P) noexcept(noexcept(P->X)) { return P->X + Y; }
  };
  B C{V, 2};
  return C.f(&C);
}
template int beingDefined(int);

// The nested class of a class template can be defined later.
template <class T> struct Outer {
  struct B;
  B *Q;
  int f() { return Q->X; }
};
template <class T> struct Outer<T>::B { int X; };
template struct Outer<int>;
