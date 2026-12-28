// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// A local class or an enumeration that is declared for each element of a pack (in
// a do-expression in the pattern of a fold-expression), or for the alternatives
// of an or-pattern that give a name it uses another type, is another type for
// each: they had one mangled name, and the functions and the variables of one
// were those of the other.

extern "C" int printf(const char *, ...);
template <class F> int once(F) { static int n = 0; return ++n; }
template <class... T> int classfold(T... xs) { int r = 0; ((r = r * 10 + do { struct L { T v; }; do_return once(L{xs}); }), ...); return r; }
template <class... T> int statfold(T... xs) { int r = 0; ((r = r * 10 + do { static int n = sizeof(xs); do_return n++; }), ...); return r; }
template <class... T> int enumfold(T... xs) { int r = 0; ((r = r * 10 + do { enum E { e = sizeof(xs) }; do_return once(e); }), ...); return r; }
template <class... T> int sizefold(T... xs) { return (0 + ... + do { struct L { T v[2]; static int s() { return sizeof(v); } }; do_return L::s(); }); }
template <class... T> int lamfold(T... xs) { int r = 0; ((r = r * 10 + do { auto l = [] { return sizeof(T); }; do_return once(l) + 0 * l(); }), ...); return r; }

struct Q { int a; long b; };
// the class has another type of member for each alternative: two classes
int plain(Q q) { if (case [auto x, 1] or [1, auto x] = q) { struct L { decltype(x) v; static int s() { return sizeof(v); } }; return once(L{x}) * 10 + L::s(); } return -1; }
template <class T> int tmpl(T q) { if (case [auto x, 1] or [1, auto x] = q) { struct L { decltype(x) v; static int s() { return sizeof(v); } }; return once(L{x}) * 10 + L::s(); } return -1; }
template <class T> int en(T q) { if (case [auto x, 1] or [1, auto x] = q) { enum E : decltype(x) { e }; return once(e) * 10 + sizeof(E); } return -1; }
inline int inl(Q q) { return match (q) { case [auto x, 1] or [1, auto x] => do { struct L { decltype(x) v; static int s() { return sizeof(v); } }; do_return once(L{x}) * 10 + L::s(); }; case _ => -1; }; }

// a class that is declared before it is defined
template <class... T> int fwd(T... xs) { return (0 + ... + do { struct L; struct K { L *p; }; struct L { T v[3]; static int s() { return sizeof(v); } }; do_return L::s() + 0 * once(K{}); }); }
int fwdfor() { int r = 0; template for (auto x : {1, 2L}) { using T = decltype(x); }; template for (constexpr int i : {1, 2}) { struct L; struct K { L *p; }; struct L { char v[i]; static int s() { return sizeof(v); } }; r = r * 10 + L::s() + 0 * once(K{}); } return r; }
inline int fwdfori() { int r = 0; template for (constexpr int i : {1, 2}) { struct L; struct K { L *p; }; struct L { char v[i]; static int s() { return sizeof(v); } }; r = r * 10 + L::s() + 0 * once(K{}); } return r; }
// nested, twice in one function, with the same name elsewhere in the function
template <class... T> int mixed(T... xs) {
  struct L { static int s() { return 100; } };
  int r = L::s() + (0 + ... + do { struct L { T v; static int s() { return sizeof(v); } }; do_return L::s(); });
  { struct L { static int s() { return 1000; } }; r += L::s(); }
  return r + (0 + ... + do { struct L { T v[2]; static int s() { return sizeof(v); } }; do_return L::s(); });
}

int main() {
  // CHECK: 11 22
  printf("%d %d\n", classfold(1, 2L), classfold(1, 2L));
  // CHECK: 48 59
  printf("%d %d\n", statfold(1, 2L), statfold(1, 2L));
  // CHECK: 11 22
  printf("%d %d\n", enumfold(1, 2L), enumfold(1, 2L));
  // CHECK: 24
  printf("%d\n", sizefold(1, 2L));
  // CHECK: 11 22
  printf("%d %d\n", lamfold(1, 2L), lamfold(1, 2L));
  // CHECK: 14 18 24
  printf("%d %d %d\n", plain({5, 1}), plain({1, 5}), plain({5, 1}));
  // CHECK: 14 18 24
  printf("%d %d %d\n", tmpl(Q{5, 1}), tmpl(Q{1, 5}), tmpl(Q{5, 1}));
  // CHECK: 14 18 24
  printf("%d %d %d\n", en(Q{5, 1}), en(Q{1, 5}), en(Q{5, 1}));
  // CHECK: 14 18 24
  printf("%d %d %d\n", inl({5, 1}), inl({1, 5}), inl({5, 1}));
  // CHECK: 36 12 12 1136
  printf("%d %d %d %d\n", fwd(1, 2L), fwdfor(), fwdfori(), mixed(1, 2L));
}
