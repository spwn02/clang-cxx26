// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// The handler of a case condition is written once and made for each of the
// alternatives of the pattern. A name that an alternative declares with a
// placeholder has no type until then, and a class or an enumeration of the
// handler that names it (a member of that type, the underlying type of an
// enumeration, a size) was a type that nothing could be made of: its members
// had no type, and its objects had no size. The class is another class for
// each type that the name gets, and one class for the copies that give the
// names the same types; a class that names nothing of the pattern is one class
// for all of the copies. The value of each function is told by hand, for the
// alternative that has the type int (x is 5, y is 0), the one that has the type
// long (x is 0, y is 7), and the object that no alternative matches.

extern "C" int printf(const char *, ...);
struct Q { int x; long y; };
template <int N> struct W { static constexpr int n = N; };
template <class T> struct Box { T t; };

#define HANDLER(NAME) long NAME(Q q) { if (case [auto v, 0] or [0, auto v] = q) {
#define END } return -1; }

// The names of the classes tell what they have: the size of the type of the
// name is in the value, with the member that the object has.
HANDLER(object)
  struct S { decltype(v) m; }; S s; s.m = v; return sizeof(s) * 100 + s.m;
END
HANDLER(aggregate)
  struct S { decltype(v) m; }; S s{v}; return sizeof(S) * 100 + s.m;
END
HANDLER(copies)
  struct S { decltype(v) m; }; S s{v}; S t = s; S u(t); u = s; return sizeof(u) * 100 + u.m;
END
HANDLER(newobject)
  struct S { decltype(v) m; }; S *p = new S{v}; long r = sizeof(*p) * 100 + p->m; delete p; return r;
END
HANDLER(array)
  struct S { decltype(v) m; }; S a[2] = {{v}, {v + 1}}; return sizeof(a) * 100 + a[0].m * 10 + a[1].m;
END
HANDLER(capture)
  struct S { decltype(v) m; }; S s{v}; auto l = [s] { return sizeof(s) * 100 + s.m; }; return l();
END
HANDLER(initcapture)
  struct S { decltype(v) m; }; auto l = [s = S{v}] { return sizeof(s) * 100 + s.m; }; return l();
END
HANDLER(binding)
  struct S { decltype(v) m; }; S s{v}; auto [z] = s; return sizeof(z) * 100 + z;
END
HANDLER(memberfunction)
  struct S { decltype(v) m; long g() { return sizeof(m) * 100 + m; } }; return S{v}.g();
END
HANDLER(memberbody)
  struct S { long g() { return sizeof(v) * 100 + sizeof(decltype(v)); } }; return S{}.g();
END
HANDLER(staticmember)
  struct S { static long sz() { return sizeof(decltype(v)); } }; return S::sz() * 100 + v;
END
HANDLER(defaulteq)
  struct S { decltype(v) m; bool operator==(const S &) const = default; }; S a{v}, b{v}, c{v + 1};
  return (a == b) * 1000 + (a == c) * 500 + sizeof(S) * 10;
END
HANDLER(anonstruct)
  struct S { struct { decltype(v) m; }; }; S s{{v}}; return sizeof(S) * 100 + s.m;
END
HANDLER(anonunion)
  struct S { union { decltype(v) m; char c; }; }; S s; s.m = v; return sizeof(S) * 100 + s.m;
END
HANDLER(unionobj)
  union U { decltype(v) m; char c[2]; }; U u; u.m = v; return sizeof(U) * 100 + u.m;
END
HANDLER(nested)
  struct S { struct N { decltype(v) m; }; N n; }; S s{{v}}; return sizeof(S) * 100 + s.n.m;
END
HANDLER(scopedenum)
  enum class E : decltype(v) { X = 3 }; E e = E::X; return sizeof(E) * 100 + (long)e;
END
HANDLER(fixedenum)
  enum F : decltype(v) { Y = 2 }; F f = Y; return sizeof(F) * 100 + f * 10;
END
HANDLER(enumbound)
  enum { K = sizeof(v) }; int z[K]; return W<K>::n * 100 + sizeof(z);
END
HANDLER(ctad)
  struct S { decltype(v) m; }; Box b{S{v}}; return sizeof(b.t) * 100 + b.t.m;
END
HANDLER(constexprobject)
  struct A { decltype(v) x; constexpr A(decltype(v) a) : x(a) {} }; constexpr A a{4}; return sizeof(a) * 100 + a.x;
