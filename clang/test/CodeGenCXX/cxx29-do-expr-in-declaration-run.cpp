// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 -g %s -o %t
// RUN: %t
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++29 -debug-info-kind=limited -emit-llvm -o /dev/null %s

// The body of a do-expression in a declaration: in decltype, in a
// requires-clause, in a default argument (also after a parameter whose type is
// `auto`, and with a default argument in it), in an initializer of a member or
// of a variable template. Its lambdas, local classes, expansion statements and
// patterns belong to the body.

struct P { int a, b; };
consteval int id(int x) { return x; }

template <class T>
auto trailing(T t) -> decltype(do {
  int n = 0;
  template for (constexpr int i : {1, 2}) { n += i; }
  do_return n;
}) { return t; }

template <class T>
int constrained(T t) requires (do {
  int k = 4;
  do_return [&](auto z) { return k; }(1) == 4;
}) { return t; }

auto after_auto = [](auto y, int x = do {
  int s = 0;
  template for (constexpr int i : {1, 2}) {
    template for (constexpr int j : {3, 4}) { s += j; }
  }
  do_return s;
}) { return x + y; };

auto not_generic = [](int x = do {
  int s = 0;
  template for (constexpr int i : {1, 2}) { s += i; }
  do_return s;
}) { return x; };

template <class T>
int variable = do {
  int s = 0;
  template for (constexpr int i : {1, 2}) {
    if (case [0, int v] = P{0, 5}) { s += v; }
    if (case [int v, 5] or [5, int v] = P{i, 5}) { s += v; }
  }
  do_return s;
};

int inner(int y = 7) { return y; }
int outer(int x = do { do_return inner(); }) { return x; }
int captured(int x = do { int k = 2; do_return [=] { return [=] { return k; }(); }(); }) { return x; }

// The member functions of a local class are defined although the operand is not
// evaluated.
using Local = decltype(do {
  struct S {
    int member() { int c = 3; return c; }
    static int function() { int c = 4; return c; }
  };
  do_return S{};
});
struct Member {
  int m = do {
    struct L { static int g() { int w = 7; return w; } };
    do_return L::g();
  };
  int n = do {
    int k = id(2);
    int sum = 0;
    template for (constexpr int i : {1, 2}) { sum += id(i); }
    if (int v = id(3)) { sum += v; }
    do_return k + sum;
  };
};

int main() {
  if (trailing(1) != 1) return 1;
  if (constrained(2) != 2) return 2;
  if (after_auto(1) != 15) return 3;
  if (not_generic() != 3) return 4;
  if (variable<int> != 13) return 5;
  if (outer() + outer() != 14) return 6;
  if (captured() != 2) return 7;
  if (Local{}.member() != 3 || Local::function() != 4) return 8;
  if (Member{}.m != 7 || Member().m != 7) return 9;
  if (Member{}.n != 8 || Member().n != 8) return 10;
  return 0;
}
