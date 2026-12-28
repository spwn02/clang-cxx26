// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2

// A function or an extern variable that is declared in the body of an expansion
// statement is the one of the enclosing namespace. The declaration was one of
// the statement, which is a dependent context: the call of the function could
// not be generated ("cannot compile this l-value expression yet"), and in a
// template it was an assertion.

namespace n {
int twice(int x);
int twice(long x, int factor);
extern int value;

int plain(int p) {
  template for (auto u : {1}) {
    int twice(int);
    return twice(p);
  }
  return -1;
}

template <class T> int in_template(T p) {
  int r = 0;
  template for (auto u : {1, 2}) {
    int twice(int);
    extern int value;
    r += twice(p) + value + u;
  }
  return r;
}

// Each block has default arguments of its own.
int default_arguments() {
  int r = 0;
  template for (auto u : {5, 6}) {
    int twice(int = 5);
    int twice(long, int = sizeof(u) + 1);
    r = r * 100 + twice() + twice(2L);
  }
  return r;
}

struct S {
  int member(int p) {
    template for (auto u : {1}) {
      int twice(int), (*pointer)(int) = twice;
      auto lambda = [&] {
        int twice(int);
        return twice(p + 1);
      };
      return pointer(p) * 100 + lambda();
    }
    return -1;
  }
};

auto generic = [](auto p) {
  template for (auto u : {1}) {
    template for (auto w : {2}) {
      int twice(int);
      int twice(int);
      return twice(p) + u + w;
    }
  }
};

int value = 4;
int twice(int x) { return x * 2; }
int twice(long x, int factor) { return x * factor; }
} // namespace n

int main() {
  if (n::plain(3) != 6)
    return 1;
  if (n::in_template(3) != (6 + 4 + 1) + (6 + 4 + 2))
    return 2;
  if (n::default_arguments() != (10 + 10) * 100 + (10 + 10))
    return 3;
  if (n::S().member(3) != 608)
    return 4;
  if (n::generic(3) != 9)
    return 5;
}