END
HANDLER(constructor)
  struct S { decltype(v) m; S(decltype(v) a) : m(a * 2) {} S() : m(1) {} };
  S a(v), b; return sizeof(S) * 100 + a.m * 10 + b.m;
END
HANDLER(conversion)
  struct S { decltype(v) m; operator decltype(v)() const { return m; } };
  S s{v}; decltype(v) r = s; return sizeof(r) * 100 + r;
END
HANDLER(operators)
  struct S { decltype(v) m; S operator+(S o) const { return S{m + o.m}; } };
  S s = S{v} + S{v}; return sizeof(s) * 100 + s.m;
END
HANDLER(baseclass)
  struct B { decltype(v) b; }; struct D : B { decltype(v) d; }; D x{{v}, v + 1}; return sizeof(D) * 100 + x.b * 10 + x.d;
END
HANDLER(virtualfn)
  struct B { virtual long f() { return sizeof(v); } }; struct D : B { long f() override { return sizeof(v) + 100; } };
  D d; B *p = &d; return p->f() * 10 + v;
END
HANDLER(typedefalias)
  struct S { decltype(v) m; }; using T = S; typedef S U; T t{v}; U u{v}; return sizeof(T) * 100 + t.m + u.m;
END
HANDLER(sizeofexpr)
  struct S { decltype(v) m[3]; }; return sizeof(S) * 100 + alignof(S);
END


// A class that names nothing of the pattern is one class for the copies.
HANDLER(plain)
  struct S { int m; long g() { return m * 2; } }; S s{3}; return s.g() * 100 + sizeof(v);
END
HANDLER(plainenum)
  enum E { A = 2, B }; E e = B; return e * 100 + sizeof(v);
END
HANDLER(statics)
  struct S { static long n() { static long c = 0; return ++c; } }; return S::n() * 100 + sizeof(v);
END
HANDLER(twoclasses)
  struct S { int m; }; struct T { S s; int n; }; T t{{1}, 2}; return (t.s.m + t.n) * 100 + sizeof(v);
END
HANDLER(emptyclass)
  struct E {}; E e; return sizeof(e) * 100 + sizeof(v);
END
HANDLER(forward)
  struct S; struct T { S *p; }; struct S { int m; }; S s{4}; T t{&s}; return t.p->m * 100 + sizeof(v);
END
HANDLER(dependsandnot)
  struct A { int m; }; struct B { decltype(v) m; A a; }; B b{v, {2}}; return b.a.m * 1000 + sizeof(B) * 10 + b.m;
END


// The handler with an expansion statement: each iteration declares a class
// (the class that the iteration of a copy has is the one of that copy, and one
// for the copies that give the names the same types).
#define ITERATED(NAME) long NAME(Q q) { if (case [auto v, 0] or [0, auto v] = q) { long r = 0; template for (constexpr int u : {1, 2}) {
#define ITERATED_END r = r * 1000 + k; } return r; } return -1; }
ITERATED(typedef_)  using T = decltype(v); struct A { T m = u; }; long k = sizeof(A) * 100 + A{}.m; ITERATED_END
ITERATED(enum_)  enum E : decltype(v) { e = u }; long k = sizeof(E) * 100 + e; ITERATED_END
ITERATED(member_)  struct A { long g() { return sizeof(v) * 10 + u; } }; long k = A{}.g(); ITERATED_END
ITERATED(static_)  struct A { static long n() { static long c; return ++c; } }; long k = A::n() * 10 + u; ITERATED_END
ITERATED(staticdep_)  struct A { decltype(v) m; static long n() { static long c; return ++c; } }; long k = A::n() * 100 + sizeof(A) * 10 + u; ITERATED_END
ITERATED(nested_)  struct A { struct N { decltype(v) m = u; }; N n; }; long k = sizeof(A) * 100 + A{}.n.m; ITERATED_END
ITERATED(pack_)  struct A { decltype(v) m[2]; }; A a{{(decltype(v))u, (decltype(v))(u + 1)}}; long k = sizeof(A) * 100 + a.m[1]; ITERATED_END
ITERATED(lambda_)  struct A { decltype(v) m = u; }; auto l = [] { return sizeof(A); }; long k = l() * 10 + u; ITERATED_END
ITERATED(ctor_)  struct A { decltype(v) m; A() : m(u) {} }; long k = sizeof(A) * 100 + A{}.m; ITERATED_END

