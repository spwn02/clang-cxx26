// P3568R4: break label; / continue label;
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s -fexperimental-new-constant-interpreter -DNO_EXPANSION
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify=cxx26 %s -DCXX26

#ifndef CXX26
#if __cpp_break_label != 202611L
#error "__cpp_break_label"
#endif
#else
#ifdef __cpp_break_label
#error "__cpp_break_label is C++29"
#endif
#endif

#ifndef CXX26
// expected-no-diagnostics
#endif

void basic(int n) {
  outer: for (int i = 0; i < n; ++i)
    for (int j = 0; j < n; ++j) {
      if (j) break outer;
      else continue outer;
    }
#ifdef CXX26
  // cxx26-error@-4 {{named 'break' is only supported in C2y and C++29}}
  // cxx26-error@-4 {{named 'continue' is only supported in C2y and C++29}}
#endif
}

#ifndef CXX26
// A chain of labels: every label names the statement.
void chain(int n) {
  a: b: while (n) { break a; }
  c: d: while (n) { continue c; break d; }
}

// Duplicate and nested labels are allowed; the innermost one wins.
void duplicates(int n) {
  a: for (;;) {
    a: for (;;) { break a; }
    break a;
  }
  a: while (n) { break a; }
}

void in_switch(int n) {
  s: switch (n) { case 1: for (;;) { break s; } }
}

constexpr int f(int n) {
  int r = 0;
  outer: for (int i = 0; i < n; ++i)
    for (int j = 0; j < n; ++j) {
      if (j == 2) continue outer;
      if (i == 3) break outer;
      r++;
    }
  return r;
}
static_assert(f(5) == 6);

constexpr int k() {
  int r = 0;
  s: switch (3) { case 3: for (;;) { r = 7; break s; } case 4: r = 9; }
  return r;
}
static_assert(k() == 7);

// A pattern-matching arm and a do expression inside a labeled loop.
int arms(int n) {
  int r = 0;
  o: for (int i = 0; i < 5; ++i) {
    match (i) { case 2 => break o; case _ => ++r; }
  }
  return r;
}

template <class T> constexpr int tf(T n) {
  int r = 0;
  o: for (T i = 0; i < n; ++i) {
    for (;;) { if (i == 2) break o; ++r; break; }
  }
  return r;
}
static_assert(tf(5) == 2);

#ifndef NO_EXPANSION
constexpr int g() {
  int r = 0;
  outer: for (int i = 0; i < 5; ++i) {
    template for (auto x : {1, 2, 3}) {
      if (x == 2) continue outer;
      if (i == 3) break outer;
      r += x;
    }
    r += 100;
  }
  return r;
}
static_assert(g() == 3);

constexpr int h() {
  int r = 0;
  e: template for (auto x : {1, 2, 3}) { if (x == 2) break e; r += x; }
  return r;
}
static_assert(h() == 1);
#endif
#endif
