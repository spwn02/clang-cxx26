// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// The result of a match is copied from a member of a temporary of its handler
// before the temporary is destroyed, in a template as well as outside of one
// (in a template the member was read after the destructor had run). The IR is
// checked in match-handler-temporary-template.cpp.

#include <stdio.h>

static int failed = 0;
#define EXPECT(CALL, VALUE)                                                   \
  do {                                                                        \
    int Got = (CALL);                                                         \
    if (Got != (VALUE)) {                                                     \
      ++failed;                                                               \
      printf("FAIL line %d: %s: got %d, wanted %d\n", __LINE__, #CALL, Got,   \
             (int)(VALUE));                                                   \
    }                                                                         \
  } while (0)

struct M {
  int v;
  M(int x) : v(x) {}
  M(const M &o) : v(o.v) {}
  M(M &&o) : v(o.v) {}
};
struct H {
  M m;
  H(int x) : m(x) {}
  ~H() { m.v = -1; }
};

M plain(int x) { return match (x) { case _ => H{x + 4}.m; }; }
template <class T> M tmpl(int x) { return match (x) { case _ => H{x + 4}.m; }; }
template <class T> M tmpl_cases(int x) {
  return match (x) { case 0 => H{x + 4}.m; case _ => H{x + 5}.m; };
}
template <class T> M guarded(int x) {
  return match (x) { case int k if (k > 3) => H{k}.m; case _ => H{x + 10}.m; };
}
constexpr auto generic = [](auto x) -> M {
  return match (x) { case _ => H{x + 4}.m; };
};

int main() {
  EXPECT(plain(1).v, 5);
  EXPECT(tmpl<int>(1).v, 5);
  EXPECT(tmpl_cases<int>(0).v, 4);
  EXPECT(tmpl_cases<int>(2).v, 7);
  EXPECT(guarded<int>(5).v, 5);
  EXPECT(guarded<int>(1).v, 11);
  EXPECT(generic(1).v, 5);
  return failed;
}