// The arm of a match expression has a handler too.
long arm(Q q) { return match (q) { case [auto v, 0] or [0, auto v] => do { struct S { decltype(v) m; }; do_return (long)sizeof(S) * 100 + S{v}.m; }; case _ => -1L; }; }
long armenum(Q q) { return match (q) { case [auto v, 0] or [0, auto v] => do { enum E : decltype(v) { e = 3 }; do_return (long)sizeof(E) * 100 + e; }; case _ => -1L; }; }

// The class of the iteration is evaluated at compile time, with the name of the
// pattern in a member of it: every alternative has the value of its own.
struct P { int a, b; };
constexpr int cx(P v) { if (case [auto x, 1] or [1, auto x] = v) { int r = 0; template for (constexpr int u : {1, 2}) { struct A { decltype(x) m = u; }; r = r * 10 + A{}.m; } return r; } return 0; }
static_assert(cx({5, 1}) == 12);
static_assert(cx({1, 5}) == 12);
static_assert(cx({2, 2}) == 0);

#define RUN(F) { long a = F({5, 0}), b = F({0, 7}), c = F({1, 1}); printf("%s %ld %ld %ld\n", #F, a, b, c); }
int main() {
  RUN(object) RUN(aggregate) RUN(copies) RUN(newobject) RUN(array) RUN(capture) RUN(initcapture) RUN(binding)
  RUN(memberfunction) RUN(memberbody) RUN(staticmember) RUN(defaulteq) RUN(anonstruct) RUN(anonunion) RUN(unionobj)
  RUN(nested) RUN(scopedenum) RUN(fixedenum) RUN(enumbound) RUN(ctad) RUN(constexprobject) RUN(constructor)
  RUN(conversion) RUN(operators) RUN(baseclass) RUN(virtualfn) RUN(typedefalias) RUN(sizeofexpr)
  RUN(plain) RUN(plainenum) RUN(statics) RUN(twoclasses) RUN(emptyclass) RUN(forward) RUN(dependsandnot) RUN(statics)
  RUN(typedef_) RUN(enum_) RUN(member_) RUN(static_) RUN(staticdep_) RUN(nested_) RUN(pack_) RUN(lambda_) RUN(ctor_)
  RUN(static_) RUN(staticdep_)
  RUN(arm) RUN(armenum)
  printf("cx %d %d %d\n", cx({5, 1}), cx({1, 5}), cx({2, 2}));
}

// CHECK: object 405 807 -1
// CHECK: aggregate 405 807 -1
// CHECK: copies 405 807 -1
// CHECK: newobject 405 807 -1
// CHECK: array 856 1678 -1
// CHECK: capture 405 807 -1
// CHECK: initcapture 405 807 -1
// CHECK: binding 405 807 -1
// CHECK: memberfunction 405 807 -1
// CHECK: memberbody 404 808 -1
// CHECK: staticmember 405 807 -1
// CHECK: defaulteq 1040 1080 -1
// CHECK: anonstruct 405 807 -1
// CHECK: anonunion 405 807 -1
// CHECK: unionobj 405 807 -1
// CHECK: nested 405 807 -1
// CHECK: scopedenum 403 803 -1
// CHECK: fixedenum 420 820 -1
// CHECK: enumbound 416 832 -1
// CHECK: ctad 405 807 -1
// CHECK: constexprobject 404 804 -1
// CHECK: constructor 501 941 -1
// CHECK: conversion 405 807 -1
// CHECK: operators 410 814 -1
// CHECK: baseclass 856 1678 -1
// CHECK: virtualfn 1045 1087 -1
// CHECK: typedefalias 410 814 -1
// CHECK: sizeofexpr 1204 2408 -1
// CHECK: plain 604 608 -1
// CHECK: plainenum 304 308 -1
// CHECK: statics 104 208 -1
// CHECK: twoclasses 304 308 -1
// CHECK: emptyclass 104 108 -1
// CHECK: forward 404 408 -1
// CHECK: dependsandnot 2085 2167 -1
// CHECK: statics 304 408 -1
// CHECK: typedef_ 401402 801802 -1
// CHECK: enum_ 401402 801802 -1
// CHECK: member_ 41042 81082 -1
// CHECK: static_ 11012 21022 -1
// CHECK: staticdep_ 141142 181182 -1
// CHECK: nested_ 401402 801802 -1
// CHECK: pack_ 802803 1603603 -1
// CHECK: lambda_ 41042 81082 -1
// CHECK: ctor_ 401402 801802 -1
// CHECK: static_ 31032 41042 -1
// CHECK: staticdep_ 241242 281282 -1
// CHECK: arm 405 807 -1
// CHECK: armenum 403 803 -1
// CHECK: cx 12 12 0
