// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -DNO_ERRORS -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -DNO_ERRORS -emit-llvm -o - %s | FileCheck %s

// A friend function template that the instantiation of a class template
// declares has the contracts of the friend declaration with the arguments of
// the class ([temp.friend], [dcl.contract.func]p3-4). They are compared with the
// contracts of its other declarations, and they are checked when the function
// is called.

template <class T> constexpr bool above(T value, int limit) { return value > limit; }

// The definition omits them.
namespace omitted {
template <class T> struct S {
  template <class U> friend constexpr int f(U a) pre(above(a, sizeof(T))); // #omitted-f
  template <class U> friend constexpr int lambda(U a)
      pre([&](auto size) { return above(a, size); }(sizeof(T))); // #omitted-lambda
  friend constexpr int abbreviated(auto a) pre(above(a, sizeof(T))); // #omitted-abbreviated
  friend constexpr int function(T, int a) pre(above(a, sizeof(T))); // #omitted-function
};
S<short> s;
template <class V> constexpr int f(V b) { return b; }
template <class V> constexpr int lambda(V b) { return b; }
constexpr int abbreviated(auto b) { return b; }
constexpr int function(short, int b) { return b; }
static_assert(f(3) == 3);
static_assert(lambda(3) == 3);
static_assert(abbreviated(3) == 3);
static_assert(function(0, 3) == 3);
int runtime() { return f(4); }
#ifndef NO_ERRORS
constexpr int e1 = f(2);
// expected-error@-1 {{constexpr variable 'e1' must be initialized by a constant expression}}
// expected-error@#omitted-f {{contract failed during execution of constexpr function}}
// expected-note@-3 {{in call to 'f<int>(2)'}}
constexpr int e2 = lambda(2);
// expected-error@-1 {{constexpr variable 'e2' must be initialized by a constant expression}}
// expected-error@#omitted-lambda {{contract failed during execution of constexpr function}}
// expected-note@-3 {{in call to 'lambda<int>(2)'}}
constexpr int e3 = abbreviated(2);
// expected-error@-1 {{constexpr variable 'e3' must be initialized by a constant expression}}
// expected-error@#omitted-abbreviated {{contract failed during execution of constexpr function}}
// expected-note@-3 {{in call to 'abbreviated<int>(2)'}}
constexpr int e4 = function(0, 2);
// expected-error@-1 {{constexpr variable 'e4' must be initialized by a constant expression}}
// expected-error@#omitted-function {{contract failed during execution of constexpr function}}
// expected-note@-3 {{in call to 'function(0, 2)'}}
#endif
} // namespace omitted
// CHECK-LABEL: define linkonce_odr noundef i32 @_ZN7omitted1fIiEEiT_(
// CHECK: call {{.*}} @_Z5aboveIiEbT_i(i32 {{.*}}, i32 noundef 2)

// The friend declaration is the definition, or the one that omits them.
namespace defined {
template <class T> struct S {
  template <class U> friend constexpr auto f(U a)
      post(r : above(r, sizeof(T))) { return a; } // #defined-f
};
S<short> s;
template <class V> constexpr auto f(V b);
static_assert(f(3) == 3);

template <class V> constexpr int first(V b) pre(above(b, 2)); // #defined-first
template <class T> struct F {
  template <class U> friend constexpr int first(U a) { return a; }
};
F<char> c;
static_assert(first(3) == 3);
#ifndef NO_ERRORS
constexpr int e1 = f(2);
// expected-error@-1 {{constexpr variable 'e1' must be initialized by a constant expression}}
// expected-error@#defined-f {{contract failed during execution of constexpr function}}
// expected-note@-3 {{in call to 'f<int>(2)'}}
constexpr int e2 = first(2);
// expected-error@-1 {{constexpr variable 'e2' must be initialized by a constant expression}}
// expected-error@#defined-first {{contract failed during execution of constexpr function}}
// expected-note@-3 {{in call to 'first<int>(2)'}}
#endif
} // namespace defined

// A pack of the class is expanded in the parameters.
namespace packs {
template <class... T> struct S {
  template <class... U> friend constexpr int f(T... t, U... u)
      pre(above((0 + ... + t), sizeof...(T)) && (... && above(u, sizeof...(U)))); // #packs-f
};
S<int, char> s;
template <class... V> constexpr int f(int, char, V... v) { return sizeof...(v); }
static_assert(f(1, 2, 4, 4, 4) == 3);
#ifndef NO_ERRORS
constexpr int e1 = f(1, 1, 4, 4, 4);
// expected-error@-1 {{constexpr variable 'e1' must be initialized by a constant expression}}
// expected-error@#packs-f {{contract failed during execution of constexpr function}}
// expected-note@-3 {{in call to 'f<int, int, int>(1, 1, 4, 4, 4)'}}
constexpr int e2 = f(1, 2, 4, 3, 4);
// expected-error@-1 {{constexpr variable 'e2' must be initialized by a constant expression}}
// expected-error@#packs-f {{contract failed during execution of constexpr function}}
// expected-note@-3 {{in call to 'f<int, int, int>(1, 2, 4, 3, 4)'}}
#endif
} // namespace packs

// Repeated: the same after the substitution of the arguments of the class.
namespace repeated {
template <class U> int before(U a) pre(a > 0);
template <class T> struct S {
  template <class U> friend int before(U b) pre(b > 0);
  template <class U> friend int after(U b) pre(b > 0);
  template <class U> friend int dependent(U b) pre(b > sizeof(T));
};
S<int> s;
template <class V> int after(V c) pre(c > 0);
template <class V> int dependent(V c) pre(c > sizeof(int));
#ifndef NO_ERRORS
template <class U> int differs(U a) pre(a > 0); // #differs
template <class T> struct D {
  template <class U> friend int differs(U b) pre(b > 1);
  // expected-error@-1 {{function redeclaration differs in contract specifier sequence}}
  // expected-note@-2 {{in contract specified here}}
  // expected-note@#differs {{contract previously specified with a non-equivalent condition}}
};
D<int> d; // expected-note {{in instantiation of template class 'repeated::D<int>' requested here}}

template <class T> struct E {
  template <class U> friend int two(U b) pre(b > sizeof(T));
  // expected-error@-1 {{function redeclaration differs in contract specifier sequence}}
  // expected-note@-2 {{in contract specified here}}
  // expected-note@-3 {{contract previously specified with a non-equivalent condition}}
};
E<int> e;
E<char> e2; // expected-note {{in instantiation of template class 'repeated::E<char>' requested here}}
#endif
} // namespace repeated

// They are instantiated when something needs them.
namespace needed {
struct Empty {};
template <class T> struct S {
  template <class U> friend constexpr int f(U a) pre(a > T::value); // #needed-f
};
S<Empty> s;
template <class V> constexpr int f(V b) { return b; }
#ifndef NO_ERRORS
int n = f(1); // expected-note {{in instantiation of member function 'needed::f' requested here}}
// expected-error@#needed-f {{no member named 'value' in 'needed::Empty'}}
#endif
} // namespace needed
