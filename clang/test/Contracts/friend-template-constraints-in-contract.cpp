// RUN: %clang_cc1 -std=c++29 -fsyntax-only -fcxx-exceptions -verify %s
// expected-no-diagnostics

// The contracts of a friend function template are substituted with the arguments
// of the class first: the constraints in them name the parameters of the
// function template after it, and are not evaluated before its arguments are
// known.
template <class T, int N> concept Size = sizeof(T) == N;

template <class T> struct OutOfClass {
  template <class U> friend constexpr int f(OutOfClass, U X)
      pre([](auto Z) requires(sizeof(T) == 1 && sizeof(U) == 8 && sizeof(Z) == 4) { return true; }(1))
      pre([]<Size<sizeof(T)> Z>(Z) { return true; }('a'))
      pre([]<class Z> requires(sizeof(T) == 1 && sizeof(U) == 8) (Z) { return true; }(0))
      pre([](Size<sizeof(T)> auto Z) { return true; }('a'))
      pre(requires { requires [](U Z) { return true; }(1); })
      pre(requires { requires [](auto Z) { return sizeof(U) == 8 && sizeof(T) == 1; }(1); })
      pre([](U Z) { return requires { requires [](U W) { return true; }(1); }; }(2))
      pre(requires { requires Size<decltype([](U Z) { return Z; }(1)), 8>; { X + 1 } -> Size<8>; });
};
OutOfClass<char> C;
template <class U> constexpr int f(OutOfClass<char>, U X) { return 5; }
static_assert(f(C, 0LL) == 5);

template <class T> struct Overloaded {
  template <class U> friend constexpr bool g(Overloaded, U X)
      pre([] {
        struct S {
          T A; U B;
          static constexpr bool h(U Z) { return requires { requires [](U W) { return sizeof(T) == 4 && sizeof(U) == 1; }(1); }; }
        };
        return S::h(1) && sizeof(S) == 8;
      }());
};
Overloaded<int> I;
template <class U> constexpr bool g(Overloaded<int>, U X) { return true; }
static_assert(g(I, 'a'));

template <class T> struct InClass {
  template <class U> friend constexpr int h(InClass, U X)
      pre(requires { requires [](U Z) { return sizeof(T) == 1; }(1); }) { return 6; }
};
InClass<char> D;
template <class U> constexpr int h(InClass<char>, U X);
static_assert(h(D, 0) == 6);

// Where the friend is defined in the class, the constraint of a lambda is as it
// was written and has the arguments of the class too.
template <class T> struct DefinedInClass {
  template <class U> friend constexpr int d1(DefinedInClass, U X)
      pre([](auto Z) requires(sizeof(U) == 8 && sizeof(T) == 1) { return true; }(X)) { return 1; }
  template <int M> friend constexpr int d2(DefinedInClass)
      pre([](auto Z) requires(M == 5 && sizeof(T) == 1) { return true; }(1)) { return 2; }
  template <template <class> class M> friend constexpr int d3(DefinedInClass)
      pre([](auto Z) requires(sizeof(M<T>) == 1) { return true; }(1)) { return 3; }
  template <class U> friend constexpr int d4(DefinedInClass, U X)
      pre([]<Size<sizeof(U)> Z>(Z) { return true; }(X)) {
    contract_assert([](auto Z) requires(sizeof(U) == 8 && sizeof(T) == 1) { return true; }(X));
    return 4;
  }
};
template <class T> struct Empty {};
static_assert(d1(DefinedInClass<char>(), 0LL) == 1);
static_assert(d2<5>(DefinedInClass<char>()) == 2);
static_assert(d3<Empty>(DefinedInClass<char>()) == 3);
static_assert(d4(DefinedInClass<char>(), 0LL) == 4);

// A nested requirement that names the class only, before one that names the
// function.
template <class T> struct TwoRequirements {
  template <class U> friend constexpr int t1(TwoRequirements, U X)
      pre(requires { requires Size<T, 1>; requires Size<U, 4>; }) { return 1; }
  template <class U> friend constexpr int t2(TwoRequirements, U X)
      pre(!requires { requires Size<T, 2>; requires Size<U, 4>; });
};
static_assert(t1(TwoRequirements<char>(), 0) == 1);
TwoRequirements<char> R;
template <class U> constexpr int t2(TwoRequirements<char>, U X) { return 2; }
static_assert(t2(R, 0) == 2);

// A constraint that names the parameters of the lambda, also a pack.
template <class T> struct NamesParameters {
  template <class U> friend constexpr int n1(NamesParameters, U X)
      pre([](auto... Z) requires((sizeof(Z) >= 4) && ...) { return sizeof...(Z) == 2; }(X, 1))
      pre([](auto Y, auto... Z) requires(sizeof(Y) == 8 && sizeof...(Z) == 1) { return true; }(X, 1));
  template <class U> friend constexpr int n2(NamesParameters, U X)
      pre([](auto... Z) requires((sizeof(Z) >= 4) && ...) { return sizeof...(Z) == 2; }(X, 1)) { return 2; }
};
NamesParameters<char> N;
template <class V> constexpr int n1(NamesParameters<char>, V X) { return 1; }
static_assert(n1(N, 0LL) == 1);
static_assert(n2(N, 0LL) == 2);

// The type-constraint of a compound requirement is no constraint of a lambda.
template <class T, class V> concept Is = __is_same(T, V);
template <class T> struct CompoundRequirement {
  template <class U> friend constexpr int c1(CompoundRequirement, U X)
      pre(requires { { T() } -> Size<1>; { U(X) } -> Size<sizeof(U)>; }) { return 1; }
  template <class U> friend constexpr int c2(CompoundRequirement, U X)
      pre([](auto Z) { return requires { { Z } -> Is<T &>; }; }(T()))
      pre(![](auto Z) { return requires { { Z } -> Is<U &>; }; }(T())) { return 2; }
};
static_assert(c1(CompoundRequirement<char>(), 0L) == 1);
static_assert(c2(CompoundRequirement<char>(), 0L) == 2);

// A constrained lambda and a pack of the function that is defined later.
template <class... T> struct PackOfFunction {
  template <class... U> friend constexpr int p1(PackOfFunction, U... X)
      pre((... && [](auto Z) requires(sizeof(Z) >= 4) { return true; }(X)))
      pre([](auto Z) requires(sizeof...(T) == 1 && sizeof...(U) == 2) { return true; }(0));
};
PackOfFunction<char> F;
template <class... V> constexpr int p1(PackOfFunction<char>, V... X) { return 1; }
static_assert(p1(F, 0L, 0) == 1);

// The constraints in the template parameter list of the lambda.
template <class T> struct ConstrainedParameters {
  template <class... U> friend constexpr int q1(ConstrainedParameters, U... X)
      pre([](Size<sizeof(T)> auto Z) { return true; }('a'))
      pre([]<class Z> requires Size<Z, 1>(Z) { return true; }('a'))
      pre((... && [](Size<sizeof(X)> auto Z) { return true; }(X)));
};
ConstrainedParameters<char> CP;
template <class... V> constexpr int q1(ConstrainedParameters<char>, V... X) { return 1; }
static_assert(q1(CP, 1, 2L) == 1);
