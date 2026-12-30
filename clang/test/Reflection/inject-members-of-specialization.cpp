// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm -DCODEGEN -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -DHEADER -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -include-pch %t.pch -DUSE -emit-llvm -o - %s | FileCheck %s
// expected-no-diagnostics

// Declarations that a token sequence injects into the instantiation of a class
// template are in the instantiated class: they have no pattern, and what they
// declare does not have the parameters of the class template as an outer level.

#ifndef USE
#include "Inputs/token-sequence.h"

namespace std::meta {
using info = decltype(^^::);
consteval auto queue_injection(token_sequence) -> void;
}
using std::meta::queue_injection;

template <class T, class U> inline constexpr bool same = false;
template <class T> inline constexpr bool same<T, T> = true;
template <class T, class U> concept Same = same<T, U>;
template <class T> struct Box { T t; };

// The arguments of a member class template are its own.
template <class T> struct MemberTemplates {
  consteval {
    queue_injection(^^{
      template <class U> struct S {
        U n;
        T t;
        int f(U) requires Same<U, long> { return 1; }
        int f(U) requires (!Same<U, long>) { return 2; }
        template <class V> static constexpr bool all = Same<U, long> && Same<V, char> && Same<T, short>;
      };
      template <class U> struct S<U *> { U n; T t; };
      template <class U> requires Same<U, long> struct Constrained { U n; };
      template <class U> using Alias = U;
      template <class U> requires Same<U, long> using ConstrainedAlias = U;
      template <class U> requires Same<U, long> static constexpr int variable = 7;
      struct Nested { template <class U> struct S { U n; T t; }; };
    });
  }
};
using Members = MemberTemplates<short>;
static_assert(same<decltype(Members::S<long>().n), long> && same<decltype(Members::S<long>().t), short>);
static_assert(same<decltype(Members::S<long *>().n), long> && same<decltype(Members::S<long *>().t), short>);
static_assert(same<decltype(Members::Constrained<long>().n), long>);
static_assert(same<decltype(Members::Nested::S<long>().n), long> && same<decltype(Members::Nested::S<long>().t), short>);
static_assert(Members::S<long>::all<char>);
static_assert(same<Members::Alias<char>, char> && same<Members::ConstrainedAlias<long>, long> && Members::variable<long> == 7);
static_assert(requires(Members::S<long> l, Members::S<char> c) { l.f(1); c.f('a'); });

template <template <class> class C> struct WithTemplate {
  consteval { queue_injection(^^{ template <class U> struct S { C<U> n; }; }); }
};
static_assert(same<decltype(WithTemplate<Box>::S<int>().n), Box<int>>);

// An explicit specialization of a member template is still a member.
template <class T> struct Specialized {
  consteval {
    queue_injection(^^{
      template <class U> struct S;
      template <> struct S<int> { int f() requires Same<T, int> { return 1; } };
    });
  }
};
static_assert(requires(Specialized<int>::S<int> s) { s.f(); });
static_assert(![]<class S>(S) { return requires(S s) { s.f(); }; }(Specialized<long>::S<int>()));

// The constraint of a friend can depend on nothing but its own parameters.
template <class T> struct Friend {
  consteval { queue_injection(^^{ template <class U> friend int befriended(U) requires Same<U, int>; }); }
};
Friend<int> friends;

// A name of the class of the object, or the argument of the parameter: the one
// that is the type of the object.
struct NamesItself { using T = NamesItself; };
struct NamesOther { using T = int; };
template <class T> struct Destroy {
  consteval {
    queue_injection(^^{
      static void f(NamesItself *p) { p->~T(); }
      static void g(T *p) { p->~T(); }
    });
  }
};
Destroy<int> destroy1;
Destroy<NamesOther> destroy2;
Destroy<NamesItself> destroy3;

// A reflection of the argument.
template <class T> struct Reflect {
  consteval { queue_injection(^^{ static constexpr auto x = ^^T, y = ^^const T; static constexpr [:^^T:] z = 1; }); }
};
static_assert(Reflect<int>::x == (^^int) && Reflect<int>::y == (^^const int) && Reflect<const int>::x == (^^const int));
static_assert(Reflect<int>::z == 1);

// There is nothing left to instantiate in an explicit instantiation, or when a
// local class is instantiated.
template <class T> struct Explicit {
  consteval {
    queue_injection(^^{
      struct In { T x; int f() { return 1; } };
      enum E { e };
      enum class F : T;
      static inline T v = 4;
      T field = 3;
    });
  }
};
template struct Explicit<int>;
extern template struct Explicit<long>;

