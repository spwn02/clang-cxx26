// RUN: %clangxx -std=c++29 %s -o %t && %t

struct P { int A, B; };

// [class.local]p3: a nested class of a local class can be defined after it.
int definedAfterClass(P Q) {
  if (case [0, auto V] or [auto V, 0] = Q) {
    struct A { struct B; B *N; enum class E : int; };
    struct A::B { int X; int get() { return X; } };
    enum class A::E : int { Z = 1 };
    A::B Y{V};
    A O{&Y};
    return O.N->get() + (int)A::E::Z;
  }
  return 0;
}

int namesNothing(P Q) {
  if (case [0, auto V] or [auto V, 0] = Q) {
    struct A { struct B; B *N; };
    struct A::B { int X; };
    A::B Y{V};
    A O{&Y};
    return O.N->X;
  }
  return 0;
}
// The alternatives give the name two types: the classes are two as well.
struct Q2 { int A; long B; };
int onlyNestedNames(Q2 Q) {
  if (case [0, auto V] or [auto V, 0] = Q) {
    struct A { struct B; B *N; };
    struct A::B { decltype(V) X; decltype(V) get() { return X; } };
    A::B Y{V};
    A O{&Y};
    return O.N->get() + sizeof(O.N->X) * 10;
  }
  return 0;
}
int onlyOuterNames(Q2 Q) {
  if (case [0, auto V] or [auto V, 0] = Q) {
    struct A { struct B; B *N; decltype(V) M; };
    struct A::B { A *Of; };
    A O{nullptr, V};
    A::B Y{&O};
    O.N = &Y;
    return O.N->Of->M + sizeof(O.N->Of->M) * 10;
  }
  return 0;
}
// Handlers in handlers and in a generic lambda in one.
int inNestedHandler(P Q) {
  if (case [0, auto W] or [auto W, 0] = Q)
    if (case [auto V, 1] or [1, auto V] = P{1, W}) {
      struct A { struct B; B *N; };
      struct A::B { int X; };
      A::B Y{V};
      A O{&Y};
      return O.N->X;
    }
  return 0;
}
int inGenericLambda(P Q) {
  if (case [0, auto W] or [auto W, 0] = Q)
    return [&](auto V) {
      struct A { struct B; B *N; };
      struct A::B { int X; };
      A::B Y{V};
      A O{&Y};
      return O.N->X;
    }(W);
  return 0;
}
int main() {
  return !(definedAfterClass({0, 7}) == 8 && definedAfterClass({7, 0}) == 8 &&
           namesNothing({0, 7}) == 7 && namesNothing({7, 0}) == 7 &&
           onlyNestedNames({0, 7}) == 87 && onlyNestedNames({7, 0}) == 47 &&
           onlyOuterNames({0, 7}) == 87 && onlyOuterNames({7, 0}) == 47 &&
           inNestedHandler({0, 7}) == 7 && inNestedHandler({7, 0}) == 7 &&
           inGenericLambda({0, 7}) == 7 && inGenericLambda({7, 0}) == 7);
}
