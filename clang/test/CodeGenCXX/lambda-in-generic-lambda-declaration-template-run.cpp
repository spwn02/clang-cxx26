// RUN: %clangxx -std=c++23 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++23 -O2 %s -o %t
// RUN: %t

// A lambda-expression in the declaration of the call operator of a generic
// lambda (see lambda-in-generic-lambda-declaration-run.cpp), in the places where
// it was not made right:
//
//  - the closure type of such a lambda is a local entity of the call operator,
//    and the call operator is local to what the generic lambda is in: the
//    linkage of the closure type was computed from the linkage of the call
//    operator, whose type is the one that names the closure type, and so on
//    until the stack was exhausted (a function template or an inline variable
//    that holds the generic lambda; the type of the call of it compared with
//    the one of another);
//  - a lambda in it that copies a parameter of the generic lambda
//    ('[x] { return x; }'): in a template, the parameter has the type of a
//    template parameter until the call operator is declared as a template, and
//    the closure type was laid out then ("!T->isDependentType()");
//  - a lambda in its trailing requires-clause: the name of the call operator,
//    which holds the requires-clause, holds the name of the closure type, which
//    is local to the call operator, and so on until the stack was exhausted.

template <class T, class U> inline constexpr bool same = false;
template <class T> inline constexpr bool same<T, T> = true;

// What the call operators do is not a constant expression, so that they are
// code: the names are looked at by the linker.
int calls = 0;
int count() { return ++calls; }

//===----------------------------------------------------------------------===//
// The linkage of the closure type.
//===----------------------------------------------------------------------===//
template <class T> auto makeGeneric() {
  return [](auto) -> decltype([] {}) { count(); return {}; };
}
template <class T> auto makeNonGeneric() {
  return []() -> decltype([] {}) { count(); return {}; };
}
template <class T> auto makeCapturing(T t) {
  return [t](auto) -> decltype([] {}) { count(); return {}; };
}
template <class T> auto makeNested() {
  return [](auto) -> decltype([](auto) -> decltype([] {}) { return {}; }) {
    count();
    return {};
  };
}
inline auto inlineNonGeneric = []() -> decltype([] {}) { count(); return {}; };
inline auto inlineGeneric = [](auto) -> decltype([] {}) { count(); return {}; };
struct Holder {
  static inline auto member = [](auto) -> decltype([] {}) { count(); return {}; };
  template <class T> static auto make() {
    return [](auto) -> decltype([] {}) { count(); return {}; };
  }
};
template <class T> struct ClassTemplate {
  static inline auto member = [](auto) -> decltype([] {}) { count(); return {}; };
  auto get() { return [](auto) -> decltype([] {}) { count(); return {}; }; }
};
// The closure type of a lambda that is in a function with an internal type
// has internal linkage still.
namespace {
struct Hidden {};
}
template <class T> auto makeHidden() {
  return [](Hidden) -> decltype([] {}) { count(); return {}; };
}

int linkage() {
  auto a = makeGeneric<int>();
  static_assert(same<decltype(a(1)), decltype(a(2))>);
  static_assert(!same<decltype(a(1)), decltype(a(2L))>);
  auto b = makeNonGeneric<int>();
  static_assert(same<decltype(b()), decltype(b())>);
  auto c = makeCapturing(3);
  static_assert(same<decltype(c(1)), decltype(c(2))>);
  auto d = makeNested<int>();
  static_assert(same<decltype(d(1)), decltype(d(2))>);
  static_assert(same<decltype(inlineNonGeneric()), decltype(inlineNonGeneric())>);
  static_assert(same<decltype(inlineGeneric(1)), decltype(inlineGeneric(2))>);
  static_assert(same<decltype(Holder::member(1)), decltype(Holder::member(2))>);
  auto e = Holder::make<int>();
  static_assert(same<decltype(e(1)), decltype(e(2))>);
  static_assert(same<decltype(ClassTemplate<int>::member(1)),
                     decltype(ClassTemplate<int>::member(2))>);
  ClassTemplate<int> ct;
  auto f = ct.get();
  static_assert(same<decltype(f(1)), decltype(f(2))>);
  auto h = makeHidden<int>();
  static_assert(same<decltype(h(Hidden{})), decltype(h(Hidden{}))>);
  // Called, so that the call operators are code.
  a(1); a(2L); b(); c(1); d(1); inlineNonGeneric(); inlineGeneric(1);
  Holder::member(1); e(1); ClassTemplate<int>::member(1); f(1); h(Hidden{});
  return calls == 12 ? 0 : 1;
}

