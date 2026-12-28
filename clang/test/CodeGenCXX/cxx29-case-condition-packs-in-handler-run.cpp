// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// P2688R6: what the handler of an or-pattern declares is one entity for the
// alternatives that give the names it uses the same types, and another one
// where they do not: a pack that the alternatives give other elements is one of
// those names. A lambda-expression that names a pack had a closure type for
// each copy of the handler, and the one that has only the size of the pack had
// the size of the first alternative.

extern "C" int printf(const char *, ...);
// packs that the alternatives give other elements; sizes; ordinary code
template <class F> int once(F) { static int n = 0; return ++n; }
struct S3 { int a; long b; int c; };
// the pack is the binding pack of the pattern: equal types in the copies -> one closure type
template <class T> int same(T v) {
  if (case [int x, 1, auto... xs] or [1, int x, auto... xs] = v) return once([=] { return (x + ... + xs); }) * 10 + (int)sizeof...(xs);
  return -1;
}
struct M { int a, b, c, d; };
template <class T> int val(T v) {
  if (case [1, auto... xs] or [auto... xs, 1] = v) return [=] { return (0 + ... + xs) * 10 + (int)sizeof...(xs); }();
  return -1;
}
template <class T> int count(T v) {
  if (case [1, auto... xs] or [auto... xs, 1] = v) return [=] { static int n = 0; ++n; return n * 100 + (0 + ... + (int)sizeof(xs)); }();
  return -1;
}
struct K { int a; int b; long c; }; // {1, ...}: (int, long); {..., 1}: (int, int)
template <class T> int only_size(T v) {
  if (case [1, auto... xs] or [auto... xs, _, 1] = v) return [] { return (int)sizeof...(xs); }();
  return -1;
}
// statics directly in a fold with a do expression
template <class... T> int dofold(S3 p, T... xs) {
  int r = 0;
  if (case [int x, _, 1] or [1, _, int x] = p) { ((r = r * 10 + do { static int n = sizeof(xs); do_return n++; }), ...); }
  return r;
}
// a local class in a do expression in a fold
template <class... T> int classfold(S3 p, T... xs) {
  int r = 0;
  if (case [int x, _, 1] or [1, _, int x] = p) { ((r = r * 10 + do { struct L { T v; }; do_return once(L{xs}); }), ...); }
  return r;
}

int main() {
  // CHECK: 12 22 32
  printf("%d %d %d\n", same(M{5, 1, 2, 3}), same(M{1, 5, 2, 3}), same(M{5, 1, 2, 3}));
  // CHECK: 93 93 -1
  printf("%d %d %d\n", val(M{1, 2, 3, 4}), val(M{2, 3, 4, 1}), val(M{2, 3, 4, 5}));
  // CHECK: 112 108 212
  printf("%d %d %d\n", count(K{1, 2, 3}), count(K{2, 3, 1}), count(K{1, 2, 3}));
  // CHECK: 3 2
  printf("%d %d\n", only_size(M{1, 2, 3, 4}), only_size(M{2, 3, 4, 1}));
  // CHECK: 48 59 70
  printf("%d %d %d\n", dofold({5, 0, 1}, 1, 2L), dofold({1, 0, 5}, 1, 2L), dofold({5, 0, 1}, 1, 2L));
  // CHECK: 11 22 11
  printf("%d %d %d\n", classfold({5, 0, 1}, 1, 2L), classfold({1, 0, 5}, 1, 2L), classfold({5, 0, 1}, 1, 2));
}
