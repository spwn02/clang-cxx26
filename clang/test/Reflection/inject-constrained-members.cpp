// RUN: %clang_cc1 %s -std=c++29 -fcxx-exceptions -fsyntax-only -verify

// What is injected into an entity that was instantiated from a template is
// created in a templated entity ([temp.pre]p8), and can have a trailing
// requires-clause, as the same declaration in the template can.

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
template <class T> concept Trivial = __is_trivially_destructible(T);

__macro members(token_sequence body) { return body; }

struct NotTrivial {
  NotTrivial();
  NotTrivial(const NotTrivial &);
  NotTrivial &operator=(const NotTrivial &);
  ~NotTrivial();
};

template <class T> struct Functions {
  consteval {
    queue_injection(^^{
      static constexpr int f() requires Trivial<T> { return 1; }
      static constexpr int f() requires (!Trivial<T>) { return 2; }
      static constexpr int more() requires Trivial<T> { return 1; }
      static constexpr int more() requires (Trivial<T> && Same<T, int>) { return 2; }
      static constexpr int only_int() noexcept(sizeof(T) == 4) requires Same<T, int> { return 3; }
      static constexpr int declared() requires Same<T, int>;
      template <class U> static constexpr int g(U) requires Same<U, T> { return 4; }
      template <class U> static constexpr int g(U) requires (!Same<U, T>) { return 5; }
      Functions() = default;
      explicit Functions(int) requires Same<T, int> {}
      operator int() const requires Same<T, int> { return 0; }
      friend constexpr int by_friend(Functions) requires Same<T, int> { return 6; }
    });
  }
};
static_assert(Functions<int>::f() == 1 && Functions<NotTrivial>::f() == 2);
static_assert(Functions<char>::more() == 1);
static_assert(Functions<int>::only_int() == 3 && noexcept(Functions<int>::only_int()));
static_assert(Functions<int>::g(1) == 4 && Functions<int>::g('a') == 5);
static_assert(by_friend(Functions<int>()) == 6);
static_assert(__is_constructible(Functions<int>, int) && !__is_constructible(Functions<char>, int));
static_assert(__is_convertible(Functions<int>, int) && !__is_convertible(Functions<char>, int));
template <class T> concept OnlyInt = requires { T::only_int(); T::declared(); };
template <class T> concept ByFriend = requires(T t) { by_friend(t); };
static_assert(OnlyInt<Functions<int>> && !OnlyInt<Functions<char>>);
static_assert(ByFriend<Functions<int>> && !ByFriend<Functions<char>>);
int not_satisfied = Functions<char>::only_int(); // expected-error {{invalid reference to function 'only_int': constraints not satisfied}}
// expected-note@-23 {{because 'Same<char, int>' evaluated to false}}
// expected-note@18 {{because 'same<char, int>' evaluated to false}}

// The special member functions of the class are the eligible ones.
template <class T> struct Special {
  T value;
  consteval {
    queue_injection(^^{
      Special();
      Special(const Special &) requires Trivial<T> = default;
      Special(const Special &) requires (!Trivial<T>) = delete;
      Special(Special &&) requires (!Trivial<T>);
      Special &operator=(const Special &) requires Trivial<T> = default;
      Special &operator=(Special &&) requires (!Trivial<T>);
      ~Special() requires Trivial<T> = default;
      ~Special() requires (!Trivial<T>) {}
    });
  }
};
static_assert(__is_trivially_copyable(Special<int>) && __is_trivially_destructible(Special<int>));
static_assert(__is_trivially_constructible(Special<int>, const Special<int> &));
static_assert(__is_trivially_assignable(Special<int> &, const Special<int> &));
static_assert(!__is_trivially_copyable(Special<NotTrivial>) && !__is_trivially_destructible(Special<NotTrivial>));
static_assert(!__is_constructible(Special<NotTrivial>, const Special<NotTrivial> &));
static_assert(__is_constructible(Special<NotTrivial>, Special<NotTrivial>));
static_assert(!__is_assignable(Special<NotTrivial> &, const Special<NotTrivial> &));
static_assert(__is_assignable(Special<NotTrivial> &, Special<NotTrivial>));

// A constrained member is preferred to one without constraints, and one that is
// not satisfied does not count.
template <class T> struct Preferred {
  consteval {
    queue_injection(^^{
      Preferred() {}
      Preferred() requires Trivial<T> = default;
      Preferred(const Preferred &) {}
      Preferred(const Preferred &) requires Trivial<T> = default;
      Preferred(Preferred &&) requires (!Trivial<T>);
      ~Preferred() {}
      ~Preferred() requires Trivial<T> = default;
    });
  }
};
static_assert(__is_trivially_constructible(Preferred<int>) && !__is_trivially_constructible(Preferred<NotTrivial>));
static_assert(__is_trivially_copyable(Preferred<int>) && !__is_trivially_copyable(Preferred<NotTrivial>));

// By a declaration macro, and in member classes.
template <class T> struct ByMacro {
  members!(
    ~ByMacro() requires Trivial<T> = default;
    ~ByMacro() {}
  );
  struct Member {
    members!(~Member() requires Trivial<T> = default; ~Member() {});
  };
  members!(struct Injected { ~Injected() requires Trivial<T> = default; ~Injected() {} };);
};
static_assert(__is_trivially_destructible(ByMacro<int>) && !__is_trivially_destructible(ByMacro<NotTrivial>));
static_assert(__is_trivially_destructible(ByMacro<int>::Member) && !__is_trivially_destructible(ByMacro<NotTrivial>::Member));
static_assert(__is_trivially_destructible(ByMacro<int>::Injected) && !__is_trivially_destructible(ByMacro<NotTrivial>::Injected));

// A local class of a function template.
template <class T> constexpr bool local() {
  struct Local {
    members!(~Local() requires Trivial<T> = default; ~Local() {});
  };
  return __is_trivially_destructible(Local);
}
static_assert(local<int>() && !local<NotTrivial>());

// Entities that are no templates' are not templated.
struct Plain {
  consteval { queue_injection(^^{ int f() requires true { return 1; } }); } // expected-error {{non-templated function cannot have a requires clause}} expected-note {{in member declarations injected into 'Plain'}}
};
template <> struct Functions<void> {
  consteval { queue_injection(^^{ int f() requires true { return 1; } }); } // expected-error {{non-templated function cannot have a requires clause}} expected-note {{in member declarations injected into 'Functions<void>'}}
};
template <class T> struct Virtual {
  consteval { queue_injection(^^{ virtual void f() requires Same<T, int> {} }); } // expected-error {{virtual function cannot have a requires clause}} expected-note {{in member declarations injected into 'Virtual<int>'}}
};
Virtual<int> v; // expected-note {{in instantiation of template class 'Virtual<int>' requested here}}
