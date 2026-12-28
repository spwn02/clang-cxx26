// RUN: rm -rf %t
// RUN: mkdir -p %t
// RUN: split-file %s %t
//
// RUN: %clang_cc1 -std=c++29 %t/m.cppm -emit-module-interface -o %t/m.pcm
// RUN: %clang_cc1 -std=c++29 %t/use.cpp -fmodule-file=m=%t/m.pcm -fsyntax-only -verify
//
// RUN: %clang_cc1 -std=c++29 %t/m.cppm -emit-reduced-module-interface -o %t/m.pcm
// RUN: %clang_cc1 -std=c++29 %t/use.cpp -fmodule-file=m=%t/m.pcm -fsyntax-only -verify

// The local class or enumeration of the handler of a case condition that names
// what an alternative of the pattern declares with a placeholder is a class of
// each type that the name gets, in a module interface as it is in the file that
// has the handler: the members of the class that the module has not used are
// made from the class that it has, where the file that imports the module uses
// them. A reduced module interface keeps what the functions need for that.

//--- m.cppm
export module m;

export struct Q { int x; long y; };

#define HANDLER(NAME) export constexpr long NAME(Q q) { if (case [auto v, 0] or [0, auto v] = q) {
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
HANDLER(forward)
  struct S; struct T { S *p; }; struct S { decltype(v) m; }; S s{4}; T t{&s}; return t.p->m * 100 + sizeof(v);
END
HANDLER(plain)
  struct S { int m; constexpr long g() { return m * 2; } }; return S{3}.g() * 100 + sizeof(v);
END

//--- use.cpp
// expected-no-diagnostics
import m;

static_assert(object({5, 0}) == 405 && object({0, 7}) == 807 && object({1, 1}) == -1);
static_assert(memberfunction({5, 0}) == 405 && memberfunction({0, 7}) == 807);
static_assert(memberbody({5, 0}) == 404 && memberbody({0, 7}) == 808);
static_assert(constructor({5, 0}) == 501 && constructor({0, 7}) == 941);
static_assert(operators({5, 0}) == 410 && operators({0, 7}) == 814);
static_assert(enumeration({5, 0}) == 432 && enumeration({0, 7}) == 832);
static_assert(enumbound({5, 0}) == 416 && enumbound({0, 7}) == 832);
static_assert(nested({5, 0}) == 405 && nested({0, 7}) == 807);
static_assert(baseclass({5, 0}) == 856 && baseclass({0, 7}) == 1678);
static_assert(forward({5, 0}) == 404 && forward({0, 7}) == 408);
static_assert(plain({5, 0}) == 604 && plain({0, 7}) == 608);
