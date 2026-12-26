// RUN: %clangxx -std=c++20 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++23 -O2 %s -o %t
// RUN: %t

// The members of a local class of a lambda in a default member initializer are
// its own, not the members of the class of the initializer (see
// SemaCXX/local-class-enclosing-this-scope.cpp): their default arguments, the
// types of their parameters, their noexcept-specifiers and their trailing return
// types name them.

struct NSDMI {
  int outer = 5;
  int d = [] {
    struct L {
      int x;
      int y = 2;
      decltype(y) z = 3;
      int i(int a = sizeof(x)) { return a; }
      int j(decltype(y) a, int b = sizeof(y)) { return a + b; }
      int k() noexcept(noexcept(x)) { return x; }
      auto m() -> decltype(x) { return x; }
      static int n(int a = sizeof(y)) { return a; }
    };
    static_assert(noexcept(L{1}.k()));
    // sizeof(int) + (1 + sizeof(int)) + 1 + 1 + sizeof(int)
    return L{1}.i() + L{1}.j(1) + L{1}.k() + L{1}.m() + L::n();
  }();
  // The class of the initializer is still the class of 'this' in it.
  int e = [this] { return outer; }();
};

int main() {
  NSDMI n;
  if (n.d != 3 * int(sizeof(int)) + 3)
    return 1;
  if (n.e != 5)
    return 2;
  return 0;
}
