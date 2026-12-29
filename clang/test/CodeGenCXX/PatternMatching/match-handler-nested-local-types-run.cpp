// RUN: %clangxx -std=c++29 %s -o %t && %t

struct P { int A, B; };

int usingEnumOfLocalClass(P Q) {
  if (case [0, auto V] or [auto V, 0] = Q) {
    struct K { enum class E { A, B }; using enum E; };
    return (int)K::B + V;
  }
  return 0;
}
int usingEnumOutsideOfClass(P Q) {
  if (case [0, auto V] or [auto V, 0] = Q) {
    struct K { enum class E { A, B }; };
    using enum K::E;
    return (int)B + V;
  }
  return 0;
}
int usingEnumInMember(P Q) {
  if (case [0, auto V] or [auto V, 0] = Q) {
    struct K {
      enum class E { A, B };
      int f() { using enum E; return (int)B; }
    };
    return K().f() + V;
  }
  return 0;
}

int main() {
  P Ps[] = {{0, 7}, {7, 0}};
  for (P Q : Ps)
    if (usingEnumOfLocalClass(Q) != 8 || usingEnumOutsideOfClass(Q) != 8 ||
        usingEnumInMember(Q) != 8)
      return 1;
}
