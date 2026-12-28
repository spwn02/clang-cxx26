// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2

// The local classes and the static variables of the do-expressions of a
// default argument, a default member initializer, a variable template and an
// alias template have names of their own: two of the same name in one body, in
// two iterations of an expansion statement, or in two alias templates, had the
// same symbol, and one of them was used for both.

#define TWO_CLASSES                                                            \
  do {                                                                         \
    int a;                                                                     \
    { struct S { static int g() { return 1; } }; a = S::g(); }                 \
    { struct S { static int g() { return 2; } }; a = a * 10 + S::g(); }        \
    do_return a;                                                               \
  }
#define ITERATIONS                                                             \
  do {                                                                         \
    int s = 0;                                                                 \
    template for (constexpr int i : {1, 2}) {                                  \
      struct S { static int g() { return i; } };                               \
      s = s * 10 + S::g();                                                     \
    }                                                                          \
    do_return s;                                                               \
  }
#define ITERATIONS_STATIC                                                      \
  do {                                                                         \
    int s = 0;                                                                 \
    template for (constexpr int i : {1, 2}) { static int v = i; s = s * 10 + v; } \
    do_return s;                                                               \
  }
#define STATICS                                                                \
  do {                                                                         \
    int s = 0;                                                                 \
    { static int v = 1; s = v; }                                               \
    { static int v = 2; s = s * 10 + v; }                                      \
    do_return s;                                                               \
  }

template <class T> int f1(int n = TWO_CLASSES) { return n; }
template <class T> int f2(int n = ITERATIONS) { return n; }
template <class T> int f3(int n = ITERATIONS_STATIC) { return n; }
template <class T> int f4(int n = STATICS) { return n; }
inline int g1(int n = TWO_CLASSES) { return n; }
inline int g2(int n = ITERATIONS) { return n; }
inline int g3(int n = ITERATIONS_STATIC) { return n; }
inline int g4(int n = STATICS) { return n; }

struct X { int a = TWO_CLASSES, b = ITERATIONS, c = ITERATIONS_STATIC, d = STATICS; };
template <class T> struct Y { int a = TWO_CLASSES, b = ITERATIONS, c = ITERATIONS_STATIC, d = STATICS; };
template <class T> inline int v1 = TWO_CLASSES;
template <class T> inline int v2 = ITERATIONS;
template <class T> inline int v4 = STATICS;

template <class T> using A = decltype(do { struct S { int g() { return 1; } }; do_return S{}; });
template <class T> using B = decltype(do { struct S { int g() { return 2; } }; do_return S{}; });

// A linkage-specification is not in the name.
extern "C++" { template <class T> using C = decltype(do { struct S { int g() { return 3; } }; do_return S{}; }); }
extern "C++" { template <class T> using D = decltype(do { struct S { int g() { return 4; } }; do_return S{}; }); }
extern "C++" { int h1(int n = do { struct S { static int g() { return 5; } }; do_return S::g(); }) { return n; } }
extern "C++" { int h2(int n = do { struct S { static int g() { return 6; } }; do_return S::g(); }) { return n; } }

int main() {
  int bad = 0;
  auto is12 = [&](int v) { bad += v != 12; };
  is12(f1<int>()), is12(f2<int>()), is12(f3<int>()), is12(f4<int>());
  is12(g1()), is12(g2()), is12(g3()), is12(g4());
  X x;
  is12(x.a), is12(x.b), is12(x.c), is12(x.d);
  Y<int> y;
  is12(y.a), is12(y.b), is12(y.c), is12(y.d);
  is12(v1<int>), is12(v2<int>), is12(v4<int>);
  is12(A<int>().g() * 10 + B<int>().g());
  bad += C<int>().g() * 10 + D<int>().g() != 34;
  bad += h1() * 10 + h2() != 56;
  return bad;
}
