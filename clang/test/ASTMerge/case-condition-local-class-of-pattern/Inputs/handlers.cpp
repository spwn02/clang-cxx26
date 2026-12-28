struct Q { int x; long y; };

#define HANDLER(NAME) constexpr long NAME(Q q) { if (case [auto v, 0] or [0, auto v] = q) {
#define END } return -1; }

HANDLER(object)
  struct S { decltype(v) m; }; S s{v}; return sizeof(s) * 100 + s.m;
END
HANDLER(memberfunction)
  struct S { decltype(v) m; constexpr long g() { return sizeof(m) * 100 + m; } }; return S{v}.g();
END
HANDLER(memberbody)
  struct S { constexpr long g() { return sizeof(v) * 100 + sizeof(decltype(v)); } }; return S{}.g();
END
HANDLER(constructor)
  struct S { decltype(v) m; constexpr S(decltype(v) a) : m(a * 2) {} constexpr S() : m(1) {} };
  S a(v), b; return sizeof(S) * 100 + a.m * 10 + b.m;
END
HANDLER(operators)
  struct S { decltype(v) m; constexpr S operator+(S o) const { return S{m + o.m}; } constexpr operator decltype(v)() const { return m; } };
  S s = S{v} + S{v}; decltype(v) r = s; return sizeof(s) * 100 + r;
END
HANDLER(enumeration)
  enum class E : decltype(v) { X = 3 }; enum F : decltype(v) { Y = 2 }; return sizeof(E) * 100 + (long)E::X * 10 + Y;
END
HANDLER(enumbound)
  enum { K = sizeof(v) }; int z[K]; return K * 100 + sizeof(z);
END
HANDLER(nested)
  struct S { struct N { decltype(v) m; }; N n; }; S s{{v}}; return sizeof(S) * 100 + s.n.m;
END
HANDLER(baseclass)
  struct B { decltype(v) b; }; struct D : B { decltype(v) d; }; D x{{v}, v + 1}; return sizeof(D) * 100 + x.b * 10 + x.d;
END
HANDLER(plain)
  struct S { int m; constexpr long g() { return m * 2; } }; return S{3}.g() * 100 + sizeof(v);
END
