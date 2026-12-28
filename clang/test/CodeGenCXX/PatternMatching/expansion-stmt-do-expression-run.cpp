// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -DIN_TEMPLATE %s -o %t
// RUN: %t

// The body of a do-expression that is in an expansion statement is a part of the
// function that the statement is in, also if the statement is in another one or
// in the handler of a case condition: naming a variable of the function was an
// error there ("reference to local variable declared in enclosing function").

#ifdef IN_TEMPLATE
#define FN(name, ...) template <class T> int name(T p __VA_OPT__(, ) __VA_ARGS__)
#else
#define FN(name, ...) int name(P p __VA_OPT__(, ) __VA_ARGS__)
#endif

struct P {
  int a, b;
};
int failures = 0;
void check(bool ok) { failures += !ok; }

FN(one_statement, int o) {
  int s = 0;
  template for (auto e : p) {
    int r = do -> int { do_return o * e; };
    s = s * 10 + r;
  }
  return s;
}
FN(nested, int o) {
  int s = 0;
  template for (auto y : p) {
    int k = y + 1;
    template for (auto e : {1, 2}) {
      s = s * 10 + do -> int { int z = o + k; do_return z * e; };
      o += do { do_return y; };
    }
  }
  return s * 100 + o;
}
FN(handler, int o) {
  int s = 0;
  if (case [0, int v] or [int v, 0] = p) {
    template for (auto e : {1, 2}) {
      s = s * 10 + do -> int { if (e == 2) do_return v; do_return o + v; };
    }
  }
  return s;
}
FN(writes) {
  int n = 0;
  template for (auto y : p) {
    template for (auto e : {1, 2}) {
      (do { n = n * 10 + y * e; });
    }
  }
  return n;
}
FN(statics) {
  int s = 0;
  template for (auto y : p) {
    template for (auto e : {1, 2}) {
      s = s * 10 + do -> int {
        static int n = 0;
        struct L { int v; };
        L l{++n};
        do_return l.v;
      };
    }
  }
  return s;
}
FN(lambdas, int o) {
  int s = 0;
  template for (auto y : p) {
    template for (auto e : {1, 2}) {
      auto l = [&] { return do -> int { do_return o * e + y; }; };
      s = s * 10 + do -> int { do_return [o, y] { return o + y; }(); } + l();
    }
  }
  return s;
}
FN(leaves, int o) {
  template for (auto y : p) {
    template for (auto e : {1, 2, 3}) {
      int r = do -> int { if (e * y == 6) return o; if (e == 2) continue; do_return 1; };
      o += r;
    }
  }
  return -1;
}
FN(in_generic_lambda, int o) {
  return [&](auto k) {
    int s = 0;
    template for (auto y : p) {
      template for (auto e : {1, 2}) {
        s += do -> int { do_return o * k + y * e; };
      }
    }
    return s;
  }(2);
}

int main() {
  check(one_statement(P{1, 2}, 3) == 36);
  // k = 2: (3 + 2) * 1, o = 4: (4 + 2) * 2, o = 5; k = 3: 5 + 3, o = 7:
  // (7 + 3) * 2, o = 9.
  check(nested(P{1, 2}, 3) == (((5 * 10 + 12) * 10 + 8) * 10 + 20) * 100 + 9);
  check(handler(P{0, 3}, 4) == 73);
  check(handler(P{3, 0}, 4) == 73);
  check(writes(P{1, 2}) == ((1 * 10 + 2) * 10 + 2) * 10 + 4);
  // A static local is one for each copy of the body.
  check(statics(P{1, 2}) == 1111);
  check(statics(P{1, 2}) == 2222);
  check(lambdas(P{1, 2}, 3) == (((4 + 4) * 10 + 4 + 7) * 10 + 5 + 5) * 10 + 5 + 8);
  check(leaves(P{1, 2}, 3) == 6);
  check(in_generic_lambda(P{1, 2}, 3) == 4 * 6 + 1 + 2 + 2 + 4);
  return failures;
}
