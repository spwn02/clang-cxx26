// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// The copies of a handler share a local class when the names that the class
// mentions have the same types in them, and have a class each otherwise. A name
// that only the constraint of a member function mentions was not looked at for
// a class in the body of an expansion statement: the class of the copy for
// `int` was the class of the copy for `long`, with the member function that its
// constraint selects there.

// CHECK: same 1 1 | differ 1 1 | iter 1

extern "C" int printf(const char *, ...);
struct Q { int a; int b; }; struct P2 { int a; long b; };
int *seen[16]; int n;
template <class T, class S> int h(S p) {
  if (case [0, auto a] or [auto a, 0] = p) {
    template for (constexpr int i : {1, 2}) {
      struct M { int *g() const requires (sizeof(a) == 4 && i == 1 && sizeof(T) == 4) { static int x; return &x; } int *g() const { static int y; return &y; } };
      seen[n++] = M{}.g();
    }
    return 1;
  }
  return 0;
}
int main() {
  h<int>(Q{0, 1}); h<int>(Q{1, 0}); h<int>(P2{0, 1}); h<int>(P2{1, 0});
  printf("same %d %d | differ %d %d | iter %d\n", seen[0] == seen[2], seen[1] == seen[3], seen[4] != seen[6], seen[5] != seen[7], seen[0] != seen[1]);
}
