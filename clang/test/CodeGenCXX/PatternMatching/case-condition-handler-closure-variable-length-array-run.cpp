// RUN: %clangxx -std=c++29 -Wno-vla-cxx-extension -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -Wno-vla-cxx-extension -O2 %s -o %t
// RUN: %t

// A lambda-expression of a handler has one closure type for the copies of the
// handler also where it captures the size of an array of variable length. The
// size is the one of the array that the copy declares, and the local classes
// that name the closure type are those of each copy.

struct P {
  int a, b;
};

template <class F> struct Box {
  F f;
  int k = 1;
  int m() const { return f(); }
};

template <class T> int count(const T &) {
  static int n = 0;
  return ++n;
}

#define COUNT(Array) (int)(sizeof(Array) / sizeof(*Array))

// The value of a function for {0, 7}, {9, 0} and {0, 1}.
#define FUNCTION(Name, ...)                                                    \
  int Name(P p) {                                                              \
    if (case [0, int v] or [int v, 0] = p) {                                   \
      int a[v];                                                                \
      a[0] = v;                                                                \
      auto l = [&] { return a[0] * 10 + COUNT(a); };                           \
      __VA_ARGS__                                                              \
    }                                                                          \
    return -1;                                                                 \
  }

FUNCTION(called, return l();)
FUNCTION(oneType, return count(l);)
FUNCTION(member, struct A {
  decltype(l) x;
  int g() { return x(); }
}; return A{l}.g();)
FUNCTION(base, struct A : Box<decltype(l)> {
  int g() { return this->m() + this->k; }
}; return A{l}.g();)
FUNCTION(initializer, struct A {
  decltype(l) x;
  int k = 1;
  int y = x() + this->k;
}; return A{l}.y;)
FUNCTION(usingDeclaration, struct A : Box<decltype(l)> {
  using Box<decltype(l)>::k;
  int g() { return k; }
}; return A{l}.g();)
FUNCTION(classInLambda, auto g = [&](auto x) {
  struct A { decltype(x) y; };
  return A{x};
}; return g(l).y();)

// Several dimensions, a pointer to an array and a type.
int types(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    typedef int Row[v + 1];
    Row a[v][3];
    a[0][0][0] = v;
    Row *q = a[0];
    typedef char T[v + 2];
    auto l = [&, q] {
      return COUNT(a) * 1000 + COUNT(a[0][0]) * 100 + COUNT(*q) * 10 +
             (int)sizeof(T) + q[0][0];
    };
    struct A {
      decltype(l) x;
      int g() { return x(); }
    };
    return A{l}.g();
  }
  return -1;
}

// A handler in a handler: the lambda is copied for the candidates of both.
int nested(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    int a[v];
    if (case [1, int w] or [int w, 1] = q) {
      int b[w];
      auto l = [&] { return COUNT(a) * 10 + COUNT(b); };
      struct A {
        decltype(l) x;
        int g() { return x(); }
      };
      return A{l}.g() * 10 + count(l);
    }
  }
  return -1;
}

// The array is outside of the handler.
int outside(P p, int n) {
  int a[n];
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] { return COUNT(a) * 10 + v; };
    struct A {
      decltype(l) x;
      int g() { return x(); }
    };
    return A{l}.g();
  }
  return -1;
}

int inMatch(P p) {
  return match (p) {
    case [0, int v] or [int v, 0] => do -> int {
      int a[v];
      auto l = [&] { return COUNT(a); };
      struct A {
        decltype(l) x;
        int g() { return x(); }
      };
      do_return A{l}.g() * 10 + count(l);
    };
    case _ => -1;
  };
}

int failures = 0;

void check(int (*f)(P), int first, int second, int third) {
  if (f({0, 7}) != first)
    ++failures;
  if (f({9, 0}) != second)
    ++failures;
  if (f({0, 1}) != third)
    ++failures;
  if (f({3, 4}) != -1)
    ++failures;
}

int main() {
  check(called, 77, 99, 11);
  check(oneType, 1, 2, 3);
  check(member, 77, 99, 11);
  check(base, 78, 100, 12);
  check(initializer, 78, 100, 12);
  check(usingDeclaration, 1, 1, 1);
  check(classInLambda, 77, 99, 11);
  check(types, 7896, 10120, 1224);
  check(inMatch, 71, 92, 13);
  if (nested({0, 7}, {1, 5}) != 751 || nested({9, 0}, {4, 1}) != 942 ||
      nested({0, 1}, {2, 2}) != -1 || nested({1, 0}, {1, 8}) != 183)
    ++failures;
  if (outside({0, 7}, 4) != 47 || outside({9, 0}, 5) != 59)
    ++failures;
  return failures;
}
