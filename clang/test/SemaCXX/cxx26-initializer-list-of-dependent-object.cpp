// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// Whether the value of a variable is one that only an immediate function can
// have was evaluated for the initializer list of an object of a dependent type,
// which has no type yet: an assertion failed for the member of an lvalue in it.

struct P {
  int a, b;
};
template <class T> struct V {
  T t;
};

template <class T> int member(P p) {
  V<T> v{p.a};
  V<T> w = {p.b};
  static P s;
  static V<T> x{s.a};
  return v.t + w.t + x.t;
}

template <int U> int localClass(P p) {
  struct N {
    int x;
  };
  N n{p.a};
  const N m{p.b};
  return n.x + m.x;
}

template <class T> struct S {
  struct N {
    int x;
  };
  int f(P p) {
    N n{p.a};
    return n.x;
  }
};

int use(P p) {
  auto l = [p](auto) {
    struct N {
      int x;
    };
    N n{p.a};
    return n.x;
  };
  return member<int>(p) + localClass<1>(p) + S<int>().f(p) + l(1);
}

#if __cplusplus > 202302L
int expansion(P p) {
  int sum = 0;
  template for (constexpr int i : {0, 1}) {
    struct N {
      int x;
    };
    N n{p.a};
    sum += n.x + i;
  }
  return sum;
}
#endif
