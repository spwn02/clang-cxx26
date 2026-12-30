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

// The definition is instantiated where it is written, not at the first use.
template <class T> int definedLater(T V) {
  struct B; // expected-note {{member is declared here}}
  int K = sizeof(B); // expected-error {{implicit instantiation of undefined member 'B'}}
  struct B { T X; };
  B C{V};
  return C.X + K;
}
template int definedLater(int); // expected-note {{in instantiation of function template specialization}}

template <class T> int nestedDefinedLater(T V) {
  struct A { struct B; B *P; int f(); };
  struct A::B { T X; };
  typename A::B C{V};
  A D{&C};
  return D.P->X;
}
template int nestedDefinedLater(int);

// A friend declaration can be the first declaration of the class.
template <class T> int friendDefinedLater(T V) {
  struct A { friend struct B; friend union U; private: T Y = 1; };
  struct B { T X; int f(A &P) { return X + P.Y; } };
  union U { T X; };
  A C;
  B D{V};
  U E{V};
  return D.f(C) + E.X;
}
template int friendDefinedLater(int);
template <class T> struct Members {
  int f(T V) {
    struct A { friend struct B; };
    struct B {};
    return sizeof(B);
  }
};
template struct Members<int>;

#if __cplusplus > 202302L
// A consteval block can complete the class when the template is instantiated, so
// the members are looked up there.
template <class T> int withConstevalBlock(T V) {
  struct B; // expected-note {{member is declared here}}
  consteval {}
  B *Q = nullptr;
  return Q->X; // expected-error {{implicit instantiation of undefined member 'B'}}
}
template int withConstevalBlock(int); // expected-note {{in instantiation of function template specialization}}

template <class T> int parameter(T V) {
  struct B; // expected-note {{member is declared here}}
  consteval {}
  auto L = [](B P) { return P.X; }; // expected-error {{implicit instantiation of undefined member 'B'}}
  return 0;
}
template int parameter(int); // expected-note {{in instantiation of function template specialization}}

template <class T> int definedAfterBlock(T V) {
  struct B; // expected-note {{member is declared here}}
  consteval {}
  B *Q = nullptr;
  if (Q) V = Q->X; // expected-error {{implicit instantiation of undefined member 'B'}}
  struct B { T X; };
  return B{V}.X;
}
template int definedAfterBlock(int); // expected-note {{in instantiation of function template specialization}}

// A class that is derived from such a class has bases that are not known.
template <class T> int base(T V) {
  struct B;
  consteval {}
  struct D : B {
    D();
    virtual ~D();
    using B::v;
    int f() { return B::w + this->x; }
    static int g();
    D &operator=(const D &) = default;
  };
  struct E : D { void f(int); };
  struct F : virtual B { virtual int f() { return 0; } };
  return D().f() + E().y;
}

template <class T> int neverInstantiated(T V) {
  struct B;
  consteval {}
  B *Q = nullptr;
  return Q->X + Q->f() + Q->template g<int>() + (*Q).operator int();
}
#endif
