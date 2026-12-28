// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2

// A static variable of a do-expression in a fold-expression is one variable
// for each element of the pack, and so is one of a match in it. Two that the
// body declares in two places are two variables.

template <class T> int id(const T &) { static int n; return ++n; }

template <class... U> int f(int v, U... u) {
  int s = 0;
  ((s = s * 10 + do {
     (void)u;
     if (v == 7) { static int n; do_return ++n; } else { static int n; do_return ++n; }
   }), ...);
  return s;
}

template <class T> struct X {
  template <class... U> int g(int v, U... u) {
    int s = 0;
    auto in = [&](auto w) {
      ((s = s * 10 + match (v) {
          case int k => do { (void)u; struct A { int q; }; static int n = k * 0; ++n; do_return n + id(A{1}); };
        }), ...);
    };
    in(1);
    in(2L);
    return s;
  }
};

template <class T> int h(int v, T) {
  int s = 0;
  template for (auto u : {1, 2}) {
    s = s * 10 + match (v) {
      case 7 => do { static int n; do_return ++n; };
      case auto k => do { static int n; do_return ++n; };
    };
  }
  return s;
}

int main() {
  int bad = 0;
  auto is = [&](int got, int want) { bad += got != want; };
  is(f(7, 1, 2L), 11), is(f(9, 1, 2L), 11), is(f(6, 1, 2L), 22), is(f(5, 1, 2L), 33);
  is(h(7, 2L), 11), is(h(9, 2L), 11), is(h(6, 2L), 22), is(h(5, 2L), 33);
  X<int> x;
  is(x.g(7, 1, 2L), 2222), is(x.g(9, 1, 2L), 4444);
  return bad;
}
