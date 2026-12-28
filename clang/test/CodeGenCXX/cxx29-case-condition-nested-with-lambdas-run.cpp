// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2

// A lambda, or a local class, in the handler of a case condition that is in the
// handler of another one, or in an expansion statement in it: the inner
// condition is expanded while the outer handler is parsed, where the names of
// the outer pattern have no type, and again for each candidate of the outer
// one. The closure type of the first expansion is not that of the others.

struct P { long a; int b; };

#define OUTER if (case [0, auto k] or [auto k, 0] = p)
#define NESTED(NAME, INNER, ...)                                               \
  int NAME(P p) { OUTER { INNER { __VA_ARGS__ } } return -1; }                 \
  template <class T> int NAME##_t(T p) { OUTER { INNER { __VA_ARGS__ } } return -1; }
#define EACH(NAME, ...)                                                        \
  NESTED(NAME##_or, if (case [0, auto w] or [auto w, 0] = p), __VA_ARGS__)     \
  NESTED(NAME##_type, if (case [0, int w] or [_, int w] = p), __VA_ARGS__)     \
  NESTED(NAME##_while, while (case [0, auto w] or [auto w, 0] = p), __VA_ARGS__) \
  NESTED(NAME##_each, template for (auto w : {5}), __VA_ARGS__)

EACH(generic, return [](auto q) -> int { return sizeof(q); }(k);)
EACH(plain, return [](int q) -> int { return q; }(sizeof(k));)
EACH(variable, auto l = [&](auto q) { return sizeof(k) + q; }; return l(0);)
EACH(init, auto l = [m = k](auto q) { return sizeof(m) + q; }; return l(0);)
EACH(member, struct L { decltype(k) m; int g() { return [](auto q) -> int { return sizeof(q); }(m); } }; return L{k}.g();)
EACH(in_lambda, return [&](auto q) { struct L { decltype(k) a; }; return (int)sizeof(L); }(w);)
EACH(class_in, return [k = k] { struct L { decltype(k) m; int g() { return sizeof(m); } }; return L{k}.g(); }();)
EACH(class_in_ref, return [&] { struct L { decltype(k) m; }; L l{k}; return (int)sizeof(l.m); }();)
EACH(two_returns, return [&] { if (k == 77) return 1; struct L { decltype(k) m; }; return (int)sizeof(L); }();)
EACH(twice, return [&](auto q) { return [&](auto r) { return sizeof(k) + q - r; }(1); }(1);)

int bad = 0;
void check(int (*f)(P)) { bad += f({0, 3}) != 4 || f({3, 0}) != 8 || f({2, 2}) != -1; }
#define CHECK(NAME)                                                            \
  check(NAME##_or), check(NAME##_type), check(NAME##_while), check(NAME##_each); \
  check(NAME##_or_t<P>), check(NAME##_type_t<P>), check(NAME##_while_t<P>), check(NAME##_each_t<P>);

int main() {
  CHECK(generic) CHECK(plain) CHECK(variable) CHECK(init) CHECK(member)
  CHECK(in_lambda) CHECK(twice) CHECK(class_in) CHECK(class_in_ref)
  CHECK(two_returns)
  return bad;
}
