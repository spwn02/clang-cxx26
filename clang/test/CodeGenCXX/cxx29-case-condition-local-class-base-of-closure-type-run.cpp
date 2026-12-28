// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2

// A local class of a handler whose base class is the closure type of a lambda
// of the handler, or a specialization of a template for it. The copy of the
// handler has another closure type: the base class was still the one of the
// handler as it was written, and so was what a using-declaration in the class
// names (an inherited constructor, a member, a type).

extern "C" int printf(const char *, ...);

struct P {
  int a, b;
};
template <class F> int &count() {
  static int n = 0;
  return n;
}
template <class F> struct B : F {
  int k = 5;
  B(F f) : F(f) {}
  B(F f, int k) : F(f), k(k) {}
  int h() { return k; }
  int h(int q) { return k + q; }
  template <class T> int t(T x) { return k * x; }
  using R = int;
};
template <class... F> struct O : F... {
  using F::operator()...;
};
template <class... F> O(F...) -> O<F...>;
int constructors(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [v] { return v; };
    struct A : B<decltype(l)> {
      using B<decltype(l)>::B;
    };
    A a(l, 7), b(l);
    count<A>()++;
    return a() * 100 + a.k * 10 + b.k;
  }
  return 0;
}
int names(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [v] { return v; };
    using L = decltype(l);
    struct A : B<L> {
      A(L m) : B<L>(m) {}
      using B<L>::h;
      using B<L>::t;
      using typename B<L>::R;
      R h(int, int) { return h() + h(1) + t(2); }
    };
    return A(l).h(1, 1) + v;
  }
  return 0;
}
int overloads(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [v] { return v; };
    auto m = [v](int x) { return v + x; };
    struct A : decltype(l), decltype(m) {
      using decltype(l)::operator();
      using decltype(m)::operator();
    };
    A a{l, m};
    O o{l, m};
    return a() + a(10) + o() + o(20);
  }
  return 0;
}
int localBase(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    struct Z {
      int g() { return 4; }
    };
    struct Y : Z {
      using Z::g;
      int g(int x) { return g() + x; }
    };
    return Y{}.g(v);
  }
  return 0;
}
template <class T> int inTemplate(T p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [v] { return v; };
    struct A : B<decltype(l)> {
      using B<decltype(l)>::B;
      using B<decltype(l)>::h;
      T q;
    };
    A a(l, 3);
    return a() + a.h() + a.h(1);
  }
  return 0;
}
int inGenericLambda(P p) {
  return [](auto p) {
    if (case [0, int v] or [int v, 0] = p) {
      auto l = [v] { return v; };
      struct A : B<decltype(l)> {
        using B<decltype(l)>::B;
      };
      return A(l, 3)() + A(l).k;
    }
    return 0;
  }(p);
}
int inMatch(P p) {
  return match (p) {
    case [0, int v] or [int v, 0] =>
      do {
        auto l = [v] { return v; };
        struct A : B<decltype(l)> {
          using B<decltype(l)>::B;
        };
        A a(l, 7);
        do_return a() + a.k;
      };
    case _ => 0;
  };
}
template <class T> int twoTypes(T p) {
  int r = 0;
  if (case [0, auto v] or [auto v, 0] = p) {
    auto l = [v] { return v; };
    struct A : B<decltype(l)> {
      using B<decltype(l)>::B;
    };
    A a(l, 7);
    r = (int)a() + a.k + sizeof(a());
  }
  return r;
}
struct Q {
  int a;
  long b;
};

static int Failed = 0;
static void check(int Line, int Value, int Expected) {
  if (Value == Expected)
    return;
  Failed = 1;
  printf("line %d: %d, expected %d\n", Line, Value, Expected);
}
#define CHECK(Call, Expected) check(__LINE__, Call, Expected)

int main() {
  CHECK(constructors({0, 3}), 375);
  CHECK(constructors({3, 0}), 375);
  CHECK(names({0, 3}), 24);
  CHECK(names({3, 0}), 24);
  CHECK(overloads({0, 3}), 42);
  CHECK(overloads({3, 0}), 42);
  CHECK(localBase({0, 3}), 7);
  CHECK(localBase({3, 0}), 7);
  CHECK(inTemplate(P{0, 3}), 10);
  CHECK(inTemplate(P{3, 0}), 10);
  CHECK(inGenericLambda({0, 3}), 8);
  CHECK(inGenericLambda({3, 0}), 8);
  CHECK(inMatch({0, 3}), 10);
  CHECK(inMatch({3, 0}), 10);
  CHECK(twoTypes(Q{0, 3}), 10 + (int)sizeof(long));
  CHECK(twoTypes(Q{3, 0}), 10 + (int)sizeof(int));
  return Failed;
}