template <class T> int local() {
  struct L {
    consteval { queue_injection(^^{ struct In { T x; }; enum E { e = 3 }; int field = 2; }); }
  };
  return L::e + L().field + typename L::In{1}.x;
}
int locals = local<int>();

// Static data members are emitted where they are used.
int init();
template <class T> struct Static {
  consteval {
    queue_injection(^^{
      static inline T constant = 4;
      static inline T dynamic = init();
      static inline T unused = init();
      static constexpr T address = 5;
      static inline int registered = init();
      struct In { static inline T nested = 6; };
    });
  }
};

// So are those of a friend template, of a partial specialization of a variable
// template, and of a template that shares its name with a member of the class
// template.
template <class T> struct Friends {
  consteval {
    queue_injection(^^{
      template <class U> friend int constrained(Friends, U) requires Same<U, long> { return 1; }
      template <class U> friend constexpr int body(Friends, U u) { U v = u; return sizeof(v) + sizeof(T) * 10; }
      friend constexpr int abbreviated(Friends, auto u) requires Same<decltype(u), long> { return 3; }
    });
  }
};
template <class T, class U> concept CanCallFriend = requires(T t, U u) { constrained(t, u); };
static_assert(CanCallFriend<Friends<int>, long> && !CanCallFriend<Friends<int>, int>);
static_assert(body(Friends<int>(), 1L) == 48 && body(Friends<long>(), 'c') == 81);
static_assert(abbreviated(Friends<int>(), 1L) == 3);

// Nothing is injected here: the friends are those of a partial and of an explicit
// specialization of a template without a definition.
template <class... Ts> struct Undefined;
template <class T, class... R> struct Undefined<T, R...> {
  template <class U> friend constexpr int friendOf(const Undefined &, U) requires Same<U, T> { return sizeof(T); }
  struct Inner { template <class U> friend constexpr int friendOfInner(const Inner &, U) requires Same<U, T> { return sizeof(T); } };
};
template <> struct Undefined<> { template <class U> friend constexpr int friendOf(const Undefined &, U) requires Same<U, int> { return 1; } };
static_assert(friendOf(Undefined<long, char>(), 1L) == 8 && friendOf(Undefined<>(), 1) == 1);
static_assert(friendOfInner(Undefined<long>::Inner(), 1L) == 8);

template <class T> struct Partial {
  int f(T);
  template <class U> struct S;
  template <class U> static constexpr int handwritten = 1;
  consteval {
    queue_injection(^^{
      template <class U> static constexpr int v = sizeof(U);
      template <class U> static constexpr int v<U *> = 100 + sizeof(U);
      template <class U> static constexpr int handwritten<U *> = sizeof(U);
      template <class U> static constexpr U f(U u, U) requires Same<U, long> { return u; }
      template <class U> struct S<U *> { U q; };
    });
  }
};
static_assert(Partial<char>::v<long> == 8 && Partial<char>::v<long *> == 108);
static_assert(Partial<char>::handwritten<long> == 1 && Partial<char>::handwritten<long *> == 8);
static_assert(Partial<char>::f(5L, 1L) == 5);
static_assert(same<decltype(Partial<char>::S<long *>().q), long>);

#endif

#if defined(CODEGEN) || defined(USE)
// (An odr-use that no code comes from.)
template <int *> void user() {}
template void user<&Static<long>::registered>();
int use() {
  const int *p = &Static<int>::address;
  return Static<int>::constant + Static<int>::dynamic + *p + Static<int>::In::nested;
}
#endif

// CHECK-NOT: @_ZN6StaticIiE6unusedE
// CHECK-DAG: @_ZN6StaticIiE8constantE = linkonce_odr global i32 4, comdat
// CHECK-DAG: @_ZN6StaticIiE7dynamicE = linkonce_odr global i32 0, comdat
// CHECK-DAG: @_ZN6StaticIlE10registeredE = linkonce_odr global i32 0, comdat
// CHECK-DAG: @_ZN6StaticIiE7addressE = linkonce_odr constant i32 5, comdat
// CHECK-DAG: @_ZN6StaticIiE2In6nestedE = linkonce_odr global i32 6, comdat
// CHECK-NOT: @_ZN6StaticIiE6unusedE
