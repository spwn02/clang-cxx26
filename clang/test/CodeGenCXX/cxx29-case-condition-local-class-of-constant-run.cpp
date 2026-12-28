// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2

// The handler of a case condition is made for each alternative of an
// or-pattern whose names have different types there. A local class that names
// a constant (a constexpr variable, an enumerator) of the handler whose value
// depends on such a type is a class of each copy: the copies shared the class
// of the first alternative, also when the constant is named in a member, in a
// lambda, in an exception specification or in a default member initializer.

struct Q { long a; int b; };

#define HANDLER(NAME, ...)                                                     \
  template <class Z> constexpr int NAME(Z p) {                                 \
    if (case [0, auto v] or [auto v, 0] = p) { __VA_ARGS__ }                   \
    return -1;                                                                 \
  }

HANDLER(array, constexpr int K = sizeof(v); struct A { char c[K]; }; return sizeof(A);)
HANDLER(enumerator, enum { K = sizeof(v) }; struct A { char c[K]; }; return sizeof(A);)
HANDLER(noexc, constexpr int K = sizeof(v); struct A { constexpr int f() noexcept(K == 4) { return noexcept(f()); } }; return A{}.f() ? 4 : 8;)
HANDLER(initializer, constexpr int K = sizeof(v); struct A { int m = K; }; return A{}.m;)
HANDLER(lambda, constexpr int K = sizeof(v); auto l = [] { return K; }; return l();)
HANDLER(enumeration, constexpr int K = sizeof(v); enum class E { e = K }; return (int)E::e;)
HANDLER(nested, constexpr int K = sizeof(v); struct A { struct B { char c[K]; }; }; return sizeof(typename A::B);)
HANDLER(notemplate, struct A { decltype(v) m; constexpr int size() const { return sizeof(*this); } }; return A{v}.size();)

// The bit-field of a copy has the type of the alternative, and is promoted
// like any other: to int, which has all the values of nine bits.
constexpr int bits(Q p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    struct A { int x : 5; unsigned y : 3; decltype(v) z : 9; };
    A a{(int)v, 2, 3};
    return a.x * 10 + a.y + ((a.y - 3) < 0) + (sizeof(a.z + 0) == sizeof(int));
  }
  return -1;
}

int main() {
  int bad = 0;
  auto is = [&](int got, int want) { bad += got != want; };
#define EACH(NAME)                                                             \
  static_assert(NAME(Q{0, 7}) == 4 && NAME(Q{9, 0}) == 8);                     \
  is(NAME(Q{0, 7}), 4), is(NAME(Q{9, 0}), 8);
  EACH(array) EACH(enumerator) EACH(noexc) EACH(initializer) EACH(lambda)
  EACH(enumeration) EACH(nested) EACH(notemplate)
  static_assert(bits({0, 7}) == 74 && bits({9, 0}) == 94);
  is(bits({0, 7}), 74), is(bits({9, 0}), 94);
  return bad;
}
