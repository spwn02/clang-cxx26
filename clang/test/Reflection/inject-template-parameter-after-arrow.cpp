// RUN: %clang_cc1 %s -std=c++29 -fcxx-exceptions -fsyntax-only -verify
// expected-no-diagnostics

// A token sequence that is written in a template names the parameters of the
// template. After `->` such a name is the type that a function returns, or a
// member that is spelled alike: the parser of the injected tokens tells.

#include "Inputs/token-sequence.h"

namespace std::meta {
using info = decltype(^^::);
consteval auto queue_injection(token_sequence) -> void;
}
using std::meta::queue_injection;
using std::meta::token_sequence;

template <class T, class U> inline constexpr bool same = false;
template <class T> inline constexpr bool same<T, T> = true;
template <class T, class U> concept Same = same<T, U>;

__macro members(token_sequence body) { return body; }

struct HasNested { using type = short; };

template <class T> struct ReturnTypes {
  T v;
  consteval {
    queue_injection(^^{
      auto value() -> T { return v; }
      auto lvalue() & -> T& { return v; }
      auto rvalue() && -> T&& { return static_cast<T &&>(v); }
      auto pointer() -> T* { return &v; }
      auto constant() const noexcept -> const T& { return v; }
      auto no_throw() const noexcept(sizeof(T) > 0) -> T { return v; }
      auto (*function)(T) -> T;
      auto (ReturnTypes::*member)() -> T;
      template <class U> auto both(U) -> T { return v; }
      template <class U> requires requires(U u) { { u + 1 } -> Same<T>; } int check(U) { return 1; }
      int lambdas() {
        return [](auto x) -> T { return x; }(3) + [] -> T { return 1; }() +
               [this]() mutable -> T { return v; }() + do -> T { do_return 1; } +
               match (1) -> T { case _ => 2; };
      }
    });
  }
  members!(
    auto from_macro() & -> T& { return v; }
    auto from_macro_const() const -> const T& { return v; }
  );
};

using R = ReturnTypes<int>;
static_assert(same<decltype(&R::value), int (R::*)()>);
static_assert(same<decltype(&R::lvalue), int &(R::*)() &>);
static_assert(same<decltype(&R::rvalue), int &&(R::*)() &&>);
static_assert(same<decltype(&R::pointer), int *(R::*)()>);
static_assert(same<decltype(&R::constant), const int &(R::*)() const noexcept>);
static_assert(same<decltype(&R::no_throw), int (R::*)() const noexcept>);
static_assert(same<decltype(R::function), int (*)(int)>);
static_assert(same<decltype(R::member), int (R::*)()>);
static_assert(same<decltype(&R::from_macro), int &(R::*)() &>);
static_assert(same<decltype(&R::from_macro_const), const int &(R::*)() const>);
static_assert(requires(R r) { r.both(1L); r.check(1); r.lambdas(); });

template <class T, int N, template <class> class C, class U> struct Several {
  consteval {
    queue_injection(^^{
      auto nested() -> typename T::type;
      auto array() -> char (&)[N];
      auto of_template() -> C<U>;
      C<U> in_front();
      C<T> *member;
      auto last() -> U;
    });
  }
};
template <class> struct Box {};
template <class T> using Pointer = T *;
using V = Several<HasNested, 3, Box, long>;
static_assert(same<decltype(&V::nested), short (V::*)()>);
static_assert(same<decltype(&V::array), char (&(V::*)())[3]>);
static_assert(same<decltype(&V::of_template), Box<long> (V::*)()>);
static_assert(same<decltype(&V::in_front), Box<long> (V::*)()>);
static_assert(same<decltype(V::member), Box<HasNested> *>);
static_assert(same<decltype(&V::last), long (V::*)()>);
static_assert(same<decltype(&Several<HasNested, 3, Pointer, long>::of_template),
                   long *(Several<HasNested, 3, Pointer, long>::*)()>);

// The names of members.
struct Object {
  int T = 1;
  int N = 2;
  struct Inner { int T = 3; } inner;
  template <class A> constexpr int C() const { return sizeof(A); }
  constexpr const Object *operator->() const { return this; }
  constexpr const Object &self() const { return *this; }
  constexpr const Object *address() const { return this; }
};
template <class> struct Base {
  int T = 4;
  constexpr int in_base() const { return 5; }
};
template <class T, int N, template <class> class C> struct Members : Base<T> {
  consteval {
    queue_injection(^^{
      static constexpr int plain(const Object &o, const Object *p) {
        return o.T + p->T + (p)->T + o.self().T + o.self()->T + o.address()->T + Object{}->T + o.inner.T;
      }
      static constexpr int value(const Object &o, const Object *p) { return o.N + p->N + o.address()->N; }
      static constexpr int templates(const Object &o, const Object *p) {
        return o.C<T>() + p->C<T>() + o.address()->C<T>() + o.address()->template C<T>();
      }
      constexpr int own() const { return this->T + Members::T + (this)->T; }
      static constexpr int designated() { Object::Inner i = {.T = 6}; return i.T; }
      static constexpr int in_scope(const T *p) { return p->T::in_base() + (p)->T::in_base() + (*p).T::in_base(); }
    });
  }
};
using M = Members<Base<int>, 9, Box>;
constexpr Object object;
static_assert(M::plain(object, &object) == 10);
static_assert(M::value(object, &object) == 6);
static_assert(M::templates(object, &object) == 4 * sizeof(Base<int>));
static_assert(M{}.own() == 12);
static_assert(M::designated() == 6);
constexpr Base<int> base;
static_assert(M::in_scope(&base) == 15);

// The class of the object has a member of that name: it is found first.
struct Hides : Base<int> { using T = Base<int>; };
template <class T> struct Qualified {
  consteval {
    queue_injection(^^{ static constexpr int f(const Hides *p) { return p->T::in_base(); } });
  }
};
static_assert(Qualified<int>::f(&static_cast<const Hides &>(Hides())) == 5);

// Destructors.
struct Counts {
  int &n;
  constexpr ~Counts() { ++n; }
};
template <class T> struct Destroy {
  consteval {
    queue_injection(^^{
      static constexpr void f(T *p) { p->~T(); }
      static constexpr void g(T *p) { (*p).~T(); }
      static constexpr void h(T *p) { (p)->~T(); }
    });
  }
};
template struct Destroy<int>;
template struct Destroy<Counts>;
template struct Destroy<int *>;

// An interpolated member is that member.
template <class T> struct Interpolated {
  consteval {
    queue_injection(^^{ static constexpr int f(const Object *p) { return p->\(^^Object::N) + p->\(^^Object::T); } });
  }
};
static_assert(Interpolated<int>::f(&object) == 3);
