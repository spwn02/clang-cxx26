// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o /dev/null %s

// expected-no-diagnostics

// The operand of a splice is a constant-expression: a lambda does not capture
// the variable that it names, also if it is rebuilt.

struct S {
  int a, b;
  constexpr int sum() const {
    int s = 0;
    template for (constexpr auto r : {^^S::a, ^^S::b})
      { s += [this] { return this->[:r:]; }(); }
    return s;
  }
};

constexpr int inExpansionStatement(S o) {
  int s = 0;
  template for (constexpr auto r : {^^S::a, ^^S::b}) {
    s += [&] { return o.[:r:]; }();
    s += [=] { return o.[:r:]; }();
    s += [](S p) { return p.[:r:]; }(o);
    s += [](auto p) { return p.[:r:]; }(o);
    s += [&](auto x) { return o.[:r:] + x - x; }(1);
    s += [p = &o] { return p->[:r:]; }();
    [&] { o.[:r:] = 1; }();
  }
  return s * 10 + o.a + o.b;
}
static_assert(inExpansionStatement({1, 2}) == 182);
static_assert(S{1, 2}.sum() == 3);

template <class T> constexpr int inTemplate(T o) {
  constexpr auto r = ^^T::b;
  int s = [&] { return o.[:r:]; }() + [](auto p) { return p.[:r:]; }(o);
  template for (constexpr int i : {1, 2}) { s += [&] { return o.[:r:] * i; }(); }
  return s;
}
static_assert(inTemplate(S{1, 2}) == 10);

int run(S o) { return inExpansionStatement(o) + inTemplate(o) + o.sum(); }
