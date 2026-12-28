// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2

// An expansion statement in a do-expression in the type of a function template
// names a parameter of the function: the parameter that template argument
// deduction makes was looked for in what the statement instantiates.

template <class T>
auto trailing(T t) -> decltype(do {
  template for (constexpr int i : {1, 2}) {
    if (i == 2)
      do_return t;
  }
  do_return t;
}) {
  return t + 1;
}

template <class T, class... Ts>
auto pack(T t, Ts... ts) -> decltype(do {
  int n[] = {1, 2};
  template for (auto &e : n) {
    do_return (t + ... + ts) * e;
  }
  do_return (t + ... + ts) * 1;
}) {
  return (t + ... + ts);
}

template <class T> struct S {
  template <class U>
  auto member(T t, U u) -> decltype(do {
    template for (auto e : {1, 2}) {
      auto l = [&] { return t + u + e; };
      do_return l();
    }
    do_return t + u + 0;
  }) {
    return t + u;
  }
};

int main() {
  static_assert(__is_same(decltype(trailing('a')), char));
  static_assert(__is_same(decltype(pack(1, 2L, 'a')), long));
  static_assert(__is_same(decltype(S<short>().member(1, 2L)), long));
  if (trailing(1) != 2)
    return 1;
  if (pack(1, 2L, 3) != 6)
    return 2;
  if (S<int>().member(1, 2L) != 3)
    return 3;
}
