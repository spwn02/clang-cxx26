// RUN: %clang_cc1 -std=c++26 -fcontract-evaluation-semantic=enforce -emit-llvm-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fcontract-evaluation-semantic=enforce -emit-llvm-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -fexperimental-new-constant-interpreter -DNO_CONSTANT_EVALUATION %s

// A declaration that omits the function-contract-specifier-seq has the one of
// the first declaration ([dcl.contract.func]p3). Nothing in it is declared a
// second time: what was specialized for the closure type of a lambda in a
// predicate was the one for another type in the definition ("no viable
// conversion", "cannot initialize object parameter").

// expected-no-diagnostics

template <class F> constexpr bool call(F f) { return f(); }
template <class F, class G> constexpr auto call2(F f, G g) { return f(g); }

// A friend of a specialization for the closure type.
template <class F> struct W {
  F f;
  friend constexpr bool test(const W &w) { return w.f(); }
};
constexpr int friendOfClass(const int q) pre(test(W{[&] { return q > 0; }}));
constexpr int friendOfClass(const int q) { return q; }

// A variable template.
template <class F>
constexpr bool (*Pointer)(const F &) = [](const F &f) { return f(); };
constexpr int variableTemplate(const int q) pre([&] {
  auto l = [&] { return q > 0; };
  return Pointer<decltype(l)>(l);
}());
constexpr int variableTemplate(const int q) { return q; }

// A class template that is a member of a specialization.
template <class T> struct A {
  template <class F> struct K {
    F f;
    constexpr bool get() const { return f(); }
  };
};
constexpr int memberTemplate(const int q) pre([&] {
  auto l = [&] { return q > 0; };
  return typename A<decltype(l)>::template K<decltype(l)>{l}.get();
}());
constexpr int memberTemplate(const int q) { return q; }

// A lambda that a generic lambda returns.
struct X {
  constexpr int f(const int q) const
      pre(call(call2([](auto f) { return [f] { return f(); }; },
                     [&] { return q > 0; })));
};
constexpr int X::f(const int q) const { return q; }

// An expansion statement.
constexpr int expansion(const int q) pre([&] {
  int s = 0;
  template for (constexpr int e : {1, 2}) {
    s += e;
  }
  return s == 3 && q > 0;
}());
constexpr int expansion(const int q) { return q; }

template <class T> constexpr int expansionT(const T q) pre([&] {
  int s = 0;
  template for (constexpr int e : {1, 2}) {
    s += e;
  }
  return s == 3 && q > 0;
}());
template <class T> constexpr int expansionT(const T q) { return q; }
template int expansionT<int>(const int);

// An operand that is not evaluated, in a template.
template <class T>
constexpr int unevaluated(const T q)
    pre(sizeof(call([] { return true; })) == 1 && q > 0);
template <class T> constexpr int unevaluated(const T q) { return q; }
template int unevaluated<int>(const int);

// The first declaration is a friend that a class template declares.
template <class T> struct Declares {
  friend constexpr int declaredByFriend(const int q) pre(q > 0);
};
Declares<int> declares;
constexpr int declaredByFriend(const int q) { return q; }

// The member of a partial specialization, with a class that is nested in a
// local class.
template <class T> struct Partial;
template <class T> struct Partial<T *> {
  constexpr int f(const T q) const pre([&] {
    struct S {
      struct N {
        T v;
        constexpr T get() const { return v; }
      };
    };
    return typename S::N{q}.get() > 0;
  }());
};
template <class U> constexpr int Partial<U *>::f(const U q) const {
  return q;
}
template struct Partial<int *>;

// The parameters have other names, and a declaration without the specifier is
// in between.
constexpr int renamed(const int a, const int b) pre(call([&] {
  return a < b;
})) post(r : call([&] { return r == a + b; }));
constexpr int renamed(const int, const int);
constexpr int renamed(const int b, const int a) { return b + a; }

// The specifier is evaluated with the arguments of the call.
#ifndef NO_CONSTANT_EVALUATION
template <int> struct Int;
template <auto F, int... Args>
constexpr bool Evaluates = requires { typename Int<F(Args...)>; };

static_assert(Evaluates<friendOfClass, 1> && !Evaluates<friendOfClass, -1>);
static_assert(Evaluates<variableTemplate, 1> &&
              !Evaluates<variableTemplate, -1>);
static_assert(Evaluates<memberTemplate, 1> && !Evaluates<memberTemplate, -1>);
constexpr int member(int q) { return X().f(q); }
static_assert(Evaluates<member, 1> && !Evaluates<member, -1>);
static_assert(Evaluates<expansion, 1> && !Evaluates<expansion, -1>);
static_assert(Evaluates<expansionT<int>, 1> && !Evaluates<expansionT<int>, -1>);
static_assert(Evaluates<unevaluated<int>, 1> &&
              !Evaluates<unevaluated<int>, -1>);
static_assert(Evaluates<declaredByFriend, 1> &&
              !Evaluates<declaredByFriend, -1>);
constexpr int partial(int q) { return Partial<int *>().f(q); }
static_assert(Evaluates<partial, 1> && !Evaluates<partial, -1>);
static_assert(Evaluates<renamed, 1, 2> && !Evaluates<renamed, 2, 1>);
#endif
