// RUN: %clangxx -std=c++20 %s -o %t && %t

// [class.local]p3: a nested class of a local class can be defined in the scope
// that the local class is defined in, also in a template.
template <class T> int inFunctionTemplate(T V) {
  struct A { struct B; B *N; enum class E : int; };
  struct A::B { T X; T get() { return X; } };
  enum class A::E : int { Z = 1 };
  typename A::B Y{V};
  A O{&Y};
  return O.N->get() + (int)A::E::Z;
}
int inGenericLambda() {
  return [](auto V) {
    struct A { struct B; B *N; };
    struct A::B { decltype(V) X; auto get() { return X; } };
    typename A::B Y{V};
    A O{&Y};
    return O.N->get();
  }(7);
}
int main() { return !(inFunctionTemplate(7) == 8 && inGenericLambda() == 7); }