//===----------------------------------------------------------------------===//
// A lambda that copies a parameter.
//===----------------------------------------------------------------------===//
template <class T> int copyCapture() {
  auto l = [](auto x) -> decltype([x] { return x; }()) { return x; };
  static_assert(same<decltype(l(1)), int>);
  static_assert(same<decltype(l('c')), char>);
  return int(l(1)) + int(l(T(2)));
}
template <class T> int defaultCapture() {
  auto l = [](auto x) -> decltype([=] { return x; }()) { return x; };
  static_assert(same<decltype(l(1L)), long>);
  return int(l(T(4)));
}
template <class T> struct CopyMember {
  int f() {
    auto l = [](auto x) -> decltype([x] { return x; }()) { return x; };
    return int(l(T(8)));
  }
  static int g() {
    auto l = [](auto x) -> decltype([=] { return x; }()) { return x; };
    return int(l(T(16)));
  }
  template <class U> int h(U u) {
    auto l = [](auto x, U y) -> decltype([x, y] { return x + y; }()) {
      return x + y;
    };
    return int(l(T(1), u));
  }
};
int copyCaptures() {
  if (copyCapture<int>() != 3 || defaultCapture<int>() != 4)
    return 1;
  if (CopyMember<int>{}.f() != 8 || CopyMember<int>::g() != 16 ||
      CopyMember<int>{}.h(2) != 3)
    return 2;
  // Not in a template.
  auto l = [](auto x) -> decltype([x] { return x; }()) { return x; };
  static_assert(same<decltype(l(1)), int>);
  return l(5) == 5 ? 0 : 3;
}

//===----------------------------------------------------------------------===//
// A lambda in the requires-clause.
//===----------------------------------------------------------------------===//
auto requiresGeneric = [](auto x) requires (sizeof([] { return 1; }()) == 4) {
  count();
  return x;
};
template <class T> int requiresInTemplate() {
  auto l = [](auto x) requires (sizeof([] { return 1; }()) == 4) {
    count();
    return x;
  };
  return int(l(T(7)));
}
template <class T> struct RequiresMember {
  static int f() {
    auto l = []<class U>(U u) requires (sizeof([] { return 1; }()) == 4) {
      count();
      return u;
    };
    return int(l(T(9)));
  }
};
// A lambda that is not generic has a requires-clause in a template; a
// lambda in the requires-clause of one in the requires-clause of another, and
// one that copies a parameter.
template <class T> int nonGenericInTemplate() {
  auto l = []() requires (sizeof([] { return 1; }()) == 4) { return count(); };
  return l() > 0 ? 1 : 0;
}
template <class T> int nestedRequires() {
  auto l = [](auto x) requires (
      sizeof([](auto y) requires (sizeof([] { return 1; }()) == 4) {
        return y;
      }(1)) == 4) {
    return x;
  };
  return l(3);
}
struct RequiresMemberTemplate {
  template <class T> int member() {
    auto l = []<class U>(U u) requires (sizeof([u] { return u; }()) == 4) {
      return u;
    };
    return l(5);
  }
};
auto requiresCopy = [](auto x) requires (sizeof([x] { return x; }()) >= 1) {
  return count() + 1;
};

int requiresClauses() {
  if (requiresGeneric(5) != 5 || requiresGeneric('c') != 'c')
    return 1;
  if (requiresInTemplate<int>() != 7 || RequiresMember<int>::f() != 9)
    return 2;
  if (nonGenericInTemplate<int>() != 1 || nestedRequires<int>() != 3 ||
      RequiresMemberTemplate{}.member<int>() != 5)
    return 3;
  if (requiresCopy(2) <= 1 || requiresCopy('c') <= 1)
    return 4;
  return 0;
}

int main() {
  if (int r = linkage())
    return 10 + r;
  if (int r = copyCaptures())
    return 20 + r;
  if (int r = requiresClauses())
    return 30 + r;
  return 0;
}
